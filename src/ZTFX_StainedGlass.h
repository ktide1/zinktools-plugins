/*
 * ZTFX_StainedGlass.h - the whole of ZT Stained Glass: tessellation, glass,
 * lead came, back light, assemble/shatter and the room it hangs in.
 *
 * HOW A REAL WINDOW IS MADE, AND WHAT THAT TURNS INTO HERE
 *
 * A glazier draws a cartoon, cuts one piece of coloured sheet glass per region,
 * paints dark line work and shading on it with vitreous paint and fires it,
 * then joins the pieces with H-section lead came soldered at every junction.
 * The picture is carried by three separate things: the cut lines, the sheet
 * colours, and the paint. A filter that only does the first two cannot hold a
 * face, which is why this one has all three.
 *
 * CUT LINES. A Voronoi diagram under an affine metric, so one engine gives
 * organic quarries, long shards, diamond quarries, running-bond brick, a
 * radial fan and square tesserae. Seeds come from the image (Faustino and de
 * Figueiredo's adaptive stained glass: sample more densely where the image has
 * detail, then relax toward a centroidal diagram), with one change that matters
 * for video. Their seeds are free samples, so the whole layout reshuffles when
 * the image changes. Here seeds are the leaves of a quadtree over a FIXED
 * pattern lattice: the image only decides how deep each cell splits. A piece
 * therefore has a stable identity and a stable position, flat regions keep
 * exactly the same pieces from one layout to the next, and only places whose
 * detail changed re-cut. The plugin additionally holds the layout source frame
 * (see ZT_StainedGlass.cpp), so the leading does not swim.
 *
 * Every pixel gets its exact perpendicular distance to the nearest cut, from
 * the bisector half-planes of its piece. That one number draws the came with a
 * true constant width, rounds its profile, places the bevel highlight, and puts
 * the grime in the corners. The two nearest bisectors intersect at the vertex,
 * which is where the solder dot goes.
 *
 * COORDINATES are ZTFX_CamAE's. The window is the plane z = 0, the room floor
 * runs toward the viewer below it, the sun sits far behind it and dust hangs in
 * front. Under the neutral camera a window point (u, v) is pixel (u, v), so the
 * effect is an exact image filter until a camera moves.
 */

#ifndef ZTFX_STAINEDGLASS_H
#define ZTFX_STAINEDGLASS_H

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"

namespace ztfx {

enum { SG_PAT_AUTO = 1, SG_PAT_ORGANIC, SG_PAT_SHARDS, SG_PAT_DIAMOND, SG_PAT_FAN,
       SG_PAT_BRICK, SG_PAT_TILE };
enum { SG_COL_AVERAGE = 1, SG_COL_DOMINANT, SG_COL_CENTRE };
enum { SG_PAL_AUTO = 1, SG_PAL_IMAGE, SG_PAL_JEWEL, SG_PAL_AMBER, SG_PAL_DECO,
       SG_PAL_PRIMARY, SG_PAL_SEA, SG_PAL_MONO };
enum { SG_MAT_AUTO = 1, SG_MAT_GLASS, SG_MAT_TESSERA };
enum { SG_GLASS_AUTO = 1, SG_GLASS_ANTIQUE, SG_GLASS_STREAKY, SG_GLASS_CATHEDRAL,
       SG_GLASS_OPAL, SG_GLASS_RIPPLE, SG_GLASS_MIXED };
enum { SG_TOD_AUTO = 1, SG_TOD_CUSTOM, SG_TOD_DAWN, SG_TOD_NOON, SG_TOD_GOLDEN,
       SG_TOD_DUSK, SG_TOD_MOON, SG_TOD_CANDLE };
enum { SG_PLAY_PROGRESS = 1, SG_PLAY_ASSEMBLE, SG_PLAY_SHATTER, SG_PLAY_LOOP };
enum { SG_MOVE_FLYIN = 1, SG_MOVE_FALL, SG_MOVE_BURST, SG_MOVE_DRIFT };
enum { SG_ORD_RANDOM = 1, SG_ORD_LR, SG_ORD_TB, SG_ORD_CENTRE, SG_ORD_SUN };
enum { SG_SHAPE_AUTO = 1, SG_SHAPE_RECT, SG_SHAPE_ARCH, SG_SHAPE_ROUND };
enum { SG_PRE_CATHEDRAL = 1, SG_PRE_LAMP, SG_PRE_DECO, SG_PRE_MODERN, SG_PRE_SHARDS,
       SG_PRE_ROSE, SG_PRE_MOSAIC, SG_PRE_CANDLE, SG_PRE_SEAGLASS };

/*
 * Values are in the units the sliders show (full-resolution pixels, 0..1 for
 * percentages). sgResolve() applies the preset, resolves the "Preset's" popup
 * entries and multiplies every pixel value by the downsample factor.
 */
struct StainedGlassParams {
    int   preset = SG_PRE_CATHEDRAL;
    float presetStrength = 1.0f;

    // cut pattern
    int   pattern = SG_PAT_AUTO;
    float pieceSize = 150.0f;
    float detail = 0.80f;
    float levels = 2.0f;
    float sensitivity = 0.55f;
    float relax = 3.0f;
    float wobble = 0.70f;
    float stretch = 1.0f;
    float grainAngle = 0.0f;          // degrees, 0 = vertical grain
    float centreX = 0.5f, centreY = 0.5f;   // fraction of the layer
    bool  centreIsDefault = true;
    float spokes = 12.0f;

    // glass colour
    int   colourMode = SG_COL_AVERAGE;
    int   palette = SG_PAL_AUTO;
    float palettePull = 0.35f;
    float saturation = 1.35f;
    float jewel = 0.40f;
    float colourLimit = 0.0f;
    float brightness = 1.0f;
    float imageThrough = 0.45f;

    // glass surface
    int   material = SG_MAT_AUTO;
    int   glassType = SG_GLASS_AUTO;
    float texture = 0.55f;
    float texScale = 1.0f;
    float thickVar = 0.35f;
    float hueVar = 0.12f;
    float refraction = 6.0f;
    float bubbles = 0.25f;
    float grime = 0.35f;
    float sheen = 0.20f;

    // painted detail
    float painted = 0.60f;
    float lineWeight = 1.5f;
    float matting = 0.40f;
    float paintR = 0.13f, paintG = 0.08f, paintB = 0.05f;

    // lead came
    float cameWidth = 6.0f;
    float cameRound = 0.75f;
    float cameR = 0.18f, cameG = 0.19f, cameB = 0.21f;
    bool  cameIsDefault = true;
    float patina = 0.40f;
    float bevel = 0.60f;
    float lightAngle = -40.0f;        // degrees, AE angle (0 = up)
    float solder = 0.45f;
    float cameWobble = 0.15f;
    float borderCame = 14.0f;

    // back light
    float backLight = 1.0f;
    float sunX = 0.0f, sunY = 0.0f;   // buffer pixels
    float sunGlow = 0.60f;
    float sunSize = 0.45f;
    float sunHeight = 40.0f;          // degrees above the horizon
    int   timeOfDay = SG_TOD_AUTO;
    float warmth = 0.15f;             // -1..1
    float glow = 0.45f;
    float glowRadius = 40.0f;
    float glowThresh = 0.55f;
    float rays = 0.30f;
    float rayLength = 0.50f;
    float flicker = 0.0f;
    float flickerSpeed = 6.0f;
    float roomLight = 0.18f;

    // assemble and shatter
    int   playMode = SG_PLAY_PROGRESS;
    float progress = 1.0f;
    float duration = 2.5f;
    int   motion = SG_MOVE_FLYIN;
    int   order = SG_ORD_RANDOM;
    float stagger = 0.70f;
    float travel = 900.0f;
    float tumble = 0.60f;

    // depth and room
    int   shape = SG_SHAPE_AUTO;
    float windowScale = 1.0f;
    bool  room = true;
    float wallR = 0.11f, wallG = 0.095f, wallB = 0.085f;
    float floorDrop = 60.0f;
    float spill = 0.70f;
    float spillSoft = 30.0f;
    float cameDepth = 10.0f;
    float motes = 70.0f;
    float moteSize = 3.0f;
    float moteDrift = 0.50f;
    float depthFade = 0.20f;

    CamAE    cam;
    uint32_t seed = 1u;
    float    time = 0.0f;
    float    ds = 1.0f;               // set by sgResolve
};

/* ------------------------------------------------------------- presets */

// The look each preset aims at, written as absolute values. Cathedral is the
// base look and equals the slider defaults.
inline StainedGlassParams sgPresetTarget(int preset) {
    StainedGlassParams T;
    T.pattern = SG_PAT_ORGANIC; T.palette = SG_PAL_JEWEL; T.material = SG_MAT_GLASS;
    T.glassType = SG_GLASS_MIXED; T.timeOfDay = SG_TOD_CUSTOM; T.shape = SG_SHAPE_RECT;
    switch (preset) {
    default:
    case SG_PRE_CATHEDRAL: break;
    case SG_PRE_LAMP:      // copper-foil lamp work: thin bright solder, opal amber
        T.pieceSize = 105; T.cameWidth = 3.5f; T.cameRound = 0.95f;
        T.cameR = 0.46f; T.cameG = 0.45f; T.cameB = 0.43f; T.bevel = 0.9f;
        T.solder = 0.35f; T.patina = 0.15f; T.borderCame = 8;
        T.glassType = SG_GLASS_OPAL; T.palette = SG_PAL_AMBER; T.palettePull = 0.6f;
        T.texture = 0.8f; T.imageThrough = 0.18f; T.painted = 0.2f; T.matting = 0.15f;
        T.warmth = 0.5f; T.glow = 0.6f; T.sunGlow = 0.8f; T.sunSize = 0.7f;
        T.rays = 0.12f; T.relax = 5; T.jewel = 0.3f; T.roomLight = 0.12f;
        break;
    case SG_PRE_DECO:      // sunburst fan, flat geometric colour
        T.pattern = SG_PAT_FAN; T.centreX = 0.5f; T.centreY = 1.0f; T.spokes = 14;
        T.pieceSize = 150; T.levels = 1; T.wobble = 0.0f; T.cameWobble = 0.0f;
        T.palette = SG_PAL_DECO; T.palettePull = 0.72f; T.glassType = SG_GLASS_ANTIQUE;
        T.cameWidth = 8; T.cameRound = 0.45f; T.solder = 0.25f; T.patina = 0.1f;
        T.cameR = 0.07f; T.cameG = 0.07f; T.cameB = 0.08f;
        T.painted = 0.25f; T.imageThrough = 0.12f; T.texture = 0.3f; T.jewel = 0.25f;
        T.thickVar = 0.2f; T.bubbles = 0.05f; T.warmth = 0.3f; T.rays = 0.2f;
        break;
    case SG_PRE_MODERN:    // big flat blocks of primary colour
        T.pattern = SG_PAT_TILE; T.pieceSize = 230; T.levels = 2; T.wobble = 0.0f;
        T.relax = 0; T.cameWobble = 0.0f; T.palette = SG_PAL_PRIMARY; T.palettePull = 0.8f;
        T.glassType = SG_GLASS_ANTIQUE; T.cameWidth = 11; T.cameRound = 0.25f;
        T.cameR = 0.05f; T.cameG = 0.05f; T.cameB = 0.055f; T.patina = 0.0f;
        T.solder = 0.0f; T.painted = 0.0f; T.matting = 0.0f; T.imageThrough = 0.0f;
        T.texture = 0.25f; T.thickVar = 0.12f; T.hueVar = 0.02f; T.bubbles = 0.0f;
        T.grime = 0.1f; T.warmth = 0.0f; T.glow = 0.3f; T.rays = 0.1f; T.jewel = 0.2f;
        T.saturation = 1.5f; T.borderCame = 18;
        break;
    case SG_PRE_SHARDS:    // long splinters of rippled glass
        T.pattern = SG_PAT_SHARDS; T.pieceSize = 130; T.cameWidth = 3.5f;
        T.glassType = SG_GLASS_RIPPLE; T.palette = SG_PAL_IMAGE; T.palettePull = 0.0f;
        T.jewel = 0.55f; T.painted = 0.3f; T.refraction = 14; T.glow = 0.6f;
        T.rays = 0.55f; T.solder = 0.3f; T.texture = 0.7f; T.relax = 2;
        T.imageThrough = 0.4f; T.borderCame = 8; T.sheen = 0.35f;
        break;
    case SG_PRE_ROSE:      // round rose window in a dark wall
        T.pattern = SG_PAT_FAN; T.shape = SG_SHAPE_ROUND; T.windowScale = 0.94f;
        T.spokes = 12; T.pieceSize = 120; T.wobble = 0.1f; T.cameWobble = 0.05f;
        T.palette = SG_PAL_JEWEL; T.palettePull = 0.6f; T.cameWidth = 8;
        T.borderCame = 24; T.glow = 0.55f; T.rays = 0.45f; T.jewel = 0.55f;
        T.sunGlow = 0.75f; T.painted = 0.35f;
        break;
    case SG_PRE_MOSAIC:    // opaque tesserae set in grout, lit from the front
        T.material = SG_MAT_TESSERA; T.pattern = SG_PAT_TILE; T.pieceSize = 56;
        T.levels = 1; T.wobble = 0.55f; T.relax = 0; T.cameWidth = 3.5f;
        T.cameRound = 0.0f; T.cameR = 0.78f; T.cameG = 0.75f; T.cameB = 0.68f;
        T.patina = 0.25f; T.bevel = 0.25f; T.solder = 0.0f; T.cameWobble = 0.3f;
        T.borderCame = 0; T.painted = 0.0f; T.matting = 0.0f; T.imageThrough = 0.0f;
        T.palette = SG_PAL_IMAGE; T.palettePull = 0.0f; T.saturation = 1.15f;
        T.jewel = 0.1f; T.glow = 0.0f; T.rays = 0.0f; T.sunGlow = 0.2f;
        T.thickVar = 0.16f; T.hueVar = 0.05f; T.bubbles = 0.0f; T.motes = 0;
        T.texture = 0.45f; T.sheen = 0.5f; T.grime = 0.3f; T.roomLight = 0.5f;
        T.warmth = 0.05f;
        break;
    case SG_PRE_CANDLE:    // a dark chapel lit by one flame
        T.timeOfDay = SG_TOD_CANDLE; T.flicker = 0.55f; T.backLight = 0.85f;
        T.roomLight = 0.05f; T.sunGlow = 1.0f; T.sunSize = 0.65f; T.glow = 0.7f;
        T.glowRadius = 60; T.glassType = SG_GLASS_CATHEDRAL; T.rays = 0.15f;
        T.jewel = 0.6f; T.grime = 0.6f; T.pieceSize = 130;
        break;
    case SG_PRE_SEAGLASS:  // frosted pastel opal in pale zinc
        T.palette = SG_PAL_SEA; T.palettePull = 0.5f; T.glassType = SG_GLASS_OPAL;
        T.cameWidth = 5; T.cameR = 0.40f; T.cameG = 0.42f; T.cameB = 0.44f;
        T.patina = 0.2f; T.saturation = 1.15f; T.jewel = 0.05f; T.relax = 6;
        T.timeOfDay = SG_TOD_NOON; T.glow = 0.22f; T.pieceSize = 120;
        T.painted = 0.3f; T.texture = 0.75f; T.warmth = -0.1f; T.rays = 0.2f;
        T.roomLight = 0.3f; T.brightness = 1.0f; T.backLight = 1.0f; T.sunGlow = 0.45f;
        break;
    }
    return T;
}

/*
 * Preset + sliders -> the values the renderer uses.
 *
 * A preset must not lock the sliders out, so every slider acts RELATIVE to the
 * preset: value = base + (preset - base) * strength + (slider - sliderDefault).
 * With the sliders at their defaults that is exactly the preset look, and every
 * slider still moves the picture under any preset. Popups carry a "Preset's"
 * first entry; choosing anything else overrides the preset for that popup.
 */
inline StainedGlassParams sgResolve(const StainedGlassParams& U, float ds) {
    const StainedGlassParams D;                       // slider defaults
    const StainedGlassParams B = sgPresetTarget(SG_PRE_CATHEDRAL);
    const StainedGlassParams T = sgPresetTarget(U.preset);
    const float st = saturate(U.presetStrength);
    StainedGlassParams P = U;

    static float StainedGlassParams::* const F[] = {
        &StainedGlassParams::pieceSize, &StainedGlassParams::detail,
        &StainedGlassParams::levels, &StainedGlassParams::sensitivity,
        &StainedGlassParams::relax, &StainedGlassParams::wobble,
        &StainedGlassParams::stretch, &StainedGlassParams::spokes,
        &StainedGlassParams::palettePull, &StainedGlassParams::saturation,
        &StainedGlassParams::jewel, &StainedGlassParams::colourLimit,
        &StainedGlassParams::brightness, &StainedGlassParams::imageThrough,
        &StainedGlassParams::texture, &StainedGlassParams::texScale,
        &StainedGlassParams::thickVar, &StainedGlassParams::hueVar,
        &StainedGlassParams::refraction, &StainedGlassParams::bubbles,
        &StainedGlassParams::grime, &StainedGlassParams::sheen,
        &StainedGlassParams::painted, &StainedGlassParams::lineWeight,
        &StainedGlassParams::matting, &StainedGlassParams::cameWidth,
        &StainedGlassParams::cameRound, &StainedGlassParams::patina,
        &StainedGlassParams::bevel, &StainedGlassParams::solder,
        &StainedGlassParams::cameWobble, &StainedGlassParams::borderCame,
        &StainedGlassParams::backLight, &StainedGlassParams::sunGlow,
        &StainedGlassParams::sunSize, &StainedGlassParams::glow,
        &StainedGlassParams::glowRadius, &StainedGlassParams::glowThresh,
        &StainedGlassParams::rays, &StainedGlassParams::rayLength,
        &StainedGlassParams::flicker, &StainedGlassParams::roomLight,
        &StainedGlassParams::windowScale, &StainedGlassParams::motes,
        &StainedGlassParams::spill
    };
    for (size_t i = 0; i < sizeof(F) / sizeof(F[0]); ++i) {
        const float v = B.*F[i] + (T.*F[i] - B.*F[i]) * st + (U.*F[i] - D.*F[i]);
        P.*F[i] = std::max(0.0f, v);
    }
    P.warmth = clampf(B.warmth + (T.warmth - B.warmth) * st + (U.warmth - D.warmth), -1.0f, 1.0f);

    const bool usePre = st >= 0.5f;
    const StainedGlassParams& K = usePre ? T : B;
    if (P.pattern == SG_PAT_AUTO)     P.pattern = K.pattern;
    if (P.palette == SG_PAL_AUTO)     P.palette = K.palette;
    if (P.material == SG_MAT_AUTO)    P.material = K.material;
    if (P.glassType == SG_GLASS_AUTO) P.glassType = K.glassType;
    if (P.timeOfDay == SG_TOD_AUTO)   P.timeOfDay = K.timeOfDay;
    if (P.shape == SG_SHAPE_AUTO)     P.shape = K.shape;
    if (U.cameIsDefault) {
        P.cameR = lerpf(B.cameR, T.cameR, st);
        P.cameG = lerpf(B.cameG, T.cameG, st);
        P.cameB = lerpf(B.cameB, T.cameB, st);
    }
    if (U.centreIsDefault) { P.centreX = K.centreX; P.centreY = K.centreY; }

    // ranges the renderer relies on
    P.windowScale = clampf(P.windowScale, 0.1f, 1.0f);
    P.levels = clampf(P.levels, 0.0f, 3.0f);
    P.relax = clampf(P.relax, 0.0f, 8.0f);
    P.stretch = clampf(P.stretch, 1.0f, 12.0f);
    P.spokes = clampf(P.spokes, 3.0f, 64.0f);
    P.texScale = std::max(0.1f, P.texScale);
    P.detail = saturate(P.detail); P.wobble = saturate(P.wobble);
    P.palettePull = saturate(P.palettePull); P.imageThrough = saturate(P.imageThrough);
    P.cameRound = saturate(P.cameRound); P.glowThresh = clampf(P.glowThresh, 0.0f, 0.98f);

    // pixels -> buffer pixels
    P.ds = std::max(0.01f, ds);
    P.pieceSize = std::max(6.0f, P.pieceSize * P.ds);
    P.refraction *= P.ds; P.lineWeight *= P.ds; P.cameWidth *= P.ds;
    P.borderCame *= P.ds; P.glowRadius *= P.ds; P.travel *= P.ds;
    P.floorDrop *= P.ds; P.spillSoft *= P.ds; P.cameDepth *= P.ds;
    P.moteSize *= P.ds;
    return P;
}

/* ---------------------------------------------------------- small maths */

inline uint32_t sgMix(uint32_t a, uint32_t b) {
    a ^= b + 0x9e3779b9u + (a << 6) + (a >> 2);
    a *= 0x85ebca6bu; a ^= a >> 13; a *= 0xc2b2ae35u; a ^= a >> 16;
    return a;
}
inline float sgRnd(uint32_t id, uint32_t k) { return hash1(sgMix(id, k)); }

inline void sgRgb2Hsv(float r, float g, float b, float& h, float& s, float& v) {
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    const float d = mx - mn;
    v = mx; s = mx > 1e-5f ? d / mx : 0.0f;
    if (d < 1e-5f) { h = 0.0f; return; }
    if (mx == r)      h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) h = (b - r) / d + 2.0f;
    else              h = (r - g) / d + 4.0f;
    h /= 6.0f;
}
inline void sgHsv2Rgb(float h, float s, float v, float& r, float& g, float& b) {
    h = fractf(h) * 6.0f;
    const int i = (int)h; const float f = h - (float)i;
    const float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
    switch (i % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
}

inline float sgBil(const Plane& p, float x, float y) {
    if (p.w < 2 || p.h < 2) return p.v.empty() ? 0.0f : p.v[0];
    x = clampf(x, 0.0f, (float)p.w - 1.001f);
    y = clampf(y, 0.0f, (float)p.h - 1.001f);
    const int x0 = (int)x, y0 = (int)y;
    const float fx = x - (float)x0, fy = y - (float)y0;
    const float* r0 = p.row(y0);
    const float* r1 = p.row(y0 + 1);
    return lerpf(lerpf(r0[x0], r0[x0 + 1], fx), lerpf(r1[x0], r1[x0 + 1], fx), fy);
}

// A small tileable fbm texture. Every glass texture, the came patina and the
// hand-cut wobble read from it, which costs four fetches instead of a dozen
// hashes per pixel.
struct SGNoise {
    enum { N = 256 };
    std::vector<float> v;
    void build(uint32_t seed) {
        v.assign((size_t)N * N, 0.0f);
        const int per[4] = { 8, 16, 32, 64 };
        const float amp[4] = { 0.5f, 0.27f, 0.15f, 0.08f };
        for (int o = 0; o < 4; ++o) {
            const int p = per[o];
            std::vector<float> lat((size_t)p * p);
            for (int i = 0; i < p * p; ++i) lat[(size_t)i] = hash2((uint32_t)i, seed + 101u * (uint32_t)o);
            for (int y = 0; y < N; ++y) {
                const float fy = (float)y * (float)p / (float)N;
                const int y0 = (int)fy; const int y1 = (y0 + 1) % p;
                float ty = fy - (float)y0; ty = ty * ty * (3.0f - 2.0f * ty);
                for (int x = 0; x < N; ++x) {
                    const float fx = (float)x * (float)p / (float)N;
                    const int x0 = (int)fx; const int x1 = (x0 + 1) % p;
                    float tx = fx - (float)x0; tx = tx * tx * (3.0f - 2.0f * tx);
                    const float a = lerpf(lat[(size_t)y0 * p + x0], lat[(size_t)y0 * p + x1], tx);
                    const float b = lerpf(lat[(size_t)y1 * p + x0], lat[(size_t)y1 * p + x1], tx);
                    v[(size_t)y * N + x] += lerpf(a, b, ty) * amp[o];
                }
            }
        }
    }
    float at(float x, float y) const {
        const float fx0 = std::floor(x), fy0 = std::floor(y);
        const float tx = x - fx0, ty = y - fy0;
        const int x0 = (int)fx0 & (N - 1), y0 = (int)fy0 & (N - 1);
        const int x1 = (x0 + 1) & (N - 1), y1 = (y0 + 1) & (N - 1);
        const float* r0 = &v[(size_t)y0 * N];
        const float* r1 = &v[(size_t)y1 * N];
        return lerpf(lerpf(r0[x0], r0[x1], tx), lerpf(r1[x0], r1[x1], tx), ty);
    }
};

/* --------------------------------------------------------------- scene */

struct SGEdge { float nx, ny, c; int other; };

struct SGPiece {
    float x = 0, y = 0;          // site
    uint32_t id = 0;             // stable identity (lattice path), not an index
    int   level = 0;
    float cx = 0, cy = 0, rad = 1;   // centroid and bounding radius, picture px
    float r = 0, g = 0, b = 0;   // sheet colour
    float present = 0;           // 0 = no glass here (transparent source)
    float lum = 0.5f;            // mean source luminance under the piece
    float home = 1;              // 1 = seated in the window, 0 = away
    float gx = 0, gy = 1;        // sheet grain direction
    float off = 0;               // texture offset: each piece is its own sheet
    int   type = SG_GLASS_ANTIQUE;
    float tx = 0, ty = 0;        // tilt, for the sheen
    int   e0 = 0, en = 0;        // edges
    int   cells = 0;
};

struct SGHit { int a = 0; int e1 = -1, e2 = -1; float d1 = 1e9f, d2 = 1e9f; };

struct SGScene {
    StainedGlassParams P;        // resolved
    Img src;
    int w = 0, h = 0, k = 1, lw = 0, lh = 0;
    float invK = 1, lowOff = 0;
    std::vector<int> label;
    std::vector<SGPiece> pc;
    std::vector<SGEdge> ed;
    Plane ca, cy;                // low-res alpha and luminance of the current frame
    Plane spR, spG, spB;         // transmitted light, low-res, picture space
    Plane line;                  // painted line work, full res
    SGNoise noise;
    bool tessera = false, anyMoving = false;
    float ctrx = 0, ctry = 0, scale = 1, invScale = 1;
    float hw = 3, borderW = 0, solderR = 0, grimeW = 8, wobA = 0, wobW = 0;
    float texF = 1;
    float l2x = 0, l2y = -1;     // came light direction on the window plane
    float liR = 1, liG = 1, liB = 1;   // back light colour
    float back = 1, sky = 0.6f, sunG = 1, sunR2 = 1, sunPx = 0, sunPy = 0;
    float leadLight = 0.6f, room = 0.2f;
    float floorY = 0;
    V3 sunWorld;
    float lx = 0, ly = 0.8f;     // sun travel direction per unit toward the viewer
    float prog = 1;
};

inline void sgDown(const Img& s, int k, int lw, int lh,
                   Plane& r, Plane& g, Plane& b, Plane& a) {
    r.init(lw, lh); g.init(lw, lh); b.init(lw, lh); a.init(lw, lh);
    std::vector<float> ar((size_t)lw), ag((size_t)lw), ab((size_t)lw), aa((size_t)lw);
    std::vector<int> an((size_t)lw);
    for (int ly = 0; ly < lh; ++ly) {
        std::fill(ar.begin(), ar.end(), 0.0f); std::fill(ag.begin(), ag.end(), 0.0f);
        std::fill(ab.begin(), ab.end(), 0.0f); std::fill(aa.begin(), aa.end(), 0.0f);
        std::fill(an.begin(), an.end(), 0);
        const int y1 = std::min(s.h, (ly + 1) * k);
        for (int y = ly * k; y < y1; ++y) {
            const PF_Pixel* sp = s.row(y);
            for (int x = 0; x < s.w; ++x) {
                const int lx = x / k;
                const float al = (float)sp[x].alpha;
                ar[(size_t)lx] += sp[x].red * al; ag[(size_t)lx] += sp[x].green * al;
                ab[(size_t)lx] += sp[x].blue * al; aa[(size_t)lx] += al;
                an[(size_t)lx]++;
            }
        }
        for (int lx = 0; lx < lw; ++lx) {
            const float sa = aa[(size_t)lx];
            const float inv = sa > 0.5f ? 1.0f / (sa * 255.0f) : 0.0f;
            r.at(lx, ly) = ar[(size_t)lx] * inv; g.at(lx, ly) = ag[(size_t)lx] * inv;
            b.at(lx, ly) = ab[(size_t)lx] * inv;
            a.at(lx, ly) = an[(size_t)lx] ? sa / (255.0f * (float)an[(size_t)lx]) : 0.0f;
        }
    }
}

/* ---- cut detection helpers (the plugin does the frame checkouts) ---- */

enum { SG_TW = 32, SG_TH = 18, SG_TN = SG_TW * SG_TH * 3 };

inline void sgThumb(const Img& s, float* t) {
    for (int i = 0; i < SG_TN; ++i) t[i] = 0.0f;
    if (s.w < SG_TW || s.h < SG_TH || !s.base) return;
    // a sparse grid of samples per cell is plenty for a scene-change measure
    for (int ty = 0; ty < SG_TH; ++ty) {
        for (int tx = 0; tx < SG_TW; ++tx) {
            float r = 0, g = 0, b = 0;
            for (int j = 0; j < 4; ++j) {
                const int y = (int)(((float)ty + ((float)j + 0.5f) * 0.25f) * (float)s.h / (float)SG_TH);
                const PF_Pixel* row = s.row(std::min(s.h - 1, y));
                for (int i = 0; i < 4; ++i) {
                    const int x = (int)(((float)tx + ((float)i + 0.5f) * 0.25f) * (float)s.w / (float)SG_TW);
                    const PF_Pixel& p = row[std::min(s.w - 1, x)];
                    r += p.red; g += p.green; b += p.blue;
                }
            }
            float* o = t + (ty * SG_TW + tx) * 3;
            o[0] = r / (16.0f * 255.0f); o[1] = g / (16.0f * 255.0f); o[2] = b / (16.0f * 255.0f);
        }
    }
}
// Mean absolute difference, 0..1.
inline float sgThumbDiff(const float* a, const float* b) {
    float s = 0.0f;
    for (int i = 0; i < SG_TN; ++i) s += std::fabs(a[i] - b[i]);
    return s / (float)SG_TN;
}

/* ------------------------------------------------------------ palettes */

inline int sgPalette(int pal, const float (**out)[3]) {
    static const float jewel[][3] = {
        {0.72f,0.05f,0.10f},{0.06f,0.18f,0.62f},{0.04f,0.45f,0.22f},{0.95f,0.62f,0.08f},
        {0.42f,0.14f,0.55f},{0.98f,0.85f,0.25f},{0.92f,0.90f,0.82f},{0.90f,0.62f,0.50f},
        {0.03f,0.35f,0.42f},{0.30f,0.08f,0.06f} };
    static const float amber[][3] = {
        {0.93f,0.66f,0.18f},{0.75f,0.38f,0.06f},{0.35f,0.45f,0.12f},{0.15f,0.42f,0.16f},
        {0.05f,0.38f,0.48f},{0.42f,0.12f,0.30f},{0.95f,0.88f,0.66f},{0.62f,0.20f,0.08f} };
    static const float deco[][3] = {
        {0.06f,0.06f,0.07f},{0.85f,0.66f,0.22f},{0.94f,0.90f,0.78f},{0.05f,0.45f,0.48f},
        {0.90f,0.42f,0.32f},{0.35f,0.65f,0.50f},{0.08f,0.12f,0.35f} };
    static const float prim[][3] = {
        {0.86f,0.10f,0.10f},{0.98f,0.82f,0.10f},{0.08f,0.22f,0.70f},{0.95f,0.95f,0.92f},
        {0.07f,0.07f,0.08f},{0.60f,0.60f,0.60f} };
    static const float sea[][3] = {
        {0.55f,0.85f,0.82f},{0.70f,0.90f,0.75f},{0.62f,0.78f,0.92f},{0.92f,0.95f,0.93f},
        {0.90f,0.84f,0.68f},{0.75f,0.70f,0.88f},{0.25f,0.55f,0.45f},{0.95f,0.70f,0.65f} };
    static const float mono[][3] = {
        {0.95f,0.92f,0.82f},{0.72f,0.68f,0.58f},{0.48f,0.44f,0.36f},{0.25f,0.22f,0.18f},
        {0.85f,0.70f,0.30f} };
    switch (pal) {
        case SG_PAL_JEWEL:   *out = jewel; return 10;
        case SG_PAL_AMBER:   *out = amber; return 8;
        case SG_PAL_DECO:    *out = deco;  return 7;
        case SG_PAL_PRIMARY: *out = prim;  return 6;
        case SG_PAL_SEA:     *out = sea;   return 8;
        case SG_PAL_MONO:    *out = mono;  return 5;
        default: *out = nullptr; return 0;
    }
}

// Source colour -> the colour of the sheet a glazier would pick for it.
inline void sgGlassColour(const StainedGlassParams& P, uint32_t id,
                          float& r, float& g, float& b) {
    float h, s, v;
    sgRgb2Hsv(r, g, b, h, s, v);
    s = saturate(s * P.saturation);
    // jewel depth: pot-metal glass is saturated and deep rather than pale
    s = 1.0f - std::pow(1.0f - s, 1.0f + 1.2f * P.jewel);
    v = std::pow(saturate(v), 1.0f + 0.45f * P.jewel) * (1.0f + 0.12f * P.jewel);
    h += (sgRnd(id, 11u) - 0.5f) * P.hueVar * 0.25f;
    sgHsv2Rgb(h, s, saturate(v), r, g, b);

    const float (*pal)[3] = nullptr;
    const int n = sgPalette(P.palette, &pal);
    if (n > 0 && P.palettePull > 0.001f) {
        int best = 0; float bd = 1e9f;
        for (int i = 0; i < n; ++i) {
            const float dr = r - pal[i][0], dg = g - pal[i][1], db = b - pal[i][2];
            const float d = dr * dr * 0.9f + dg * dg * 1.2f + db * db * 0.8f;
            if (d < bd) { bd = d; best = i; }
        }
        r = lerpf(r, pal[best][0], P.palettePull);
        g = lerpf(g, pal[best][1], P.palettePull);
        b = lerpf(b, pal[best][2], P.palettePull);
    }
    const int lim = (int)(P.colourLimit + 0.5f);
    if (lim >= 2) {                      // a glazier's rack only has so many sheets
        sgRgb2Hsv(r, g, b, h, s, v);
        h = std::floor(h * (float)lim + 0.5f) / (float)lim;
        v = std::max(0.14f, std::floor(v * 4.0f + 0.5f) / 4.0f);
        s = s < 0.16f ? 0.0f : std::max(0.5f, std::floor(s * 3.0f + 0.5f) / 3.0f);
        sgHsv2Rgb(h, s, v, r, g, b);
    }
    // thickness: the same sheet is darker where it was blown thicker
    const float th = 1.0f + P.thickVar * (sgRnd(id, 12u) - 0.6f) * 0.9f;
    r *= P.brightness * th; g *= P.brightness * th; b *= P.brightness * th;
}

/* --------------------------------------------------------- tessellation */

struct SGNode { float p, q, sz; int level; uint32_t id; float nring; };

inline void sgLabelSweep(const std::vector<SGPiece>& pc, const float M[3],
                         int k, int lw, int lh, std::vector<int>& lab,
                         std::vector<float>& dist) {
    lab.assign((size_t)lw * lh, -1);
    dist.assign((size_t)lw * lh, 1e30f);
    const float half = 0.5f * (float)(k - 1);
    auto dOf = [&](int s, int x, int y) {
        const float dx = (float)x * (float)k + half - pc[(size_t)s].x;
        const float dy = (float)y * (float)k + half - pc[(size_t)s].y;
        return M[0] * dx * dx + 2.0f * M[1] * dx * dy + M[2] * dy * dy;
    };
    for (int s = 0; s < (int)pc.size(); ++s) {
        const int x = std::min(lw - 1, std::max(0, (int)(pc[(size_t)s].x / (float)k)));
        const int y = std::min(lh - 1, std::max(0, (int)(pc[(size_t)s].y / (float)k)));
        const float d = dOf(s, x, y);
        const size_t i = (size_t)y * lw + x;
        if (d < dist[i]) { dist[i] = d; lab[i] = s; }
    }
    auto relaxFrom = [&](int x, int y, int nx, int ny) {
        if (nx < 0 || ny < 0 || nx >= lw || ny >= lh) return;
        const int s = lab[(size_t)ny * lw + nx];
        if (s < 0) return;
        const size_t i = (size_t)y * lw + x;
        if (lab[i] == s) return;
        const float d = dOf(s, x, y);
        if (d < dist[i]) { dist[i] = d; lab[i] = s; }
    };
    // Vector propagation: two forward/backward rounds are enough for convex
    // cells, and the full-resolution pass re-derives the exact piece anyway.
    for (int round = 0; round < 2; ++round) {
        for (int y = 0; y < lh; ++y) {
            for (int x = 0; x < lw; ++x) {
                relaxFrom(x, y, x - 1, y); relaxFrom(x, y, x, y - 1);
                relaxFrom(x, y, x - 1, y - 1); relaxFrom(x, y, x + 1, y - 1);
            }
            for (int x = lw - 1; x >= 0; --x) relaxFrom(x, y, x + 1, y);
        }
        for (int y = lh - 1; y >= 0; --y) {
            for (int x = lw - 1; x >= 0; --x) {
                relaxFrom(x, y, x + 1, y); relaxFrom(x, y, x, y + 1);
                relaxFrom(x, y, x + 1, y + 1); relaxFrom(x, y, x - 1, y + 1);
            }
            for (int x = 0; x < lw; ++x) relaxFrom(x, y, x - 1, y);
        }
    }
    for (size_t i = 0; i < lab.size(); ++i) if (lab[i] < 0) lab[i] = 0;
}

/*
 * Build everything that does not depend on the output pixel: the pieces, their
 * edges, colours, seat state, and the low-resolution light the room receives.
 * `lay` is the frame the cut pattern is designed from; `src` is the frame the
 * glass is coloured and painted from. They are the same frame unless the plugin
 * is holding the layout.
 */
inline void sgBuild(SGScene& S, const StainedGlassParams& Pin, const Img& src,
                    const Img& layIn, int w, int h) {
    S.P = Pin;
    const StainedGlassParams& P = S.P;
    S.src = src; S.w = w; S.h = h;
    const Img& lay = (layIn.base && layIn.w == src.w && layIn.h == src.h) ? layIn : src;

    int k = std::max((w + 479) / 480, (h + 359) / 360);
    k = std::min(8, std::max(1, k));
    S.k = k; S.lw = (w + k - 1) / k; S.lh = (h + k - 1) / k;
    S.invK = 1.0f / (float)k; S.lowOff = 0.5f * (float)(k - 1);
    const int lw = S.lw, lh = S.lh;

    S.tessera = P.material == SG_MAT_TESSERA;
    S.noise.build(P.seed * 7919u + 13u);

    Plane cr, cg, cb;
    sgDown(src, k, lw, lh, cr, cg, cb, S.ca);
    S.cy.init(lw, lh);
    for (size_t i = 0; i < S.cy.v.size(); ++i)
        S.cy.v[i] = 0.299f * cr.v[i] + 0.587f * cg.v[i] + 0.114f * cb.v[i];

    /* ---- where the image has detail ---- */
    Plane D; D.init(lw, lh);
    Plane lr, lg, lb, la;
    const bool same = lay.base == src.base;
    {
        if (!same) sgDown(lay, k, lw, lh, lr, lg, lb, la);
        const Plane& R0 = same ? cr : lr; const Plane& G0 = same ? cg : lg;
        const Plane& B0 = same ? cb : lb; const Plane& A0 = same ? S.ca : la;
        Plane Y, C; Y.init(lw, lh); C.init(lw, lh);
        for (size_t i = 0; i < Y.v.size(); ++i) {
            Y.v[i] = (0.299f * R0.v[i] + 0.587f * G0.v[i] + 0.114f * B0.v[i]) * A0.v[i];
            C.v[i] = (R0.v[i] - B0.v[i]) * A0.v[i];
        }
        double mean = 0.0;
        for (int y = 0; y < lh; ++y) {
            const int ym = std::max(0, y - 1), yp = std::min(lh - 1, y + 1);
            for (int x = 0; x < lw; ++x) {
                const int xm = std::max(0, x - 1), xp = std::min(lw - 1, x + 1);
                const float gx = Y.at(xp, ym) + 2.0f * Y.at(xp, y) + Y.at(xp, yp)
                               - Y.at(xm, ym) - 2.0f * Y.at(xm, y) - Y.at(xm, yp);
                const float gy = Y.at(xm, yp) + 2.0f * Y.at(x, yp) + Y.at(xp, yp)
                               - Y.at(xm, ym) - 2.0f * Y.at(x, ym) - Y.at(xp, ym);
                const float cx = C.at(xp, y) - C.at(xm, y), cyv = C.at(x, yp) - C.at(x, ym);
                const float m = std::sqrt(gx * gx + gy * gy) + std::sqrt(cx * cx + cyv * cyv);
                D.at(x, y) = std::min(m, 2.0f);
                mean += D.at(x, y);
            }
        }
        mean /= (double)std::max<size_t>(1, D.v.size());
        blurPlane(D, clampf(P.pieceSize / ((float)k * 3.0f), 1.0f, 40.0f));
        const float nrm = 1.0f / (2.5f * (float)mean + 0.02f);
        for (size_t i = 0; i < D.v.size(); ++i) D.v[i] = std::min(1.5f, D.v[i] * nrm);
    }

    /* ---- metric and lattice ---- */
    const int pat = P.pattern;
    const float S0 = P.pieceSize;
    const float ctrx = 0.5f * (float)(w - 1), ctry = 0.5f * (float)(h - 1);
    S.ctrx = ctrx; S.ctry = ctry;
    S.scale = P.windowScale; S.invScale = 1.0f / P.windowScale;

    float A[4] = { 1, 0, 0, 1 };
    if (pat != SG_PAT_FAN && pat != SG_PAT_BRICK) {
        const float ga = P.grainAngle * kPI / 180.0f;
        const float gdx = std::sin(ga), gdy = -std::cos(ga);     // along the grain
        const float adx = std::cos(ga), ady = std::sin(ga);      // across it
        const float st = P.stretch * (pat == SG_PAT_SHARDS ? 4.0f : 1.0f);
        const float G[4] = { adx, ady, gdx / st, gdy / st };
        float M0[4] = { 1, 0, 0, 1 };
        if (pat == SG_PAT_DIAMOND) {
            const float c = 0.70710678f, asp = 1.6f;
            M0[0] = c; M0[1] = -c / asp; M0[2] = c; M0[3] = c / asp;
        }
        A[0] = M0[0] * G[0] + M0[1] * G[2]; A[1] = M0[0] * G[1] + M0[1] * G[3];
        A[2] = M0[2] * G[0] + M0[3] * G[2]; A[3] = M0[2] * G[1] + M0[3] * G[3];
    } else if (pat == SG_PAT_BRICK) {
        A[3] = 5.0f;      // rows dominate, so the hexagons a running bond would
                          // give under a round metric square off into bricks
    }
    const float det = A[0] * A[3] - A[1] * A[2];
    const float Ai[4] = { A[3] / det, -A[1] / det, -A[2] / det, A[0] / det };
    const float Mq[3] = { A[0] * A[0] + A[2] * A[2], A[0] * A[1] + A[2] * A[3],
                          A[1] * A[1] + A[3] * A[3] };          // A^T A
    const float Sw = S0 * std::sqrt(std::fabs(det));
    const float fcx = P.centreX * (float)w, fcy = P.centreY * (float)h;
    const float Wb = S0 * 1.4142f, Hb = S0 * 0.7071f;

    static const float kJit[8] = { 0, 0, 0.9f, 0.9f, 0.22f, 0.25f, 0.18f, 0.45f };
    const float jit = P.wobble * kJit[pat & 7];
    const int maxLevel = (int)(P.levels + 0.5f);
    const float needK = (0.5f + 1.5f * P.sensitivity) * (float)maxLevel * P.detail / 0.8f;
    const uint32_t seed = P.seed;

    auto mapPQ = [&](const SGNode& n, float p, float q, float& x, float& y) {
        if (pat == SG_PAT_FAN) {
            const float r = S0 * (p + 0.5f);
            const float th = 2.0f * kPI * q / n.nring - kPI * 0.5f;
            x = fcx + std::cos(th) * r; y = fcy + std::sin(th) * r;
        } else if (pat == SG_PAT_BRICK) {
            const int row = (int)std::floor(n.q);
            x = Wb * (p + ((row & 1) ? 0.5f : 0.0f)); y = Hb * q;
        } else {
            const float wx = Sw * p, wy = Sw * q;
            x = ctrx + Ai[0] * wx + Ai[1] * wy; y = ctry + Ai[2] * wx + Ai[3] * wy;
        }
    };

    std::vector<SGNode> stack;
    if (pat == SG_PAT_FAN) {
        const float farR = std::sqrt(std::max(fcx, (float)w - fcx) * std::max(fcx, (float)w - fcx)
                                  + std::max(fcy, (float)h - fcy) * std::max(fcy, (float)h - fcy));
        const int rings = std::min(400, (int)(farR / S0) + 2);
        const float sp = std::floor(P.spokes + 0.5f);
        for (int i = 0; i < rings; ++i) {
            const float want = 2.0f * kPI * ((float)i + 1.0f) / sp;
            const int m = std::max(0, (int)std::floor(std::log2(std::max(1.0f, want)) + 0.5f));
            const float n = sp * (float)(1 << std::min(m, 10));
            for (int j = 0; j < (int)n; ++j)
                stack.push_back({ (float)i, (float)j, 1.0f, 0,
                                  sgMix(sgMix(seed, (uint32_t)i + 77u), (uint32_t)j), n });
        }
    } else if (pat == SG_PAT_BRICK) {
        const int nj = (int)((float)h / Hb) + 2, ni = (int)((float)w / Wb) + 2;
        for (int j = -1; j < nj; ++j)
            for (int i = -1; i < ni; ++i)
                stack.push_back({ (float)i, (float)j, 1.0f, 0,
                                  sgMix(sgMix(seed, (uint32_t)(i + 4096)), (uint32_t)(j + 4096)), 1.0f });
    } else {
        float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
        for (int c = 0; c < 4; ++c) {
            const float dx = ((c & 1) ? (float)w : 0.0f) - ctrx;
            const float dy = ((c & 2) ? (float)h : 0.0f) - ctry;
            const float wx = A[0] * dx + A[1] * dy, wy = A[2] * dx + A[3] * dy;
            mnx = std::min(mnx, wx); mxx = std::max(mxx, wx);
            mny = std::min(mny, wy); mxy = std::max(mxy, wy);
        }
        const int i0 = (int)std::floor(mnx / Sw) - 1, i1 = (int)std::ceil(mxx / Sw) + 1;
        const int j0 = (int)std::floor(mny / Sw) - 1, j1 = (int)std::ceil(mxy / Sw) + 1;
        if ((long long)(i1 - i0) * (long long)(j1 - j0) < 400000LL) {
            for (int j = j0; j < j1; ++j)
                for (int i = i0; i < i1; ++i)
                    stack.push_back({ (float)i, (float)j, 1.0f, 0,
                                      sgMix(sgMix(seed, (uint32_t)(i + 4096)), (uint32_t)(j + 4096)), 1.0f });
        }
    }

    S.pc.clear();
    const float mg = S0 * (pat == SG_PAT_ORGANIC || pat == SG_PAT_SHARDS ? 0.35f : 0.8f);
    const size_t kMaxPieces = 9000;
    while (!stack.empty()) {
        const SGNode n = stack.back(); stack.pop_back();
        const float pm = n.p + 0.5f * n.sz, qm = n.q + 0.5f * n.sz;
        float x, y; mapPQ(n, pm, qm, x, y);
        if (x < -mg || y < -mg || x > (float)w + mg || y > (float)h + mg) continue;
        const bool inside = x >= 0 && y >= 0 && x < (float)w && y < (float)h;
        if (inside && n.level < maxLevel && S.pc.size() + stack.size() < kMaxPieces) {
            const float need = D.at(std::min(lw - 1, (int)(x * S.invK)),
                                    std::min(lh - 1, (int)(y * S.invK))) * needK;
            if (need > (float)n.level + 0.3f + 0.5f * sgRnd(n.id, 3u)) {
                const float hs = 0.5f * n.sz;
                for (int c = 0; c < 4; ++c)
                    stack.push_back({ n.p + ((c & 1) ? hs : 0.0f), n.q + ((c & 2) ? hs : 0.0f),
                                      hs, n.level + 1, sgMix(n.id, (uint32_t)c + 1u), n.nring });
                continue;
            }
        }
        if (S.pc.size() >= kMaxPieces) continue;
        SGPiece pcs;
        const float jp = pm + (sgRnd(n.id, 1u) - 0.5f) * jit * n.sz;
        const float jq = qm + (sgRnd(n.id, 2u) - 0.5f) * jit * n.sz;
        mapPQ(n, jp, jq, pcs.x, pcs.y);
        pcs.id = n.id; pcs.level = n.level;
        S.pc.push_back(pcs);
    }
    if (pat == SG_PAT_FAN) {                 // the boss at the centre of the fan
        SGPiece b; b.x = fcx; b.y = fcy; b.id = sgMix(seed, 0xB055u);
        S.pc.push_back(b);
    }
    if (S.pc.empty()) { SGPiece b; b.x = ctrx; b.y = ctry; b.id = seed; S.pc.push_back(b); }

    // The order pieces come off the stack is not meaningful; sort by identity
    // so indices (and therefore every tie-break) are reproducible.
    std::sort(S.pc.begin(), S.pc.end(), [](const SGPiece& a, const SGPiece& b) {
        return a.id != b.id ? a.id < b.id : (a.x != b.x ? a.x < b.x : a.y < b.y);
    });
    const int N = (int)S.pc.size();

    /* ---- Lloyd relaxation, then the final labelling ---- */
    std::vector<float> dist;
    const int relax = (pat == SG_PAT_ORGANIC || pat == SG_PAT_SHARDS)
                    ? (int)(P.relax + 0.5f) : 0;
    std::vector<double> sx((size_t)N), sy((size_t)N), sw((size_t)N);
    std::vector<float> mr((size_t)N), mgv((size_t)N), mb((size_t)N);
    std::vector<int> cnt((size_t)N);
    const Plane& LR = same ? cr : lr; const Plane& LG = same ? cg : lg;
    const Plane& LB = same ? cb : lb;
    for (int it = 0; it <= relax; ++it) {
        sgLabelSweep(S.pc, Mq, k, lw, lh, S.label, dist);
        if (it == relax) break;
        // A glazier cuts along the drawing. Plain Lloyd centres each seed in
        // its cell; here the centroid is weighted toward the part of the cell
        // that matches the cell's own colour, so a seed whose cell straddles an
        // outline retreats from it, and so does its neighbour on the far side.
        // The cut between them settles on the outline.
        std::fill(sx.begin(), sx.end(), 0.0); std::fill(sy.begin(), sy.end(), 0.0);
        std::fill(sw.begin(), sw.end(), 0.0);
        std::fill(mr.begin(), mr.end(), 0.0f); std::fill(mgv.begin(), mgv.end(), 0.0f);
        std::fill(mb.begin(), mb.end(), 0.0f);
        std::fill(cnt.begin(), cnt.end(), 0);
        for (size_t i = 0; i < S.label.size(); ++i) {
            const size_t a = (size_t)S.label[i];
            mr[a] += LR.v[i]; mgv[a] += LG.v[i]; mb[a] += LB.v[i]; cnt[a]++;
        }
        for (int a = 0; a < N; ++a) if (cnt[(size_t)a]) {
            const float inv = 1.0f / (float)cnt[(size_t)a];
            mr[(size_t)a] *= inv; mgv[(size_t)a] *= inv; mb[(size_t)a] *= inv;
        }
        const float follow = 260.0f * P.detail;
        for (int y = 0; y < lh; ++y)
            for (int x = 0; x < lw; ++x) {
                const size_t i = (size_t)y * lw + x;
                const size_t a = (size_t)S.label[i];
                const float dr = LR.v[i] - mr[a], dg = LG.v[i] - mgv[a], db = LB.v[i] - mb[a];
                const double wgt = 1.0 / (1.0 + (double)((dr * dr + dg * dg + db * db) * follow));
                sx[a] += x * wgt; sy[a] += y * wgt; sw[a] += wgt;
            }
        for (int a = 0; a < N; ++a) {
            if (!cnt[(size_t)a] || sw[(size_t)a] < 1e-9) continue;
            const float mx = (float)(sx[(size_t)a] / sw[(size_t)a]) * (float)k + S.lowOff;
            const float my = (float)(sy[(size_t)a] / sw[(size_t)a]) * (float)k + S.lowOff;
            S.pc[(size_t)a].x = lerpf(S.pc[(size_t)a].x, mx, 0.85f);
            S.pc[(size_t)a].y = lerpf(S.pc[(size_t)a].y, my, 0.85f);
        }
    }

    /* ---- neighbours -> bisector half-planes ---- */
    enum { MAXNB = 24 };
    std::vector<int> nb((size_t)N * MAXNB), nbc((size_t)N, 0);
    auto link = [&](int a, int b) {
        if (a == b) return;
        int* la = &nb[(size_t)a * MAXNB];
        for (int i = 0; i < nbc[(size_t)a]; ++i) if (la[i] == b) return;
        if (nbc[(size_t)a] < MAXNB) la[nbc[(size_t)a]++] = b;
    };
    for (int y = 0; y < lh; ++y)
        for (int x = 0; x < lw; ++x) {
            const int a = S.label[(size_t)y * lw + x];
            if (x + 1 < lw) { const int b = S.label[(size_t)y * lw + x + 1]; link(a, b); link(b, a); }
            if (y + 1 < lh) {
                const int b = S.label[(size_t)(y + 1) * lw + x]; link(a, b); link(b, a);
                if (x + 1 < lw) { const int c = S.label[(size_t)(y + 1) * lw + x + 1]; link(a, c); link(c, a); }
                if (x > 0)      { const int c = S.label[(size_t)(y + 1) * lw + x - 1]; link(a, c); link(c, a); }
            }
        }
    S.ed.clear();
    for (int a = 0; a < N; ++a) {
        SGPiece& pa = S.pc[(size_t)a];
        pa.e0 = (int)S.ed.size();
        for (int i = 0; i < nbc[(size_t)a]; ++i) {
            const SGPiece& pb = S.pc[(size_t)nb[(size_t)a * MAXNB + i]];
            const float dx = pb.x - pa.x, dy = pb.y - pa.y;
            float nx = Mq[0] * dx + Mq[1] * dy, ny = Mq[1] * dx + Mq[2] * dy;
            const float len = std::sqrt(nx * nx + ny * ny);
            if (len < 1e-6f) continue;
            // under the metric M = A^T A the bisector is still a straight line
            // through the midpoint; only its normal changes, to M (b - a)
            nx /= len; ny /= len;
            const float mx = 0.5f * (pa.x + pb.x), my = 0.5f * (pa.y + pb.y);
            S.ed.push_back({ nx, ny, nx * mx + ny * my, nb[(size_t)a * MAXNB + i] });
        }
        pa.en = (int)S.ed.size() - pa.e0;
    }

    /* ---- per-piece statistics from the CURRENT frame ---- */
    {
        std::vector<double> ar((size_t)N, 0.0), ag((size_t)N, 0.0), ab((size_t)N, 0.0),
                            aa((size_t)N, 0.0), ax((size_t)N, 0.0), ay((size_t)N, 0.0);
        std::vector<float> x0((size_t)N, 1e9f), y0((size_t)N, 1e9f),
                           x1((size_t)N, -1e9f), y1((size_t)N, -1e9f);
        for (int y = 0; y < lh; ++y)
            for (int x = 0; x < lw; ++x) {
                const size_t i = (size_t)y * lw + x;
                const size_t a = (size_t)S.label[i];
                const float al = S.ca.v[i];
                ar[a] += cr.v[i] * al; ag[a] += cg.v[i] * al; ab[a] += cb.v[i] * al;
                aa[a] += al; ax[a] += x; ay[a] += y; S.pc[a].cells++;
                x0[a] = std::min(x0[a], (float)x); x1[a] = std::max(x1[a], (float)x);
                y0[a] = std::min(y0[a], (float)y); y1[a] = std::max(y1[a], (float)y);
            }
        std::vector<int> bins, domBin;
        if (P.colourMode == SG_COL_DOMINANT) {
            bins.assign((size_t)N * 64, 0); domBin.assign((size_t)N, 0);
            auto binOf = [&](size_t i) {
                const int r = std::min(3, (int)(cr.v[i] * 4.0f)), g = std::min(3, (int)(cg.v[i] * 4.0f)),
                          b = std::min(3, (int)(cb.v[i] * 4.0f));
                return (r << 4) | (g << 2) | b;
            };
            for (size_t i = 0; i < S.label.size(); ++i)
                if (S.ca.v[i] > 0.3f) bins[(size_t)S.label[i] * 64 + (size_t)binOf(i)]++;
            for (int a = 0; a < N; ++a) {
                int best = 0;
                for (int q = 1; q < 64; ++q)
                    if (bins[(size_t)a * 64 + q] > bins[(size_t)a * 64 + best]) best = q;
                domBin[(size_t)a] = best;
                ar[(size_t)a] = ag[(size_t)a] = ab[(size_t)a] = 0.0; sx[(size_t)a] = 0.0;
            }
            for (size_t i = 0; i < S.label.size(); ++i) {
                const size_t a = (size_t)S.label[i];
                if (S.ca.v[i] > 0.3f && binOf(i) == domBin[a]) {
                    ar[a] += cr.v[i]; ag[a] += cg.v[i]; ab[a] += cb.v[i]; sx[a] += 1.0;
                }
            }
        }
        for (int a = 0; a < N; ++a) {
            SGPiece& p = S.pc[(size_t)a];
            const size_t ua = (size_t)a;
            if (!p.cells) { p.present = 0; p.cx = p.x; p.cy = p.y; continue; }
            p.cx = (float)(ax[ua] / p.cells) * (float)k + S.lowOff;
            p.cy = (float)(ay[ua] / p.cells) * (float)k + S.lowOff;
            const float bw = (x1[ua] - x0[ua] + 2.0f) * (float)k, bh = (y1[ua] - y0[ua] + 2.0f) * (float)k;
            p.rad = 0.5f * std::sqrt(bw * bw + bh * bh) + (float)k;
            p.present = (float)(aa[ua] / p.cells) >= 0.3f ? 1.0f : 0.0f;
            float r, g, b;
            if (P.colourMode == SG_COL_DOMINANT && sx[ua] > 0.5) {
                r = (float)(ar[ua] / sx[ua]); g = (float)(ag[ua] / sx[ua]); b = (float)(ab[ua] / sx[ua]);
            } else if (P.colourMode == SG_COL_CENTRE) {
                const int qx = std::min(lw - 1, std::max(0, (int)(p.cx * S.invK)));
                const int qy = std::min(lh - 1, std::max(0, (int)(p.cy * S.invK)));
                r = cr.at(qx, qy); g = cg.at(qx, qy); b = cb.at(qx, qy);
            } else {
                const float inv = aa[ua] > 1e-4 ? (float)(1.0 / aa[ua]) : 0.0f;
                r = (float)ar[ua] * inv; g = (float)ag[ua] * inv; b = (float)ab[ua] * inv;
            }
            p.lum = 0.299f * r + 0.587f * g + 0.114f * b;
            sgGlassColour(P, p.id, r, g, b);
            p.r = r; p.g = g; p.b = b;
            const float ga = (sgRnd(p.id, 21u) - 0.5f) * kPI + P.grainAngle * kPI / 180.0f;
            p.gx = std::sin(ga); p.gy = -std::cos(ga);
            p.off = sgRnd(p.id, 22u) * 256.0f;
            p.tx = sgRnd(p.id, 23u) - 0.5f; p.ty = sgRnd(p.id, 24u) - 0.5f;
            p.type = P.glassType;
            if (p.type == SG_GLASS_MIXED) {
                // mostly quiet antique sheet with the showier glasses as accents
                const float t = sgRnd(p.id, 25u);
                p.type = t < 0.40f ? SG_GLASS_ANTIQUE : t < 0.62f ? SG_GLASS_STREAKY
                       : t < 0.80f ? SG_GLASS_CATHEDRAL : t < 0.92f ? SG_GLASS_RIPPLE
                       : SG_GLASS_OPAL;
            }
        }
    }

    /* ---- light ---- */
    static const float kTod[9][4] = {
        {1,1,1,1}, {1,1,1,1}, {1.0f,0.97f,0.92f,1.0f},      // -, auto, custom
        {1.0f,0.80f,0.78f,0.92f},                            // dawn
        {1.0f,1.0f,0.97f,1.08f},                             // noon
        {1.0f,0.80f,0.52f,1.0f},                             // golden hour
        {1.0f,0.56f,0.40f,0.85f},                            // dusk
        {0.55f,0.68f,1.0f,0.62f},                            // moonlight
        {1.0f,0.70f,0.40f,1.0f} };                          // candle
    const float* tod = kTod[std::min(8, std::max(2, P.timeOfDay))];
    const float wm = P.warmth;
    S.liR = tod[0] * (1.0f + 0.10f * std::max(0.0f, wm) - 0.28f * std::max(0.0f, -wm));
    S.liG = tod[1] * (1.0f - 0.16f * std::fabs(wm));
    S.liB = tod[2] * (1.0f - 0.45f * std::max(0.0f, wm) + 0.08f * std::max(0.0f, -wm));
    float flick = 1.0f, fdx = 0.0f, fdy = 0.0f;
    const float fl = saturate(P.flicker);
    if (fl > 0.001f) {
        const float ft = P.time * std::max(0.1f, P.flickerSpeed);
        const float n = 0.55f * vnoise1(ft, P.seed + 5u) + 0.30f * vnoise1(ft * 2.7f, P.seed + 6u)
                      + 0.15f * vnoise1(ft * 6.1f, P.seed + 7u);
        flick = 1.0f - fl * 0.75f * n;
        fdx = (vnoise1(ft * 0.9f, P.seed + 8u) - 0.5f) * fl * 40.0f * P.ds;
        fdy = (vnoise1(ft * 1.3f, P.seed + 9u) - 0.5f) * fl * 26.0f * P.ds;
    }
    S.back = P.backLight * tod[3] * flick;
    S.sunG = P.sunGlow * 1.6f;
    S.sky = 0.62f;
    const float sr = (0.12f + 0.9f * P.sunSize) * 0.5f * (float)std::min(w, h);
    S.sunR2 = 1.0f / std::max(4.0f, sr * sr);
    S.room = P.roomLight;
    S.leadLight = S.tessera ? (0.55f + 0.9f * P.roomLight) : (0.18f + 2.0f * P.roomLight);

    // The sun is a point far behind the glass. It is placed so that under the
    // neutral camera its hot spot sits exactly on the Sun Position control;
    // from anywhere else the hot spot slides across the window as it should.
    const float sunDist = 2600.0f * P.ds;
    S.sunWorld = g3Anchor(P.cam, P.sunX + fdx, P.sunY + fdy, sunDist);
    {
        const CamAE& c = P.cam;
        const float dz = S.sunWorld.z - c.pz;
        const float t = std::fabs(dz) > 1e-3f ? (0.0f - c.pz) / dz : 0.0f;
        const float wx = c.px + (S.sunWorld.x - c.px) * t, wy = c.py + (S.sunWorld.y - c.py) * t;
        S.sunPx = ctrx + (wx - ctrx) * S.invScale; S.sunPy = ctry + (wy - ctry) * S.invScale;
    }
    const float lang = P.lightAngle * kPI / 180.0f;
    S.l2x = std::cos(lang - kPI * 0.5f); S.l2y = std::sin(lang - kPI * 0.5f);
    // direction the sunlight travels after the glass, per unit toward the viewer
    S.lx = (ctrx - P.sunX) / std::max(1.0f, (float)w) * 1.1f;
    S.ly = std::tan(clampf(P.sunHeight, 2.0f, 85.0f) * kPI / 180.0f);
    S.floorY = ctry + ((float)h - ctry) * S.scale + P.floorDrop;

    /* ---- came ---- */
    S.hw = 0.5f * P.cameWidth;
    S.borderW = P.borderCame;
    S.solderR = P.solder > 0.01f && S.hw > 0.3f ? S.hw * (1.0f + 1.5f * P.solder) : 0.0f;
    S.grimeW = 3.0f * P.ds + S.hw * 2.2f + P.pieceSize * 0.05f;
    S.wobA = P.cameWobble * 1.5f * S.hw;
    S.wobW = P.cameWobble * 0.9f;
    S.texF = 1.0f / (P.ds * P.texScale);

    /* ---- assemble / shatter ---- */
    float prog = saturate(P.progress);
    const float dur = std::max(0.05f, P.duration);
    if (P.playMode == SG_PLAY_ASSEMBLE) prog = saturate(P.time / dur);
    else if (P.playMode == SG_PLAY_SHATTER) prog = 1.0f - saturate(P.time / dur);
    else if (P.playMode == SG_PLAY_LOOP) {
        const float hold = std::max(1.5f, dur), gap = 0.35f;
        const float cyc = hold + dur + gap + dur;
        const float t = P.time - std::floor(P.time / cyc) * cyc;
        if (t < hold) prog = 1.0f;
        else if (t < hold + dur) prog = 1.0f - (t - hold) / dur;
        else if (t < hold + dur + gap) prog = 0.0f;
        else prog = (t - hold - dur - gap) / dur;
    }
    S.prog = prog;
    S.anyMoving = false;
    {
        const float wdt = 1.0f - saturate(P.stagger) * 0.85f;
        const float diag = std::sqrt((float)w * (float)w + (float)h * (float)h);
        for (int a = 0; a < N; ++a) {
            SGPiece& p = S.pc[(size_t)a];
            float key = sgRnd(p.id, 31u);
            switch (P.order) {
                case SG_ORD_LR: key = p.cx / (float)w; break;
                case SG_ORD_TB: key = p.cy / (float)h; break;
                case SG_ORD_CENTRE: key = std::sqrt((p.cx - fcx) * (p.cx - fcx) + (p.cy - fcy) * (p.cy - fcy)) / (0.6f * diag); break;
                case SG_ORD_SUN: key = std::sqrt((p.cx - P.sunX) * (p.cx - P.sunX) + (p.cy - P.sunY) * (p.cy - P.sunY)) / (0.8f * diag); break;
                default: break;
            }
            key = saturate(key) * 0.9f + 0.1f * sgRnd(p.id, 32u);
            const float tau = saturate((prog - key * (1.0f - wdt)) / wdt);
            const float inv = 1.0f - tau;
            p.home = prog >= 1.0f ? 1.0f : 1.0f - inv * inv * inv;
            if (p.home < 0.9995f && p.home > 0.0005f && p.present > 0.5f) S.anyMoving = true;
        }
    }

    /* ---- the light that reaches the room: low-res, in picture space ---- */
    S.spR.init(lw, lh); S.spG.init(lw, lh); S.spB.init(lw, lh);
    if (!S.tessera) {
        for (int y = 0; y < lh; ++y)
            for (int x = 0; x < lw; ++x) {
                const size_t i = (size_t)y * lw + x;
                const SGPiece& p = S.pc[(size_t)S.label[i]];
                if (p.home < 0.9995f || p.present < 0.5f) continue;
                const float px = (float)x * (float)k + S.lowOff, py = (float)y * (float)k + S.lowOff;
                const float dx = px - S.sunPx, dy = py - S.sunPy;
                const float L = S.back * (S.sky + S.sunG / (1.0f + (dx * dx + dy * dy) * S.sunR2));
                S.spR.v[i] = p.r * S.liR * L; S.spG.v[i] = p.g * S.liG * L; S.spB.v[i] = p.b * S.liB * L;
            }
        const float sg = std::max(0.6f, P.spillSoft / (float)k);
        blurPlane(S.spR, sg); blurPlane(S.spG, sg); blurPlane(S.spB, sg);
    }

    /* ---- painted line work: where the source is darker than its surround ---- */
    S.line.init(0, 0);
    if (P.painted > 0.002f && !S.tessera) {
        Plane Y; Y.init(w, h);
        for (int y = 0; y < h; ++y) {
            const PF_Pixel* sp = src.row(y);
            float* yr = Y.row(y);
            for (int x = 0; x < w; ++x)
                yr[x] = (0.299f * sp[x].red + 0.587f * sp[x].green + 0.114f * sp[x].blue) * (1.0f / 255.0f);
        }
        S.line.init(w, h);
        const int r = std::max(2, (int)(P.lineWeight * 2.2f + 1.5f));
        for (int y = 0; y < h; ++y) {
            const float* ym = Y.row(std::max(0, y - r));
            const float* yp = Y.row(std::min(h - 1, y + r));
            const float* yc = Y.row(y);
            float* lr = S.line.row(y);
            for (int x = 0; x < w; ++x) {
                const float nbv = 0.25f * (ym[x] + yp[x] + yc[std::max(0, x - r)] + yc[std::min(w - 1, x + r)]);
                lr[x] = saturate((nbv - yc[x]) * 8.0f - 0.07f);
            }
        }
        const int rb = (int)(P.lineWeight * 0.5f);
        if (rb >= 1) { boxBlurH(S.line, rb); boxBlurV(S.line, rb); }
    }
}

/* ------------------------------------------------------- per-pixel work */

inline void sgEdgesOf(const SGScene& S, int a, float px, float py, SGHit& h) {
    const SGPiece& pc = S.pc[(size_t)a];
    h.a = a; h.d1 = h.d2 = 1e9f; h.e1 = h.e2 = -1;
    const SGEdge* E = S.ed.data() + pc.e0;
    for (int e = 0; e < pc.en; ++e) {
        const float d = E[e].c - E[e].nx * px - E[e].ny * py;
        if (d < h.d1) { h.d2 = h.d1; h.e2 = h.e1; h.d1 = d; h.e1 = pc.e0 + e; }
        else if (d < h.d2) { h.d2 = d; h.e2 = pc.e0 + e; }
    }
}

// Which piece owns picture point (px, py), and how far it is from that piece's
// two nearest cuts. Starts from the low-res label and walks across bisectors.
inline void sgLocate(const SGScene& S, float px, float py, SGHit& h) {
    const int lx = std::min(S.lw - 1, std::max(0, (int)(px * S.invK)));
    const int ly = std::min(S.lh - 1, std::max(0, (int)(py * S.invK)));
    int a = S.label[(size_t)ly * S.lw + lx];
    for (int it = 0; it < 6; ++it) {
        sgEdgesOf(S, a, px, py, h);
        if (h.d1 >= 0.0f || h.e1 < 0) break;
        a = S.ed[(size_t)h.e1].other;
    }
    if (h.d1 < 0.0f) h.d1 = 0.0f;
}

// Signed distance to the window outline (positive inside) and the inward normal.
inline float sgShape(const SGScene& S, float px, float py, float& nx, float& ny) {
    const float W = (float)S.w, H = (float)S.h;
    if (S.P.shape == SG_SHAPE_ROUND) {
        const float R = 0.5f * std::min(W, H);
        const float dx = px - S.ctrx, dy = py - S.ctry;
        const float l = std::sqrt(dx * dx + dy * dy);
        nx = l > 1e-3f ? -dx / l : 0.0f; ny = l > 1e-3f ? -dy / l : 1.0f;
        return R - l;
    }
    float d = px + 0.5f; nx = 1; ny = 0;
    if (W - 0.5f - px < d) { d = W - 0.5f - px; nx = -1; ny = 0; }
    if (H - 0.5f - py < d) { d = H - 0.5f - py; nx = 0; ny = -1; }
    float top = py + 0.5f;
    if (S.P.shape == SG_SHAPE_ARCH) {
        // a pointed arch that still fits a wide frame: vertical springing,
        // a cusp at the apex
        const float rise = std::min(0.5f * W, 0.62f * H);
        const float t = std::min(1.0f, std::fabs(px - S.ctrx) / (0.5f * W));
        const float yt = rise * (1.0f - std::pow(1.0f - t, 0.55f));
        top = (py - yt) * 0.78f;
    }
    if (top < d) { d = top; nx = 0; ny = 1; }
    return d;
}

struct SGCame {
    float cov = 0;        // 0 glass .. 1 metal
    float nx = 0, ny = 0; // surface tilt on the window plane
    float beyond = 1e9f;  // distance past the came edge, for grime
    bool  solder = false;
};

inline void sgCame(const SGScene& S, const SGHit& h, float px, float py,
                   float dB, float bnx, float bny, SGCame& c) {
    const float wf = 0.55f * S.texF;
    const float nz = S.noise.at(px * wf + 31.0f, py * wf + 57.0f) - 0.5f;
    const float hw = S.hw * (1.0f + S.wobW * (S.noise.at(px * wf * 1.9f + 3.0f, py * wf * 1.9f + 90.0f) - 0.5f) * 2.0f);
    c.cov = 0; c.nx = c.ny = 0; c.solder = false; c.beyond = 1e9f;

    if (h.e1 >= 0 && hw > 0.05f) {
        // the cut wanders by the same amount seen from both sides of it, so the
        // came stays one strip rather than two that disagree
        const SGEdge& E1 = S.ed[(size_t)h.e1];
        float d = h.d1 + ((h.a < E1.other) ? nz : -nz) * S.wobA;
        const SGEdge* E = &E1;
        if (h.e2 >= 0) {
            const SGEdge& E2 = S.ed[(size_t)h.e2];
            const float d2 = h.d2 + ((h.a < E2.other) ? nz : -nz) * S.wobA;
            if (d2 < d) { d = d2; E = &E2; }
        }
        d = std::max(0.0f, d);
        c.cov = saturate(hw - d + 0.5f);
        const float s = saturate(d / hw);
        c.nx = -E->nx * s; c.ny = -E->ny * s;
        c.beyond = d - hw;

        if (S.solderR > 0.5f && h.e2 >= 0 && h.d2 < S.solderR * 2.2f) {
            const SGEdge& A = S.ed[(size_t)h.e1];
            const SGEdge& B = S.ed[(size_t)h.e2];
            const float det = A.nx * B.ny - A.ny * B.nx;
            if (std::fabs(det) > 0.08f) {
                const float vx = (A.c * B.ny - A.ny * B.c) / det;
                const float vy = (A.nx * B.c - A.c * B.nx) / det;
                const float rx = px - vx, ry = py - vy;
                const float r = std::sqrt(rx * rx + ry * ry);
                const float cs = saturate(S.solderR - r + 0.5f);
                if (cs > 0.0f) {
                    if (cs >= c.cov) { c.nx = rx / S.solderR * 0.8f; c.ny = ry / S.solderR * 0.8f; c.solder = true; }
                    c.cov = std::max(c.cov, cs);
                    c.beyond = std::min(c.beyond, r - S.solderR);
                }
            }
        }
    }
    if (S.borderW > 0.05f) {
        const float cb = saturate(S.borderW - dB + 0.5f);
        if (cb > c.cov) {
            const float s = saturate(dB / S.borderW);
            c.cov = cb; c.nx = bnx * s; c.ny = bny * s; c.solder = false;
        }
        c.beyond = std::min(c.beyond, dB - S.borderW);
    }
}

inline void sgLead(const SGScene& S, const SGCame& c, float px, float py, float rgb[3]) {
    const StainedGlassParams& P = S.P;
    const float rd = P.cameRound;
    const float nx = c.nx * rd * 0.95f, ny = c.ny * rd * 0.95f;
    const float nz = std::sqrt(std::max(0.05f, 1.0f - nx * nx - ny * ny));
    const float ndl = nx * S.l2x + ny * S.l2y;
    const float diff = saturate(ndl * 0.72f + nz * 0.66f);
    float sp = saturate(ndl * 0.38f + nz * 0.925f);
    sp *= sp; sp *= sp; sp *= sp; sp = sp * sp * sp;          // ^24
    const float mott = S.noise.at(px * 1.7f * S.texF + 77.0f, py * 1.7f * S.texF + 13.0f);
    float r = P.cameR, g = P.cameG, b = P.cameB;
    const float pat = P.patina * smoothstepf(0.45f, 0.75f, mott);
    if (S.tessera) {          // grout: matte, sandy, darker in the joint
        const float sh = (0.82f + 0.3f * mott) * (0.75f + 0.25f * saturate(nz));
        r *= sh * (1.0f - 0.2f * pat); g *= sh * (1.0f - 0.22f * pat); b *= sh * (1.0f - 0.25f * pat);
        const float k = 0.75f + 0.6f * S.room;
        rgb[0] = r * k; rgb[1] = g * k; rgb[2] = b * k;
        return;
    }
    // lead oxidises to a pale grey-green bloom in the hollows
    r = lerpf(r, 0.50f, pat * 0.35f); g = lerpf(g, 0.56f, pat * 0.35f); b = lerpf(b, 0.53f, pat * 0.35f);
    const float body = (0.28f + 0.9f * diff) * (1.0f - 0.3f * P.patina * mott) * (c.solder ? 1.2f : 1.0f);
    const float spec = sp * P.bevel * rd * (c.solder ? 1.5f : 1.0f) * (0.35f + 2.2f * S.room + 0.25f);
    rgb[0] = r * body * S.leadLight + spec * 0.85f;
    rgb[1] = g * body * S.leadLight + spec * 0.88f;
    rgb[2] = b * body * S.leadLight + spec * 0.95f;
}

inline void sgGlass(const SGScene& S, const SGHit& h, float px, float py,
                    const SGCame& cm, float rgb[3]) {
    const StainedGlassParams& P = S.P;
    const SGPiece& pc = S.pc[(size_t)h.a];
    const float ts = S.texF, amt = P.texture, o = pc.off;
    const float al = px * pc.gx + py * pc.gy, ac = -px * pc.gy + py * pc.gx;

    float mod = 1.0f, white = 0.0f, milk = 0.0f, rx = 0.0f, ry = 0.0f;
    switch (pc.type) {
    default:
    case SG_GLASS_ANTIQUE: {
        const float t = S.noise.at(px * 0.35f * ts + o, py * 0.35f * ts + o * 0.37f);
        const float u = S.noise.at(al * 0.05f * ts + o, ac * 1.9f * ts);      // faint cylinder striae
        mod = 1.0f + amt * ((t - 0.5f) * 0.55f + (u - 0.5f) * 0.3f);
        rx = (t - 0.5f) * 0.9f; ry = (u - 0.5f) * 0.9f;
    } break;
    case SG_GLASS_STREAKY: {
        const float t = S.noise.at(al * 0.10f * ts + o, ac * 1.25f * ts + o * 0.61f);
        const float u = S.noise.at(al * 0.22f * ts + 9.0f, ac * 2.9f * ts + o);
        mod = 1.0f + amt * ((t - 0.5f) * 1.0f + (u - 0.5f) * 0.4f);
        white = amt * 0.55f * smoothstepf(0.52f, 0.78f, t);
        rx = (u - 0.5f) * pc.gy * -1.2f; ry = (u - 0.5f) * pc.gx * 1.2f;
    } break;
    case SG_GLASS_CATHEDRAL: {
        const float t = S.noise.at(px * 3.1f * ts + o, py * 3.1f * ts);
        const float u = S.noise.at(px * 3.1f * ts + 119.0f, py * 3.1f * ts + o);
        mod = 1.0f + amt * (t - 0.5f) * 0.85f;
        rx = (t - 0.5f) * 2.2f; ry = (u - 0.5f) * 2.2f;
    } break;
    case SG_GLASS_OPAL: {
        const float wv = S.noise.at(px * 0.3f * ts + o, py * 0.3f * ts + 40.0f);
        const float t = S.noise.at(px * 0.7f * ts + wv * 60.0f, py * 0.7f * ts + o);
        milk = saturate(amt * (0.35f + 0.75f * t));
        mod = 1.0f + amt * (t - 0.5f) * 0.5f;
        rx = (wv - 0.5f) * 0.6f; ry = (t - 0.5f) * 0.6f;
    } break;
    case SG_GLASS_RIPPLE: {
        const float wv = S.noise.at(px * 0.4f * ts + o, py * 0.4f * ts);
        const float ph = al * 0.21f * ts + (wv - 0.5f) * 9.0f + o;
        const float sn = std::sin(ph), cs = std::cos(ph);
        mod = 1.0f + amt * (0.34f * sn + 0.22f * sn * sn * sn);
        rx = pc.gx * cs * 2.4f; ry = pc.gy * cs * 2.4f;
    } break;
    }

    // refraction: each piece is a slightly different lens over the picture
    const float refr = P.refraction;
    const float irad = 1.0f / std::max(4.0f, pc.rad);
    const float sxp = px + refr * (rx - (px - pc.cx) * irad * 0.9f + pc.tx * 1.6f);
    const float syp = py + refr * (ry - (py - pc.cy) * irad * 0.9f + pc.ty * 1.6f);

    float r = pc.r, g = pc.g, b = pc.b;
    if (P.imageThrough > 0.002f) {
        float s4[4];
        sampleBilinear(S.src, sxp, syp, s4);
        float ir = s4[1] * (1.0f / 255.0f), ig = s4[2] * (1.0f / 255.0f), ib = s4[3] * (1.0f / 255.0f);
        const float l = 0.299f * ir + 0.587f * ig + 0.114f * ib;
        const float sat = 0.4f + 0.75f * P.saturation;
        ir = std::max(0.0f, l + (ir - l) * sat); ig = std::max(0.0f, l + (ig - l) * sat);
        ib = std::max(0.0f, l + (ib - l) * sat);
        const float it = P.imageThrough;
        // keep the sheet's hue in charge: the image modulates it
        r = lerpf(r, 0.5f * (ir + r * (0.4f + l * 1.2f)), it);
        g = lerpf(g, 0.5f * (ig + g * (0.4f + l * 1.2f)), it);
        b = lerpf(b, 0.5f * (ib + b * (0.4f + l * 1.2f)), it);
    }
    if (P.matting > 0.002f && !S.tessera) {
        // matting: a thin wash of paint that models light and shade on the piece
        const float yl = sgBil(S.cy, (sxp - S.lowOff) * S.invK, (syp - S.lowOff) * S.invK);
        const float mf = clampf(yl / std::max(0.06f, pc.lum), 0.35f, 1.35f);
        const float m = lerpf(1.0f, mf, P.matting);
        r *= m; g *= m; b *= m;
    }
    r *= mod; g *= mod; b *= mod;
    if (white > 0.0f) {
        const float l = 0.6f + 0.4f * std::max(r, std::max(g, b));
        r = lerpf(r, l, white); g = lerpf(g, l, white); b = lerpf(b, l * 0.97f, white);
    }

    if (P.bubbles > 0.002f && !S.tessera) {      // seeds: trapped round bubbles
        const float cs = 44.0f * P.ds * P.texScale;
        const float gxf = std::floor(px / cs), gyf = std::floor(py / cs);
        const uint32_t ch = sgMix(sgMix((uint32_t)(int)gxf * 7349u, (uint32_t)(int)gyf * 911u), pc.id);
        if (hash1(ch) < P.bubbles * 0.7f) {
            const float bx = (gxf + 0.2f + 0.6f * hash1(ch + 1u)) * cs;
            const float by = (gyf + 0.2f + 0.6f * hash1(ch + 2u)) * cs;
            const float br = (1.2f + 2.6f * hash1(ch + 3u)) * P.ds * std::sqrt(P.texScale);
            const float dx = px - bx, dy = py - by;
            const float t = std::sqrt(dx * dx + dy * dy) / br;
            if (t < 1.25f) {
                const float core = saturate(1.0f - t);
                const float rim = smoothstepf(0.55f, 0.95f, t) * (1.0f - smoothstepf(0.95f, 1.25f, t));
                const float bm = 1.0f + 1.1f * core * core - 0.5f * rim;
                r *= bm; g *= bm; b *= bm;
            }
        }
    }

    if (S.tessera) {
        // An opaque tile: lit from the front, each set at a slightly different
        // angle, with a pillowed edge where it meets the grout.
        const float edge = saturate(1.0f - cm.beyond / (2.5f * P.ds + 0.12f * pc.rad));
        const float nx = pc.tx * 0.3f, ny = pc.ty * 0.3f;
        const float ndl = nx * S.l2x + ny * S.l2y;
        const float lit = 0.62f + 0.55f * ndl - 0.28f * edge * edge;
        float sp = saturate(0.80f + ndl * 0.9f + (mod - 1.0f) * 0.3f);
        sp *= sp; sp *= sp; sp *= sp;
        const float kk = (0.55f + 0.9f * S.room) * lit;
        const float gl = sp * P.sheen * 0.55f;
        rgb[0] = r * kk * S.liR + gl; rgb[1] = g * kk * S.liG + gl; rgb[2] = b * kk * S.liB + gl;
        return;
    }

    if (S.line.w > 0 && P.painted > 0.002f) {    // trace lines, fired on
        const float ln = saturate(sgBil(S.line, sxp, syp) * P.painted * 2.0f);
        r = lerpf(r, P.paintR * r * 2.0f + P.paintR * 0.3f, ln);
        g = lerpf(g, P.paintG * g * 2.0f + P.paintG * 0.3f, ln);
        b = lerpf(b, P.paintB * b * 2.0f + P.paintB * 0.3f, ln);
    }
    if (P.grime > 0.002f) {                      // dirt gathers against the lead
        const float gm = 1.0f - 0.6f * P.grime * smoothstepf(S.grimeW, 0.0f, cm.beyond);
        r *= gm; g *= gm; b *= gm;
    }

    // back light: sky plus the sun's hot spot, diffused by milky glass
    const float dx = px - S.sunPx, dy = py - S.sunPy;
    const float hot = S.sunG / (1.0f + (dx * dx + dy * dy) * S.sunR2);
    const float skyv = S.sky * (1.12f - 0.24f * py / (float)S.h);
    const float L = S.back * (skyv + lerpf(hot, 0.3f * S.sunG, milk * 0.85f));
    float orr = r * S.liR * L, og = g * S.liG * L, ob = b * S.liB * L;
    if (milk > 0.0f) {
        // opal glass scatters: it glows evenly and loses depth of colour
        const float sc = milk * 0.30f * L * (0.5f + 0.5f * std::max(r, std::max(g, b)));
        orr = lerpf(orr, orr * 0.75f + sc * S.liR, milk);
        og = lerpf(og, og * 0.75f + sc * S.liG, milk);
        ob = lerpf(ob, ob * 0.75f + sc * S.liB, milk);
    }
    // room light off the front face, and a soft reflection that differs per piece
    const float lean = saturate(0.5f + ((px - pc.cx) * pc.tx + (py - pc.cy) * pc.ty) * irad * 1.6f
                                + (pc.tx + pc.ty) * 0.5f);
    const float sh = P.sheen * lean * lean * (0.06f + 0.5f * S.room) + milk * S.room * 0.25f;
    rgb[0] = orr + r * S.room * 0.35f + sh;
    rgb[1] = og + g * S.room * 0.35f + sh;
    rgb[2] = ob + b * S.room * 0.35f + sh * 1.04f;
}

// The finished window at one picture point: glass with the came over it.
inline void sgWindow(const SGScene& S, const SGHit& h, float px, float py,
                     float dB, float bnx, float bny, float rgb[3]) {
    SGCame cm;
    sgCame(S, h, px, py, dB, bnx, bny, cm);
    float lead[3] = { 0, 0, 0 };
    if (cm.cov > 0.0f) sgLead(S, cm, px, py, lead);
    if (cm.cov >= 0.999f) { rgb[0] = lead[0]; rgb[1] = lead[1]; rgb[2] = lead[2]; return; }
    sgGlass(S, h, px, py, cm, rgb);
    rgb[0] = lerpf(rgb[0], lead[0], cm.cov);
    rgb[1] = lerpf(rgb[1], lead[1], cm.cov);
    rgb[2] = lerpf(rgb[2], lead[2], cm.cov);
}

inline void sgSpill(const SGScene& S, float px, float py, float rgb[3]) {
    const float x = (px - S.lowOff) * S.invK, y = (py - S.lowOff) * S.invK;
    rgb[0] = sgBil(S.spR, x, y); rgb[1] = sgBil(S.spG, x, y); rgb[2] = sgBil(S.spB, x, y);
}

/* ----------------------------------------------------- flying pieces */

struct SGFly { int a; float depth; V3 O, ex, ey, n; float alpha, dim; };

inline bool sgFlyPose(const SGScene& S, int a, SGFly& f) {
    const StainedGlassParams& P = S.P;
    const SGPiece& pc = S.pc[(size_t)a];
    const float away = 1.0f - pc.home;
    const float h1 = sgRnd(pc.id, 41u), h2 = sgRnd(pc.id, 42u), h3 = sgRnd(pc.id, 43u),
                h4 = sgRnd(pc.id, 44u);
    const float D = P.travel;
    V3 d;
    switch (P.motion) {
    default:
    case SG_MOVE_FLYIN:
        d = V3((h1 - 0.5f) * D * 0.7f * away, (h2 - 0.5f) * D * 0.5f * away,
               -std::min(D * (0.6f + 0.6f * h3), P.cam.dist * 0.82f) * away);
        break;
    case SG_MOVE_FALL:
        d = V3((h1 - 0.5f) * D * 0.25f * away, D * (0.7f + 0.8f * h2) * away * away * 1.3f,
               -D * 0.22f * (0.3f + h3) * away);
        break;
    case SG_MOVE_BURST: {
        float bx = pc.cx - S.P.centreX * (float)S.w, by = pc.cy - S.P.centreY * (float)S.h;
        const float l = std::sqrt(bx * bx + by * by) + 1.0f;
        bx /= l; by /= l;
        d = V3(bx * D * (0.5f + 0.7f * h1) * away, by * D * (0.5f + 0.7f * h1) * away + D * 0.25f * away * away,
               -std::min(D * 0.55f * (0.4f + h3), P.cam.dist * 0.8f) * away);
    } break;
    case SG_MOVE_DRIFT:
        d = V3((h1 - 0.5f) * D * 0.3f * away, (h2 - 0.6f) * D * 0.3f * away, D * (0.8f + 0.8f * h3) * away);
        break;
    }
    const V3 axis = g3Norm(V3(h1 - 0.5f, h2 - 0.5f, (h3 - 0.5f) * 0.5f));
    const float ang = P.tumble * away * (2.2f + 3.5f * h4);
    f.a = a;
    f.ex = g3Rot(V3(1, 0, 0), axis, ang);
    f.ey = g3Rot(V3(0, 1, 0), axis, ang);
    f.n = g3Cross(f.ex, f.ey);
    f.O = V3(S.ctrx + (pc.cx - S.ctrx) * S.scale + d.x,
             S.ctry + (pc.cy - S.ctry) * S.scale + d.y, d.z);
    const P3 ps = g3Project(P.cam, f.O);
    if (!ps.ok) return false;
    f.depth = ps.depth;
    f.alpha = smoothstepf(0.0f, 0.22f, pc.home);
    f.dim = 1.0f - saturate(P.depthFade) * saturate(d.z / std::max(1.0f, D * 1.2f));
    return f.alpha > 0.003f;
}

inline void sgDrawFly(const SGScene& S, const SGFly& f, int w, int h,
                      Plane& R, Plane& G, Plane& B, Plane& A) {
    const CamAE& c = S.P.cam;
    const SGPiece& pc = S.pc[(size_t)f.a];
    const P3 ps = g3Project(c, f.O);
    const float rs = pc.rad * S.scale * ps.scale * 1.05f + 3.0f;
    const int xa = std::max(0, (int)std::floor(ps.x - rs)), xb = std::min(w - 1, (int)std::ceil(ps.x + rs));
    const int ya = std::max(0, (int)std::floor(ps.y - rs)), yb = std::min(h - 1, (int)std::ceil(ps.y + rs));
    if (xa > xb || ya > yb) return;
    const V3 o(c.px, c.py, c.pz);
    const float nDotO = g3Dot(f.n, f.O - o);
    // a turning piece catches the light once per tumble
    const V3 hv = g3Norm(V3(S.l2x * 0.35f, S.l2y * 0.35f, -1.0f));
    float glint = std::fabs(g3Dot(f.n, hv));
    glint = std::pow(glint, 60.0f) * 0.9f * (0.4f + S.P.sheen * 2.0f);
    const float facing = std::fabs(f.n.z);
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float ux = ((float)x - c.cx) / c.dist, vy = ((float)y - c.cy) / c.dist;
            const V3 dir(ux * c.xx + vy * c.yx + c.zx, ux * c.xy + vy * c.yy + c.zy,
                         ux * c.xz + vy * c.yz + c.zz);
            const float den = g3Dot(f.n, dir);
            if (std::fabs(den) < 1e-5f) continue;
            const float t = nDotO / den;
            if (t <= 0.0f) continue;
            const V3 rel = o + dir * t - f.O;
            const float px = pc.cx + g3Dot(rel, f.ex) * S.invScale;
            const float py = pc.cy + g3Dot(rel, f.ey) * S.invScale;
            SGHit hh;
            sgEdgesOf(S, f.a, px, py, hh);
            if (hh.d1 < -0.5f) continue;
            float bnx, bny;
            const float dB = sgShape(S, px, py, bnx, bny);
            if (dB < -0.5f) continue;
            const float cov = saturate(hh.d1 + 0.5f) * saturate(dB + 0.5f) * f.alpha;
            hh.d1 = std::max(0.0f, hh.d1);
            float rgb[3];
            sgWindow(S, hh, px, py, dB, bnx, bny, rgb);
            const float lk = (0.5f + 0.5f * facing) * f.dim;
            const size_t i = (size_t)y * w + x;
            R.v[i] = (rgb[0] * lk + glint) * cov + R.v[i] * (1.0f - cov);
            G.v[i] = (rgb[1] * lk + glint) * cov + G.v[i] * (1.0f - cov);
            B.v[i] = (rgb[2] * lk + glint) * cov + B.v[i] * (1.0f - cov);
            A.v[i] = cov + A.v[i] * (1.0f - cov);
        }
    }
}

/* ---------------------------------------------------------------- render */

/*
 * Fills premultiplied R, G, B, A (w x h, same size as the layer). Alpha is 0
 * wherever there is no glass: missing pieces, a transparent source, and the
 * surround when the room is switched off.
 */
inline void renderStainedGlass(const StainedGlassParams& Presolved, const Img& src,
                               const Img& layoutSrc, int w, int h,
                               Plane& R, Plane& G, Plane& B, Plane& A) {
    R.init(w, h); G.init(w, h); B.init(w, h); A.init(w, h);
    if (w < 4 || h < 4 || !src.base) return;
    SGScene S;
    sgBuild(S, Presolved, src, layoutSrc, w, h);
    const StainedGlassParams& P = S.P;
    const CamAE& c = P.cam;

    std::vector<SGFly> back, front;
    if (S.anyMoving) {
        for (int a = 0; a < (int)S.pc.size(); ++a) {
            const SGPiece& pc = S.pc[(size_t)a];
            if (pc.present < 0.5f || pc.home >= 0.9995f || pc.home <= 0.0005f) continue;
            SGFly f;
            if (!sgFlyPose(S, a, f)) continue;
            (f.O.z > 0.0f ? back : front).push_back(f);
        }
        auto farFirst = [](const SGFly& a, const SGFly& b) {
            return a.depth != b.depth ? a.depth > b.depth : a.a < b.a;
        };
        std::sort(back.begin(), back.end(), farFirst);
        std::sort(front.begin(), front.end(), farFirst);
        for (const SGFly& f : back) sgDrawFly(S, f, w, h, R, G, B, A);
    }

    const bool neutral = !c.hasCamera;
    const bool flatFull = neutral && P.windowScale >= 0.9999f;
    const float wallK = 0.35f + 1.6f * S.room;
    const float cdepth = S.tessera ? 0.0f : P.cameDepth;

    #pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        float* rr = R.row(y); float* gr = G.row(y); float* br = B.row(y); float* ar = A.row(y);
        for (int x = 0; x < w; ++x) {
            float u = (float)x, v = (float)y;       // window-plane point
            float ug = u, vg = v;                    // the glass, set back in the came
            float us = u, vs = v;                    // half way down the came wall
            bool onFloor = false, hitWall = true;
            float fx = 0, fz = 0;
            if (!neutral) {
                const float ux = ((float)x - c.cx) / c.dist, vy = ((float)y - c.cy) / c.dist;
                const float dx = ux * c.xx + vy * c.yx + c.zx;
                const float dy = ux * c.xy + vy * c.yy + c.zy;
                const float dz = ux * c.xz + vy * c.yz + c.zz;
                if (P.room && dy > 1e-5f && c.py < S.floorY) {
                    const float tf = (S.floorY - c.py) / dy;
                    const float zf = c.pz + tf * dz;
                    if (zf < 0.0f) { onFloor = true; fx = c.px + tf * dx; fz = zf; }
                }
                if (!onFloor) {
                    if (dz > 1e-5f && c.pz < 0.0f) {
                        const float t0 = -c.pz / dz;
                        u = c.px + t0 * dx; v = c.py + t0 * dy;
                        // The glass sits back in the came. Its shift is measured
                        // against the rest view so a parked camera is an exact no-op.
                        ug = u + cdepth * 0.5f * (dx / dz - (u - c.cx) / c.dist);
                        vg = v + cdepth * 0.5f * (dy / dz - (v - c.cy) / c.dist);
                        us = 0.5f * (u + ug); vs = 0.5f * (v + vg);
                    } else hitWall = false;
                }
            } else if (P.room && !flatFull) {
                // a level neutral camera can still see the floor once the window
                // is scaled down inside the frame
                const float vy = ((float)y - c.cy) / c.dist;
                if (vy > 1e-5f && c.py < S.floorY) {
                    const float tf = (S.floorY - c.py) / vy;
                    const float zf = c.pz + tf;
                    if (zf < 0.0f) { onFloor = true; fx = c.px + tf * ((float)x - c.cx) / c.dist; fz = zf; }
                }
            }

            if (onFloor) {
                // trace the sunlight back up through the glass
                const float wx = fx + S.lx * fz, wy = S.floorY + S.ly * fz;
                const float px = S.ctrx + (wx - S.ctrx) * S.invScale;
                const float py = S.ctry + (wy - S.ctry) * S.invScale;
                float sp[3] = { 0, 0, 0 }, nx, ny;
                if (sgShape(S, px, py, nx, ny) > 0.0f) sgSpill(S, px, py, sp);
                const float fade = 1.0f / (1.0f + (fz * fz) / (1.6e6f * P.ds * P.ds));
                const float flag = 220.0f * P.ds;
                const float jx = std::fabs(fractf(fx / flag) - 0.5f), jz = std::fabs(fractf(fz / flag + 0.5f * std::floor(fx / flag)) - 0.5f);
                const float joint = 1.0f - 0.35f * smoothstepf(0.47f, 0.5f, std::max(jx, jz));
                const float stone = (0.8f + 0.4f * S.noise.at(fx * 0.9f * S.texF, fz * 0.9f * S.texF)) * joint;
                const float dfade = 1.0f - saturate(P.depthFade) * saturate(-fz / std::max(1.0f, c.dist));
                const float sk = P.spill * 2.4f * fade;
                rr[x] = (P.wallR * 1.25f * stone * wallK + stone * sp[0] * sk) * dfade;
                gr[x] = (P.wallG * 1.25f * stone * wallK + stone * sp[1] * sk) * dfade;
                br[x] = (P.wallB * 1.25f * stone * wallK + stone * sp[2] * sk) * dfade;
                ar[x] = 1.0f;
                continue;
            }
            if (!hitWall) continue;

            const float px = flatFull ? u : S.ctrx + (u - S.ctrx) * S.invScale;
            const float py = flatFull ? v : S.ctry + (v - S.ctry) * S.invScale;
            float bnx, bny;
            const float dB = sgShape(S, px, py, bnx, bny);
            const float wcov = saturate(dB + 0.5f);
            float wall[3] = { 0, 0, 0 };
            if (wcov < 1.0f && P.room) {
                // stone, with the window's colour glowing onto the reveal
                float sp[3];
                sgSpill(S, clampf(px, 0.0f, (float)w - 1.0f), clampf(py, 0.0f, (float)h - 1.0f), sp);
                const float fall = P.spill * 0.55f * std::exp(dB / (70.0f * P.ds));
                const float stone = 0.75f + 0.5f * S.noise.at(u * 0.8f * S.texF + 5.0f, v * 0.8f * S.texF);
                wall[0] = P.wallR * stone * wallK + sp[0] * fall * stone;
                wall[1] = P.wallG * stone * wallK + sp[1] * fall * stone;
                wall[2] = P.wallB * stone * wallK + sp[2] * fall * stone;
            }
            if (wcov <= 0.0f) {
                if (P.room) { rr[x] = wall[0]; gr[x] = wall[1]; br[x] = wall[2]; ar[x] = 1.0f; }
                continue;
            }

            SGHit hit;
            sgLocate(S, px, py, hit);
            const SGPiece& pc = S.pc[(size_t)hit.a];
            const bool seated = pc.present > 0.5f && pc.home >= 0.9995f;
            float rgb[3] = { 0, 0, 0 };
            float cov = 0.0f;
            if (neutral || cdepth < 0.05f) {
                if (seated) { sgWindow(S, hit, px, py, dB, bnx, bny, rgb); cov = 1.0f; }
            } else {
                // The came stands proud of the glass. Looking along it you see
                // its top face, then its wall, then the glass set back behind.
                SGCame top;
                float lead[3] = { 0, 0, 0 };
                if (seated) { sgCame(S, hit, px, py, dB, bnx, bny, top); if (top.cov > 0.0f) sgLead(S, top, px, py, lead); }
                else top.cov = 0.0f;
                float under[3] = { 0, 0, 0 };
                float ucov = 0.0f;
                if (top.cov < 0.999f) {
                    const float gx = S.ctrx + (ug - S.ctrx) * S.invScale, gy = S.ctry + (vg - S.ctry) * S.invScale;
                    const float sx = S.ctrx + (us - S.ctrx) * S.invScale, sy = S.ctry + (vs - S.ctry) * S.invScale;
                    float n1, n2;
                    SGHit hs, hg;
                    SGCame cs, cg;
                    const float dS = sgShape(S, sx, sy, n1, n2);
                    sgLocate(S, sx, sy, hs);
                    const SGPiece& ps = S.pc[(size_t)hs.a];
                    float wallc = 0.0f;
                    if (ps.present > 0.5f && ps.home >= 0.9995f && dS > -0.5f) {
                        sgCame(S, hs, sx, sy, std::max(0.0f, dS), n1, n2, cs);
                        wallc = cs.cov;
                    }
                    const float dG = sgShape(S, gx, gy, n1, n2);
                    sgLocate(S, gx, gy, hg);
                    const SGPiece& pg = S.pc[(size_t)hg.a];
                    if (pg.present > 0.5f && pg.home >= 0.9995f && dG > -0.5f) {
                        sgCame(S, hg, gx, gy, std::max(0.0f, dG), n1, n2, cg);
                        sgGlass(S, hg, gx, gy, cg, under);
                        wallc = std::max(wallc, cg.cov);
                        ucov = 1.0f;
                    }
                    // only the part of the wall the top face does not already hide
                    wallc = saturate((wallc - top.cov) / std::max(1e-3f, 1.0f - top.cov));
                    const float dk = 0.16f * S.leadLight;
                    under[0] = lerpf(under[0], P.cameR * dk, wallc);
                    under[1] = lerpf(under[1], P.cameG * dk, wallc);
                    under[2] = lerpf(under[2], P.cameB * dk, wallc);
                    ucov = std::max(ucov, wallc);
                }
                rgb[0] = lerpf(under[0] * ucov, lead[0], top.cov);
                rgb[1] = lerpf(under[1] * ucov, lead[1], top.cov);
                rgb[2] = lerpf(under[2] * ucov, lead[2], top.cov);
                cov = lerpf(ucov, 1.0f, top.cov);
            }

            if (P.room) {
                // the opening is cut through the wall; an empty seat shows what is behind
                const float a0 = cov * wcov;
                const float keep = wcov * (1.0f - cov);        // hole: leave what was drawn behind
                rr[x] = rgb[0] * wcov + wall[0] * (1.0f - wcov) + rr[x] * keep;
                gr[x] = rgb[1] * wcov + wall[1] * (1.0f - wcov) + gr[x] * keep;
                br[x] = rgb[2] * wcov + wall[2] * (1.0f - wcov) + br[x] * keep;
                ar[x] = a0 + (1.0f - wcov) + ar[x] * keep;
            } else {
                const float a0 = cov * wcov;
                rr[x] = rgb[0] * wcov + rr[x] * (1.0f - a0);
                gr[x] = rgb[1] * wcov + gr[x] * (1.0f - a0);
                br[x] = rgb[2] * wcov + br[x] * (1.0f - a0);
                ar[x] = a0 + ar[x] * (1.0f - a0);
            }
        }
    }

    for (const SGFly& f : front) sgDrawFly(S, f, w, h, R, G, B, A);

    /* ---- bloom and rays, at low resolution in screen space ---- */
    const int k = S.k, lw = S.lw, lh = S.lh;
    const bool wantGlow = P.glow > 0.004f && P.glowRadius >= 0.5f;
    const bool wantRays = P.rays > 0.004f && !S.tessera;
    if (wantGlow || wantRays) {
        Plane br0, bg0, bb0;
        br0.init(lw, lh); bg0.init(lw, lh); bb0.init(lw, lh);
        const float thr = P.glowThresh, ik = 1.0f / std::max(0.05f, 1.0f - thr);
        for (int ly = 0; ly < lh; ++ly) {
            const int y1 = std::min(h, (ly + 1) * k);
            for (int lx = 0; lx < lw; ++lx) {
                const int x1 = std::min(w, (lx + 1) * k);
                float sr = 0, sg = 0, sb = 0; int n = 0;
                for (int y = ly * k; y < y1; ++y) {
                    const float* r0 = R.row(y); const float* g0 = G.row(y); const float* b0 = B.row(y);
                    for (int x = lx * k; x < x1; ++x) {
                        const float l = 0.299f * r0[x] + 0.587f * g0[x] + 0.114f * b0[x];
                        const float wgt = saturate((l - thr) * ik);
                        sr += r0[x] * wgt; sg += g0[x] * wgt; sb += b0[x] * wgt; ++n;
                    }
                }
                const float inv = n ? 1.0f / (float)n : 0.0f;
                br0.at(lx, ly) = std::min(4.0f, sr * inv); bg0.at(lx, ly) = std::min(4.0f, sg * inv);
                bb0.at(lx, ly) = std::min(4.0f, sb * inv);
            }
        }
        Plane ar0, ag0, ab0;                    // what gets added back
        ar0.init(lw, lh); ag0.init(lw, lh); ab0.init(lw, lh);
        if (wantRays) {
            const P3 ss = g3Project(c, S.sunWorld);
            if (ss.ok) {
                const float sx = ss.x / (float)k, sy = ss.y / (float)k;
                Plane t1r = br0, t1g = bg0, t1b = bb0;
                blurPlane(t1r, 1.2f); blurPlane(t1g, 1.2f); blurPlane(t1b, 1.2f);
                Plane t2r, t2g, t2b;
                // Two passes of a few taps toward the sun: the second works at a
                // sixth of the reach, so together they behave like 36 taps.
                const float reach = clampf(P.rayLength, 0.02f, 1.0f) * 0.85f;
                for (int pass = 0; pass < 2; ++pass) {
                    const float span = pass == 0 ? reach : reach / 6.0f;
                    const Plane& sr = pass == 0 ? t1r : t2r; const Plane& sgp = pass == 0 ? t1g : t2g;
                    const Plane& sb = pass == 0 ? t1b : t2b;
                    Plane& dr = pass == 0 ? t2r : ar0; Plane& dg = pass == 0 ? t2g : ag0;
                    Plane& db = pass == 0 ? t2b : ab0;
                    dr.init(lw, lh); dg.init(lw, lh); db.init(lw, lh);
                    for (int y = 0; y < lh; ++y)
                        for (int x = 0; x < lw; ++x) {
                            float accR = 0, accG = 0, accB = 0, wsum = 0;
                            for (int i = 0; i < 6; ++i) {
                                const float f = span * (float)i / 6.0f;
                                const int qx = std::min(lw - 1, std::max(0, (int)((float)x + (sx - (float)x) * f + 0.5f)));
                                const int qy = std::min(lh - 1, std::max(0, (int)((float)y + (sy - (float)y) * f + 0.5f)));
                                const float wgt = 1.0f - (float)i / 7.5f;
                                accR += sr.at(qx, qy) * wgt; accG += sgp.at(qx, qy) * wgt; accB += sb.at(qx, qy) * wgt;
                                wsum += wgt;
                            }
                            dr.at(x, y) = accR / wsum; dg.at(x, y) = accG / wsum; db.at(x, y) = accB / wsum;
                        }
                }
                const float rk = P.rays * 1.5f;
                for (size_t i = 0; i < ar0.v.size(); ++i) { ar0.v[i] *= rk; ag0.v[i] *= rk; ab0.v[i] *= rk; }
            }
        }
        if (wantGlow) {
            const float sg = std::max(0.6f, P.glowRadius / (float)k);
            blurPlane(br0, sg); blurPlane(bg0, sg); blurPlane(bb0, sg);
            const float gk = P.glow * 1.1f;
            for (size_t i = 0; i < ar0.v.size(); ++i) {
                ar0.v[i] += br0.v[i] * gk; ag0.v[i] += bg0.v[i] * gk; ab0.v[i] += bb0.v[i] * gk;
            }
        }
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            float* rr = R.row(y); float* gr = G.row(y); float* br = B.row(y); float* ar = A.row(y);
            const float fy = ((float)y - S.lowOff) * S.invK;
            for (int x = 0; x < w; ++x) {
                const float fxx = ((float)x - S.lowOff) * S.invK;
                const float ar1 = sgBil(ar0, fxx, fy), ag1 = sgBil(ag0, fxx, fy), ab1 = sgBil(ab0, fxx, fy);
                rr[x] += ar1; gr[x] += ag1; br[x] += ab1;
                const float l = saturate(0.4f * (ar1 + ag1 + ab1));
                ar[x] = 1.0f - (1.0f - saturate(ar[x])) * (1.0f - l);
            }
        }
    }

    /* ---- dust in the light, in front of the glass ---- */
    const int motes = S.tessera ? 0 : std::min(600, (int)(P.motes + 0.5f));
    if (motes > 0 && P.moteSize > 0.05f) {
        const float zR = std::min(1500.0f * P.ds, c.dist * 0.7f);
        const float boxH = (float)h * 1.1f;
        for (int i = 0; i < motes; ++i) {
            const uint32_t id = sgMix(P.seed + 0xD057u, (uint32_t)i);
            const float h1 = sgRnd(id, 1u), h2 = sgRnd(id, 2u), h3 = sgRnd(id, 3u),
                        h4 = sgRnd(id, 4u), h5 = sgRnd(id, 5u), h6 = sgRnd(id, 6u);
            const float dr = P.moteDrift;
            float my = h2 * boxH - P.time * (5.0f + 14.0f * h4) * P.ds * dr;
            my = my - std::floor(my / boxH) * boxH - 0.05f * (float)h;
            const float mx = (-0.1f + 1.2f * h1) * (float)w
                           + std::sin(P.time * (0.25f + 0.5f * h5) + 6.283f * h6) * 30.0f * P.ds * dr;
            const float mz = -(30.0f * P.ds + h3 * zR)
                           + std::cos(P.time * (0.2f + 0.4f * h6) + 6.283f * h5) * 24.0f * P.ds * dr;
            // the light that reaches this mote came through one spot of glass
            const float wx = mx + S.lx * mz, wy = my + S.ly * mz;
            const float px = S.ctrx + (wx - S.ctrx) * S.invScale, py = S.ctry + (wy - S.ctry) * S.invScale;
            float sp[3] = { 0, 0, 0 }, nx, ny;
            if (sgShape(S, px, py, nx, ny) > 0.0f) sgSpill(S, px, py, sp);
            const float lum = sp[0] + sp[1] + sp[2];
            if (lum < 0.02f) continue;
            const float blur = 1.0f + 1.1f * std::fabs(-mz / zR - 0.35f);
            const float tw = 0.55f + 0.45f * std::sin(P.time * (1.2f + 2.5f * h4) + 6.283f * h3);
            const float al = saturate(0.8f * tw / (blur * blur));
            g3Dot3D(R, G, B, A, w, h, c, V3(mx, my, mz), P.moteSize * (0.5f + h5) * blur,
                    0.35f, (0.25f + sp[0]) * 1.3f, (0.25f + sp[1]) * 1.3f, (0.22f + sp[2]) * 1.3f, al);
        }
    }
}

} // namespace ztfx

#endif // ZTFX_STAINEDGLASS_H
