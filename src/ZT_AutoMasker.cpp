/*
 * ZT Auto Masker - one character image in, one transparent layer per body part out.
 *
 * "Mask this layer..." sends the layer's image (or the current frame) to the ZT Auto Masker engine that
 * Install.bat set up (See-through, a local AI that splits anime art into parts and paints the hidden
 * areas). When it finishes, the parts come back as PNG layers in a new comp, back to front, placed
 * exactly over the original layer, which is switched off.
 *
 * The engine is separate from this effect: it lives wherever Install.bat put it, and the path is read
 * from %APPDATA%\ZinkTools\AutoMasker\home.txt. This effect makes no network calls and needs no key.
 * The effect itself just passes the layer through.
 *
 * Glo=0, Glo2=134217728 (threaded render).
 */
#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "AE_GeneralPlug.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_RELEASE
#define BUILD_VERSION 1

enum {
    ZAM_INPUT = 0,
    ZAM_BUILD, ZAM_PROFILE,
    ZAM_SPEED, ZAM_QUICKFACE,   // appended
    ZAM_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    (void)in_data; (void)params; (void)output;
    PF_SPRINTF(out_data->return_msg, "ZT Auto Masker v%d.%d\rSplits a character into body-part layers with hidden areas painted in.\r"
               "Needs the engine from Install.bat and an NVIDIA GPU. Very GPU intensive, can fail, not always accurate.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    (void)in_data; (void)params; (void)output;
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags = 0;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    (void)in_data; (void)params; (void)output;
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Masker", "Mask this layer...", 0, PF_ParamFlag_SUPERVISE, ZAM_BUILD);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("GPU Profile", 4, 1, "As installed|RTX 5090 class (24 GB+)|RTX 3060 class (12 GB)|Low VRAM (6-8 GB)", ZAM_PROFILE);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Speed", 3, 1, "Quality (30 steps)|Balanced (20 steps)|Fast (12 steps)", ZAM_SPEED);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Quick Face Pass", 0, 0, ZAM_QUICKFACE);
    out_data->num_params = ZAM_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    (void)out_data;
    return PF_COPY(&params[ZAM_INPUT]->u.ld, output, NULL, NULL);
}

static AEGP_PluginID amPluginID(const AEGP_UtilitySuite6* utS) {
    static AEGP_PluginID sID = 0L; static std::once_flag sOnce; static bool sFailed = false;
    if (!utS || !utS->AEGP_RegisterWithAEGP) return 0L;
    std::call_once(sOnce, [&]() { if (utS->AEGP_RegisterWithAEGP(nullptr, "ZT Auto Masker", &sID)) sFailed = true; });
    return sFailed ? 0L : sID;
}

static void runMasker(PF_InData* in_data, int profile, int speed, bool quickFace) {
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return;
    SPBasicSuite* bas = in_data->pica_basicP;
    const AEGP_PFInterfaceSuite1* pfS = nullptr; const AEGP_LayerSuite5* lyS = nullptr; const AEGP_CompSuite10* cpS = nullptr;
    const AEGP_ItemSuite9* itS = nullptr; const AEGP_UtilitySuite6* utS = nullptr; const AEGP_MemorySuite1* meS = nullptr;
    auto get = [&](const char* n, int v, const void** o) { if (bas->AcquireSuite(n, v, o) != kSPNoError || !*o) *o = nullptr; };
    get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, (const void**)&pfS); get(kAEGPLayerSuite, kAEGPLayerSuiteVersion5, (const void**)&lyS);
    get(kAEGPCompSuite, kAEGPCompSuiteVersion10, (const void**)&cpS); get(kAEGPItemSuite, kAEGPItemSuiteVersion9, (const void**)&itS);
    get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, (const void**)&utS); get(kAEGPMemorySuite, kAEGPMemorySuiteVersion1, (const void**)&meS);
    if (pfS && lyS && cpS && itS && utS && meS && utS->AEGP_ExecuteScript) {
        const AEGP_PluginID pid = amPluginID(utS);
        AEGP_LayerH lh = nullptr; AEGP_CompH ch = nullptr; AEGP_ItemH ih = nullptr; A_long li = -1, iid = 0;
        if (pid && !pfS->AEGP_GetEffectLayer(in_data->effect_ref, &lh) && lh && !lyS->AEGP_GetLayerIndex(lh, &li) &&
            !lyS->AEGP_GetLayerParentComp(lh, &ch) && ch && !cpS->AEGP_GetItemFromComp(ch, &ih) && ih && !itS->AEGP_GetItemID(ih, &iid)) {
            static const char* kProf[] = { "auto", "5090", "3060", "low" };
            // %APPDATA% straight from Windows: ExtendScript's Folder.userData does not point there in every AE build
            std::string appdata;
            if (const char* ad = std::getenv("APPDATA")) appdata = ad;
            for (char& ch : appdata) if (ch == '\\') ch = '/';
            std::string safe;
            for (char ch : appdata) if (ch != '"' && ch != '\r' && ch != '\n') safe += ch;
            char hdr[1024];
            static const char* kSpeed[] = { "quality", "balanced", "fast" };
            std::snprintf(hdr, sizeof(hdr), "var C=%ld,LI=%ld,PROF=\"%s\",SPEED=\"%s\",FACE=\"%s\",APPD=\"%s\";", (long)iid, (long)(li + 1),
                          kProf[(profile >= 1 && profile <= 4) ? profile - 1 : 0], kSpeed[(speed >= 1 && speed <= 3) ? speed - 1 : 0],
                          quickFace ? "quick" : "full", safe.c_str());
            // Queued with app.scheduleTask: editing the project from inside USER_CHANGED_PARAM crashes AE.
            std::string script = std::string("$.global.__ztamRun=function(){") + hdr + R"JS(
try{var comp=null,i;for(i=1;i<=app.project.numItems;i++){var it=app.project.item(i);if(it instanceof CompItem&&it.id==C){comp=it;break;}}
if(!comp||LI<1||LI>comp.numLayers)return;var L=comp.layer(LI);
var fx=L.property("ADBE Effect Parade").property("Zink ZT Auto Masker");if(!fx){alert("ZT Auto Masker: effect not found on the layer.");return;}
if(!app.preferences.getPrefAsLong("Main Pref Section","Pref_SCRIPTING_FILE_NETWORK_SECURITY")){alert("ZT Auto Masker needs Edit > Preferences > Scripting & Expressions > Allow Scripts to Write Files and Access Network.");return;}
var tried=[],hf=null,cand=[];if(APPD)cand.push(APPD);try{var ev=$.getenv("APPDATA");if(ev)cand.push(ev);}catch(e){}
try{cand.push(Folder.userData.fsName);}catch(e){}try{cand.push(Folder("~").fsName+"/AppData/Roaming");}catch(e){}
for(i=0;i<cand.length;i++){var f0=new File(cand[i]+"/ZinkTools/AutoMasker/home.txt");tried.push(f0.fsName);if(f0.exists){hf=f0;break;}}
var HOME=null;
if(hf){hf.open("r");HOME=String(hf.read()).replace(/^\s+|\s+$/g,"");hf.close();}
else{var dl="CDEFGHIJKLMNOPQRSTUVWXYZAB";for(i=0;i<dl.length&&!HOME;i++){var g=dl.charAt(i)+":/ZinkTools/AutoMasker";tried.push(g);if(new File(g+"/engine/run.bat").exists)HOME=g;}}
if(!HOME){alert("ZT Auto Masker: the engine is not installed yet. Run Install.bat from the ZT Auto Masker download first.\n\nLooked for:\n"+tried.join("\n"));return;}
var run=new File(HOME+"/engine/run.bat");if(!run.exists){alert("ZT Auto Masker: the engine was not found at "+HOME+". Run Install.bat again.");return;}
var root=new Folder(HOME+"/jobs");if(!root.exists)root.create();
var cf=new File(root.fsName+"/next.txt"),id=1;if(cf.exists){cf.open("r");id=parseInt(cf.read(),10)||1;cf.close();}
cf.open("w");cf.write(String(id+1));cf.close();
var job=new Folder(root.fsName+"/"+id);if(!job.exists)job.create();
var img=null,src=L.source,still=false;
if(src&&src.mainSource&&(src.mainSource instanceof FileSource)&&src.mainSource.isStill&&src.mainSource.file){img=src.mainSource.file.fsName;still=true;}
else{var on=fx.enabled;fx.enabled=false;var shot=new File(job.fsName+"/source frame.png");
 var keep=[];for(i=1;i<=comp.numLayers;i++){keep.push(comp.layer(i).enabled);comp.layer(i).enabled=(i==LI);}
 comp.saveFrameToPng(comp.time,shot);for(i=1;i<=comp.numLayers;i++)comp.layer(i).enabled=keep[i-1];fx.enabled=on;img=shot.fsName;}
var w=function(p){return p.replace(/\//g,"\\");};
var bat=new File(job.fsName+"/mask.bat");bat.open("w");
bat.write('@echo off\r\ncall "'+w(run.fsName)+'" "'+w(img)+'" "'+w(job.fsName)+'" '+PROF+' '+SPEED+' '+FACE+' > "'+w(job.fsName)+'\\mask.log" 2>&1\r\necho %ERRORLEVEL% > "'+w(job.fsName)+'\\mask.done"\r\n');bat.close();
var done=new File(job.fsName+"/mask.done");if(done.exists)done.remove();
// Launched fully detached so After Effects stays usable while the GPU works.
var vbs=new File(job.fsName+"/mask.vbs");vbs.open("w");
vbs.write('CreateObject("WScript.Shell").Run """'+w(bat.fsName)+'""", 0, False\r\n');vbs.close();
vbs.execute();
$.global.__ztamWait={comp:C,layer:LI,job:job.fsName,id:id,still:still,start:(new Date()).getTime(),tailLines:[],stage:"start",pass:0,lastStep:-1,lastT:0,pos:0};
app.scheduleTask("$.global.__ztamPoll()",1000,false);
writeLn("ZT Auto Masker: job "+id+" started. This can take 3 to 40 minutes depending on your GPU.");
}catch(e){alert("ZT Auto Masker: "+e.toString());}};
$.global.__ztamPoll=function(){var w0=$.global.__ztamWait;if(!w0)return;var PG=$.global.__ztamProg,now=(new Date()).getTime();
if(!w0.tailLines){w0.tailLines=[];w0.stage="start";w0.pass=0;w0.lastStep=-1;w0.lastT=0;w0.pos=0;}
try{PG.read(w0);}catch(e){}
var d=new File(w0.job+"/mask.done");
if(w0.cancelled){if(d.exists||now-w0.cancelAt>4000){$.global.__ztamWait=null;PG.close(w0);writeLn("ZT Auto Masker: job "+w0.id+" cancelled.");return;}
 try{PG.show(w0);}catch(e){}app.scheduleTask("$.global.__ztamPoll()",1000,false);return;}
if(!d.exists){try{PG.show(w0);}catch(e){}
 if(now-w0.start<10800000)app.scheduleTask("$.global.__ztamPoll()",1000,false);
 else{$.global.__ztamWait=null;PG.fail(w0,"Still not done after 3 hours. Log: "+w0.job+"\\mask.log");}return;}
$.global.__ztamWait=null;d.open("r");var code=String(d.read()).replace(/\s/g,"");d.close();
try{PG.read(w0);}catch(e){}
if(code!=="0"){PG.fail(w0,"It can run out of GPU memory; try a lower GPU Profile. Log: "+w0.job+"\\mask.log");return;}
PG.close(w0);
try{var comp=null,i;for(i=1;i<=app.project.numItems;i++){var it=app.project.item(i);if(it instanceof CompItem&&it.id==w0.comp){comp=it;break;}}
if(!comp)return;var L=comp.layer(w0.layer);
var of=new File(w0.job+"/layers/order.txt");of.open("r");var names=String(of.read()).split(/\r?\n/);of.close();
app.beginUndoGroup("ZT Auto Masker");
var fold=app.project.items.addFolder(L.name+" parts (ZT Auto Masker)");var items=[];
for(i=0;i<names.length;i++){if(!names[i])continue;var f=new File(w0.job+"/layers/"+names[i]);if(!f.exists)continue;
 var ft=app.project.importFile(new ImportOptions(f));ft.parentFolder=fold;items.push(ft);}
if(!items.length){app.endUndoGroup();alert("ZT Auto Masker: no layers came back. See "+w0.job+"\\mask.log");return;}
var pc=app.project.items.addComp(L.name+" parts",items[0].width,items[0].height,1,comp.duration,comp.frameRate);pc.parentFolder=fold;
for(i=0;i<items.length;i++){var nl=pc.layers.add(items[i]);nl.name=items[i].name.replace(/^\d+\s+/,"").replace(/\.png$/i,"");}
var P=comp.layers.add(pc);P.moveBefore(L);P.startTime=0;
if(w0.still){var tr=["ADBE Anchor Point","ADBE Position","ADBE Scale","ADBE Rotate Z","ADBE Opacity"];
 for(i=0;i<tr.length;i++){try{P.property("ADBE Transform Group").property(tr[i]).setValue(L.property("ADBE Transform Group").property(tr[i]).value);}catch(e){}}}
L.enabled=false;app.endUndoGroup();
writeLn("ZT Auto Masker: job "+w0.id+" done, "+items.length+" layers in comp \""+pc.name+"\".");
}catch(e){alert("ZT Auto Masker: "+e.toString());}};
app.scheduleTask("$.global.__ztamRun()",60,false);
)JS" + std::string(R"JS(
// ZT Auto Masker: live progress window. Reads the job's mask.log (the engine's stage lines and tqdm bars) once a second.
$.global.__ztamProg={
fmt:function(s){s=Math.max(0,Math.round(s));var m=Math.floor(s/60),r=s%60;return m+":"+(r<10?"0":"")+r;},
secs:function(t){if(!t||t.indexOf("?")>=0)return -1;var a=t.split(":"),s=0;for(var i=0;i<a.length;i++)s=s*60+parseInt(a[i],10);return s;},
ui:function(w0){if(w0.noUI)return null;if(w0.win)return w0.win;
 try{var w=new Window("palette","ZT Auto Masker - job "+w0.id,undefined,{resizeable:false});
 w.orientation="column";w.alignChildren=["fill","top"];w.margins=14;w.spacing=8;
 var st=w.add("statictext",undefined,"Starting the AI engine...");try{st.graphics.font=ScriptUI.newFont("dialog","BOLD",13);}catch(e){}st.preferredSize=[380,20];
 var bar=w.add("progressbar",undefined,0,1000);bar.preferredSize=[380,14];
 var det=w.add("statictext",undefined," ");det.preferredSize=[380,18];
 var tm=w.add("statictext",undefined," ");tm.preferredSize=[380,18];
 var tail=w.add("edittext",undefined,"",{multiline:true,readonly:true,scrollable:true});tail.preferredSize=[380,120];tail.visible=false;
 var g=w.add("group");g.alignment=["right","top"];var bLog=g.add("button",undefined,"Open log"),bCancel=g.add("button",undefined,"Cancel");
 bLog.onClick=function(){try{new File(w0.job+"/mask.log").execute();}catch(e){}};
 bCancel.onClick=function(){if(w0.finished){w.close();return;}$.global.__ztamProg.cancel(w0);};
 w.onClose=function(){if(!w0.finished&&!w0.cancelled)w0.noUI=true;w0.win=null;};
 w.st=st;w.bar=bar;w.det=det;w.tm=tm;w.tail=tail;w.bCancel=bCancel;
 w.layout.layout(true);w.center();w.show();w0.win=w;return w;}catch(e){w0.noUI=true;return null;}},
read:function(w0){var f=new File(w0.job+"/mask.log");if(!f.exists)return;f.encoding="UTF-8";
 if(!f.open("r"))return;var len=f.length;if(!w0.pos||len<w0.pos)w0.pos=0;
 if(len-w0.pos>400000)w0.pos=len-400000;f.seek(w0.pos);var chunk=(w0.rest||"")+String(f.read());w0.pos=len;f.close();
 var cut=Math.max(chunk.lastIndexOf("\r"),chunk.lastIndexOf("\n"));
 if(cut<0){w0.rest=chunk.length>4000?"":chunk;return;}
 w0.rest=chunk.substr(cut+1);chunk=chunk.substr(0,cut);
 var bits=chunk.split(/[\r\n]+/),i,b,m;
 for(i=0;i<bits.length;i++){b=bits[i].replace(/\x1b\[[0-9;]*[A-Za-z]/g,"").replace(/\[A/g,"").replace(/^\s+|\s+$/g,"");if(!b)continue;
  m=b.match(/^(.*?)\s*(\d+)%\|[^|]*\|\s*(\d+)\/(\d+)\s*\[([\d:]+)<([\d:?]+)(?:,\s*([\d.]+)\s*(s\/it|it\/s))?/);
  if(m){var pre=m[1],s=parseInt(m[3],10),T=parseInt(m[4],10);
   if(/Loading weights/i.test(pre))continue;
   if(/Loading pipeline/i.test(pre)){if(w0.stage=="start")w0.stage="load";w0.loadFrac=T?s/T:0;continue;}
   if(/[A-Za-z]/.test(pre)&&w0.stage!="paint"&&w0.stage!="depth")continue;
   if((w0.stage=="load"||w0.stage=="start")&&T>=10)w0.stage="paint";
   if(w0.stage!="paint"&&w0.stage!="depth")continue;
   if(w0.stage=="paint"){if(w0.lastT==T&&s<w0.lastStep)w0.pass++;w0.lastStep=s;w0.lastT=T;
    w0.rate=m[7]?(m[8]=="s/it"?parseFloat(m[7]):1/Math.max(0.001,parseFloat(m[7]))):w0.rate;}
   w0.frac=T?s/T:0;w0.step=s;w0.T=T;w0.left=$.global.__ztamProg.secs(m[6]);continue;}
  if(/warnings\.warn|UserWarning|FutureWarning/i.test(b))continue;
  if(/Running LayerDiff|running layerdiff/i.test(b)){w0.stage="paint";}
  else if(/Marigold/i.test(b)){w0.stage="depth";w0.frac=0;}
  else if(/PSD assembly/i.test(b)){w0.stage="psd";}
  else if(/wrote \d+ layers/i.test(b)){w0.stage="done";}
  else if(/Building|Loading pipeline/i.test(b)&&w0.stage=="start"){w0.stage="load";}
  w0.tailLines.push(b.length>160?b.substr(0,160)+"...":b);if(w0.tailLines.length>14)w0.tailLines.shift();}},
show:function(w0){var w=$.global.__ztamProg.ui(w0);if(!w)return;var P=$.global.__ztamProg;
 var pct=0,label="Starting the AI engine...",det=" ",left=-1,passes=Math.max(2,w0.pass+1);
 if(w0.stage=="load"){pct=0.03+0.05*(w0.loadFrac||0);label="Loading the model...";}
 else if(w0.stage=="paint"&&!w0.T){pct=0.05;label="Loading the model...";}
 else if(w0.stage=="paint"){var done=Math.min(w0.pass,passes-1)+(w0.frac||0);pct=0.08+0.80*done/passes;
  label="Splitting the parts and painting hidden areas";
  det="Pass "+(w0.pass+1)+" of "+passes+"   step "+(w0.step||0)+"/"+(w0.T||"?")+(w0.rate?"   "+w0.rate.toFixed(1)+" s/step":"");
  if(w0.left>=0)left=w0.left+(w0.pass<passes-1&&w0.rate&&w0.T?w0.rate*w0.T*(passes-1-w0.pass):0)+30;}
 else if(w0.stage=="depth"){pct=0.88+0.07*(w0.frac||0);label="Depth pass";left=w0.left>=0?w0.left+15:-1;}
 else if(w0.stage=="psd"){pct=0.96;label="Assembling the layers";left=10;}
 else if(w0.stage=="done"){pct=1;label="Importing the layers...";}
 if(w0.cancelled)label="Cancelling...";
 w.st.text=label;w.bar.value=Math.round(Math.min(1,pct)*1000);w.det.text=det;
 var el=((new Date()).getTime()-w0.start)/1000;
 w.tm.text=Math.round(pct*100)+"%   elapsed "+P.fmt(el)+(left>=0?"   about "+P.fmt(left)+" left":"");},
fail:function(w0,msg){w0.finished=true;var w=$.global.__ztamProg.ui(w0);
 if(!w){alert(msg+"\n\n"+w0.tailLines.slice(-8).join("\n"));return;}
 w.st.text="Masking failed";w.det.text=msg;w.tail.visible=true;w.tail.text=w0.tailLines.join("\n");w.bCancel.text="Close";w.layout.layout(true);},
close:function(w0){w0.finished=true;try{if(w0.win)w0.win.close();}catch(e){}w0.win=null;},
cancel:function(w0){if(w0.cancelled)return;w0.cancelled=true;
 try{var j=w0.job.replace(/\//g,"\\")+"\\";
  var ps=new File(w0.job+"/kill.ps1");ps.open("w");
  ps.write("$j='"+j.replace(/'/g,"''")+"'\r\nGet-CimInstance Win32_Process | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($j) -and $_.CommandLine -notmatch 'kill\\.(ps1|vbs)' -and $_.ProcessId -ne $PID } | ForEach-Object { & taskkill.exe /T /F /PID $_.ProcessId | Out-Null }\r\n");ps.close();
  var vb=new File(w0.job+"/kill.vbs");vb.open("w");
  vb.write('CreateObject("WScript.Shell").Run "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File ""'+ps.fsName+'""", 0, False\r\n');vb.close();
  vb.execute();}catch(e){alert("ZT Auto Masker: could not stop the job: "+e.toString());}
 w0.cancelAt=(new Date()).getTime();}
};
)JS");
            AEGP_MemHandle rh = nullptr, eh = nullptr;
            utS->AEGP_ExecuteScript(pid, script.c_str(), 0, &rh, &eh);
            if (rh) meS->AEGP_FreeMemHandle(rh);
            if (eh) meS->AEGP_FreeMemHandle(eh);
        }
    }
    if (meS) bas->ReleaseSuite(kAEGPMemorySuite, kAEGPMemorySuiteVersion1); if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    if (itS) bas->ReleaseSuite(kAEGPItemSuite, kAEGPItemSuiteVersion9); if (cpS) bas->ReleaseSuite(kAEGPCompSuite, kAEGPCompSuiteVersion10);
    if (lyS) bas->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5); if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
}

static PF_Err UserChangedParam(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], void* extra) {
    (void)out_data;
    const PF_UserChangedParamExtra* ex = reinterpret_cast<const PF_UserChangedParamExtra*>(extra);
    if (ex && ex->param_index == ZAM_BUILD) runMasker(in_data, params[ZAM_PROFILE] ? params[ZAM_PROFILE]->u.pd.value : 1,
                                                          params[ZAM_SPEED] ? params[ZAM_SPEED]->u.pd.value : 1,
                                                          params[ZAM_QUICKFACE] ? params[ZAM_QUICKFACE]->u.bd.value != 0 : false);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
                                           PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE;
    ZTFX_LICENSE_GATE();
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:              err = About(in_data, out_data, params, output); break;
            case PF_Cmd_GLOBAL_SETUP:       err = GlobalSetup(in_data, out_data, params, output); break;
            case PF_Cmd_PARAMS_SETUP:       err = ParamsSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:             err = Render(in_data, out_data, params, output); break;
            case PF_Cmd_USER_CHANGED_PARAM: err = UserChangedParam(in_data, out_data, params, extra); break;
            default: break;
        }
    } catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
    return err;
}
