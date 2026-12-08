#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <shlwapi.h>
#include <gdiplus.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>
#include "../catalog.h"
#include "gallery.h"
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"dwmapi.lib")
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace ztfx::practical {
namespace {
using namespace Gdiplus;
using Box=RectF;
constexpr int searchId=902;
constexpr float rail=178,margin=23,gridTop=84,gap=12,footer=38;
constexpr const wchar_t* groups[]={L"All presets",L"Water",L"Weather",L"Fire & sparks",L"Debris",L"Botanical",L"Atmosphere"};
constexpr int section[]={2,1,2,2,1,1,1,1,4,4,3,3,5,5,5,4,6,6,4,6,1,3};
constexpr int curated[]={204,215,126,0,42,111,153,66,31,203,23,138,193,174,187,92,13,83,161,53,74,144};
const Color paper(244,240,233),muted(170,174,177),quiet(135,141,147),accent(255,185,128),
            bg(23,25,29),sidebar(28,30,35),card(35,38,43),line(57,60,65);
std::wstring wide(const char* s){return {s,s+std::char_traits<char>::length(s)};}
std::wstring lower(std::wstring s){for(auto& c:s)c=static_cast<wchar_t>(std::towlower(c));return s;}
bool inside(const Box& b,float x,float y){return b.Contains(x,y);}
void fill(Graphics& g,Box b,Color c){SolidBrush brush(c);g.FillRectangle(&brush,b);}
void stroke(Graphics& g,Box b,Color c,float w=1){Pen p(c,w);g.DrawRectangle(&p,b);}
void label(Graphics& g,Box b,const std::wstring& s,float size,Color c,bool bold=false,bool right=false){
    Font font(L"Segoe UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(c);StringFormat fmt;
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetAlignment(right?StringAlignmentFar:StringAlignmentNear);
    g.DrawString(s.c_str(),-1,&font,b,&fmt,&brush);
}
struct Picture{
    IStream* stream=nullptr;
    std::unique_ptr<Bitmap> bitmap;
    Picture(HINSTANCE module,int id){
        HRSRC res=FindResourceW(module,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        if(!res)return;
        auto data=static_cast<const BYTE*>(LockResource(LoadResource(module,res)));
        if(data)stream=SHCreateMemStream(data,SizeofResource(module,res));
        if(stream)bitmap.reset(Bitmap::FromStream(stream));
        if(bitmap&&bitmap->GetLastStatus()!=Ok)bitmap.reset();
    }
    ~Picture(){bitmap.reset();if(stream)stream->Release();}
};
struct Browser{
    HWND window=nullptr,edit=nullptr;
    HINSTANCE module=reinterpret_cast<HINSTANCE>(&__ImageBase);
    HFONT editFont=nullptr;HBRUSH editBrush=CreateSolidBrush(RGB(35,38,43));
    float scale=1,width=0,height=0,scroll=0,tileWidth=0,tileHeight=0,viewHeight=0;
    int cols=3,group=0,current=0,focus=0,hover=-1,playing=-1,pressed=-1,tick=0;
    float dragOffset=0;
    bool dragging=false,tracking=false;
    std::wstring query;
    std::vector<int> visible;
    std::array<int,std::size(groups)> counts{};
    std::array<std::unique_ptr<Picture>,lookCount> posters;
    std::unique_ptr<Picture> animation;
    explicit Browser(int preset):current(preset),focus(preset){
        counts[0]=lookCount;
        for(const auto& l:looks)++counts[section[l.motion]];
    }
    ~Browser(){if(editFont)DeleteObject(editFont);DeleteObject(editBrush);}
    float origin()const{return rail+margin;}
    float bottom()const{return height-footer;}
    float limit()const{
        int rows=(static_cast<int>(visible.size())+cols-1)/cols;
        return std::max(0.f,rows*(tileHeight+gap)-viewHeight);
    }
    Box item(int i)const{
        return {origin()+(i%cols)*(tileWidth+gap),gridTop+(i/cols)*(tileHeight+gap)-scroll,tileWidth,tileHeight};
    }
    Box nav(int i)const{return {11,119.f+37*i,rail-22,32};}
    Box track()const{return {width-12,gridTop,8,std::max(0.f,viewHeight)};}
    Box thumb()const{
        auto t=track();float range=limit();
        float length=std::min(t.Height,std::max(28.f,t.Height*t.Height/(t.Height+range)));
        return {t.X+2,t.Y+(range?scroll/range*(t.Height-length):0),4,length};
    }
    void update(){InvalidateRect(window,nullptr,FALSE);}
    void play(int slot){
        if(slot==playing)return;
        KillTimer(window,9);animation.reset();playing=slot;tick=0;
        if(slot>=0){
            animation=std::make_unique<Picture>(module,1000+slot);
            if(animation->bitmap)SetTimer(window,9,84,nullptr);
        }
    }
    void filter(){
        visible.clear();
        auto matches=[&](int i){
            auto& look=looks[i];
            return (!group||section[look.motion]==group) &&
                (query.empty()||lower(wide(look.name)+L" "+wide(shelves[look.motion])).find(query)!=std::wstring::npos);
        };
        std::array<bool,lookCount> used{};
        if(!group&&query.empty())for(auto id:curated){if(!used[id]){visible.push_back(id);used[id]=true;}}
        for(int i=0;i<lookCount;++i)if(!used[i]&&matches(i))visible.push_back(i);
        scroll=0;hover=-1;play(-1);
        focus=visible.empty()?-1:visible.front();update();
    }
    void reveal(int slot){
        auto it=std::find(visible.begin(),visible.end(),slot);if(it==visible.end())return;
        Box box=item(int(it-visible.begin()));
        if(box.Y<gridTop)scroll+=box.Y-gridTop;
        else if(box.GetBottom()>bottom())scroll+=box.GetBottom()-bottom();
        scroll=std::clamp(scroll,0.f,limit());
    }
    void layout(){
        RECT r{};GetClientRect(window,&r);scale=GetDpiForWindow(window)/96.f;
        width=r.right/scale;height=r.bottom/scale;viewHeight=std::max(1.f,bottom()-gridTop);
        float available=std::max(10.f,width-origin()-margin);
        cols=std::clamp(int((available+gap)/212),1,5);
        tileWidth=(available-(cols-1)*gap)/cols;tileHeight=std::round(tileWidth*9/16)+47;
        scroll=std::clamp(scroll,0.f,limit());
        float searchWidth=std::clamp(width*.23f,145.f,240.f);
        Box editBox{width-margin-searchWidth+33,23,searchWidth-42,26};
        MoveWindow(edit,int(editBox.X*scale),int(editBox.Y*scale),int(editBox.Width*scale),int(editBox.Height*scale),TRUE);
        update();
    }
    void poster(Graphics& g,int slot,Box box,bool anim){
        if(!posters[slot])posters[slot]=std::make_unique<Picture>(module,2000+slot);
        auto* img=anim&&animation&&animation->bitmap?animation->bitmap.get():posters[slot]->bitmap.get();
        if(!img)return;
        int frame=(anim&&animation&&img==animation->bitmap.get())?tick:0;
        g.DrawImage(img,box,float(frame%4*256),float(frame/4*144),256.f,144.f,UnitPixel);
    }
    void draw(Graphics& g){
        g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeBilinear);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        fill(g,{0,0,width,height},bg);fill(g,{0,0,rail,height},sidebar);
        fill(g,{rail-1,0,1,height},line);
        // A compact four-point star doubles as the RiSirius wordmark.
        PointF star[]={{23,18},{26,28},{35,31},{26,34},{23,44},{20,34},{11,31},{20,28}};
        SolidBrush copper(accent);g.FillPolygon(&copper,star,8);
        label(g,{41,12,128,38},L"RiSirius",24,paper,true);
        label(g,{18,49,150,22},L"Particle library",12,muted);
        fill(g,{15,85,rail-30,1},line);label(g,{18,93,145,20},L"COLLECTIONS",10,quiet,true);
        for(int i=0;i<int(std::size(groups));++i){
            Box b=nav(i);
            if(i==group){fill(g,b,Color(58,49,44));fill(g,{b.X,b.Y+6,2,b.Height-12},accent);}
            label(g,{b.X+10,b.Y,b.Width-40,b.Height},groups[i],13,i==group?accent:muted,i==group);
            label(g,{b.GetRight()-36,b.Y,25,b.Height},std::to_wstring(counts[i]),11,i==group?accent:quiet,false,true);
        }
        label(g,{15,height-79,rail-30,18},L"ON THIS LAYER",10,quiet,true);
        label(g,{15,height-58,rail-24,25},wide(looks[current].name),12,paper,true);
        label(g,{origin(),8,width-origin()-margin-width*.27f,37},groups[group],25,paper,true);
        label(g,{origin(),46,210,21},std::to_wstring(visible.size())+(visible.size()==1?L" preset":L" presets"),12,muted);
        float sw=std::clamp(width*.23f,145.f,240.f);
        Box search{width-margin-sw,17,sw,38};fill(g,search,card);stroke(g,search,GetFocus()==edit?accent:line);
        Pen glass(muted,1.5f);g.DrawEllipse(&glass,search.X+12,29.f,9.f,9.f);g.DrawLine(&glass,search.X+20,37.f,search.X+24,41.f);
        fill(g,{rail,73,width-rail,1},line);
        auto state=g.Save();g.SetClip(Box(origin()-2,gridTop-2,width-origin(),viewHeight+2));
        std::array<bool,lookCount> onScreen{};
        int first=std::max(0,int(scroll/(tileHeight+gap))*cols);
        for(int i=first;i<int(visible.size());++i){
            Box b=item(i);if(b.Y>=bottom())break;
            int slot=visible[i];onScreen[slot]=true;bool active=slot==hover||(GetFocus()!=edit&&slot==focus);
            fill(g,b,card);Box photo{b.X+1,b.Y+1,b.Width-2,b.Height-48};
            poster(g,slot,photo,slot==playing);
            label(g,{b.X+10,b.GetBottom()-44,b.Width-21,23},wide(looks[slot].name),13,paper,true);
            label(g,{b.X+10,b.GetBottom()-23,b.Width-20,18},wide(shelves[looks[slot].motion]),11,muted);
            stroke(g,b,active?accent:(slot==current?Color(162,118,83):line),active?2.f:1.f);
            if(slot==current){
                SolidBrush badge(accent);g.FillEllipse(&badge,b.GetRight()-20,b.Y+7,13.f,13.f);
                Pen ink(bg,1.5f);g.DrawLine(&ink,b.GetRight()-17,b.Y+13,b.GetRight()-14,b.Y+16);
                g.DrawLine(&ink,b.GetRight()-14,b.Y+16,b.GetRight()-10,b.Y+10);
            }
        }
        // Keep only visible thumbnails and one motion strip resident.
        for(int i=0;i<lookCount;++i)if(!onScreen[i])posters[i].reset();
        if(visible.empty())label(g,{origin(),gridTop+20,width-origin()-margin,50},L"No matching presets",18,muted);
        g.Restore(state);
        if(limit()>0)fill(g,thumb(),Color(108,111,117));
        fill(g,{rail,bottom(),width-rail,1},line);
        label(g,{origin(),bottom()+3,width-origin()-margin,31},L"Hover to preview     \u00b7     Click to apply",12,muted);
    }
    void paint(HDC dest){
        RECT rc{};GetClientRect(window,&rc);if(rc.right<=0||rc.bottom<=0)return;
        HDC mem=CreateCompatibleDC(dest);HBITMAP bmp=CreateCompatibleBitmap(dest,rc.right,rc.bottom);
        if(mem&&bmp){
            auto old=SelectObject(mem,bmp);
            {Graphics g(mem);draw(g);}
            BitBlt(dest,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);
        }
        if(bmp)DeleteObject(bmp);if(mem)DeleteDC(mem);
    }
    int hit(float x,float y)const{
        if(x<origin()||y<gridTop||y>=bottom())return -1;
        int col=int((x-origin())/(tileWidth+gap)),row=int((y-gridTop+scroll)/(tileHeight+gap));
        int i=row*cols+col;
        return col<cols&&i>=0&&i<int(visible.size())&&inside(item(i),x,y)?visible[i]:-1;
    }
    void mouse(float x,float y){
        if(dragging){
            auto t=track(),b=thumb();
            scroll=std::clamp((y-dragOffset-t.Y)/std::max(1.f,t.Height-b.Height)*limit(),0.f,limit());update();return;
        }
        int next=hit(x,y);
        if(next!=hover){hover=next;play(hover);update();}
        if(!tracking){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,window,0};tracking=TrackMouseEvent(&t)!=FALSE;}
        bool hand=next>=0;
        for(int i=0;i<int(std::size(groups));++i)hand|=inside(nav(i),x,y);
        SetCursor(LoadCursor(nullptr,hand?IDC_HAND:IDC_ARROW));
    }
    void apply(int slot){if(slot>=0&&slot<lookCount)EndDialog(window,slot+1);}
    bool advancePreview(){
        auto it=std::find(visible.begin(),visible.end(),playing);
        if(it==visible.end()||!animation||!animation->bitmap)return false;
        Box tile=item(int(it-visible.begin()));
        if(tile.GetBottom()<=gridTop||tile.Y>=bottom())return false;
        tick=(tick+1)%16;
        HDC dc=GetDC(window);
        if(!dc)return false;
        {
            Graphics g(dc);g.ScaleTransform(scale,scale);
            g.SetClip(Box(origin(),gridTop,width-origin(),viewHeight));
            // The timer repaints only the moving photograph. The frame, check
            // mark and labels continue to belong to the normal WM_PAINT path.
            if(playing==current)g.ExcludeClip(Box(tile.GetRight()-21,tile.Y+6,15,15));
            poster(g,playing,{tile.X+2,tile.Y+2,tile.Width-4,tile.Height-50},true);
        }
        ReleaseDC(window,dc);return true;
    }
    void click(float x,float y){
        for(int i=0;i<int(std::size(groups));++i)if(inside(nav(i),x,y)){
            group=i;filter();SetFocus(window);return;
        }
        if(limit()>0&&inside(track(),x,y)){
            Box b=thumb();dragOffset=(y>=b.Y&&y<=b.GetBottom())?y-b.Y:b.Height*.5f;
            dragging=true;SetCapture(window);play(-1);mouse(x,y);return;
        }
        pressed=hit(x,y);
        if(pressed>=0)SetCapture(window);
    }
    void moveFocus(int delta){
        if(visible.empty())return;
        auto it=std::find(visible.begin(),visible.end(),focus);
        int index=it==visible.end()?0:int(it-visible.begin());
        focus=visible[std::clamp(index+delta,0,int(visible.size())-1)];
        SetFocus(window);hover=-1;reveal(focus);play(focus);update();
    }
    bool key(WPARAM key,bool typing){
        if(key==VK_ESCAPE){EndDialog(window,0);return true;}
        if(key==VK_RETURN){apply(focus);return true;}
        if(key=='F'&&(GetKeyState(VK_CONTROL)&0x8000)){SetFocus(edit);SendMessage(edit,EM_SETSEL,0,-1);return true;}
        if(key==VK_DOWN||key==VK_UP)moveFocus((key==VK_DOWN?1:-1)*cols);
        else if(key==VK_NEXT||key==VK_PRIOR)moveFocus((key==VK_NEXT?1:-1)*cols*std::max(1,int(viewHeight/(tileHeight+gap))));
        else if(!typing&&(key==VK_HOME||key==VK_END))moveFocus(key==VK_HOME?-lookCount:lookCount);
        else if(!typing&&(key==VK_LEFT||key==VK_RIGHT))moveFocus(key==VK_LEFT?-1:1);
        else return false;
        return true;
    }
};
LRESULT CALLBACK editProc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR ref){
    auto& b=*reinterpret_cast<Browser*>(ref);
    if(msg==WM_GETDLGCODE)return DefSubclassProc(w,msg,wp,lp)|DLGC_WANTARROWS|DLGC_WANTALLKEYS;
    if(msg==WM_KEYDOWN&&b.key(wp,true))return 0;
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS)b.update();
    if((msg==WM_PAINT||msg==WM_PRINTCLIENT)&&GetWindowTextLengthW(w)==0){
        auto result=DefSubclassProc(w,msg,wp,lp);
        HDC dc=msg==WM_PRINTCLIENT?reinterpret_cast<HDC>(wp):GetDC(w);
        RECT rc{};GetClientRect(w,&rc);rc.left+=4;
        auto prior=SelectObject(dc,b.editFont);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(163,168,174));
        DrawTextW(dc,L"Search presets",-1,&rc,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        SelectObject(dc,prior);if(msg==WM_PAINT)ReleaseDC(w,dc);
        return result;
    }
    return DefSubclassProc(w,msg,wp,lp);
}
INT_PTR CALLBACK dialog(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    auto b=reinterpret_cast<Browser*>(GetWindowLongPtrW(w,DWLP_USER));
    if(msg==WM_INITDIALOG){
        b=reinterpret_cast<Browser*>(lp);SetWindowLongPtrW(w,DWLP_USER,lp);b->window=w;b->edit=GetDlgItem(w,searchId);
        SetWindowLongPtrW(b->edit,GWL_EXSTYLE,GetWindowLongPtrW(b->edit,GWL_EXSTYLE)&~WS_EX_CLIENTEDGE);
        SetWindowSubclass(b->edit,editProc,1,reinterpret_cast<DWORD_PTR>(b));
        float s=GetDpiForWindow(w)/96.f;
        b->editFont=CreateFontW(-int(15*s),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        SendMessage(b->edit,WM_SETFONT,reinterpret_cast<WPARAM>(b->editFont),TRUE);
        BOOL dark=TRUE;DwmSetWindowAttribute(w,20,&dark,sizeof(dark));
        SendMessage(b->edit,EM_SETLIMITTEXT,160,0);
        MONITORINFO m{sizeof(m)};GetMonitorInfo(MonitorFromWindow(GetParent(w)?GetParent(w):w,MONITOR_DEFAULTTONEAREST),&m);
        RECT a=m.rcWork;int ww=std::min(int(1000*s),int(a.right-a.left)),hh=std::min(int(680*s),int(a.bottom-a.top));
        SetWindowPos(w,nullptr,(a.left+a.right-ww)/2,(a.top+a.bottom-hh)/2,ww,hh,SWP_NOZORDER);
        b->layout();b->filter();b->focus=b->current;b->reveal(b->current);SetFocus(b->edit);return FALSE;
    }
    if(!b)return FALSE;
    switch(msg){
        case WM_SIZE:b->layout();return TRUE;
        case WM_GETMINMAXINFO:{auto mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMinTrackSize={LONG(620*b->scale),LONG(520*b->scale)};return TRUE;}
        case WM_DPICHANGED:{auto a=reinterpret_cast<RECT*>(lp);SetWindowPos(w,nullptr,a->left,a->top,a->right-a->left,a->bottom-a->top,SWP_NOZORDER);b->layout();return TRUE;}
        case WM_ERASEBKGND:return TRUE;
        case WM_PAINT:{PAINTSTRUCT ps{};auto dc=BeginPaint(w,&ps);b->paint(dc);EndPaint(w,&ps);return TRUE;}
        case WM_PRINTCLIENT:b->paint(reinterpret_cast<HDC>(wp));return TRUE;
        case WM_CTLCOLOREDIT:{auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(244,240,233));SetBkColor(dc,RGB(35,38,43));return reinterpret_cast<INT_PTR>(b->editBrush);}
        case WM_COMMAND:
            if(LOWORD(wp)==searchId&&HIWORD(wp)==EN_CHANGE){wchar_t s[161]{};GetWindowTextW(b->edit,s,161);b->query=lower(s);b->filter();return TRUE;}
            if(LOWORD(wp)==IDCANCEL){EndDialog(w,0);return TRUE;}
            if(LOWORD(wp)==IDOK){b->apply(b->focus);return TRUE;}break;
        case WM_KEYDOWN:return b->key(wp,false);
        case WM_MOUSEMOVE:b->mouse(GET_X_LPARAM(lp)/b->scale,GET_Y_LPARAM(lp)/b->scale);return TRUE;
        case WM_MOUSELEAVE:b->tracking=false;b->hover=-1;b->play(-1);b->update();return TRUE;
        case WM_LBUTTONDOWN:b->click(GET_X_LPARAM(lp)/b->scale,GET_Y_LPARAM(lp)/b->scale);return TRUE;
        case WM_LBUTTONUP:{
            int pressed=b->pressed;
            if(GetCapture()==w)ReleaseCapture();
            if(pressed>=0&&pressed==b->hit(GET_X_LPARAM(lp)/b->scale,GET_Y_LPARAM(lp)/b->scale))b->apply(pressed);
            return TRUE;}
        case WM_CAPTURECHANGED:b->dragging=false;b->pressed=-1;return TRUE;
        case WM_MOUSEWHEEL:{
            b->scroll=std::clamp(b->scroll-GET_WHEEL_DELTA_WPARAM(wp)/120.f*93,0.f,b->limit());
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(w,&p);b->mouse(p.x/b->scale,p.y/b->scale);b->update();return TRUE;}
        case WM_TIMER:if(wp==9&&b->playing>=0&&!b->advancePreview())b->play(-1);return TRUE;
        case WM_CLOSE:EndDialog(w,0);return TRUE;
        case WM_DESTROY:KillTimer(w,9);return TRUE;
    }
    return FALSE;
}
}
int browsePresets(int current){
    GdiplusStartupInput input;ULONG_PTR token{};
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return -1;
    INT_PTR result=0;
    {
        Browser browser(std::clamp(current,0,lookCount-1));
        HWND owner=GetActiveWindow();
        result=DialogBoxParamW(browser.module,MAKEINTRESOURCEW(901),owner,dialog,reinterpret_cast<LPARAM>(&browser));
    }
    GdiplusShutdown(token);
    return result>0&&result<=lookCount?int(result)-1:-1;
}
}
