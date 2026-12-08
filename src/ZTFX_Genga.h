/*
 * ZTFX_Genga.h - the whole picture maths of ZT Genga (the plugin .cpp only
 * reads controls; the offline preview calls the same function).
 *
 * ZT Genga turns finished anime footage back into production paperwork: a key
 * animation drawing (genga) with its colour-pencil shadow and highlight
 * guides, a pencil / line test with a running counter, or a re-shaded finished
 * cel. One frame is solved on its own, in five steps:
 *
 *   1 scan      the ZT Kagenashi solver finds the ink, the paint regions and
 *               the base colour of every region. Whatever in the frame is
 *               darker than its region's base is a SCANNED SHADOW, whatever is
 *               brighter a SCANNED HIGHLIGHT. A region with two clear shadow
 *               depths has a second shadow (2-gou kage).
 *   2 auto      where a region has no shadow of its own (or when asked), one
 *     shader    is made: every region is inflated into a rounded form (its
 *               own bulge, plus the bulge of the whole silhouette), lit from
 *               the Light direction and cut at a threshold, the way an
 *               animator draws a shadow that hugs the far side of a form.
 *   3 style     the shadow shapes are restyled: none (kagenashi), one or two
 *               tones, all shadow (zenkage), backlit rim (gyakko), hatched
 *               "touch" edge, solid black (beta), soft brush, highlights only.
 *   4 look      genga pencil on paper with blue shadow lines, red highlight
 *               lines, light-blue / yellow / pink pencil fills; the same over
 *               a colour wash; a grey line test; the finished colour cel; a
 *               flat shadow guide; or a scan report.
 *   5 paperwork counter (seconds + koma), timecode, cut number, stamp, a time
 *               sheet strip, region labels and typed notes in any colour.
 *
 * Colour conventions follow common Japanese practice (they vary by studio):
 * black outline, blue shadow line, red highlight line, light-blue shadow
 * strokes, yellow highlight fill, pink second shadow, green black-fill;
 * correction paper yellow (animation director), pink (director / episode
 * director), pale aqua and green as other stock colours. The layout frame is
 * the 16:9 main frame with a 90% safe frame and a centre cross.
 *
 * Everything is a deterministic function of the frame and the drawing number.
 */

#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_Kagenashi.h"
#include "ZTFX_MepCineSubs.h"      // outline fonts + exact-area rasteriser
#include "ZTFX_PencilSketch.h"     // the drawing itself: ZT Pencil Sketch's stroke engine
#include "as2/ZTMapShader.h"       // ZT Auto Shader 2's normal-map cel shading (copied, see as2/README.txt)

#include <string>
#include "ZTFX_GengaStructure.h"
#include "ZTFX_GengaOverlap.h"
#include "ZTFX_GengaClean.h"
#include "ZTFX_GengaSheetPaint.h"

namespace ztgenga {

using namespace ztfx;
using namespace ztkage;

enum { GL_GENGA = 1, GL_WASH, GL_LINETEST, GL_COLOUR, GL_GUIDE, GL_SCAN, GL_SETTEI, GL_DETAIL };
enum { GS_SHOT = 1, GS_KAGENASHI, GS_ONE, GS_TWO, GS_ZENKAGE, GS_GYAKKO, GS_TOUCH, GS_BETA, GS_SOFT, GS_HIONLY };
enum { GF_AUTO = 1, GF_SCAN, GF_NEW, GF_BOTH };
enum { GT_SHOT = 1, GT_COOL, GT_WARM, GT_DUSK, GT_NIGHT, GT_SUNSET, GT_GREY, GT_CUSTOM };
enum { GP_WHITE = 1, GP_YELLOW, GP_PINK, GP_AQUA, GP_GREEN, GP_CUSTOM, GP_NONE };
enum { GC_SECKOMA = 1, GC_TC, GC_FRAME, GC_BOTH, GC_OFF };
enum { GR_FADE = 1, GR_WIPE, GR_REGION };
enum { GM_NONE = 1, GM_GENGA, GM_KEY, GM_ROUGH, GM_LAYOUT, GM_SAKKAN, GM_LINETEST, GM_RETAKE, GM_OK };

struct GengaParams {
    GStructure structure;
    GCleanDrawing clean;
    GSheetPaint sheetPaint;
    int   look = GL_GENGA;
    int   style = GS_SHOT;
    int   source = GF_AUTO;
    float lightAngle = -0.785398f;    // radians, AE convention (0 = light from above, clockwise)
    float shadowAmount = 0.5f;        // 0..1, how much of a form a made shadow covers
    int   tone = GT_SHOT;
    float reveal = 0.0f;              // 0 = the look, 1 = the untouched footage

    // scan
    float scanSens = 0.5f;            // 0..1
    float lineDepth = 0.30f;
    int   lineRadius = 3;
    float flatten = 1.0f;             // kagenashi strength 0..2
    int   minArea = 24;
    float keepHi = 1.0f;              // 0..1 highlights carried into the result
    float reach = 0.5f;               // 0..1 how far from drawn lines shading is trusted (1 = the whole frame)
    float borderSens = 0.5f;          // 0..1 how faint a colour step still counts as the edge of a form

    // new shadows: ZT Auto Shader 2 on a normal map. Without a normal map
    // nothing is invented; only the shot's own shadows are used.
    const Img* normal = nullptr;      // normal map layer (X right, Y up, Z to the viewer)
    float normalStrength = 0.27f;
    bool  flipX = false, flipY = false;
    float lightHeight = 0.6f;         // 0..2: how high the light stands over the picture
    float second = 0.5f;              // 0..1 size of the made second shadow (Two Shadows style)
    float genHi = 0.0f;               // 0..1 made highlights
    float simplify = 5.0f;            // buffer px: Auto Shader 2's shape cleanup
    float rimWidth2 = 0.0f;           // unused

    // style
    float touchLen = 14.0f;           // buffer px
    float touchSpace = 9.0f;          // buffer px
    float softness = 10.0f;           // buffer px
    float rimWidth = 8.0f;            // buffer px
    float shadowRGB[3] = { 150.0f, 160.0f, 215.0f };
    float shadowDepth = 1.0f;
    float hiRGB[3] = { 255.0f, 250.0f, 235.0f };

    // pencil
    float lineRGB[3] = { 52.0f, 52.0f, 60.0f };
    float lineStrength = 1.0f;
    float paintEdges = 1.0f;           // Detailed Key: one-sided paint steps versus drawn valleys
    float rejectPaint = 0.0f;
    float joinLines = 0.0f;
    const Img* retouch[2] = {nullptr,nullptr};  // black-neutral, premultiplied RGB lift and ink
    float retouchAmount = 0.0f;
    float rough = 0.6f;               // buffer px of wobble
    float grain = 0.5f;
    float shRGB[3] = { 60.0f, 120.0f, 225.0f };      // shadow pencil (blue)
    float sh2RGB[3] = { 235.0f, 110.0f, 170.0f };    // second shadow pencil (pink)
    float hlRGB[3] = { 230.0f, 60.0f, 50.0f };       // highlight pencil (red)
    float hlFillRGB[3] = { 250.0f, 222.0f, 70.0f };  // highlight fill (yellow)
    float blRGB[3] = { 60.0f, 160.0f, 90.0f };       // black-fill pencil (green)
    float fill = 0.5f;                // 0..1
    float guideWidth = 1.6f;          // buffer px

    // paper
    int   paper = GP_WHITE;
    float paperRGB[3] = { 250.0f, 249.0f, 244.0f };
    float tooth = 0.4f;
    bool  pegs = true;
    bool  frameGuide = false;

    // paperwork
    bool  overlays = true;
    int   counter = GC_SECKOMA;
    int   counterOffset = 0;
    int   cut = 1;
    int   stamp = GM_GENGA;
    bool  sheet = true;
    bool  labels = true;
    float textRGB[3] = { 52.0f, 52.0f, 60.0f };
    float counterRGB[3] = { 225.0f, 45.0f, 40.0f };
    float stampRGB[3] = { 215.0f, 40.0f, 45.0f };
    float textSize = 1.0f;
    std::string notes;                // typed notes (see parseNotes)

    // reveal
    int   revealStyle = GR_FADE;
    float wipeAngle = 1.570796f;      // radians, AE convention (direction the wipe travels)
    float wipeSoft = 0.06f;           // share of the frame

    // time
    int   frame = 0;                  // current frame number of the layer
    int   drawing = 0;                // held drawing number (frame / hold)
    int   hold = 1;                   // koma per drawing
    float fps = 24.0f;
    float scale = 1.0f;               // buffer pixels per full-resolution pixel

    // Colour Genga look: flat colour-pencil fills under clean line art
    float fillRGB[3] = { 190.0f, 222.0f, 248.0f };      // shadow fill (pale blue)
    float skinFillRGB[3] = { 248.0f, 212.0f, 178.0f };  // shadow fill on skin (peach)
    float fillOutline = 0.8f;                           // 0..1 darker edge around each fill
};

struct GengaStats {
    int shapes = 0, shapesWithShadow = 0;
    long figurePx = 0, scanShadowPx = 0, scan2Px = 0, scanHiPx = 0, genShadowPx = 0, finalShadowPx = 0, final2Px = 0, finalHiPx = 0, inkPx = 0;
    int labels = 0, notes = 0;
    bool usedScan = false, usedGen = false;
};

// ------------------------------------------------------------------- text
struct GText {
    static inline void blend(const Img& dst, const ztcs::Mask& M, const float rgb[3], float alpha) {
        if (!M.w || alpha <= 0.001f) return;
        const int ya = std::max(0, M.y0), yb = std::min(dst.h, M.y0 + M.h), xa = std::max(0, M.x0), xb = std::min(dst.w, M.x0 + M.w);
        for (int y = ya; y < yb; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = xa; x < xb; ++x) {
                const float a = M.at(x, y) * alpha;
                if (a < 1e-3f) continue;
                dp[x].red   = to8x(lerpf((float)dp[x].red,   rgb[0], a));
                dp[x].green = to8x(lerpf((float)dp[x].green, rgb[1], a));
                dp[x].blue  = to8x(lerpf((float)dp[x].blue,  rgb[2], a));
                dp[x].alpha = (A_u_char)std::max((int)dp[x].alpha, (int)(a * 255.0f + 0.5f));
            }
        }
    }
    static inline float width(const std::string& s, float em, bool italic) {
        return ztcs::textWidth(italic ? ztcs::kFontItalic : ztcs::kFontTitle, s, em, 1.0f, 0.02f);
    }
    // align 0 left, 1 centre, 2 right; (x, base) is the baseline anchor
    static inline void draw(const Img& dst, const std::string& s, float x, float base, float em, const float rgb[3], float alpha, bool italic, int align) {
        if (s.empty() || em < 2.0f) return;
        const float wd = width(s, em, italic);
        if (align == 1) x -= wd * 0.5f; else if (align == 2) x -= wd;
        ztcs::Edges E; ztcs::Xf X;
        ztcs::addText(E, italic ? ztcs::kFontItalic : ztcs::kFontTitle, s, x, base, em, 1.0f, 0.02f, 0.0f, X);
        ztcs::Mask M;
        const int pad = 2 + (int)(em * 0.03f);
        if (!ztcs::raster(E, pad, M)) return;
        // the face is a high-contrast serif whose hairlines vanish at counter sizes: thicken it a little
        const float bold = std::min(1.6f, em * 0.014f);
        if (bold >= 0.3f) {
            ztcs::blurMask(M, bold * 2.0f + 1.0f, bold * 2.0f + 1.0f);
            for (float& a : M.a) a = saturate(a * 2.4f);
        }
        blend(dst, M, rgb, alpha);
    }
};
inline void gFill(const Img& dst, float x0, float y0, float x1, float y1, const float rgb[3], float alpha) {
    const int xa = std::max(0, (int)std::floor(x0)), xb = std::min(dst.w, (int)std::ceil(x1));
    const int ya = std::max(0, (int)std::floor(y0)), yb = std::min(dst.h, (int)std::ceil(y1));
    for (int y = ya; y < yb; ++y) {
        const float cy = std::min((float)(y + 1), y1) - std::max((float)y, y0);
        if (cy <= 0.0f) continue;
        PF_Pixel* dp = dst.row(y);
        for (int x = xa; x < xb; ++x) {
            const float cx = std::min((float)(x + 1), x1) - std::max((float)x, x0);
            if (cx <= 0.0f) continue;
            const float a = saturate(cx * cy) * alpha;
            dp[x].red   = to8x(lerpf((float)dp[x].red,   rgb[0], a));
            dp[x].green = to8x(lerpf((float)dp[x].green, rgb[1], a));
            dp[x].blue  = to8x(lerpf((float)dp[x].blue,  rgb[2], a));
            dp[x].alpha = (A_u_char)std::max((int)dp[x].alpha, (int)(a * 255.0f + 0.5f));
        }
    }
}
inline void gBox(const Img& dst, float x0, float y0, float x1, float y1, float t, const float rgb[3], float alpha) {
    gFill(dst, x0, y0, x1, y0 + t, rgb, alpha); gFill(dst, x0, y1 - t, x1, y1, rgb, alpha);
    gFill(dst, x0, y0 + t, x0 + t, y1 - t, rgb, alpha); gFill(dst, x1 - t, y0 + t, x1, y1 - t, rgb, alpha);
}
inline void gDisc(const Img& dst, float cx, float cy, float r, const float rgb[3], float alpha, float ring = 0.0f) {
    const int xa = std::max(0, (int)std::floor(cx - r - 1)), xb = std::min(dst.w, (int)std::ceil(cx + r + 1));
    const int ya = std::max(0, (int)std::floor(cy - r - 1)), yb = std::min(dst.h, (int)std::ceil(cy + r + 1));
    for (int y = ya; y < yb; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = xa; x < xb; ++x) {
            const float d = std::hypot((float)x + 0.5f - cx, (float)y + 0.5f - cy);
            float a = saturate(r - d + 0.5f);
            if (ring > 0.0f) a *= saturate(d - (r - ring) + 0.5f);
            a *= alpha;
            if (a < 1e-3f) continue;
            dp[x].red   = to8x(lerpf((float)dp[x].red,   rgb[0], a));
            dp[x].green = to8x(lerpf((float)dp[x].green, rgb[1], a));
            dp[x].blue  = to8x(lerpf((float)dp[x].blue,  rgb[2], a));
            dp[x].alpha = (A_u_char)std::max((int)dp[x].alpha, (int)(a * 255.0f + 0.5f));
        }
    }
}

// ------------------------------------------------------------------ notes
/*
 * One note per line. Words at the start of the line set it up, the rest is the
 * text:
 *   @tl @tc @tr @ml @c @mr @bl @bc @br     where (default @bl, stacked upward)
 *   @40,25                                 or a position in percent of the frame
 *   red: blue: green: black: orange: purple: pink: yellow: white:  or  #ff8800:
 *   !big  !small  !box  !hand              size, a frame around it, slanted hand
 *   1+0-3+12:                              only between these times (seconds+koma)
 * In the text: {cut} {sec} {koma} {frame} {tc} {count} are filled in per frame.
 * A line starting with # is a comment.
 */
struct GNote {
    std::string text;
    int anchor = 6;                 // 0..8 row-major (tl tc tr / ml c mr / bl bc br), -1 = xy
    float x = 0, y = 0;             // percent
    float rgb[3] = { -1, -1, -1 };  // -1 = the Text Colour control
    float size = 1.0f;
    bool box = false, hand = false;
    int f0 = -1, f1 = -1;           // frame range, -1 = always
};
inline bool gnColour(const std::string& w, float rgb[3]) {
    static const struct { const char* n; float r, g, b; } tab[] = {
        { "red", 225, 45, 40 }, { "blue", 50, 110, 225 }, { "green", 50, 160, 90 }, { "black", 30, 30, 34 },
        { "orange", 240, 140, 40 }, { "purple", 140, 80, 200 }, { "pink", 235, 110, 170 }, { "yellow", 240, 205, 40 },
        { "white", 255, 255, 255 }, { "grey", 120, 120, 126 }, { "gray", 120, 120, 126 } };
    for (const auto& t : tab) if (w == t.n) { rgb[0] = t.r; rgb[1] = t.g; rgb[2] = t.b; return true; }
    if (w.size() == 7 && w[0] == '#') {
        int v[3];
        for (int k = 0; k < 3; ++k) {
            int acc = 0;
            for (int j = 0; j < 2; ++j) {
                const char c = w[1 + k * 2 + j];
                int d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1));
                if (d < 0) return false;
                acc = acc * 16 + d;
            }
            v[k] = acc;
        }
        rgb[0] = (float)v[0]; rgb[1] = (float)v[1]; rgb[2] = (float)v[2];
        return true;
    }
    return false;
}
// "S+K" or "S" -> frames; -1 on failure
inline int gnTime(const std::string& s, int fps) {
    if (s.empty()) return -1;
    int sec = 0, koma = 0; size_t i = 0; bool any = false;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) { sec = sec * 10 + (s[i] - '0'); any = true; }
    if (!any) return -1;
    if (i < s.size()) {
        if (s[i] != '+') return -1;
        ++i; any = false;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) { koma = koma * 10 + (s[i] - '0'); any = true; }
        if (!any || i != s.size()) return -1;
    }
    return sec * fps + koma;
}
inline void parseNotes(const std::string& raw, int fps, std::vector<GNote>& out) {
    out.clear();
    size_t p = 0;
    while (p <= raw.size() && out.size() < 48) {
        size_t e = raw.find('\n', p);
        if (e == std::string::npos) e = raw.size();
        std::string line = raw.substr(p, e - p);
        p = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size()) continue;
        if (line[i] == '#') {           // a comment, unless the first word is a "#rrggbb:" colour
            float tmp[3];
            const size_t sp = line.find(' ', i);
            const std::string w0 = line.substr(i, (sp == std::string::npos ? line.size() : sp) - i);
            if (!(w0.size() == 8 && w0.back() == ':' && gnColour(w0.substr(0, 7), tmp))) continue;
        }
        GNote n;
        for (;;) {
            while (i < line.size() && line[i] == ' ') ++i;
            size_t sp = line.find(' ', i);
            if (sp == std::string::npos) sp = line.size();
            const std::string w = line.substr(i, sp - i);
            if (w.empty()) break;
            bool used = false;
            if (w[0] == '@') {
                static const char* an[9] = { "@tl", "@tc", "@tr", "@ml", "@c", "@mr", "@bl", "@bc", "@br" };
                for (int k = 0; k < 9; ++k) if (w == an[k]) { n.anchor = k; used = true; }
                if (!used) {
                    const size_t c = w.find(',');
                    if (c != std::string::npos && c > 1) {
                        n.x = (float)std::atof(w.substr(1, c - 1).c_str()); n.y = (float)std::atof(w.substr(c + 1).c_str());
                        n.anchor = -1; used = true;
                    }
                }
            } else if (w[0] == '!') {
                if (w == "!big") { n.size = 1.8f; used = true; } else if (w == "!small") { n.size = 0.7f; used = true; }
                else if (w == "!box") { n.box = true; used = true; } else if (w == "!hand") { n.hand = true; used = true; }
            } else if (w.size() > 1 && w.back() == ':') {
                const std::string k = w.substr(0, w.size() - 1);
                if (gnColour(k, n.rgb)) used = true;
                else {
                    const size_t d = k.find('-');
                    if (d != std::string::npos) {
                        const int a = gnTime(k.substr(0, d), fps), b = gnTime(k.substr(d + 1), fps);
                        if (a >= 0 && b >= a) { n.f0 = a; n.f1 = b; used = true; }
                    }
                }
            }
            if (!used) break;
            i = sp;
        }
        while (i < line.size() && line[i] == ' ') ++i;
        n.text = line.substr(i, 96);
        if (!n.text.empty()) out.push_back(n);
    }
}
inline std::string gnFill(const std::string& s, const GengaParams& P, int frame) {
    const int fps = std::max(1, (int)(P.fps + 0.5f));
    const int f = std::max(0, frame);
    std::string o;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '{') {
            const size_t e = s.find('}', i);
            if (e != std::string::npos) {
                const std::string k = s.substr(i + 1, e - i - 1);
                char b[48]; b[0] = 0;
                if (k == "cut") std::snprintf(b, sizeof(b), "%03d", P.cut);
                else if (k == "sec") std::snprintf(b, sizeof(b), "%d", f / fps);
                else if (k == "koma") std::snprintf(b, sizeof(b), "%02d", f % fps);
                else if (k == "frame") std::snprintf(b, sizeof(b), "%d", f);
                else if (k == "count") std::snprintf(b, sizeof(b), "%d+%02d", f / fps, f % fps);
                else if (k == "tc") std::snprintf(b, sizeof(b), "%02d:%02d:%02d:%02d", f / fps / 3600, (f / fps / 60) % 60, (f / fps) % 60, f % fps);
                else { o += s.substr(i, e - i + 1); i = e + 1; continue; }
                o += b; i = e + 1; continue;
            }
        }
        o += s[i++];
    }
    return o;
}

// ------------------------------------------------------------- distances
// Chamfer distance (1, sqrt 2) to the nearest zero of `d`; d holds 0 on
// barriers and `cap` elsewhere on entry.
inline void gChamfer(std::vector<float>& d, int w, int h, float cap) {
    const float D1 = 1.0f, D2 = 1.41421356f;
    for (int y = 0; y < h; ++y) {
        float* r = d.data() + (size_t)y * w;
        const float* u = y > 0 ? r - w : nullptr;
        for (int x = 0; x < w; ++x) {
            float v = r[x];
            if (v <= 0.0f) continue;
            if (x > 0) v = std::min(v, r[x - 1] + D1);
            if (u) {
                v = std::min(v, u[x] + D1);
                if (x > 0) v = std::min(v, u[x - 1] + D2);
                if (x < w - 1) v = std::min(v, u[x + 1] + D2);
            }
            r[x] = v;
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        float* r = d.data() + (size_t)y * w;
        const float* u = y < h - 1 ? r + w : nullptr;
        for (int x = w - 1; x >= 0; --x) {
            float v = r[x];
            if (v <= 0.0f) continue;
            if (x < w - 1) v = std::min(v, r[x + 1] + D1);
            if (u) {
                v = std::min(v, u[x] + D1);
                if (x > 0) v = std::min(v, u[x - 1] + D2);
                if (x < w - 1) v = std::min(v, u[x + 1] + D2);
            }
            r[x] = std::min(v, cap);
        }
    }
}
inline float gDome(float t) { t = saturate(t); const float q = 1.0f - t; return std::sqrt(std::max(0.0f, 1.0f - q * q)); }

inline void gToneTint(int tone, const GengaParams& P, float t[3]) {
    switch (tone) {
        case GT_WARM:   t[0] = 0.88f; t[1] = 0.68f; t[2] = 0.62f; break;
        case GT_DUSK:   t[0] = 0.68f; t[1] = 0.58f; t[2] = 0.84f; break;
        case GT_NIGHT:  t[0] = 0.40f; t[1] = 0.46f; t[2] = 0.72f; break;
        case GT_SUNSET: t[0] = 0.94f; t[1] = 0.62f; t[2] = 0.50f; break;
        case GT_GREY:   t[0] = 0.68f; t[1] = 0.68f; t[2] = 0.68f; break;
        case GT_CUSTOM: for (int k = 0; k < 3; ++k) t[k] = clampf(P.shadowRGB[k], 0.0f, 255.0f) / 255.0f; break;
        default:        t[0] = 0.62f; t[1] = 0.67f; t[2] = 0.88f; break;      // cool
    }
}

inline void gPaperColour(const GengaParams& P, float c[3]) {
    switch (P.paper) {
        case GP_YELLOW: c[0] = 252; c[1] = 242; c[2] = 150; break;     // animation director's correction
        case GP_PINK:   c[0] = 252; c[1] = 214; c[2] = 222; break;     // director / episode director
        case GP_AQUA:   c[0] = 200; c[1] = 234; c[2] = 228; break;
        case GP_GREEN:  c[0] = 212; c[1] = 240; c[2] = 196; break;
        case GP_CUSTOM: for (int k = 0; k < 3; ++k) c[k] = clampf(P.paperRGB[k], 0.0f, 255.0f); break;
        default:        c[0] = 250; c[1] = 249; c[2] = 244; break;
    }
}

// Bilinear taps keep an oblique stroke's cross-section continuous at small sizes.
inline float gDetailSample(const Plane& p, float x, float y) {
    x = clampf(x, 0.0f, float(p.w - 1)); y = clampf(y, 0.0f, float(p.h - 1));
    const int ix = int(x), iy = int(y);
    const int jx = std::min(ix + 1, p.w - 1), jy = std::min(iy + 1, p.h - 1);
    return lerpf(lerpf(p.at(ix, iy), p.at(jx, iy), x - ix),
                 lerpf(p.at(ix, jy), p.at(jx, jy), x - ix), y - iy);
}

// Compare the two paints across an edge in opponent colour space. A lit cel and
// its shadow often share hue even when their brightness differs dramatically.
inline float gSamePaint(const Img& src, int x, int y, float dx, float dy) {
    float a[4], b[4];
    sampleBilinear(src,x-dx,y-dy,a); sampleBilinear(src,x+dx,y+dy,b);
    if (std::min(a[0],b[0])<230.0f) return 0.0f;
    const float u=a[1]-a[2], v=(a[1]+a[2]-2.0f*a[3])*0.57735f;
    const float s=b[1]-b[2], t=(b[1]+b[2]-2.0f*b[3])*0.57735f;
    const float ca=std::sqrt(u*u+v*v), cb=std::sqrt(s*s+t*t);
    const float cosine=(u*s+v*t)/std::max(1.0f,ca*cb);
    return smoothstepf(0.55f,0.94f,cosine) * smoothstepf(16,45,std::min(ca,cb));
}

inline void gJoinFineLines(const Plane& ink, const Img& src, const GengaParams& P,
                           float r, std::vector<uint32_t>& out, std::vector<uint8_t>& alpha) {
    // Require two aligned fragments with clear space beside both. Reading a
    // frozen coverage plane prevents a join from growing on subsequent pixels.
    const float dirs[][2]={{1,0},{0.924f,0.383f},{0.707f,0.707f},{0.383f,0.924f},
                           {0,1},{-0.383f,0.924f},{-0.707f,0.707f},{-0.924f,0.383f}};
    for (int y=0;y<ink.h;++y) for (int x=0;x<ink.w;++x) {
        const size_t i=size_t(y)*ink.w+x;
        const float original=ink.v[i];
        if (original>=0.88f || src.row(y)[x].alpha<16) continue;
        float desired=original;
        for (const auto& d : dirs) {
            const float dx=r*d[0], dy=r*d[1];
            const float near=std::min(gDetailSample(ink,x-dx,y-dy),gDetailSample(ink,x+dx,y+dy));
            if (near<=desired+0.04f) continue;
            const float far=std::min(gDetailSample(ink,x-2*dx,y-2*dy),gDetailSample(ink,x+2*dx,y+2*dy));
            const float side=std::max(gDetailSample(ink,x+dy,y-dx),gDetailSample(ink,x-dy,y+dx));
            desired=std::max(desired, std::min(near,far+0.12f)*(1.0f-smoothstepf(0.12f,0.62f,side)));
        }
        const float blend=P.joinLines*(desired-original)/(1.0f-original)*src.row(y)[x].alpha/255.0f;
        if (blend<=0) continue;
        const uint32_t c=out[i];
        out[i]=kgPack(int(lerpf(float(kgR(c)),P.lineRGB[0],blend)+0.5f),
                      int(lerpf(float(kgG(c)),P.lineRGB[1],blend)+0.5f),
                      int(lerpf(float(kgB(c)),P.lineRGB[2],blend)+0.5f));
        alpha[i]=A_u_char(lerpf(float(alpha[i]),255.0f,blend)+0.5f);
    }
}

inline void gDrawDetailedKey(const Img& src, const GengaParams& P, const Plane& shadow,
                             const Plane& second, const Plane& highlight, const float paper[3],
                             std::vector<uint32_t>& out, std::vector<uint8_t>& alpha) {
    const int w = shadow.w, h = shadow.h;
    Plane value, opponent;
    value.init(w, h); opponent.init(w, h);
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* row = src.row(y);
        for (int x = 0; x < w; ++x) {
            const PF_Pixel& p = row[x];
            // Composite premultiplied footage onto white for measuring the silhouette.
            const float v = std::min(255.0f, 255.0f - p.alpha + 0.26f*p.red + 0.57f*p.green + 0.17f*p.blue);
            value.at(x,y) = 255.0f * std::sqrt((v + 6.0f) / 261.0f);
            opponent.at(x,y) = 0.60f*p.red - 0.12f*p.green - 0.48f*p.blue;
        }
    }
    const float scale = float(h) / 540.0f;
    const float width = clampf(0.8f * P.lineRadius / std::max(0.1f, P.scale), 1.3f, 5.0f);
    const float radius = std::max(1.05f, width * scale);
    // At preview sizes a fine pencil covers a fraction of one buffer pixel.
    const float subpixelCover = clampf(0.28f+0.72f*P.scale,0.38f,1.0f);
    if (radius > 2.4f) {
        blurPlane(value, radius * 0.22f); blurPlane(opponent, radius * 0.22f);
    }
    // Locate the crest of a softer gradient across its normal. This supplies a
    // single antialiased contour where defocus has spread a hair or sleeve edge.
    Plane soft = value, slope, normalX, normalY;
    blurPlane(soft, std::max(0.7f, radius*0.75f));
    slope.init(w,h); normalX.init(w,h); normalY.init(w,h);
    for (int y=0; y<h; ++y) for (int x=0; x<w; ++x) {
        const float dx = 0.5f*(soft.at(std::min(w-1,x+1),y)-soft.at(std::max(0,x-1),y));
        const float dy = 0.5f*(soft.at(x,std::min(h-1,y+1))-soft.at(x,std::max(0,y-1)));
        const float length = std::sqrt(dx*dx+dy*dy);
        slope.at(x,y) = length;
        const float inv = 1.0f/std::max(length,0.001f);
        normalX.at(x,y) = dx*inv; normalY.at(x,y) = dy*inv;
    }
    // Average the fine band slightly so a codec speck cannot become a full pencil dot.
    Plane local = value; boxBlurH(local,1); boxBlurV(local,1);
    for (size_t i=0; i<value.v.size(); ++i) value.v[i] = lerpf(value.v[i],local.v[i],0.53f);
    const float threshold = 1.0f + 7.5f * P.lineDepth;
    Plane strokes,coreInk;
    if(P.clean.amount>0)coreInk.init(w,h);
    if (P.joinLines>0) strokes.init(w,h);
    const float dirs[4][2] = {{1,0},{0,1},{0.707107f,0.707107f},{0.707107f,-0.707107f}};
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const size_t i = size_t(y) * w + x;
        const float center = value.v[i], chroma = opponent.v[i];
        float ink = 0, colourEdge = 0;
        float paintKeep=1.0f;
        if (P.rejectPaint>0 && slope.v[i]>threshold*0.4f) {
            const float probe=std::max(2.0f,3.0f*radius);
            paintKeep-=P.rejectPaint*gSamePaint(src,x,y,probe*normalX.v[i],probe*normalY.v[i]);
        }
        for (const auto& dir : dirs) {
            const float dx = radius * dir[0], dy = radius * dir[1];
            const float left = gDetailSample(value, x-dx, y-dy) - center;
            const float right = gDetailSample(value, x+dx, y+dy) - center;
            // A dark trough receives more pressure than a one-sided paint boundary.
            // A linear ramp has zero response even when the lighting changes steeply.
            const float ridge = std::max(0.0f, std::min(left,right)) + paintKeep * P.paintEdges * 0.13f * (left + right);
            ink = std::max(ink, ridge);
            const float bend = chroma - 0.5f * (gDetailSample(opponent,x-dx,y-dy) + gDetailSample(opponent,x+dx,y+dy));
            colourEdge = std::max(colourEdge, bend);
        }
        const float texture = 1.0f - 0.20f * P.grain * hash2(x,y);
        float contour = 0.0f;
        const float peak = slope.v[i], step = std::max(1.2f, radius*0.92f);
        if (peak > threshold*0.57f) {
            const float dx = normalX.v[i]*step, dy = normalY.v[i]*step;
            const float a = gDetailSample(slope,x-dx,y-dy), b = gDetailSample(slope,x+dx,y+dy);
            const float curvature = 2.0f*peak-a-b;
            if (curvature > 0.045f*peak) {
                const float distance = std::fabs(0.5f*(b-a)/curvature)*step;
                const float halfWidth = std::max(0.35f, radius*0.28f);
                const float cover = saturate(halfWidth+0.55f-distance);
                // If intensity rises again immediately beyond the dark flank,
                // this is the side of an ink stroke. Let its center draw the line.
                const float inner = gDetailSample(value,x-dx,y-dy);
                const float far = gDetailSample(value,x-2.2f*dx,y-2.2f*dy);
                const float flank = smoothstepf(threshold,threshold+8.0f,far-inner);
                contour = cover * (0.32f + 0.68f*smoothstepf(threshold*0.57f,threshold*3.4f,peak))
                                * smoothstepf(threshold*0.57f, threshold,peak) * (1.0f-0.65f*flank);
            }
        }
        const float core = 1.0f-std::exp(-std::max(0.0f,ink-threshold)/13.0f);
        const int a = src.row(y)[x].alpha;
        const int reach = std::max(1,int(radius*0.55f+0.5f));
        const int nearAlpha = std::min(std::min(src.row(y)[std::max(0,x-reach)].alpha,
                                                src.row(y)[std::min(w-1,x+reach)].alpha),
                                       std::min(src.row(std::max(0,y-reach))[x].alpha,
                                                src.row(std::min(h-1,y+reach))[x].alpha));
        const float silhouette = std::max(0,a-nearAlpha)/255.0f;
        const float graphite = subpixelCover * saturate(P.lineStrength * texture * std::max(silhouette,std::max(paintKeep*P.paintEdges*contour,core))) * (a/255.0f);
        if(!coreInk.v.empty())coreInk.v[i]=subpixelCover*std::max(silhouette,saturate(P.lineStrength*core))*(a/255.f);
        const float colourLine = subpixelCover * saturate(paintKeep * P.paintEdges * P.lineStrength * 0.70f * smoothstepf(3,19,colourEdge) * P.borderSens * 2.0f) * (a/255.0f);
        if (P.joinLines>0) strokes.v[i]=graphite;
        const float guide = saturate(P.fill) * 0.37f;
        const float sh = guide * shadow.v[i], deep = guide * second.v[i], hi = guide * highlight.v[i];
        float coverage = P.paper == GP_NONE ? 0.0f : 1.0f;
        float c[3];
        const float tooth = (hash2(x+13,y+27) - 0.5f) * P.tooth * 3.0f;
        for (int k=0; k<3; ++k) c[k] = coverage * clampf((P.paper==GP_WHITE ? 250.0f : paper[k])+tooth,0,255);
        auto lay = [&](const float rgb[3], float amt) {
            for (int k=0; k<3; ++k) c[k] = lerpf(c[k],rgb[k],amt);
            coverage += (1.0f-coverage)*amt;
        };
        lay(P.shRGB,sh); lay(P.sh2RGB,deep); lay(P.hlFillRGB,hi);
        const PF_Pixel& pixel = src.row(y)[x];
        const float cool = float(pixel.blue)-pixel.red;
        const float* lead = cool >= 0 ? P.shRGB : P.hlRGB;
        // Coloured lead distinguishes luminous paint boundaries from graphite.
        // Dark valleys keep the user's line pencil, including the iris and lashes.
        const float guideEdge = smoothstepf(18,90,std::fabs(cool)) * smoothstepf(125,205,center)
                                * (1.0f-smoothstepf(0.12f,0.5f,core)) * (1.0f-silhouette);
        float pencil[3];
        for (int k=0;k<3;++k) pencil[k] = lerpf(P.lineRGB[k],lead[k],0.78f*guideEdge);
        lay(lead,colourLine); lay(pencil,graphite);
        out[i] = kgPack(int(c[0]+0.5f),int(c[1]+0.5f),int(c[2]+0.5f));
        alpha[i] = to8(coverage);
    }
    if (P.joinLines>0) gJoinFineLines(strokes,src,P,std::max(1.25f,radius),out,alpha);
    Plane inkArea,castArea,finalStrokes,secondPencil;
    if(P.clean.amount>0){
        const float pixels=std::max(.40f,h/360.f);
        Plane lead=gContinuousInk(src,slope,normalX,normalY,pixels),selected,lift;
        gPruneClothSpecks(coreInk,pixels*.68f);
        for(size_t i=0;i<lead.v.size();++i)lead.v[i]=std::max(lead.v[i],.75f*coreInk.v[i]);
        if(P.clean.merge>0){
            Plane boundary,interior;boundary.init(w,h);interior.init(w,h);
            for(int k=0;k<3;++k)gMergeInkMaterial(src,P.clean.materials[k],pixels,interior,boundary,k);
            for(size_t i=0;i<lead.v.size();++i)
                lead.v[i]=std::max(lead.v[i]*(1-P.clean.merge*interior.v[i]),P.clean.merge*boundary.v[i]);
        }
        if(P.clean.eyeInk>0){
            Plane eyes,wipe;eyes.init(w,h);wipe.init(w,h);
            for(const auto& eye:P.clean.eyes)gLidInk(src,eye,pixels,wipe,eyes);
            for(size_t i=0;i<lead.v.size();++i)
                lead.v[i]=std::max(lead.v[i]*(1-P.clean.eyeInk*wipe.v[i]),P.clean.eyeInk*eyes.v[i]);
        }
        if(P.clean.accent>0){
            selected.init(w,h);lift.init(w,h);
            finalStrokes.init(w,h);secondPencil.init(w,h);
            for(int k=0;k<int(P.clean.arcs.size());++k){
                Plane& target=(k==2||k==3||k==4||k==5||k==15||k==16)?secondPencil:selected;
                gInkArc(src,P.clean.arcs[k],target,lift,pixels);
            }
            for(size_t i=0;i<selected.v.size();++i){
                selected.v[i]=std::max(selected.v[i],secondPencil.v[i]);
                finalStrokes.v[i]=P.clean.accent*selected.v[i];
            }
        }
        if(P.clean.limit>0){
            inkArea.init(w,h);castArea.init(w,h);
            gInkArea(P.clean.subject,inkArea);gInkArea(P.clean.backgroundCast,castArea);
            blurPlane(castArea,std::max(1.f,2.f*pixels));
            for(size_t i=0;i<inkArea.v.size();++i)inkArea.v[i]=std::max(inkArea.v[i],castArea.v[i]);
            if(*std::max_element(inkArea.v.begin(),inkArea.v.end())==0)inkArea=Plane{};
            else blurPlane(inkArea,std::max(1.f,2.f*pixels));
        }
        for(size_t i=0;i<out.size();++i){
            float strokes=lead.v[i];
            if(!selected.v.empty())strokes=std::max(strokes*(1-P.clean.accent*lift.v[i]),P.clean.accent*selected.v[i]);
            float keep=inkArea.v.empty()?1:lerpf(1,inkArea.v[i],P.clean.limit);
            strokes*=keep*src.row(int(i/w))[i%w].alpha/255.f;
            float rgb[3],old[3]={float(kgR(out[i])),float(kgG(out[i])),float(kgB(out[i]))};
            for(int k=0;k<3;++k){
                float base=P.paper==GP_NONE?0.f:(P.paper==GP_WHITE?250.f:paper[k]);
                float clean=lerpf(base,P.lineRGB[k],strokes);
                if(!secondPencil.v.empty())clean=lerpf(clean,P.clean.secondaryRGB[k],
                    keep*P.clean.accent*P.clean.secondary*secondPencil.v[i]);
                rgb[k]=lerpf(old[k],clean,P.clean.amount);
            }
            out[i]=kgPack(int(rgb[0]+.5f),int(rgb[1]+.5f),int(rgb[2]+.5f));
            alpha[i]=to8(lerpf(alpha[i]/255.f,P.paper==GP_NONE?strokes:1.f,P.clean.amount));
        }
    }
    const auto& s=P.structure;
    if(s.folds==1 && s.cloth<=0 && s.isolate<=0)return;
    Plane figure,cloth,envelope,ribs,trim,wash,figInk,clothInk,seam,valleys,reflection,binding,foldLift,foldInk;
    GPos seamEnd=gBufferPoint(s.creaseB,w,h);
    GCuffEdge cuffEdge{};
    float structScale=std::max(.45f,h/360.f);
    if(s.isolate>0) {
        figure=gFigure(src,w,h,s);
        if(*std::max_element(figure.v.begin(),figure.v.end())<.5f)figure=Plane{};
    }
    if(!figure.v.empty()){figInk.init(w,h);gMaterialContour(src,figure,figInk,structScale);}
    bool fittedGarment=false;
    if(s.cloth>0){
        cloth.init(w,h);clothInk.init(w,h);
        fittedGarment=P.clean.amount>0 && s.folds==2 && gFittedGarment(src,P.clean.garment,structScale,cloth,clothInk);
        if(!fittedGarment){cloth=gCloth(src,w,h,s);gMaterialContour(src,cloth,clothInk,structScale);}
        valleys.init(w,h);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            size_t i=size_t(y)*w+x;if(cloth.v[i]<.02f)continue;
            float valley=0;
            for(const auto& dir:dirs){
                float dx=dir[0]*2.8f*structScale,dy=dir[1]*2.8f*structScale;
                valley=std::max(valley,std::min(gDetailSample(value,x-dx,y-dy),gDetailSample(value,x+dx,y+dy))-value.v[i]);}
            valleys.v[i]=smoothstepf(3.6f,10.f,valley);
        }
        gPruneClothSpecks(valleys,structScale);
        if(s.crease>0 || s.cuff>0)seam.init(w,h);
        if(s.crease>0 && s.joinCuff<=0)gClothCrease(src,s,cloth,seam,structScale);
        if(s.cuff>0)gWristBand(src,s,cloth,figure,seam,structScale);
    }
    if(s.folds>1 && s.ribAmount>0){
        envelope.init(w,h);ribs.init(w,h);trim.init(w,h);wash.init(w,h);
        gMeasureFan(src,s,figure.v.empty()?nullptr:&figure,figInk.v.empty()?nullptr:&figInk,envelope,ribs,trim,wash,
                    P.sheetPaint.amount*P.sheetPaint.fanRim);
    }
    if(s.cuffHighlight>0 && s.cloth>0){
        reflection.init(w,h);binding.init(w,h);gCuffHighlight(src,s,reflection,binding,structScale,s.joinCuff>0?&cuffEdge:nullptr);
    }
    Plane earlierCel,front,frontInk,frontShade,handPaint,handInk,bandMask,bandInk,printLift,printPencil,buttonLift,buttonInk;
    GPos travel{};
    if(s.joinCuff>0 && s.cloth>0){
        GPos topCorner=gBufferPoint(s.fastenerSeed,w,h);
        bandMask.init(w,h);bandInk.init(w,h);
        bool attached=gJoinedBand(src,s,seamEnd,cuffEdge,bandMask,bandInk,structScale,topCorner);
        if(!attached && cuffEdge.valid)gCuffHighlight(src,s,reflection,binding,structScale);
        if(!attached && s.crease>0)gClothCrease(src,s,cloth,seam,structScale);
        if(attached && s.crease>0){
            GStructure joined=s;joined.creaseB={seamEnd.x/w,seamEnd.y/h};
            GPos start=gBufferPoint(joined.creaseA,w,h),unused{};
            if(!gFittedCrease(src,cloth,start,seamEnd,true,structScale,bandMask,bandInk,start,unused,false,true))
                gClothCrease(src,joined,cloth,bandInk,structScale,true);
        }
        if(attached && s.upperFold>0){
            foldLift.init(w,h);foldInk.init(w,h);
            GPos start=gBufferPoint(s.foldStart,w,h),join=gBufferPoint(s.junction,w,h),shared=join;
            GPos tail=join+(join-topCorner)*1.58f;
            gFittedCrease(src,cloth,tail,topCorner,true,structScale,foldLift,foldInk,join,shared);
            GPos ignored{};
            gFittedCrease(src,cloth,start,shared,true,structScale,foldLift,foldInk,shared,ignored,true);
        }
        if(attached && s.fastener>0){
            buttonLift.init(w,h);buttonInk.init(w,h);
            float radius=.30f*gLength(gBufferPoint(s.creaseB-s.bandSeed,w,h));
            gMeasuredLoop(src,s.fastenerSeed,radius,structScale,buttonLift,buttonInk);
            gButtonReturn(src,s,radius,structScale,buttonLift,buttonInk);
        }
    }
    std::vector<uint32_t> prior;
    std::vector<uint8_t> priorAlpha;
    if(s.folds==2 && s.earlier && s.revealBehind>0 && !ribs.v.empty()){
        std::vector<PF_Pixel> restored;Img early=*s.earlier;
        GengaParams clean=P;clean.structure=GStructure{};clean.clean.accent=0;clean.clean.limit=0;clean.clean.merge=0;clean.clean.eyeInk=0;clean.fill=.7f*P.fill;clean.joinLines=0;
        clean.lineStrength*=1.22f;
        if(s.earlierFigure>0)earlierCel=gEarlierCel(*s.earlier,s);
        if(s.occlude>0){
            travel=gTrackEarlier(*s.earlier,src,s.track,structScale);
            clean.paintEdges=lerpf(clean.paintEdges,.60f,s.clearBetween);
            clean.borderSens=lerpf(clean.borderSens,.24f,s.clearBetween);
            front.init(w,h);frontInk.init(w,h);gFrontCel(*s.earlier,s,front,frontInk,structScale);
            if(s.companion>0){
                GStructure second=s;second.top=s.secondTop;second.bottom=s.secondBottom;
                float ratio=clampf((second.bottom.y-second.top.y)/std::max(.01f,s.bottom.y-s.top.y),.1f,2.f);
                second.upperWidth*=ratio;second.lowerWidth*=ratio;
                Plane matte,edge;matte.init(w,h);edge.init(w,h);gFrontCel(*s.earlier,second,matte,edge,structScale);
                for(size_t i=0;i<front.v.size();++i){
                    front.v[i]=std::max(front.v[i],matte.v[i]*s.companion);
                    frontInk.v[i]=std::max(frontInk.v[i],edge.v[i]*s.companion);
                }
            }
            if(s.handCel>0){
                handPaint=gHandPaint(src,s,structScale);handInk.init(w,h);gMaterialContour(src,handPaint,handInk,structScale);
            }
            if(s.witness && s.recover>0)early=gRecoveredFabric(*s.earlier,*s.witness,s,front,structScale,restored);
            frontShade=gCelShade(early,w,h,structScale);
            if(s.marks>0){
                printLift.init(w,h);printPencil.init(w,h);
                gMeasuredLoop(early,s.markA,w*s.markRadius,structScale,printLift,printPencil);
                gMeasuredLoop(early,s.markB,w*s.markRadius,structScale,printLift,printPencil);
            }
        }
        Plane zero;zero.init(w,h);prior.resize(out.size());priorAlpha.resize(out.size());
        gDrawDetailedKey(early,clean,zero,zero,zero,paper,prior,priorAlpha);
    }
    const GPos hub=gBufferPoint(s.hinge,w,h);
    const float graphite[3]={49,46,54};
    const float paperAlpha=P.paper==GP_NONE?0.f:1.f;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        size_t i=size_t(y)*w+x;
        const uint32_t c=out[i];
        float rgb[3]={float(kgR(c)),float(kgG(c)),float(kgB(c))},a=alpha[i]/255.f;
        const float tooth=(hash2(x+13,y+27)-.5f)*P.tooth*3;
        float ground[3];for(int k=0;k<3;++k)ground[k]=paperAlpha*clampf((P.paper==GP_WHITE?250.f:paper[k])+tooth,0,255);
        auto mix=[&](const float color[3],float targetAlpha,float weight){
            for(int k=0;k<3;++k)rgb[k]=lerpf(rgb[k],color[k],weight);
            a=lerpf(a,targetAlpha,weight);
        };
        if(!cloth.v.empty()){
            float m=cloth.v[i];
            mix(ground,paperAlpha,s.cloth*m);
            mix(P.lineRGB,1,s.cloth*m*valleys.v[i]*(1-.88f*P.clean.amount));
            mix(P.lineRGB,1,s.cloth*clothInk.v[i]*smoothstepf(.9f,4.f,slope.v[i]));
            if(!seam.v.empty())mix(P.lineRGB,1,seam.v[i]*s.cloth);
        }
        if(!figure.v.empty()){
            float m=figure.v[i];
            mix(ground,paperAlpha,s.isolate*(1-m));
            float edge=smoothstepf(1.f,5.5f,slope.v[i]);
            mix(P.lineRGB,1,s.isolate*figInk.v[i]*(.18f+.82f*edge));
        }
        if(!reflection.v.empty()){
            mix(ground,paperAlpha,s.cuffHighlight*reflection.v[i]);
            mix(P.lineRGB,1,binding.v[i]);
        }
        if(!bandMask.v.empty()){
            if(!foldLift.v.empty()){
                mix(ground,paperAlpha,s.upperFold*foldLift.v[i]);
                mix(P.lineRGB,1,s.upperFold*foldInk.v[i]);
            }
            mix(ground,paperAlpha,bandMask.v[i]*s.joinCuff);
            if(!buttonLift.v.empty()){
                mix(ground,paperAlpha,.82f*buttonLift.v[i]*s.fastener);
                mix(P.lineRGB,1,buttonInk.v[i]*s.fastener);
            }
            mix(P.lineRGB,1,bandInk.v[i]*s.joinCuff);
        }
        if(!ribs.v.empty()){
            float hand=smoothstepf(10*h/360.f,36*h/360.f,gLength(GPos{float(x),float(y)}-hub));
            float m=envelope.v[i]*s.ribAmount*hand;
            if(s.folds==3)mix(ground,paperAlpha,m*.90f);
            if(!prior.empty()){
                int ox=std::max(0,std::min(w-1,x-int(travel.x))),oy=std::max(0,std::min(h-1,y-int(travel.y)));
                size_t j=size_t(oy)*w+ox;
                uint32_t p=prior[j];float q[3]={float(kgR(p)),float(kgG(p)),float(kgB(p))};
                float reveal=m*s.revealBehind;
                float cast=!castArea.v.empty()?castArea.v[i]:0;
                if(P.clean.amount>0){
                    if(!cloth.v.empty())cast*=1-cloth.v[i];
                    if(!handPaint.v.empty())cast*=1-handPaint.v[i];
                    mix(ground,paperAlpha,P.clean.amount*std::max(m,cast));
                }
                if(!earlierCel.v.empty()){
                    GRgb before=gSource(*s.earlier,{float(ox),float(oy)}),current=gSource(src,{float(x),float(y)});
                    float moved=smoothstepf(8,36,gRgbStep(before,current));
                    float reach=gLength(gBufferPoint(s.rimA,w,h)-hub);
                    float nearHand=1-smoothstepf(.26f*reach,.62f*reach,gLength(GPos{float(x),float(y)}-hub));
                    reveal=std::max(reveal,earlierCel.v[j]*s.earlierFigure*nearHand*moved);
                }
                if(!front.v.empty()){
                    float mask=s.clearBetween*(1-front.v[j]);
                    for(int k=0;k<3;++k)q[k]=lerpf(q[k],ground[k],mask);
                }
                float garment=cloth.v.empty()?0:cloth.v[i];
                reveal=lerpf(reveal,std::max(cast,reveal)*(1-garment),P.clean.amount);
                mix(q,priorAlpha[j]/255.f,reveal);
            }
            if(s.wash>0 && wash.v[i]>0){
                const float pigment[3]={117,145,171};
                for(int k=0;k<3;++k){
                    float color=lerpf(pigment[k],P.sheetPaint.rgb[0][k],P.sheetPaint.amount);
                    rgb[k]*=lerpf(1,color/255.f,wash.v[i]*hand);
                }
            }
            mix(graphite,1,ribs.v[i]*hand*(src.row(y)[x].alpha/255.f));
            mix(P.hlRGB,1,trim.v[i]*hand*(src.row(y)[x].alpha/255.f));
            if(!front.v.empty()){
                int ox=x-int(travel.x),oy=y-int(travel.y);
                if(ox>=0 && ox<w && oy>=0 && oy<h){
                    size_t j=size_t(oy)*w+ox;float cover=front.v[j]*s.occlude*(1-(cloth.v.empty()?0:cloth.v[i])*P.clean.amount);
                    float pigment=frontShade.v[j];
                    uint32_t p=prior[j];float priorRgb[3]={float(kgR(p)),float(kgG(p)),float(kgB(p))};
                    const float celShade[3]={113,144,165};float lead[3];
                    float neutral=.26f*priorRgb[0]+.57f*priorRgb[1]+.17f*priorRgb[2];
                    for(int k=0;k<3;++k){
                        float darkness=std::max(0.f,ground[k]-lerpf(neutral,priorRgb[k],.15f))*1.85f;
                        lead[k]=std::max(0.f,lerpf(ground[k],celShade[k],pigment*P.fill*1.4f)-darkness);
                    }
                    mix(lead,priorAlpha[j]/255.f,cover);
                    if(!printLift.v.empty()){
                        mix(ground,paperAlpha,printLift.v[j]*s.marks*front.v[j]*lerpf(s.occlude,1.f,P.clean.amount));
                        mix(P.hlRGB,1,printPencil.v[j]*s.marks*front.v[j]*lerpf(s.occlude,1.f,P.clean.amount));
                    }
                    mix(P.lineRGB,1,s.occlude*frontInk.v[j]);
                }
                if(!handPaint.v.empty()){
                    float m=handPaint.v[i]*s.handCel;
                    float under[3]={float(kgR(c)),float(kgG(c)),float(kgB(c))};
                    float ink=saturate(std::max({ground[0]-under[0],ground[1]-under[1],ground[2]-under[2]})/100.f);
                    mix(under,alpha[i]/255.f,m*lerpf(.55f+.45f*ink,1.f,P.clean.amount));
                    mix(graphite,1,handInk.v[i]*s.handCel);
                }
            }
        }
        if(!figure.v.empty() && P.fill>0){
            const auto& px=src.row(y)[x];
            float light=.26f*px.red+.57f*px.green+.17f*px.blue;
            float paperDistance=std::max({std::fabs(rgb[0]-ground[0]),std::fabs(rgb[1]-ground[1]),std::fabs(rgb[2]-ground[2])});
            float region=figure.v[i]*(cloth.v.empty()?1.f:1.f-cloth.v[i])*(envelope.v.empty()?1.f:1.f-envelope.v[i]);
            float paint=smoothstepf(12,39,float(px.blue)-px.green);
            float amount=.48f*P.fill*s.isolate*region*paint*smoothstepf(29,102,light)*(1.f-smoothstepf(2,35,paperDistance));
            mix(P.shRGB,1,amount*(px.alpha/255.f));
        }
        if(P.clean.amount>0 && s.folds==2 && !clothInk.v.empty()){
            float amount=P.clean.amount*s.cloth;
            float keepBand=bandMask.v.empty()?0:bandMask.v[i];
            mix(ground,paperAlpha,amount*cloth.v[i]*(1-keepBand));
            float outline=clothInk.v[i]*(fittedGarment?1.f:smoothstepf(.9f,3.8f,slope.v[i]));
            mix(P.lineRGB,1,outline*amount*(1-keepBand));
            if(!bandInk.v.empty())mix(P.lineRGB,1,bandInk.v[i]*s.joinCuff);
        }
        if(!finalStrokes.v.empty() && !cloth.v.empty()){
            mix(P.lineRGB,1,cloth.v[i]*P.clean.amount*finalStrokes.v[i]);
            if(P.clean.secondary>0)mix(P.clean.secondaryRGB,1,cloth.v[i]*P.clean.amount*P.clean.accent*P.clean.secondary*secondPencil.v[i]);
        }
        if(!inkArea.v.empty()){
            float keep=inkArea.v[i];
            if(!envelope.v.empty())keep=std::max(keep,envelope.v[i]);
            if(!handPaint.v.empty())keep=std::max(keep,handPaint.v[i]);
            if(fittedGarment)keep=std::max({keep,cloth.v[i],clothInk.v[i]});
            if(!finalStrokes.v.empty())keep=std::max(keep,finalStrokes.v[i]);
            mix(ground,paperAlpha,(1-keep)*P.clean.limit*P.clean.amount);
        }
        out[i]=kgPack(int(rgb[0]+.5f),int(rgb[1]+.5f),int(rgb[2]+.5f));alpha[i]=to8(a);
    }
}

// ----------------------------------------------------------------- render
// `src` is the drawing being shown (the held frame), `now` the footage at the
// current time for Reveal (null = src).
inline void gengaRender(const Img& src, Img& dst, const GengaParams& P, GengaStats* stats = nullptr, const Img* now = nullptr) {
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0) return;
    const size_t N = (size_t)w * (size_t)h;
    const float ds = std::max(0.05f, P.scale);
    GengaStats st;

    // ------------------------------------------------------------ 1 scan
    KageMaps M;
    {
        KageParams K;
        K.style = KG_KAGENASHI; K.amount = 1.0f; K.strength = clampf(P.flatten, 0.0f, 2.0f); K.keepHi = 0.3f;
        K.lineDepth = P.lineDepth; K.lineRadius = P.lineRadius; K.minArea = P.minArea; K.scale = ds;
        std::vector<PF_Pixel> tmp(N);
        Img t; t.base = tmp.data(); t.w = w; t.h = h; t.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)w);
        Img s = src; s.w = w; s.h = h;
        kageRender(s, t, K, nullptr, &M);
    }
    if (M.flat.size() != N) {          // the solver bailed out: pass through
        for (int y = 0; y < h; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)w);
        return;
    }
    const int nShapes = std::max(1, M.shapes);

    std::vector<uint32_t> col(N);
    std::vector<uint8_t> al(N);
    bool anyClear = false;
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(y);
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            col[o + x] = (uint32_t)sp[x].red | ((uint32_t)sp[x].green << 8) | ((uint32_t)sp[x].blue << 16);
            al[o + x] = sp[x].alpha;
            if (sp[x].alpha < 8) anyClear = true;
        }
    }
    // the drawing: every ink line the solver found plus the fainter and coloured
    // lines it is too careful to call ink (thin dark valleys of the luma)
    std::vector<uint8_t> line(M.ink);
    {
        std::vector<uint8_t> L(N), t0(N), t1(N), cl(N);
        for (size_t i = 0; i < N; ++i) L[i] = al[i] < 8 ? 255 : (uint8_t)kgLuma(col[i]);
        const int r = std::max(1, P.lineRadius);
        kgMinMaxH(L.data(), t0.data(), w, h, r, true);
        kgMinMaxV(t0.data(), t1.data(), w, h, r, true);
        kgMinMaxH(t1.data(), t0.data(), w, h, r, false);
        kgMinMaxV(t0.data(), cl.data(), w, h, r, false);
        const float lo = clampf(P.lineDepth, 0.05f, 0.95f) * 0.25f, hi2 = lo * 2.6f;
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8) continue;
            const int bh = (int)cl[i] - (int)L[i];
            if (bh > 5) line[i] = (uint8_t)std::max((int)line[i], (int)(255.0f * smoothstepf(lo, hi2, (float)bh / (float)std::max((int)cl[i], 40))));
        }
    }
    // where the drawing is. Cel artwork is held together by drawn lines; a
    // painted background has none. So shading (found or made) is trusted among
    // lines and fades out away from them: a soft weight, never a hard mask, so
    // nothing flips and no outline of the weight ever shows. A cut-out layer is
    // drawing everywhere inside its alpha.
    std::vector<uint8_t> subj(N, 0);
    Plane wD; wD.init(w, h);
    {
        const bool all = anyClear || P.reach >= 0.995f;
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8) continue;
            subj[i] = 255;
            wD.v[i] = all ? 1.0f : (line[i] > 70 ? 1.0f : 0.0f);
        }
        if (!all) {
            const float sg = std::max(4.0f, 0.05f * (float)std::min(w, h) * lerpf(0.4f, 2.0f, saturate(P.reach)));
            blurPlane(wD, sg);
            for (size_t i = 0; i < N; ++i) wD.v[i] = smoothstepf(0.006f, 0.03f, wD.v[i]);
            blurPlane(wD, sg * 0.5f);
        }
        for (size_t i = 0; i < N; ++i) if (subj[i] && wD.v[i] >= 0.5f) ++st.figurePx;
    }
    // the border between two different paints is a line too (an animator draws
    // it whether or not the finished cel shows one): the ridge of the colour
    // step in the flattened picture, where no drawn line already runs
    std::vector<uint8_t> border(N, 0);         // 255 = a paint border or a line: where one form ends
    {
        Plane ch[3];
        for (int k = 0; k < 3; ++k) {
            ch[k].init(w, h);
            for (size_t i = 0; i < N; ++i) ch[k].v[i] = (float)((M.flat[i] >> (k * 8)) & 255u);
            blurPlane(ch[k], std::max(1.0f, 1.3f * ds));
        }
        Plane G; G.init(w, h);
        std::vector<uint8_t> ax(N, 0);
        for (int y = 1; y < h - 1; ++y)
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = (size_t)y * w + x;
                float gx = 0, gy = 0;
                for (int k = 0; k < 3; ++k) {
                    gx = std::max(gx, std::fabs(ch[k].v[i + 1] - ch[k].v[i - 1]));
                    gy = std::max(gy, std::fabs(ch[k].v[i + w] - ch[k].v[i - w]));
                }
                G.v[i] = std::max(gx, gy); ax[i] = gy > gx ? 1 : 0;
            }
        std::vector<uint8_t> t0(N), lineD(N);
        const int lr = std::max(2, (int)(2.5f * ds + 0.5f));
        kgMinMaxH(line.data(), t0.data(), w, h, lr, true);
        kgMinMaxV(t0.data(), lineD.data(), w, h, lr, true);
        const float T = lerpf(34.0f, 10.0f, saturate(P.borderSens));
        for (int y = 1; y < h - 1; ++y)
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = (size_t)y * w + x;
                if (al[i] < 8) continue;
                if (line[i] > 110) { border[i] = 255; continue; }
                const float g = G.v[i];
                if (g < T) continue;
                border[i] = 255;
                if (lineD[i] > 110) continue;                                   // the flank of a drawn line
                const size_t st_ = ax[i] ? (size_t)w : 1;
                if (g >= G.v[i - st_] && g > G.v[i + st_])                       // the ridge: one pixel wide
                    line[i] = (uint8_t)std::max((int)line[i], (int)(110.0f + 110.0f * smoothstepf(T, T * 2.5f, g)));
            }
    }

    Plane sS, s2S, hS, rr;             // scanned shadow, second shadow, highlight, relative depth
    sS.init(w, h); s2S.init(w, h); hS.init(w, h); rr.init(w, h);
    std::vector<int> area((size_t)nShapes, 0), shCnt((size_t)nShapes, 0);
    std::vector<double> sumC((size_t)nShapes * 3, 0.0), sumF((size_t)nShapes * 3, 0.0);
    enum { HB = 16 };
    std::vector<int> hist((size_t)nShapes * HB, 0);
    double gC[3] = { 0, 0, 0 }, gF[3] = { 0, 0, 0 }; long gN = 0;
    {
        const float sens = saturate(P.scanSens);
        const float thr = sens <= 0.5f ? lerpf(0.16f, 0.07f, sens * 2.0f) : lerpf(0.07f, 0.03f, sens * 2.0f - 1.0f);
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8) continue;
            const int sh = M.shape[i];
            if (sh >= 0) ++area[sh];
            if (M.ink[i] > 60) { if (M.ink[i] > 128) ++st.inkPx; continue; }
            const float gate = smoothstepf(0.25f, 0.5f, wD.v[i]);
            if (gate <= 0.0f) continue;
            const uint32_t F = M.flat[i], C = col[i];
            const int lf = kgLuma(F), lc = kgLuma(C);
            const int md = kgMaxDiff(F, C);
            if (md < 8) continue;
            if (lf > lc) {
                const float r = (float)(lf - lc) / (float)std::max(lf, 24);
                const float s = smoothstepf(thr, thr * 1.7f, r) * gate;
                if (s <= 0.0f) continue;
                sS.v[i] = s; rr.v[i] = r;
                if (s > 0.5f && sh >= 0) {
                    ++shCnt[sh];
                    ++hist[(size_t)sh * HB + std::min(HB - 1, (int)(r * (float)HB / 0.8f))];
                    for (int k = 0; k < 3; ++k) {
                        sumC[(size_t)sh * 3 + k] += (double)((C >> (k * 8)) & 255u);
                        sumF[(size_t)sh * 3 + k] += (double)((F >> (k * 8)) & 255u);
                        gC[k] += (double)((C >> (k * 8)) & 255u); gF[k] += (double)((F >> (k * 8)) & 255u);
                    }
                    ++gN;
                    if (subj[i]) ++st.scanShadowPx;
                }
            } else if (lc > lf) {
                const float hv = smoothstepf(8.0f, 18.0f, (float)(lc - lf)) * gate;
                hS.v[i] = hv;
                if (hv > 0.5f && subj[i]) ++st.scanHiPx;
            }
        }
    }
    // second shadow: a region whose shadow depths fall into two clear groups
    std::vector<float> thr2((size_t)nShapes, 1e9f);
    std::vector<uint8_t> hasShadow((size_t)nShapes, 0);
    {
        const int minPx = std::max(40, (int)(60.0f * ds * ds));
        for (int s = 0; s < nShapes; ++s) {
            if (!area[s]) continue;
            ++st.shapes;
            if (shCnt[s] > std::max(12, (int)(0.015f * (float)area[s]))) { hasShadow[s] = 1; ++st.shapesWithShadow; }
            if (shCnt[s] < minPx) continue;
            const int* hp = &hist[(size_t)s * HB];
            double tot = 0, sum = 0;
            for (int b = 0; b < HB; ++b) { tot += hp[b]; sum += (double)b * hp[b]; }
            double best = 0, w0 = 0, s0 = 0; int cut = -1; double m0b = 0, m1b = 0, w0b = 0;
            for (int b = 0; b < HB - 1; ++b) {
                w0 += hp[b]; s0 += (double)b * hp[b];
                const double w1 = tot - w0;
                if (w0 <= 0 || w1 <= 0) continue;
                const double m0 = s0 / w0, m1 = (sum - s0) / w1, v = w0 * w1 * (m1 - m0) * (m1 - m0);
                if (v > best) { best = v; cut = b; m0b = m0; m1b = m1; w0b = w0; }
            }
            if (cut < 0) continue;
            const double minor = std::min(w0b, tot - w0b) / tot;
            if (m1b - m0b >= 2.0 && minor >= 0.08) thr2[s] = ((float)cut + 1.0f) * 0.8f / (float)HB;
        }
        for (size_t i = 0; i < N; ++i) {
            const int sh = M.shape[i];
            if (sh < 0 || sS.v[i] <= 0.5f) continue;
            if (rr.v[i] >= thr2[sh]) { s2S.v[i] = 1.0f; if (subj[i]) ++st.scan2Px; }
        }
    }

    // ----------------------------------------------------- 2 auto shader
    const float lx = std::sin(P.lightAngle), ly = -std::cos(P.lightAngle);       // toward the light, y down
    Plane sG, s2G, hG, rim;
    sG.init(w, h); s2G.init(w, h); hG.init(w, h); rim.init(w, h);
    // ---- new shadows from a normal map, through ZT Auto Shader 2's cel shader
    if (P.source != GF_SCAN && P.normal && P.normal->base && P.normal->w > 0 && P.normal->h > 0) {
        zt::Image srcI, nrm;
        srcI.w = w; srcI.h = h; srcI.px.resize(N);
        for (size_t i = 0; i < N; ++i) {
            const uint32_t c = M.flat[i];
            srcI.px[i] = { { kgR(c) / 255.0f, kgG(c) / 255.0f, kgB(c) / 255.0f }, al[i] / 255.0f };
        }
        nrm.w = P.normal->w; nrm.h = P.normal->h; nrm.px.resize((size_t)nrm.w * nrm.h);
        for (int y = 0; y < nrm.h; ++y) {
            const PF_Pixel* np = P.normal->row(y);
            for (int x = 0; x < nrm.w; ++x)
                nrm.px[(size_t)y * nrm.w + x] = { { np[x].red / 255.0f, np[x].green / 255.0f, np[x].blue / 255.0f }, np[x].alpha / 255.0f };
        }
        zt::Settings S;
        S.cel = true; S.graphic = true; S.tones = 2;
        S.normalStrength = P.normalStrength; S.flipX = P.flipX; S.flipY = P.flipY;
        S.normalCleanup = 4.9f * ds; S.planeSmooth = std::max(0.0f, P.simplify * 1.6f); S.minRegion = 6.0f * ds * ds;
        S.lineSimplify = 2.5f * ds; S.detailProtect = 0.7f; S.feather = 0.01f;
        S.ambient = 0.25f; S.intensity = 1.0f; S.aoStrength = 0.0f;
        const float R = 0.5f * (float)w;
        S.light = { 0.5f * (float)w + lx * R, 0.5f * (float)h + ly * R, std::max(1.0f, R * clampf(P.lightHeight, 0.02f, 2.0f)) };
        S.point = false;
        const float th = 0.22f + 0.52f * saturate(P.shadowAmount);
        zt::Image none;
        zt::Prepared prep = zt::prepare(srcI, nrm, none, none, S);
        auto mask = [&](float threshold, int view, Plane& outP) {
            zt::Settings T = S; T.threshold = threshold; T.view = view;
            zt::Image o;
            if (!zt::render(srcI, prep, T, o) || !o.valid()) return;
            for (size_t i = 0; i < N; ++i) outP.v[i] = o.px[i].rgb.x;
        };
        mask(th, 8, sG);
        if (P.style == GS_TWO && P.second > 0.0f) mask(th - lerpf(0.30f, 0.06f, saturate(P.second)), 8, s2G);
        if (P.genHi > 0.0f) {
            mask(0.0f, 9, hG);                 // the lighting energy
            const float hiT = lerpf(0.995f, 0.86f, saturate(P.genHi));     // the energy view is clamped to 1
            for (size_t i = 0; i < N; ++i) hG.v[i] = smoothstepf(hiT - 0.02f, hiT + 0.02f, hG.v[i]);
        }
        for (size_t i = 0; i < N; ++i) {
            const float wgt = smoothstepf(0.2f, 0.6f, wD.v[i]);
            sG.v[i] *= wgt; s2G.v[i] = std::min(s2G.v[i] * wgt, sG.v[i]); hG.v[i] *= wgt;
            if (sG.v[i] > 0.5f) ++st.genShadowPx;
        }
    }
    // ---- the lit rim of a backlit figure (Backlit Rim style only): the band of
    // each form just inside its edge on the side facing the light
    if (P.style == GS_GYAKKO) {
        const float rimW = std::max(1.0f, P.rimWidth);
        const int maxT = (int)std::ceil(rimW) + 1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                if (al[i] < 8 || border[i]) continue;
                for (int k = 1; k <= maxT; ++k) {
                    const int qx = (int)std::floor((float)x + lx * (float)k + 0.5f), qy = (int)std::floor((float)y + ly * (float)k + 0.5f);
                    if (qx < 0 || qy < 0 || qx >= w || qy >= h) break;
                    const size_t j = (size_t)qy * w + qx;
                    if (al[j] < 8 || border[j]) { if ((float)k <= rimW) rim.v[i] = 1.0f; break; }
                }
            }
        blurPlane(rim, std::max(0.8f, 0.6f * ds));
        for (size_t i = 0; i < N; ++i) rim.v[i] = smoothstepf(0.4f, 0.6f, rim.v[i]);
    }

    // --------------------------------------------------------- combine
    Plane s1, s2, hi;
    s1.init(w, h); s2.init(w, h); hi.init(w, h);
    std::vector<uint8_t> fromScan(N, 0);
    {
        // Auto: the shot's own shadows where it has them, made ones where it has
        // none nearby. "Nearby" is a wide soft window, so the hand-over between
        // the two is gradual in space and does not flip from frame to frame.
        Plane dens;
        if (P.source == GF_AUTO) {
            dens = sS;
            for (size_t i = 0; i < N; ++i) if (!subj[i]) dens.v[i] = 0.0f;
            blurPlane(dens, std::max(4.0f, 0.07f * (float)std::min(w, h)));
        }
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8 || !subj[i]) continue;
            float a = 0, b = 0, c = 0; bool scan = false;
            const float sc = sS.v[i], sc2 = s2S.v[i], hc = hS.v[i];
            switch (P.source) {
                case GF_SCAN: a = sc; b = sc2; c = hc; scan = true; break;
                case GF_NEW:  a = sG.v[i]; b = s2G.v[i]; c = std::max(hG.v[i], hc); break;
                case GF_BOTH: a = std::max(sc, sG.v[i]); b = std::max(sc2, s2G.v[i]); c = std::max(hc, hG.v[i]); scan = sc >= sG.v[i]; break;
                default: {
                    const float wGen = 1.0f - smoothstepf(0.025f, 0.09f, dens.v[i]);
                    const float g = sG.v[i] * wGen;
                    a = std::max(sc, g); b = std::max(sc2, s2G.v[i] * wGen); c = std::max(hc, hG.v[i] * wGen); scan = sc >= g;
                } break;
            }
            s1.v[i] = a; s2.v[i] = b; hi.v[i] = c; fromScan[i] = scan ? 1 : 0;
            if (scan && a > 0.5f) st.usedScan = true;
            if (!scan && a > 0.5f) st.usedGen = true;
        }
    }
    Plane scanS1 = s1;                 // before restyling, for the scan report
    std::vector<uint8_t> scanFrom(fromScan);

    // ------------------------------------------------------------ 3 style
    bool exact = P.style == GS_SHOT || P.style == GS_ONE || P.style == GS_TWO || P.style == GS_BETA;   // shadow shapes untouched
    {
        const float keepHi = saturate(P.keepHi);
        switch (P.style) {
            case GS_KAGENASHI:
                std::fill(s1.v.begin(), s1.v.end(), 0.0f); std::fill(s2.v.begin(), s2.v.end(), 0.0f); std::fill(hi.v.begin(), hi.v.end(), 0.0f);
                break;
            case GS_HIONLY:
                std::fill(s1.v.begin(), s1.v.end(), 0.0f); std::fill(s2.v.begin(), s2.v.end(), 0.0f);
                break;
            case GS_ONE: case GS_BETA:
                for (size_t i = 0; i < N; ++i) { s1.v[i] = std::max(s1.v[i], s2.v[i]); s2.v[i] = 0.0f; }
                break;
            case GS_TWO: {
                double n1 = 0, n2 = 0;
                for (size_t i = 0; i < N; ++i) { if (s1.v[i] > 0.5f) ++n1; if (s2.v[i] > 0.5f) ++n2; }
                if (n2 < 0.04 * n1) {             // no second tone found or made: the core of each shadow
                    Plane b = s1;
                    blurPlane(b, std::max(2.0f, 0.03f * (float)std::min(w, h)));
                    for (size_t i = 0; i < N; ++i) s2.v[i] = std::max(s2.v[i], smoothstepf(0.90f, 0.97f, b.v[i]) * s1.v[i]);
                }
            } break;
            case GS_ZENKAGE:
                for (size_t i = 0; i < N; ++i) { s1.v[i] = subj[i] ? 1.0f : 0.0f; s2.v[i] = 0.0f; hi.v[i] = 0.0f; fromScan[i] = 0; }
                break;
            case GS_GYAKKO:
                for (size_t i = 0; i < N; ++i) {
                    s1.v[i] = subj[i] ? 1.0f - (rim.v.empty() ? 0.0f : rim.v[i]) : 0.0f;
                    s2.v[i] = 0.0f; hi.v[i] = 0.0f; fromScan[i] = 0;
                }
                break;
            case GS_TOUCH: {
                // the shadow edge breaks into tapered strokes that run out toward the light
                Plane b = s1;
                for (size_t i = 0; i < N; ++i) b.v[i] = std::max(b.v[i], s2.v[i]);
                blurPlane(b, std::max(1.0f, P.touchLen * 0.5f));
                const float px = -ly, py = lx, sp = std::max(2.0f, P.touchSpace);
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        const size_t i = (size_t)y * w + x;
                        if (!subj[i]) { s1.v[i] = 0.0f; continue; }
                        const float u = ((float)x * px + (float)y * py) / sp;
                        const float cell = std::floor(u), f = u - cell;
                        const float tooth = std::pow(1.0f - std::fabs(2.0f * f - 1.0f), 1.4f);
                        const float len = 0.35f + 0.65f * hash1((uint32_t)(int)(cell + 40000.0f) * 2654435761u + 77u);
                        const float t = lerpf(0.64f, 0.12f, tooth * len);
                        s1.v[i] = smoothstepf(t - 0.04f, t + 0.04f, b.v[i]);
                        fromScan[i] = 0;
                    }
                for (size_t i = 0; i < N; ++i) s2.v[i] = 0.0f;
            } break;
            case GS_SOFT:
                for (size_t i = 0; i < N; ++i) { s1.v[i] = std::max(s1.v[i], s2.v[i]); s2.v[i] = 0.0f; }
                blurPlane(s1, std::max(1.0f, P.softness));
                for (size_t i = 0; i < N; ++i) { if (!subj[i]) s1.v[i] = 0.0f; fromScan[i] = 0; }
                break;
            default: break;
        }
        if (keepHi < 1.0f) for (size_t i = 0; i < N; ++i) hi.v[i] *= keepHi;
        for (size_t i = 0; i < N; ++i) {
            if (s2.v[i] > s1.v[i]) s2.v[i] = s1.v[i];
            if (s1.v[i] > 0.5f) { ++st.finalShadowPx; if (s2.v[i] > 0.5f) ++st.final2Px; }
            if (hi.v[i] > 0.5f) ++st.finalHiPx;
        }
    }

    // ------------------------------------------------------ colour image
    // (the finished cel: flat paint, the styled shadow in the chosen tone)
    std::vector<uint32_t> colour(N);
    {
        float tint[3];
        gToneTint(P.tone == GT_SHOT ? GT_COOL : P.tone, P, tint);
        float gRatio[3] = { tint[0], tint[1], tint[2] };
        if (P.tone == GT_SHOT && gN > 200)
            for (int k = 0; k < 3; ++k) gRatio[k] = clampf((float)(gC[k] / std::max(1.0, gF[k])), 0.15f, 1.0f);
        const float dep = clampf(P.shadowDepth, 0.0f, 1.5f);
        const bool beta = P.style == GS_BETA;
        const int minPx = std::max(30, (int)(40.0f * ds * ds));
        for (size_t i = 0; i < N; ++i) {
            const uint32_t F = M.flat[i], C = col[i];
            if (al[i] < 8) { colour[i] = C; continue; }
            const float a = s1.v[i], b = s2.v[i], hl = hi.v[i];
            if (a <= 0.001f && hl <= 0.001f) { colour[i] = F; continue; }
            const int sh = M.shape[i];
            float t[3] = { gRatio[0], gRatio[1], gRatio[2] };
            if (P.tone == GT_SHOT && sh >= 0 && shCnt[sh] >= minPx)
                for (int k = 0; k < 3; ++k) t[k] = clampf((float)(sumC[(size_t)sh * 3 + k] / std::max(1.0, sumF[(size_t)sh * 3 + k])), 0.15f, 1.0f);
            const bool own = exact && !beta && P.tone == GT_SHOT && fromScan[i] && sS.v[i] > 0.5f;   // the shot's own shadow pixel
            int o3[3];
            for (int k = 0; k < 3; ++k) {
                const float f = (float)((F >> (k * 8)) & 255u), c = (float)((C >> (k * 8)) & 255u);
                float tk = beta ? (k == 2 ? 0.10f : 0.07f) : std::pow(std::max(0.02f, t[k]), dep);
                float shade = own ? c : f * tk;
                float v = lerpf(f, shade, a);
                if (b > 0.001f && !own) v = lerpf(v, f * tk * (beta ? 1.0f : std::pow(std::max(0.02f, t[k]), 0.8f)), b);
                if (hl > 0.001f) {
                    const bool ownHi = P.tone == GT_SHOT && hS.v[i] > 0.5f;
                    v = lerpf(v, ownHi ? c : lerpf(f, clampf(P.hiRGB[k], 0.0f, 255.0f), 0.6f), hl);
                }
                o3[k] = (int)(v + 0.5f);
            }
            colour[i] = kgPack(o3[0], o3[1], o3[2]);
        }
    }

    // -------------------------------------------------------------- 4 look
    std::vector<uint32_t> out(N);
    std::vector<uint8_t> outA(N, 255);
    const bool settei = P.look == GL_SETTEI;
    const bool paperLook = P.look == GL_GENGA || P.look == GL_WASH || P.look == GL_LINETEST || settei || P.look == GL_DETAIL;
    float paper[3]; gPaperColour(P, paper);
    if (P.look == GL_DETAIL) {
        gDrawDetailedKey(src,P,s1,s2,hi,paper,out,outA);
        if(P.sheetPaint.amount>0){
            float sheetGround[3];
            for(int k=0;k<3;++k)sheetGround[k]=P.paper==GP_WHITE?250.f:paper[k];
            gPrintSheetPaint(src,P.sheetPaint,sheetGround,P.paper==GP_NONE,out,outA);
        }
    } else if (P.look == GL_COLOUR) {
        out = colour;
        for (size_t i = 0; i < N; ++i) outA[i] = al[i];
    } else if (P.look == GL_GUIDE) {
        // colour designer's guide: every region pale, shadow / second shadow /
        // highlight as flat pencil colours, ink black
        for (size_t i = 0; i < N; ++i) {
            outA[i] = al[i];
            if (al[i] < 8) { out[i] = col[i]; continue; }
            const uint32_t F = M.flat[i];
            float c[3];
            for (int k = 0; k < 3; ++k) c[k] = lerpf(255.0f, (float)((F >> (k * 8)) & 255u), subj[i] ? 0.30f : 0.12f);
            const bool beta = P.style == GS_BETA;
            for (int k = 0; k < 3; ++k) {
                c[k] = lerpf(c[k], beta ? P.blRGB[k] : P.shRGB[k], 0.75f * s1.v[i]);
                c[k] = lerpf(c[k], P.sh2RGB[k], 0.85f * s2.v[i]);
                c[k] = lerpf(c[k], P.hlFillRGB[k], 0.85f * hi.v[i]);
                c[k] = lerpf(c[k], 20.0f, (float)line[i] / 255.0f);
            }
            out[i] = kgPack((int)(c[0] + 0.5f), (int)(c[1] + 0.5f), (int)(c[2] + 0.5f));
        }
    } else if (P.look == GL_SCAN) {
        // what the scan found: blue = shadow in the shot, violet = its second
        // shadow, red = highlight in the shot, green = shadow made by the auto
        // shader, grey = not part of the subject
        for (size_t i = 0; i < N; ++i) {
            outA[i] = al[i];
            if (al[i] < 8) { out[i] = col[i]; continue; }
            const float g = (float)kgLuma(M.flat[i]);
            float c[3] = { lerpf(150.0f, g, 0.5f), lerpf(150.0f, g, 0.5f), lerpf(150.0f, g, 0.5f) };
            for (int k = 0; k < 3; ++k) c[k] = lerpf(c[k], 70.0f, 0.6f * (1.0f - wD.v[i]));
            {
                const float a = scanS1.v[i];
                const float sc[3] = { 40, 110, 240 }, gn[3] = { 40, 190, 90 }, vi[3] = { 150, 60, 220 }, rd[3] = { 240, 60, 50 };
                for (int k = 0; k < 3; ++k) {
                    c[k] = lerpf(c[k], scanFrom[i] ? sc[k] : gn[k], 0.8f * a);
                    c[k] = lerpf(c[k], vi[k], 0.8f * s2S.v[i] * (scanFrom[i] ? 1.0f : 0.0f));
                    c[k] = lerpf(c[k], rd[k], 0.8f * hS.v[i]);
                }
            }
            for (int k = 0; k < 3; ++k) c[k] = lerpf(c[k], 0.0f, (float)M.ink[i] / 255.0f);
            // region borders
            const int sh = M.shape[i];
            const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w);
            if (sh >= 0 && ((x < w - 1 && M.shape[i + 1] >= 0 && M.shape[i + 1] != sh) || (y < h - 1 && M.shape[i + w] >= 0 && M.shape[i + w] != sh)))
                for (int k = 0; k < 3; ++k) c[k] = lerpf(c[k], 255.0f, 0.55f);
            out[i] = kgPack((int)(c[0] + 0.5f), (int)(c[1] + 0.5f), (int)(c[2] + 0.5f));
        }
    } else {
        // ---- the drawing. ZT Pencil Sketch's Genga preset draws it stroke by
        // stroke, from the flattened picture (the shading taken off, so a shadow
        // edge never turns into a graphite line), with the shadow and highlight
        // areas found above as its colour-pencil guides.
        {
            const float cs = std::max(1.0f, (settei ? 3.2f : 2.2f) * ds);   // slivers and specks are not drawn
            Plane* pl[3] = { &s1, &s2, &hi };
            for (int q = 0; q < 3; ++q) {
                Plane b = *pl[q];
                blurPlane(b, cs);
                for (size_t i = 0; i < N; ++i) pl[q]->v[i] = subj[i] ? smoothstepf(0.40f, 0.60f, b.v[i]) : 0.0f;
            }
        }
        std::vector<PF_Pixel> flatPx(N), drawn(N);
        for (size_t i = 0; i < N; ++i) {
            const uint32_t c = M.flat[i];
            flatPx[i].alpha = al[i]; flatPx[i].red = (A_u_char)kgR(c); flatPx[i].green = (A_u_char)kgG(c); flatPx[i].blue = (A_u_char)kgB(c);
        }
        Img Fimg; Fimg.base = flatPx.data(); Fimg.w = w; Fimg.h = h; Fimg.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)w);
        Img Dimg; Dimg.base = drawn.data(); Dimg.w = w; Dimg.h = h; Dimg.rowbytes = Fimg.rowbytes;
        PencilUser PU;
        PU.preset = PSP_GENGA;
        PU.play = PSPLAY_DONE;
        PU.boil = std::min(5, std::max(1, P.hold) + 1);
        PU.composite = P.paper == GP_NONE ? PSCMP_STROKES : PSCMP_PAPER;
        // the drawing's own time: everything the pencil does is held with the drawing
        PU.time = (float)std::max(0, (P.frame / std::max(1, P.hold)) * std::max(1, P.hold)) / std::max(1.0f, P.fps);
        PU.fps = P.fps;
        PU.ds = (float)h / 540.0f;
        PU.seed = 7;
        auto rgb = [](const float c[3]) { return PSRGB{ clampf(c[0], 0.0f, 255.0f) / 255.0f, clampf(c[1], 0.0f, 255.0f) / 255.0f, clampf(c[2], 0.0f, 255.0f) / 255.0f }; };
        const bool beta = P.style == GS_BETA;
        PU.c[PSC_LINE] = rgb(P.lineRGB);
        PU.c[PSC_SHADOW] = rgb(beta ? P.blRGB : P.shRGB);
        PU.c[PSC_HILITE] = rgb(P.hlRGB);
        PU.c[PSC_PAPER] = PSRGB{ paper[0] / 255.0f, paper[1] / 255.0f, paper[2] / 255.0f };
        PU.guide2Col = rgb(P.sh2RGB);
        // Colour Genga: clean line only (the colour goes under it as flat fills)
        const float cleanK = settei ? 0.45f : 1.0f;
        PU.v[PSV_GD_FILL] = settei ? 0.0f : saturate(P.fill) * 100.0f;
        PU.v[PSV_LINE_AMT] = clampf(psMeta(PSV_LINE_AMT).def * P.lineStrength, 0.0f, 100.0f);
        PU.v[PSV_LINE_WOBBLE] = cleanK * psMeta(PSV_LINE_WOBBLE).def * clampf(P.rough / std::max(0.05f, 0.6f * ds), 0.0f, 8.0f);
        PU.v[PSV_PAP_TOOTH] = cleanK * psMeta(PSV_PAP_TOOTH).def * clampf(saturate(P.tooth) / 0.4f, 0.0f, 2.5f);
        PU.v[PSV_MED_GRAIN] = cleanK * psMeta(PSV_MED_GRAIN).def * clampf(saturate(P.grain) / 0.5f, 0.0f, 2.0f);
        if (!settei) { PU.guide[0] = &s1; PU.guide[1] = &s2; PU.guide[2] = &hi; }
        PSStats pst; renderPencilSketch(PU, Fimg, Dimg, &pst);
#ifdef GENGA_DEBUG
        {
            long on = 0; for (size_t i = 0; i < N; ++i) if (s1.v[i] > 0.5f) ++on;
            std::printf("  [dbg] guide shadow px %ld, guide paths %d, line paths %d\n", on, pst.guidePaths, pst.linePaths);            FILE* f = std::fopen("A:/zt7_scratch/genga/out/dbg_s1.pgm", "wb");
            if (f) { std::fprintf(f, "P5\n%d %d\n255\n", w, h); for (size_t i = 0; i < N; ++i) std::fputc((int)(255 * saturate(s1.v[i])), f); std::fclose(f); }
        }
#endif
        // ---- Colour Genga fills: each shadow a flat colour-pencil area with a
        // slightly darker edge, peach on skin and pale blue elsewhere, a deeper
        // tone for the second shadow, pale yellow highlights edged in red.
        Plane e1, e2, eH;
        if (settei) {
            auto edgeOf = [&](const Plane& m, Plane& e) {
                e = m; blurPlane(e, std::max(0.8f, 1.1f * ds));
                for (size_t i = 0; i < N; ++i) { const float b = e.v[i]; e.v[i] = smoothstepf(0.12f, 0.45f, b) * (1.0f - smoothstepf(0.55f, 0.88f, b)); }
            };
            edgeOf(s1, e1); edgeOf(s2, e2); edgeOf(hi, eH);
        }
        auto isSkin = [](uint32_t F) {
            const int r = (int)kgR(F), g = (int)kgG(F), b = (int)kgB(F);
            return r > 140 && r >= g && g >= b && r - b >= 22 && r - b <= 130 && g - b >= 6 && (r + g + b) > 390;
        };
        const float olA = settei ? saturate(P.fillOutline) : 0.0f;
        const float yel[3] = { lerpf(P.hlFillRGB[0], 255.0f, 0.45f), lerpf(P.hlFillRGB[1], 255.0f, 0.45f), lerpf(P.hlFillRGB[2], 255.0f, 0.45f) };

        const bool lineTest = P.look == GL_LINETEST;
        const float flick = lineTest ? 0.96f + 0.06f * hash1((uint32_t)P.drawing * 7919u * 31u + 5u) : 1.0f;
        const float invW = 1.0f / (float)w, invH = 1.0f / (float)h;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                const PF_Pixel& d = drawn[i];
                float c[3] = { (float)d.red, (float)d.green, (float)d.blue };
                int aOut = d.alpha;
                if (settei && al[i] >= 8) {
                    const float a1 = s1.v[i], a2 = s2.v[i], ah = hi.v[i] * (1.0f - a1);
                    const float ed1 = e1.v[i], ed2 = e2.v[i], edh = eH.v[i];
                    if (a1 > 0.001f || ah > 0.001f || ed1 > 0.001f || edh > 0.001f) {
                        if (d.alpha < 255) {      // no paper: the fill shows on its own
                            const float t = (float)d.alpha / 255.0f;
                            for (int k = 0; k < 3; ++k) c[k] = lerpf(255.0f, c[k], t);
                        }
                        const bool skin = isSkin(M.flat[i]);
                        const float* f1 = skin ? P.skinFillRGB : P.fillRGB;
                        float f2[3], o1[3], o2[3], oh[3];
                        for (int k = 0; k < 3; ++k) {
                            f2[k] = skin ? lerpf(f1[k], k == 0 ? 240.0f : (k == 1 ? 188.0f : 158.0f), 0.6f) : lerpf(f1[k], P.shRGB[k], 0.28f);
                            o1[k] = skin ? lerpf(f1[k], k == 0 ? 232.0f : (k == 1 ? 168.0f : 135.0f), 0.5f) : lerpf(f1[k], P.shRGB[k], 0.55f);
                            o2[k] = skin ? lerpf(f2[k], k == 0 ? 225.0f : (k == 1 ? 155.0f : 120.0f), 0.5f) : lerpf(f2[k], P.shRGB[k], 0.6f);
                            oh[k] = P.hlRGB[k];
                        }
                        float cover = 0.0f;
                        for (int k = 0; k < 3; ++k) {
                            float m = lerpf(1.0f, f1[k] / 255.0f, a1);
                            m *= lerpf(1.0f, f2[k] / std::max(1.0f, f1[k]), a2);
                            m *= lerpf(1.0f, yel[k] / 255.0f, ah);
                            m *= lerpf(1.0f, o1[k] / 255.0f, olA * ed1);
                            m *= lerpf(1.0f, o2[k] / 255.0f, olA * ed2);
                            m *= lerpf(1.0f, oh[k] / 255.0f, 0.75f * olA * edh);
                            c[k] *= m;
                        }
                        cover = std::max(std::max(a1, ah), olA * std::max(ed1, edh));
                        aOut = std::max(aOut, (int)(255.0f * saturate(cover) * (float)al[i] / 255.0f + 0.5f));
                    }
                }
                if (P.look == GL_WASH && al[i] >= 8) {
                    // a quick colour wash under the pencil, in the cel's flat colours
                    const uint32_t F = colour[i];
                    for (int k = 0; k < 3; ++k) c[k] *= lerpf(1.0f, (float)((F >> (k * 8)) & 255u) / 255.0f, 0.6f);
                }
                if (lineTest) {
                    // shot under a rostrum camera: nearly monochrome, a little flat, falling off to the corners
                    const float g = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
                    const float u = ((float)x + 0.5f) * invW - 0.5f, v = ((float)y + 0.5f) * invH - 0.5f;
                    const float vig = 1.0f - 0.28f * smoothstepf(0.35f, 1.0f, std::sqrt(u * u + v * v) * 1.4f);
                    for (int k = 0; k < 3; ++k) {
                        float q = lerpf(g, c[k], 0.22f);
                        q = 24.0f + (q - 24.0f) * 0.9f;
                        c[k] = q * vig * flick;
                    }
                }
                out[i] = kgPack((int)(c[0] + 0.5f), (int)(c[1] + 0.5f), (int)(c[2] + 0.5f));
                outA[i] = (uint8_t)aOut;
            }

    }

    // ------------------------------------------------------------- write
    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            const uint32_t c = out[o + x];
            dp[x].red = (A_u_char)kgR(c); dp[x].green = (A_u_char)kgG(c); dp[x].blue = (A_u_char)kgB(c);
            dp[x].alpha = outA[o + x];
        }
    }
    Img D = dst; D.w = w; D.h = h;
    const float U = (float)h / 540.0f;            // layout unit: one pixel of a 540-line frame

    // paper furniture
    if (paperLook) {
        if (P.frameGuide) {
            const float fr[3] = { 120.0f, 150.0f, 200.0f };
            const float fw = (float)w * 0.88f, fh = fw * 9.0f / 16.0f > (float)h * 0.88f ? (float)h * 0.88f : fw * 9.0f / 16.0f;
            const float fw2 = fh * 16.0f / 9.0f;
            const float cx = (float)w * 0.5f, cy = (float)h * 0.5f, t = std::max(1.0f, 1.2f * U);
            gBox(D, cx - fw2 * 0.5f, cy - fh * 0.5f, cx + fw2 * 0.5f, cy + fh * 0.5f, t, fr, 0.7f);
            // 90% safe frame, dashed
            const float sw = fw2 * 0.9f, sh = fh * 0.9f, dash = 10.0f * U;
            for (float q = 0; q < sw; q += dash * 2.0f) {
                gFill(D, cx - sw * 0.5f + q, cy - sh * 0.5f, std::min(cx + sw * 0.5f, cx - sw * 0.5f + q + dash), cy - sh * 0.5f + t, fr, 0.55f);
                gFill(D, cx - sw * 0.5f + q, cy + sh * 0.5f - t, std::min(cx + sw * 0.5f, cx - sw * 0.5f + q + dash), cy + sh * 0.5f, fr, 0.55f);
            }
            for (float q = 0; q < sh; q += dash * 2.0f) {
                gFill(D, cx - sw * 0.5f, cy - sh * 0.5f + q, cx - sw * 0.5f + t, std::min(cy + sh * 0.5f, cy - sh * 0.5f + q + dash), fr, 0.55f);
                gFill(D, cx + sw * 0.5f - t, cy - sh * 0.5f + q, cx + sw * 0.5f, std::min(cy + sh * 0.5f, cy - sh * 0.5f + q + dash), fr, 0.55f);
            }
            gFill(D, cx - 14.0f * U, cy - t * 0.5f, cx + 14.0f * U, cy + t * 0.5f, fr, 0.6f);
            gFill(D, cx - t * 0.5f, cy - 14.0f * U, cx + t * 0.5f, cy + 14.0f * U, fr, 0.6f);
        }
        if (settei && P.pegs) {
            // a printed genga sheet: red peg marks, faint TITLE / C. / TIME header
            // and the frame lines, drawn under the paperwork
            const float red[3] = { 222.0f, 70.0f, 70.0f }, grey[3] = { 150.0f, 150.0f, 156.0f };
            const float t = std::max(1.0f, 1.3f * U);
            const float cx = (float)w * 0.5f, cy = 15.0f * U, off = (float)w * 0.34f;
            gDisc(D, cx, cy, 7.5f * U, red, 0.9f, t);
            gFill(D, cx - 7.5f * U, cy - t * 0.5f, cx + 7.5f * U, cy + t * 0.5f, red, 0.9f);
            gFill(D, cx - t * 0.5f, cy - 7.5f * U, cx + t * 0.5f, cy + 7.5f * U, red, 0.9f);
            for (int s = -1; s <= 1; s += 2) {
                const float sx = cx + (float)s * off, hw = 18.0f * U, hh = 4.2f * U;
                gDisc(D, sx - hw, cy, hh, red, 0.9f, t); gDisc(D, sx + hw, cy, hh, red, 0.9f, t);
                gFill(D, sx - hw, cy - hh, sx + hw, cy - hh + t, red, 0.9f);
                gFill(D, sx - hw, cy + hh - t, sx + hw, cy + hh, red, 0.9f);
                gFill(D, sx - t * 0.5f, cy - hh, sx + t * 0.5f, cy + hh, red, 0.9f);
            }
            const float em = 11.0f * U, base = (P.overlays ? 70.0f : 40.0f) * U, mx = (float)w * 0.075f;   // under the stamp and cut boxes
            GText::draw(D, "TITLE.", mx, base, em, grey, 0.55f, false, 0);
            GText::draw(D, "C.", (float)w * 0.66f, base, em, grey, 0.55f, false, 0);
            GText::draw(D, "TIME (            )", (float)w * 0.93f, base, em, grey, 0.55f, false, 2);
            const float tl = std::max(1.0f, 0.8f * U);
            gFill(D, mx * 0.6f, base + 6.0f * U, (float)w - mx * 0.6f, base + 6.0f * U + tl, grey, 0.35f);
            gBox(D, mx, base + 22.0f * U, (float)w - mx, (float)h - 26.0f * U, tl, grey, 0.30f);
            gBox(D, mx * 1.6f, base + 34.0f * U, (float)w - mx * 1.6f, (float)h - 40.0f * U, tl, grey, 0.22f);
        }
        if (P.pegs && P.paper != GP_NONE && !settei) {
            const float hole[3] = { 34.0f, 34.0f, 38.0f };
            const float cx = (float)w * 0.5f, cy = 15.0f * U, r = 6.0f * U, off = (float)w * 0.21f;
            gDisc(D, cx, cy, r, hole, 0.92f);
            for (int s = -1; s <= 1; s += 2) {
                const float sx = cx + (float)s * off;
                gFill(D, sx - 13.0f * U, cy - 3.2f * U, sx + 13.0f * U, cy + 3.2f * U, hole, 0.92f);
            }
        }
    }

    // ----------------------------------------------------------- 5 paperwork
    const float revealAmt = saturate(P.reveal);
    const float ovA = P.overlays ? 1.0f - smoothstepf(0.6f, 1.0f, revealAmt) : 0.0f;
    auto drawPaperwork = [&]() {
        if (ovA <= 0.01f) return;
        const float ts = clampf(P.textSize, 0.3f, 4.0f) * U;
        const int fps = std::max(1, (int)(P.fps + 0.5f));
        const int f = std::max(0, P.frame + P.counterOffset);
        const float m = 18.0f * U;                // margin
        float plate[3] = { paper[0], paper[1], paper[2] };
        if (!paperLook) { plate[0] = plate[1] = plate[2] = 250.0f; }
        const float plateA = paperLook ? 0.0f : 0.82f;
        char b[64];
        // cut number, top right
        {
            std::snprintf(b, sizeof(b), "C-%03d", std::max(0, P.cut));
            const float em = 26.0f * ts, wd = GText::width(b, em, false);
            const float x1 = (float)w - m, x0 = x1 - wd - 16.0f * ts, y0 = m + (P.pegs && paperLook ? 14.0f * U : 0.0f), y1 = y0 + em * 1.15f;
            if (plateA > 0.0f) gFill(D, x0, y0, x1, y1, plate, plateA * ovA);
            gBox(D, x0, y0, x1, y1, std::max(1.0f, 1.6f * ts), P.textRGB, 0.9f * ovA);
            GText::draw(D, b, x0 + 8.0f * ts, y1 - em * 0.28f, em, P.textRGB, 0.95f * ovA, false, 0);
        }
        // stamp, top left
        if (P.stamp != GM_NONE) {
            static const char* names[] = { "", "", "GENGA", "KEY ANIMATION", "ROUGH", "LAYOUT", "SAKKAN CORRECTION", "LINE TEST", "RETAKE", "OK" };
            const char* s = names[std::min(std::max(P.stamp, 1), 9)];
            const float em = 17.0f * ts, wd = GText::width(s, em, false);
            const float x0 = m, y0 = m + (P.pegs && paperLook ? 14.0f * U : 0.0f), x1 = x0 + wd + 16.0f * ts, y1 = y0 + em * 1.5f;
            if (plateA > 0.0f) gFill(D, x0, y0, x1, y1, plate, plateA * ovA);
            gBox(D, x0, y0, x1, y1, std::max(1.0f, 2.0f * ts), P.stampRGB, 0.85f * ovA);
            gBox(D, x0 + 3.0f * ts, y0 + 3.0f * ts, x1 - 3.0f * ts, y1 - 3.0f * ts, std::max(1.0f, 0.8f * ts), P.stampRGB, 0.7f * ovA);
            GText::draw(D, s, x0 + 8.0f * ts, y1 - em * 0.45f, em, P.stampRGB, 0.9f * ovA, false, 0);
        }
        // counter, bottom right
        if (P.counter != GC_OFF) {
            char big[64], small[64]; small[0] = 0;
            if (P.counter == GC_TC) std::snprintf(big, sizeof(big), "%02d:%02d:%02d:%02d", f / fps / 3600, (f / fps / 60) % 60, (f / fps) % 60, f % fps);
            else if (P.counter == GC_FRAME) std::snprintf(big, sizeof(big), "%04d", f);
            else std::snprintf(big, sizeof(big), "%d+%02d", f / fps, f % fps);
            if (P.counter == GC_BOTH) std::snprintf(small, sizeof(small), "%02d:%02d:%02d:%02d", f / fps / 3600, (f / fps / 60) % 60, (f / fps) % 60, f % fps);
            const float em = (P.counter == GC_TC ? 26.0f : 34.0f) * ts, em2 = 14.0f * ts;
            // fixed-width plate so the digits do not make the box jump
            const float wd = std::max(GText::width(P.counter == GC_TC ? "00:00:00:00" : (P.counter == GC_FRAME ? "0000" : "00+00"), em, false), GText::width(big, em, false));
            const float x1 = (float)w - m, y1 = (float)h - m, x0 = x1 - wd - 14.0f * ts, y0 = y1 - em * 1.1f - (small[0] ? em2 * 1.2f : 0.0f);
            if (plateA > 0.0f) gFill(D, x0, y0, x1, y1, plate, plateA * ovA);
            GText::draw(D, big, x1 - 7.0f * ts, y0 + em * 0.9f, em, P.counterRGB, 0.95f * ovA, false, 2);
            if (small[0]) GText::draw(D, small, x1 - 7.0f * ts, y1 - em2 * 0.3f, em2, P.counterRGB, 0.85f * ovA, false, 2);
        }
        // time sheet strip, left edge: one second of koma, heavier rule every 6
        if (P.sheet) {
            const int rows = std::min(fps, 60);
            const float x0 = m, x1 = x0 + 30.0f * ts, y0 = (float)h * 0.22f, y1 = (float)h * 0.80f, rh = (y1 - y0) / (float)rows;
            const float sc[3] = { 90.0f, 130.0f, 110.0f };
            if (plateA > 0.0f) gFill(D, x0 - 2.0f, y0 - 18.0f * ts, x1 + 2.0f, y1 + 2.0f, plate, plateA * ovA);
            std::snprintf(b, sizeof(b), "%ds", f / fps);
            GText::draw(D, b, (x0 + x1) * 0.5f, y0 - 5.0f * ts, 12.0f * ts, sc, 0.9f * ovA, false, 1);
            gBox(D, x0, y0, x1, y1, std::max(1.0f, 1.0f * ts), sc, 0.8f * ovA);
            for (int r = 1; r < rows; ++r) {
                const float yy = y0 + rh * (float)r, t = (r % 6 == 0 ? 1.6f : 0.7f) * std::max(1.0f, ts);
                gFill(D, x0, yy - t * 0.5f, x1, yy + t * 0.5f, sc, (r % 6 == 0 ? 0.8f : 0.4f) * ovA);
            }
            const int hold = std::max(1, P.hold), koma = f % fps;
            for (int r = 0; r < rows; ++r) {
                const float cy = y0 + rh * ((float)r + 0.5f), cx = (x0 + x1) * 0.5f;
                const int fr = (f / fps) * fps + r;
                if (fr % hold == 0) gDisc(D, cx, cy, std::min(rh * 0.38f, 4.0f * ts), P.textRGB, 0.85f * ovA, std::max(1.0f, 1.1f * ts));   // a new drawing
                else gFill(D, cx - 0.6f * ts, cy - rh * 0.5f, cx + 0.6f * ts, cy + rh * 0.5f, P.textRGB, 0.6f * ovA);                  // held
            }
            const float cy = y0 + rh * ((float)koma + 0.5f);
            gFill(D, x0 - 6.0f * ts, cy - rh * 0.5f, x0 - 2.0f * ts, cy + rh * 0.5f, P.counterRGB, 0.95f * ovA);
            gBox(D, x0, y0 + rh * (float)koma, x1, y0 + rh * (float)(koma + 1), std::max(1.0f, 1.4f * ts), P.counterRGB, 0.9f * ovA);
        }
        // region labels: the biggest shadow / highlight areas get the animator's tag
        if (P.labels && P.look != GL_COLOUR) {
            const int cs = std::max(4, (int)(8.0f * ds + 0.5f));
            const int gw_ = (w + cs - 1) / cs, gh_ = (h + cs - 1) / cs;
            for (int pass = 0; pass < 2; ++pass) {
                const Plane& src_ = pass == 0 ? s1 : hi;
                std::vector<int> lab((size_t)gw_ * gh_, -1);
                std::vector<uint8_t> on((size_t)gw_ * gh_, 0);
                for (int gy = 0; gy < gh_; ++gy)
                    for (int gx = 0; gx < gw_; ++gx) {
                        const int x = std::min(w - 1, gx * cs + cs / 2), y = std::min(h - 1, gy * cs + cs / 2);
                        on[(size_t)gy * gw_ + gx] = src_.at(x, y) > 0.5f && M.ink[(size_t)y * w + x] < 110;
                    }
                struct Comp { int area; double sx, sy; int best; float bestD; };
                std::vector<Comp> comps;
                std::vector<int> stack;
                for (size_t s = 0; s < on.size(); ++s) {
                    if (!on[s] || lab[s] >= 0) continue;
                    const int id = (int)comps.size();
                    comps.push_back({ 0, 0.0, 0.0, (int)s, 1e9f });
                    stack.push_back((int)s); lab[s] = id;
                    while (!stack.empty()) {
                        const int q = stack.back(); stack.pop_back();
                        const int qx = q % gw_, qy = q / gw_;
                        ++comps[id].area; comps[id].sx += qx; comps[id].sy += qy;
                        const int nb[4] = { qx > 0 ? q - 1 : -1, qx < gw_ - 1 ? q + 1 : -1, qy > 0 ? q - gw_ : -1, qy < gh_ - 1 ? q + gw_ : -1 };
                        for (int k = 0; k < 4; ++k) if (nb[k] >= 0 && on[nb[k]] && lab[nb[k]] < 0) { lab[nb[k]] = id; stack.push_back(nb[k]); }
                    }
                }
                for (size_t s = 0; s < on.size(); ++s) {      // the cell of each area nearest its centre
                    const int id = lab[s];
                    if (id < 0) continue;
                    const float dx = (float)(s % gw_) - (float)(comps[id].sx / comps[id].area), dy = (float)(s / gw_) - (float)(comps[id].sy / comps[id].area);
                    const float d = dx * dx + dy * dy;
                    if (d < comps[id].bestD) { comps[id].bestD = d; comps[id].best = (int)s; }
                }
                std::vector<int> order;
                for (int i = 0; i < (int)comps.size(); ++i) if (comps[i].area >= (pass == 0 ? 14 : 6)) order.push_back(i);
                std::stable_sort(order.begin(), order.end(), [&](int a, int c) { return comps[a].area > comps[c].area; });
                const int maxN = pass == 0 ? 3 : 2;
                const char* tag = pass == 0 ? (P.style == GS_BETA ? "BL" : "KAGE") : "HI";
                const float* rgb = pass == 0 ? (P.style == GS_BETA ? P.blRGB : P.shRGB) : P.hlRGB;
                for (int k = 0; k < (int)order.size() && k < maxN; ++k) {
                    const int s = comps[order[k]].best;
                    const float x = ((float)(s % gw_) + 0.5f) * (float)cs, y = ((float)(s / gw_) + 0.5f) * (float)cs;
                    const float em = 12.0f * ts;
                    if (!paperLook) {
                        const float wd = GText::width(tag, em, true);
                        gFill(D, x - wd * 0.5f - 3.0f, y - em * 0.6f, x + wd * 0.5f + 3.0f, y + em * 0.5f, plate, 0.8f * ovA);
                    }
                    GText::draw(D, tag, x, y + em * 0.35f, em, rgb, 0.95f * ovA, true, 1);
                    ++st.labels;
                }
            }
        }
        // typed notes
        if (!P.notes.empty()) {
            std::vector<GNote> notes;
            parseNotes(P.notes, fps, notes);
            float stackY[9]; for (int k = 0; k < 9; ++k) stackY[k] = 0.0f;
            for (const GNote& n : notes) {
                if (n.f0 >= 0 && (f < n.f0 || f > n.f1)) continue;
                const std::string s = gnFill(n.text, P, f);
                const float em = 17.0f * ts * n.size, wd = GText::width(s, em, n.hand);
                const float* rgb = n.rgb[0] >= 0.0f ? n.rgb : P.textRGB;
                float x, base; int align = 0;
                if (n.anchor < 0) { x = (float)w * n.x * 0.01f; base = (float)h * n.y * 0.01f; }
                else {
                    const int cx = n.anchor % 3, cy = n.anchor / 3;
                    align = cx;
                    // keep clear of the fixed paperwork in the corners
                    const float topPad = m + 58.0f * ts + (P.pegs && paperLook ? 14.0f * U : 0.0f), botPad = m + (cx == 2 ? 66.0f * ts : 6.0f * ts);
                    const float leftPad = m + (P.sheet && cy == 1 ? 44.0f * ts : (P.sheet ? 0.0f : 0.0f));
                    x = cx == 0 ? leftPad : (cx == 1 ? (float)w * 0.5f : (float)w - m);
                    if (cy == 0) { base = topPad + em + stackY[n.anchor]; }
                    else if (cy == 1) { base = (float)h * 0.5f + stackY[n.anchor]; }
                    else { base = (float)h - botPad - stackY[n.anchor]; }
                    stackY[n.anchor] += em * 1.35f;
                }
                const float bx0 = align == 0 ? x : (align == 1 ? x - wd * 0.5f : x - wd);
                if (plateA > 0.0f) gFill(D, bx0 - 5.0f * ts, base - em * 0.95f, bx0 + wd + 5.0f * ts, base + em * 0.35f, plate, plateA * ovA);
                if (n.box) gBox(D, bx0 - 6.0f * ts, base - em * 1.0f, bx0 + wd + 6.0f * ts, base + em * 0.4f, std::max(1.0f, 1.5f * ts * n.size), rgb, 0.9f * ovA);
                GText::draw(D, s, x, base, em, rgb, 0.95f * ovA, n.hand, align);
                ++st.notes;
            }
        }
    };

    // Corrections are aligned to a held drawing. Black is neutral and alpha
    // stays that of the underlying drawing. Apply both maps before clipping.
    if (P.look==GL_DETAIL && P.retouchAmount>0 && (P.retouch[0] || P.retouch[1])) {
        for (int y=0; y<h; ++y) {
            auto* row=dst.row(y);
            const auto* lift=P.retouch[0] ? P.retouch[0]->row(y) : nullptr;
            const auto* ink=P.retouch[1] ? P.retouch[1]->row(y) : nullptr;
            for (int x=0; x<w; ++x) {
                const PF_Pixel a=lift ? lift[x] : PF_Pixel{};
                const PF_Pixel b=ink ? ink[x] : PF_Pixel{};
                const auto adjust=[&](int base,int add,int sub) {
                    return A_u_char(clampf(base+P.retouchAmount*(std::min(add,int(a.alpha))-std::min(sub,int(b.alpha))),
                                           0.0f,float(row[x].alpha))+0.5f);
                };
                row[x].red=adjust(row[x].red,a.red,b.red);
                row[x].green=adjust(row[x].green,a.green,b.green);
                row[x].blue=adjust(row[x].blue,a.blue,b.blue);
            }
        }
    }
    // ------------------------------------------------------------- reveal
    if (revealAmt > 0.0f) {
        const Img& T = now ? *now : src;
        const int tw = std::min(w, T.w), th = std::min(h, T.h);
        const float wx = std::sin(P.wipeAngle), wy = -std::cos(P.wipeAngle);
        const float span = std::fabs(wx) * (float)w + std::fabs(wy) * (float)h;
        const float soft = std::max(0.002f, P.wipeSoft);
        for (int y = 0; y < th; ++y) {
            const PF_Pixel* tp = T.row(y);
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < tw; ++x) {
                const size_t i = (size_t)y * w + x;
                float a = revealAmt;
                if (P.revealStyle == GR_WIPE) {
                    const float u = (((float)x - (float)w * 0.5f) * wx + ((float)y - (float)h * 0.5f) * wy) / std::max(1.0f, span) + 0.5f;
                    a = 1.0f - smoothstepf(revealAmt * (1.0f + soft) - soft, revealAmt * (1.0f + soft), u);
                } else if (P.revealStyle == GR_REGION) {
                    // painted in, one region at a time, roughly left to right
                    const int sh = M.shape[i];
                    float rank;
                    if (sh >= 0) rank = 0.15f + 0.8f * hash1((uint32_t)sh * 2654435761u + 99u);
                    else rank = 0.05f + 0.1f * hash2((uint32_t)(x / std::max(1, (int)(24 * ds))), (uint32_t)(y / std::max(1, (int)(24 * ds))));
                    a = revealAmt >= 0.999f ? 1.0f : (revealAmt * 1.0f > rank ? 1.0f : 0.0f);
                    if (M.ink[i] > 128 && revealAmt < 0.999f) a = std::min(a, smoothstepf(0.85f, 1.0f, revealAmt));   // the lines stay pencil until the end
                }
                if (a <= 0.0f) continue;
                dp[x].red   = to8x(lerpf((float)dp[x].red,   (float)tp[x].red,   a));
                dp[x].green = to8x(lerpf((float)dp[x].green, (float)tp[x].green, a));
                dp[x].blue  = to8x(lerpf((float)dp[x].blue,  (float)tp[x].blue,  a));
                dp[x].alpha = to8x(lerpf((float)dp[x].alpha, (float)tp[x].alpha, a));
            }
        }
    }
    drawPaperwork();

    // anything of dst outside the common rectangle
    if (dst.w > w || dst.h > h) {
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const int x0 = y < h ? w : 0;
            if (x0 < dst.w) std::memset(dp + x0, 0, sizeof(PF_Pixel) * (size_t)(dst.w - x0));
        }
    }
    if (stats) *stats = st;
}

} // namespace ztgenga
