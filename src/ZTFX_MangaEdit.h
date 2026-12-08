/*
 * ZTFX_MangaEdit.h -- all visual logic for ZT Manga Edit.
 *
 * One effect that takes a manga panel (ink on paper, or a cutout with alpha)
 * and builds the finished "manga edit" shot around it, in the order an editor
 * stacks it by hand:
 *
 *   subject matte (paper key) -> tone (duotone / tritone) -> backdrop behind
 *   the subject -> 2.5D camera (far / subject / near planes) -> backlight and
 *   light wrap -> foreground occluder -> focus falloff -> light pass (rays,
 *   anamorphic streak, rainbow ghost, light shafts) -> energy FX (fire,
 *   lightning, fire bolts, neon outline, explosion, glow orb) -> impact
 *   frames -> overlays (pseudo text, ink mass, halftone, paper grain) ->
 *   particles -> finish (bloom, diffusion, grade, vignette, fringe, grain,
 *   letterbox) -> transition in / out.
 *
 * The 23 Shot Looks are the treatments measured off the reference edit
 * (a 31 s fan edit, 28 shots); see MANGA_EDIT_GUIDE.md
 * for the shot table. Everything here is procedural: no footage, no fonts,
 * no artwork is embedded. Text overlays are pseudo-glyph strokes that read as
 * print at overlay size; real text can be supplied through the Text Layer.
 *
 * Lives in a header so tests/mangaedit_preview.cpp renders the identical code.
 */
#pragma once

#include "ZTFX_Common.h"

namespace ztfx {
namespace medit {

struct Rgb { float r, g, b; };
inline Rgb rgb(float r, float g, float b) { Rgb c; c.r = r; c.g = g; c.b = b; return c; }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline Rgb mixc(Rgb a, Rgb b, float t) { return rgb(mixf(a.r, b.r, t), mixf(a.g, b.g, t), mixf(a.b, b.b, t)); }
inline Rgb mulc(Rgb a, float k) { return rgb(a.r * k, a.g * k, a.b * k); }
inline float lum(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }
inline float lumc(Rgb c) { return lum(c.r, c.g, c.b); }
inline float fin(float v) { return (v == v && v > -1e18f && v < 1e18f) ? v : 0.0f; }

enum { KEY_AUTO = 1, KEY_PAPER, KEY_ALPHA, KEY_LAYER, KEY_NONE };
enum { TONE_OFF = 0, TONE_DUO, TONE_TRI };
enum { BD_NONE = 0, BD_GRADIENT, BD_CLOUD, BD_GLOW, BD_VOID, BD_FLOWERS, BD_DUSK, BD_LAYER };
enum { CAM_NONE = 0, CAM_PUSH, CAM_PULL, CAM_LEFT, CAM_RIGHT, CAM_RISE, CAM_SINK, CAM_SWAY };
enum { FG_NONE = 0, FG_CANOPY, FG_FOLIAGE, FG_TRUNK, FG_FLOWERS, FG_LAYER };
enum { FX_NONE = 0, FX_FIRE, FX_LIGHTNING, FX_FIREBOLTS, FX_NEON, FX_EXPLOSION, FX_ORB };
enum { IMP_NONE = 0, IMP_BW, IMP_RED, IMP_INVERT };
enum { TXT_NONE = 0, TXT_PARAGRAPH, TXT_NEWSPRINT, TXT_VERTICAL, TXT_LAYER };
enum { PT_NONE = 0, PT_DUST, PT_EMBERS, PT_PETALS, PT_DEBRIS };
enum { TR_NONE = 0, TR_WHITE, TR_BLACK, TR_WHIP, TR_ZOOM, TR_INK };
enum { OUT_FINAL = 1, OUT_MATTE, OUT_TONED, OUT_BACKDROP, OUT_PLANES, OUT_LIGHT, OUT_FX, OUT_PREFINISH };

enum {
    LOOK_CUSTOM = 1, LOOK_BACKLIT, LOOK_BLUE_MEADOW, LOOK_INFERNO, LOOK_PAPER_MEMORY,
    LOOK_FLOWER_RUSH, LOOK_SUMMER_SKY, LOOK_COLD_CLOSE, LOOK_IMPACT_CUT, LOOK_CRIMSON_NEON,
    LOOK_FLAME_BOLTS, LOOK_BLOOD_FLARE, LOOK_DETONATION, LOOK_RED_STORM, LOOK_BRICK_SHAFTS,
    LOOK_SEPIA_INK, LOOK_NEWSPRINT_GHOST, LOOK_INK_MASS, LOOK_RED_ORB, LOOK_DARK_THRONE,
    LOOK_WHITE_DOORWAY, LOOK_HIGHKEY, LOOK_FLOWER_GRAVE, LOOK_LAVENDER, LOOK_COUNT_PLUS1
};

struct Params {
    // system
    int   output = OUT_FINAL;
    float mix = 1.0f;
    float time = 0.0f;        // seconds since the shot start
    float length = 1.5f;      // shot length in seconds
    uint32_t seed = 7;

    // subject
    int   keyMode = KEY_AUTO;
    float paperWhite = 0.82f;
    float keySoft = 1.2f;     // px @1080
    float choke = 0.0f;       // px @1080, + shrinks

    // tone
    int   toneMode = TONE_OFF;
    float toneAmt = 0.0f;
    Rgb   shColor = rgb(0.03f, 0.05f, 0.09f);
    Rgb   midColor = rgb(0.45f, 0.52f, 0.60f);
    Rgb   hiColor = rgb(1.0f, 1.0f, 1.0f);
    float inkBlack = 0.0f;
    float keepColor = 0.0f;

    // backdrop
    int   bdMode = BD_NONE;
    Rgb   bdTop = rgb(0.35f, 0.62f, 0.85f);
    Rgb   bdBot = rgb(0.92f, 0.97f, 1.0f);
    float bdHorizon = 0.62f;
    float bdDetail = 0.6f;
    float bdBlur = 6.0f;      // px @1080
    float bdExposure = 0.0f;

    // camera
    int   camMove = CAM_NONE;
    float camAmt = 1.0f;
    float camPar = 1.0f;
    float shake = 0.0f;
    float shakeSpeed = 1.0f;
    float roll = 0.0f;        // degrees, static

    // focus
    float defocus = 0.0f;
    float focusY = 0.5f;
    float focusRange = 0.35f;

    // foreground
    int   fgMode = FG_NONE;
    float fgAmt = 0.0f;
    Rgb   fgColor = rgb(0.02f, 0.04f, 0.07f);
    float fgScale = 1.0f;
    float fgBlur = 1.0f;

    // light
    float lx = 0.62f, ly = 0.30f;
    Rgb   lightColor = rgb(1.0f, 1.0f, 1.0f);
    float backlight = 0.0f;
    float wrap = 0.0f;
    float rays = 0.0f;
    float rayLen = 1.0f;
    float streak = 0.0f;
    float streakLen = 1.0f;
    Rgb   streakColor = rgb(0.45f, 0.62f, 1.0f);
    float ghost = 0.0f;
    float shafts = 0.0f;
    float shaftAngle = -0.45f;   // radians
    Rgb   shaftColor = rgb(1.0f, 0.35f, 0.35f);

    // energy fx
    int   fxMode = FX_NONE;
    float fxAmt = 0.0f;
    Rgb   fxA = rgb(1.0f, 0.55f, 0.10f);
    Rgb   fxB = rgb(0.75f, 0.10f, 0.03f);
    float fxScale = 1.0f;
    float fxSpeed = 1.0f;

    // impact frames
    int   impMode = IMP_NONE;
    float impTime = 0.0f;
    float impFrames = 2.0f;
    float impThresh = 0.5f;
    float fps = 24.0f;

    // overlays
    int   textMode = TXT_NONE;
    float textAmt = 0.0f;
    float textScale = 1.0f;
    int   textSide = 0;       // 0 full, 1 left, 2 right
    float inkMass = 0.0f;
    float halftone = 0.0f;
    float paperGrain = 0.0f;

    // particles
    int   ptMode = PT_NONE;
    float ptAmt = 0.0f;
    float ptCount = 1.0f;
    float ptSize = 1.0f;
    Rgb   ptColor = rgb(1.0f, 1.0f, 1.0f);

    // transition
    int   trIn = TR_NONE;
    float trInDur = 0.25f;
    int   trOut = TR_NONE;
    float trOutDur = 0.2f;

    // finish
    float bloom = 0.0f;
    float bloomRadius = 1.0f;
    float diffusion = 0.0f;
    float exposure = 0.0f;
    float contrast = 0.0f;
    float saturation = 0.0f;
    float vignette = 0.0f;
    Rgb   vigColor = rgb(0.0f, 0.0f, 0.0f);
    float fringe = 0.0f;
    float grain = 0.0f;
    float letterbox = 0.0f;
};

// Fields that scale with Look Strength. Modes, colours and sizes are taken
// from the look whole; amounts interpolate from the neutral base.
#define ZT_ME_AMOUNTS(X) \
    X(toneAmt) X(inkBlack) X(keepColor) X(bdExposure) X(shake) X(defocus) X(fgAmt) \
    X(backlight) X(wrap) X(rays) X(streak) X(ghost) X(shafts) X(fxAmt) X(textAmt) \
    X(inkMass) X(halftone) X(paperGrain) X(ptAmt) X(bloom) X(diffusion) X(exposure) \
    X(contrast) X(saturation) X(vignette) X(fringe) X(grain) X(letterbox)

inline void lookInto(Params& p, int which) {
    switch (which) {
    case LOOK_BACKLIT:            // shot 1: dark figure against a blown-out sky
        p.toneMode = TONE_DUO; p.toneAmt = 1.0f; p.inkBlack = 0.25f;
        p.shColor = rgb(0.03f, 0.05f, 0.09f); p.hiColor = rgb(0.93f, 0.95f, 1.0f);
        p.bdMode = BD_GLOW; p.bdTop = rgb(1, 1, 1); p.bdBot = rgb(0.80f, 0.88f, 0.98f); p.bdBlur = 30;
        p.fgMode = FG_CANOPY; p.fgAmt = 1.0f; p.fgColor = rgb(0.02f, 0.04f, 0.07f);
        p.backlight = 0.7f; p.wrap = 0.6f; p.rays = 0.55f; p.streak = 0.15f;
        p.ptMode = PT_DUST; p.ptAmt = 0.6f; p.camMove = CAM_PUSH; p.defocus = 0.25f;
        p.bloom = 0.45f; p.diffusion = 0.3f; p.vignette = 0.45f; p.vigColor = rgb(0.01f, 0.03f, 0.07f);
        p.grain = 0.04f; p.trIn = TR_WHITE; break;
    case LOOK_BLUE_MEADOW:        // shot 2: teal day scene, defocused bush, thin blue streak
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.02f, 0.07f, 0.12f); p.midColor = rgb(0.25f, 0.48f, 0.60f); p.hiColor = rgb(0.90f, 0.97f, 1.0f);
        p.bdMode = BD_CLOUD; p.bdTop = rgb(0.35f, 0.62f, 0.85f); p.bdBot = rgb(0.92f, 0.97f, 1.0f);
        p.fgMode = FG_FOLIAGE; p.fgAmt = 1.0f; p.fgColor = rgb(0.01f, 0.04f, 0.07f);
        p.streak = 0.35f; p.streakColor = rgb(0.40f, 0.60f, 1.0f); p.rays = 0.3f;
        p.ptMode = PT_DUST; p.ptAmt = 0.5f; p.camMove = CAM_RIGHT;
        p.defocus = 0.35f; p.focusY = 0.6f; p.bloom = 0.4f; p.fringe = 0.6f; p.vignette = 0.3f;
        p.vigColor = rgb(0.0f, 0.03f, 0.06f); p.trIn = TR_WHITE; break;
    case LOOK_INFERNO:            // shot 3: fire plates, red anamorphic streak, embers
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.05f, 0.03f, 0.06f); p.midColor = rgb(0.42f, 0.33f, 0.30f); p.hiColor = rgb(1.0f, 0.88f, 0.72f);
        p.bdMode = BD_VOID; p.bdTop = rgb(0.10f, 0.07f, 0.10f); p.bdBot = rgb(0.25f, 0.10f, 0.05f);
        p.fxMode = FX_FIRE; p.fxAmt = 0.9f; p.fxA = rgb(1.0f, 0.60f, 0.12f); p.fxB = rgb(0.90f, 0.24f, 0.03f);
        p.streak = 0.8f; p.streakColor = rgb(1.0f, 0.25f, 0.08f); p.backlight = 0.3f;
        p.lightColor = rgb(1.0f, 0.75f, 0.45f);
        p.ptMode = PT_EMBERS; p.ptAmt = 0.8f; p.ptColor = rgb(1.0f, 0.55f, 0.15f);
        p.camMove = CAM_PUSH; p.shake = 0.25f; p.bloom = 0.6f; p.vignette = 0.45f; p.contrast = 0.15f;
        p.trIn = TR_WHITE; break;
    case LOOK_PAPER_MEMORY:       // shot 4: white paper, text block, faint figure
        p.toneMode = TONE_DUO; p.toneAmt = 0.9f;
        p.shColor = rgb(0.12f, 0.13f, 0.16f); p.hiColor = rgb(1, 1, 1);
        p.textMode = TXT_PARAGRAPH; p.textAmt = 0.7f; p.textSide = 1;
        p.diffusion = 0.5f; p.exposure = 0.25f; p.grain = 0.03f; p.paperGrain = 0.3f;
        p.camMove = CAM_LEFT; p.trOut = TR_INK; break;
    case LOOK_FLOWER_RUSH:        // shot 5: white-out zoom blur into a flower field
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.05f, 0.16f, 0.25f); p.midColor = rgb(0.42f, 0.60f, 0.70f); p.hiColor = rgb(0.96f, 1.0f, 1.0f);
        p.bdMode = BD_FLOWERS; p.bdTop = rgb(0.95f, 0.97f, 1.0f); p.bdBot = rgb(0.80f, 0.32f, 0.70f); p.bdBlur = 3;
        p.trIn = TR_ZOOM; p.trInDur = 0.5f; p.camMove = CAM_PUSH; p.camAmt = 1.6f;
        p.bloom = 0.7f; p.diffusion = 0.5f; p.exposure = 0.3f; p.saturation = 0.25f;
        p.defocus = 0.5f; p.focusY = 0.45f; break;
    case LOOK_SUMMER_SKY:         // shot 6: vivid cloud sky, purple flowers in front
        p.toneMode = TONE_TRI; p.toneAmt = 0.9f; p.keepColor = 0.8f;
        p.shColor = rgb(0.10f, 0.12f, 0.28f); p.midColor = rgb(0.55f, 0.62f, 0.85f); p.hiColor = rgb(1, 1, 1);
        p.bdMode = BD_CLOUD; p.bdTop = rgb(0.20f, 0.50f, 0.95f); p.bdBot = rgb(0.85f, 0.93f, 1.0f); p.bdDetail = 0.9f;
        p.fgMode = FG_FLOWERS; p.fgAmt = 0.9f; p.fgColor = rgb(0.45f, 0.25f, 0.70f);
        p.camMove = CAM_PUSH; p.bloom = 0.5f; p.saturation = 0.3f; p.rays = 0.25f; p.fringe = 0.3f; break;
    case LOOK_COLD_CLOSE:         // shots 7 / 24: blue-white close-up with sparkles
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.03f, 0.07f, 0.14f); p.midColor = rgb(0.45f, 0.60f, 0.72f); p.hiColor = rgb(0.96f, 0.99f, 1.0f);
        p.bdMode = BD_GRADIENT; p.bdTop = rgb(0.75f, 0.86f, 0.95f); p.bdBot = rgb(0.97f, 0.99f, 1.0f);
        p.ptMode = PT_DUST; p.ptAmt = 0.5f; p.camMove = CAM_LEFT;
        p.bloom = 0.4f; p.diffusion = 0.35f; p.vignette = 0.35f; p.vigColor = rgb(0.02f, 0.06f, 0.12f);
        p.streak = 0.2f; break;
    case LOOK_IMPACT_CUT:         // shots 8 / 10: one or two posterized frames
        p.toneMode = TONE_DUO; p.toneAmt = 1.0f; p.shColor = rgb(0, 0, 0); p.hiColor = rgb(1, 1, 1);
        p.impMode = IMP_BW; p.impTime = 0.0f; p.impFrames = 9999.0f;
        p.fringe = 1.2f; p.shake = 0.6f; break;
    case LOOK_CRIMSON_NEON:       // shot 9: red glowing outline and arcs on black
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0, 0, 0); p.midColor = rgb(0.35f, 0.08f, 0.06f); p.hiColor = rgb(1.0f, 0.92f, 0.88f);
        p.bdMode = BD_VOID; p.bdTop = rgb(0.10f, 0.02f, 0.02f); p.bdBot = rgb(0.20f, 0.04f, 0.03f);
        p.fxMode = FX_NEON; p.fxAmt = 1.0f; p.fxA = rgb(1.0f, 0.15f, 0.08f); p.fxB = rgb(0.6f, 0.02f, 0.02f);
        p.vignette = 0.6f; p.bloom = 0.6f; p.shake = 0.35f; p.fringe = 0.8f; p.halftone = 0.2f; break;
    case LOOK_FLAME_BOLTS:        // shot 11: thick orange bolts over a desaturated figure
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.08f, 0.06f, 0.05f); p.midColor = rgb(0.50f, 0.42f, 0.34f); p.hiColor = rgb(0.95f, 0.88f, 0.75f);
        p.bdMode = BD_VOID; p.bdTop = rgb(0.28f, 0.25f, 0.24f); p.bdBot = rgb(0.45f, 0.30f, 0.18f);
        p.fxMode = FX_FIREBOLTS; p.fxAmt = 1.0f; p.fxA = rgb(1.0f, 0.75f, 0.15f); p.fxB = rgb(0.9f, 0.15f, 0.05f);
        p.bloom = 0.6f; p.shake = 0.5f; p.camMove = CAM_RIGHT; p.contrast = 0.1f; break;
    case LOOK_BLOOD_FLARE:        // shot 12a: red star flare on a dusk sky
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.03f, 0.05f, 0.12f); p.midColor = rgb(0.25f, 0.25f, 0.40f); p.hiColor = rgb(0.90f, 0.60f, 0.55f);
        p.bdMode = BD_DUSK; p.bdTop = rgb(0.10f, 0.16f, 0.30f); p.bdBot = rgb(0.45f, 0.15f, 0.15f);
        p.streak = 1.0f; p.streakColor = rgb(1.0f, 0.12f, 0.10f); p.rays = 0.5f; p.lightColor = rgb(1.0f, 0.2f, 0.15f);
        p.camMove = CAM_PUSH; p.bloom = 0.6f; p.vignette = 0.5f; break;
    case LOOK_DETONATION:         // shot 12c: white-hot blast, debris
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.10f, 0.02f, 0.03f); p.midColor = rgb(0.70f, 0.20f, 0.12f); p.hiColor = rgb(1.0f, 0.90f, 0.80f);
        p.bdMode = BD_DUSK; p.bdTop = rgb(0.35f, 0.10f, 0.12f); p.bdBot = rgb(0.85f, 0.25f, 0.12f);
        p.lightColor = rgb(1.0f, 0.5f, 0.3f);
        p.fxMode = FX_EXPLOSION; p.fxAmt = 1.0f; p.fxA = rgb(1.0f, 0.60f, 0.20f); p.fxB = rgb(0.9f, 0.12f, 0.06f);
        p.ptMode = PT_DEBRIS; p.ptAmt = 0.8f; p.ptColor = rgb(0.10f, 0.03f, 0.03f);
        p.shake = 0.8f; p.bloom = 0.8f; p.trIn = TR_WHITE; p.camMove = CAM_PULL; break;
    case LOOK_RED_STORM:          // shot 13: red lightning, black silhouettes, rocks
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0, 0, 0); p.midColor = rgb(0.25f, 0.03f, 0.04f); p.hiColor = rgb(1.0f, 0.35f, 0.30f);
        p.bdMode = BD_VOID; p.bdTop = rgb(0.06f, 0.02f, 0.03f); p.bdBot = rgb(0.75f, 0.06f, 0.06f);
        p.fxMode = FX_LIGHTNING; p.fxAmt = 1.0f; p.fxA = rgb(1.0f, 0.10f, 0.10f); p.fxB = rgb(1.0f, 0.80f, 0.80f);
        p.ptMode = PT_DEBRIS; p.ptAmt = 0.6f; p.ptColor = rgb(0.03f, 0.01f, 0.01f);
        p.vignette = 0.6f; p.bloom = 0.7f; p.shake = 0.4f; break;
    case LOOK_BRICK_SHAFTS:       // shots 14 / 15: dark wall, red light shafts, script
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.02f, 0.02f, 0.03f); p.midColor = rgb(0.30f, 0.26f, 0.28f); p.hiColor = rgb(0.92f, 0.80f, 0.80f);
        p.shafts = 0.9f; p.shaftAngle = -0.45f; p.shaftColor = rgb(1.0f, 0.35f, 0.35f);
        p.textMode = TXT_PARAGRAPH; p.textAmt = 0.35f; p.textSide = 2; p.textScale = 1.6f;
        p.vignette = 0.65f; p.camMove = CAM_LEFT; p.defocus = 0.2f; p.grain = 0.06f; p.bloom = 0.35f; break;
    case LOOK_SEPIA_INK:          // shot 16: warm black-and-white close-up
        p.toneMode = TONE_DUO; p.toneAmt = 1.0f;
        p.shColor = rgb(0.07f, 0.04f, 0.04f); p.hiColor = rgb(0.98f, 0.93f, 0.90f);
        p.vignette = 0.7f; p.vigColor = rgb(0.08f, 0.03f, 0.03f);
        p.ptMode = PT_DUST; p.ptAmt = 0.35f; p.camMove = CAM_PUSH; p.diffusion = 0.25f; p.grain = 0.05f; break;
    case LOOK_NEWSPRINT_GHOST:    // shot 17: blue day, trunk in front, newsprint haze
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.03f, 0.06f, 0.10f); p.midColor = rgb(0.40f, 0.52f, 0.62f); p.hiColor = rgb(0.95f, 0.98f, 1.0f);
        p.bdMode = BD_CLOUD; p.bdTop = rgb(0.45f, 0.70f, 0.90f); p.bdBot = rgb(0.95f, 0.98f, 1.0f);
        p.fgMode = FG_TRUNK; p.fgAmt = 1.0f; p.fgColor = rgb(0.02f, 0.04f, 0.07f);
        p.textMode = TXT_NEWSPRINT; p.textAmt = 0.6f; p.textSide = 2;
        p.diffusion = 0.4f; p.streak = 0.3f; p.ghost = 0.25f; p.camMove = CAM_RISE; p.vignette = 0.3f; break;
    case LOOK_INK_MASS:           // shot 19: colour sky, ink and newsprint mass on one side
        p.toneMode = TONE_TRI; p.toneAmt = 0.9f; p.keepColor = 0.5f;
        p.shColor = rgb(0.05f, 0.06f, 0.08f); p.midColor = rgb(0.5f, 0.5f, 0.5f); p.hiColor = rgb(0.97f, 0.97f, 0.95f);
        p.bdMode = BD_GRADIENT; p.bdTop = rgb(0.35f, 0.75f, 0.90f); p.bdBot = rgb(0.85f, 0.95f, 0.98f);
        p.inkMass = 0.9f; p.textMode = TXT_NEWSPRINT; p.textAmt = 0.5f; p.textSide = 1;
        p.camMove = CAM_RIGHT; p.streak = 0.2f; p.grain = 0.05f; break;
    case LOOK_RED_ORB:            // shots 20 / 21: white ground, dark mass, red glowing orb
        p.toneMode = TONE_DUO; p.toneAmt = 1.0f;
        p.shColor = rgb(0.08f, 0.05f, 0.06f); p.hiColor = rgb(1.0f, 0.97f, 0.97f);
        p.fxMode = FX_ORB; p.fxAmt = 1.0f; p.fxA = rgb(1.0f, 0.12f, 0.10f); p.fxB = rgb(0.5f, 0.0f, 0.0f);
        p.inkMass = 0.6f; p.textSide = 2;
        p.ptMode = PT_DEBRIS; p.ptAmt = 0.4f; p.ptColor = rgb(0.05f, 0.02f, 0.03f);
        p.bloom = 0.5f; p.fringe = 0.5f; p.vignette = 0.2f; break;
    case LOOK_DARK_THRONE:        // shot 22: dark red hall, vertical light pillar
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.01f, 0.01f, 0.02f); p.midColor = rgb(0.22f, 0.10f, 0.12f); p.hiColor = rgb(0.85f, 0.55f, 0.55f);
        p.bdMode = BD_VOID; p.bdTop = rgb(0.03f, 0.02f, 0.03f); p.bdBot = rgb(0.25f, 0.04f, 0.05f);
        p.shafts = 0.5f; p.shaftAngle = 1.5708f; p.shaftColor = rgb(1.0f, 0.15f, 0.15f);
        p.ptMode = PT_EMBERS; p.ptAmt = 0.4f; p.ptColor = rgb(1.0f, 0.15f, 0.12f);
        p.vignette = 0.7f; p.bloom = 0.6f; p.fringe = 0.7f; p.camMove = CAM_PUSH; break;
    case LOOK_WHITE_DOORWAY:      // shot 23: figures against a white opening
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.02f, 0.04f, 0.07f); p.midColor = rgb(0.35f, 0.42f, 0.48f); p.hiColor = rgb(1, 1, 1);
        p.bdMode = BD_GLOW; p.bdTop = rgb(1, 1, 1); p.bdBot = rgb(0.90f, 0.94f, 1.0f); p.bdBlur = 30;
        p.backlight = 1.0f; p.wrap = 0.9f; p.rays = 0.7f;
        p.vignette = 0.7f; p.vigColor = rgb(0.02f, 0.04f, 0.07f);
        p.bloom = 0.8f; p.diffusion = 0.4f; p.camMove = CAM_PUSH; break;
    case LOOK_HIGHKEY:            // shots 25 / 26: washed-out memory
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.25f, 0.38f, 0.50f); p.midColor = rgb(0.80f, 0.88f, 0.94f); p.hiColor = rgb(1, 1, 1);
        p.bdMode = BD_GLOW; p.bdTop = rgb(1, 1, 1); p.bdBot = rgb(0.93f, 0.97f, 1.0f); p.bdBlur = 30;
        p.diffusion = 0.5f; p.bloom = 0.4f; p.exposure = 0.18f; p.contrast = -0.15f; p.saturation = -0.2f;
        p.ptMode = PT_DUST; p.ptAmt = 0.3f; p.camMove = CAM_LEFT; break;
    case LOOK_FLOWER_GRAVE:       // shot 27: pastel field, warm soft flowers in front
        p.toneMode = TONE_TRI; p.toneAmt = 0.9f; p.keepColor = 0.6f;
        p.shColor = rgb(0.12f, 0.14f, 0.22f); p.midColor = rgb(0.60f, 0.66f, 0.78f); p.hiColor = rgb(1, 1, 1);
        p.bdMode = BD_FLOWERS; p.bdTop = rgb(0.80f, 0.88f, 1.0f); p.bdBot = rgb(0.92f, 0.55f, 0.80f); p.bdBlur = 3;
        p.fgMode = FG_FLOWERS; p.fgAmt = 0.8f; p.fgColor = rgb(0.62f, 0.45f, 0.38f);
        p.rays = 0.3f; p.ptMode = PT_DUST; p.ptAmt = 0.4f;
        p.bloom = 0.5f; p.diffusion = 0.45f; p.camMove = CAM_RISE; p.defocus = 0.4f; p.focusY = 0.5f; break;
    case LOOK_LAVENDER:           // shot 28: lavender close-up, rainbow ghost, bars
        p.toneMode = TONE_TRI; p.toneAmt = 1.0f;
        p.shColor = rgb(0.14f, 0.13f, 0.25f); p.midColor = rgb(0.55f, 0.55f, 0.72f); p.hiColor = rgb(1.0f, 0.98f, 0.96f);
        p.bdMode = BD_GLOW; p.bdTop = rgb(1, 1, 1); p.bdBot = rgb(0.85f, 0.82f, 0.95f); p.bdBlur = 30;
        p.fgMode = FG_FLOWERS; p.fgAmt = 0.8f; p.fgColor = rgb(0.45f, 0.40f, 0.55f);
        p.streak = 0.6f; p.streakColor = rgb(0.45f, 0.55f, 1.0f); p.ghost = 0.8f;
        p.wrap = 0.7f; p.backlight = 0.4f; p.ptMode = PT_DUST; p.ptAmt = 0.5f;
        p.letterbox = 0.35f; p.bloom = 0.5f; p.diffusion = 0.4f; p.camMove = CAM_PUSH; p.camAmt = 0.6f; break;
    default: break;
    }
}

inline Params blendedLook(int which, float s) {
    Params n;
    Params l; lookInto(l, which);
    if (which <= LOOK_CUSTOM || s <= 0.0f) return n;
#define ZT_ME_LERP(f) l.f = mixf(n.f, l.f, s);
    ZT_ME_AMOUNTS(ZT_ME_LERP)
#undef ZT_ME_LERP
    return l;
}

// ------------------------------------------------------------ buffers ----
struct Pl3 {
    Plane r, g, b;
    void init(int w, int h) { r.init(w, h); g.init(w, h); b.init(w, h); }
};

inline float samplePlane(const Plane& p, float x, float y) {
    x = clampf(x, 0.0f, (float)(p.w - 1)); y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - x0, fy = y - y0;
    const float* r0 = p.row(y0); const float* r1 = p.row(y1);
    return (r0[x0] * (1 - fx) + r0[x1] * fx) * (1 - fy) + (r1[x0] * (1 - fx) + r1[x1] * fx) * fy;
}

// Wide blurs run on a reduced plane: a sigma-40 blur has no detail above a
// quarter of the sampling rate, and three full-res box passes per plane per
// stage is what would make this effect unusable at 4K.
inline void blurWide(Plane& p, float sigma) {
    if (sigma < 0.5f || p.w < 2 || p.h < 2) return;
    const int f = sigma > 24.0f ? 4 : (sigma > 8.0f ? 2 : 1);
    if (f == 1) { blurPlane(p, sigma); return; }
    const int w2 = (p.w + f - 1) / f, h2 = (p.h + f - 1) / f;
    Plane s; s.init(w2, h2);
    for (int y = 0; y < h2; ++y) {
        float* d = s.row(y);
        for (int x = 0; x < w2; ++x) {
            float acc = 0; int n = 0;
            for (int j = 0; j < f; ++j) {
                const int yy = std::min(y * f + j, p.h - 1);
                const float* r = p.row(yy);
                for (int i = 0; i < f; ++i) { acc += r[std::min(x * f + i, p.w - 1)]; ++n; }
            }
            d[x] = acc / (float)n;
        }
    }
    blurPlane(s, sigma / (float)f);
    const float inv = 1.0f / (float)f;
    for (int y = 0; y < p.h; ++y) {
        float* d = p.row(y);
        const float sy = ((float)y + 0.5f) * inv - 0.5f;
        for (int x = 0; x < p.w; ++x) d[x] = samplePlane(s, ((float)x + 0.5f) * inv - 0.5f, sy);
    }
}
inline void blur3(Pl3& p, float sigma) { blurWide(p.r, sigma); blurWide(p.g, sigma); blurWide(p.b, sigma); }

// ------------------------------------------------------------- camera ----
struct PlaneXf { float s, c, sn, ox, oy; bool identity; };

// Output pixel -> source pixel for one depth plane.
inline void xfApply(const PlaneXf& t, float cx, float cy, float x, float y, float& sx, float& sy) {
    const float dx = x - cx - t.ox, dy = y - cy - t.oy;
    sx = cx + (dx * t.c + dy * t.sn) / t.s;
    sy = cy + (-dx * t.sn + dy * t.c) / t.s;
}

struct Camera { PlaneXf farP, midP, nearP; };

inline Camera buildCamera(const Params& P, int W, int H) {
    const float u = (float)H / 1080.0f;
    const float len = std::max(0.05f, P.length);
    const float xl = saturate(P.time / len);
    const float e = 1.0f - (1.0f - xl) * (1.0f - xl) * (1.0f - xl);
    const float p = 0.8f * e + 0.2f * xl;
    const float a = P.camAmt;
    float zoom = 1.0f, panx = 0.0f, pany = 0.0f, roll = P.roll * kPI / 180.0f;
    float maxPan = 0.0f;
    switch (P.camMove) {
        case CAM_PUSH:  zoom = 1.0f + 0.10f * a * p; break;
        case CAM_PULL:  zoom = 1.0f + 0.10f * a * (1.0f - p); break;
        case CAM_LEFT:  panx = (0.5f - p) * 0.08f * a; maxPan = 0.04f * a; break;
        case CAM_RIGHT: panx = (p - 0.5f) * 0.08f * a; maxPan = 0.04f * a; break;
        case CAM_RISE:  pany = (0.5f - p) * 0.06f * a; maxPan = 0.03f * a; break;
        case CAM_SINK:  pany = (p - 0.5f) * 0.06f * a; maxPan = 0.03f * a; break;
        case CAM_SWAY:  roll += (p - 0.5f) * 0.07f * a; zoom = 1.0f + 0.04f * a * p; break;
        default: break;
    }
    float shx = 0.0f, shy = 0.0f;
    if (P.shake > 0.0f) {
        const float ts = P.time * 14.0f * P.shakeSpeed;
        // decays over the first 0.6 s the way a hit does, with a small floor
        const float env = 0.25f + 0.75f * std::exp(-P.time * 4.0f);
        shx = (vnoise1(ts, P.seed + 11u) - 0.5f) * 2.0f * 0.012f * P.shake * env;
        shy = (vnoise1(ts, P.seed + 23u) - 0.5f) * 2.0f * 0.012f * P.shake * env;
        roll += (vnoise1(ts * 0.7f, P.seed + 37u) - 0.5f) * 0.012f * P.shake * env;
    }
    const float par = saturate(P.camPar * 0.5f) * 2.0f;
    const float kFar = mixf(1.0f, 0.40f, std::min(1.0f, par));
    const float kNear = mixf(1.0f, 2.0f, std::min(1.0f, par)) + std::max(0.0f, par - 1.0f);
    // overscan so a pan, shake or roll never drags the frame edge into view
    const float over = 2.0f * (maxPan + 0.012f * P.shake) + std::fabs(roll) * 1.3f;
    auto mk = [&](float k) {
        PlaneXf t;
        t.s = (1.0f + over * k) * (1.0f + (zoom - 1.0f) * k);
        t.c = std::cos(roll); t.sn = std::sin(roll);
        t.ox = (panx * k + shx) * (float)H; t.oy = (pany * k + shy) * (float)H;
        t.identity = (std::fabs(t.s - 1.0f) < 1e-5f && std::fabs(roll) < 1e-6f &&
                      std::fabs(t.ox) < 1e-3f && std::fabs(t.oy) < 1e-3f);
        return t;
    };
    (void)u; (void)W;
    Camera c; c.farP = mk(kFar); c.midP = mk(1.0f); c.nearP = mk(kNear);
    return c;
}

// ----------------------------------------------------------- backdrop ----
inline Rgb layerAt(const Img& L, float u, float v, float* aOut) {
    float o[4];
    sampleBilinear(L, u * (float)(L.w - 1), v * (float)(L.h - 1), o);
    if (aOut) *aOut = o[0] / 255.0f;
    return rgb(o[1] / 255.0f, o[2] / 255.0f, o[3] / 255.0f);
}

inline Rgb skyAt(const Params& P, float u, float v, float asp, float hor) {
    const float k = smoothstepf(0.0f, 1.0f, saturate(v / std::max(0.05f, hor)));
    Rgb c = mixc(P.bdTop, P.bdBot, k);
    const float x = u * asp;
    const float n = fbm2(x * 2.6f + P.time * 0.02f + 3.0f, v * 5.0f + 1.0f, P.seed + 51u);
    const float n2 = fbm2(x * 7.0f + P.time * 0.03f, v * 12.0f, P.seed + 67u);
    const float cov = smoothstepf(0.47f, 0.70f, n * 0.75f + n2 * 0.25f + k * 0.16f - 0.03f);
    const float shade = smoothstepf(0.45f, 0.9f, n2);
    const Rgb cloud = mixc(mulc(mixc(P.bdBot, rgb(1, 1, 1), 0.6f), 0.93f), rgb(1, 1, 1), shade);
    return mixc(c, cloud, cov * P.bdDetail);
}

inline Rgb backdropAt(const Params& P, float u, float v, float asp, const Img* layer) {
    switch (P.bdMode) {
    case BD_GRADIENT: {
        const float k = smoothstepf(0.0f, 1.0f, saturate(v / std::max(0.05f, P.bdHorizon)));
        return mixc(P.bdTop, P.bdBot, k);
    }
    case BD_CLOUD: return skyAt(P, u, v, asp, P.bdHorizon);
    case BD_GLOW: {
        const float dx = (u - P.lx) * asp, dy = v - P.ly;
        const float k = std::exp(-(dx * dx + dy * dy) * 2.2f);
        return mixc(P.bdBot, P.bdTop, saturate(0.45f + 0.7f * k));
    }
    case BD_VOID: {
        const float k = std::pow(saturate(v), 1.6f);
        const float n = fbm2(u * asp * 2.2f + 9.0f, v * 2.2f + P.time * 0.05f, P.seed + 71u);
        return mulc(mixc(P.bdTop, P.bdBot, k), 0.70f + 0.6f * n * P.bdDetail + 0.3f * (1.0f - P.bdDetail));
    }
    case BD_FLOWERS: {
        const float hor = P.bdHorizon;
        if (v < hor) {
            Params q = P; q.bdBot = mixc(P.bdTop, rgb(1, 1, 1), 0.7f);
            return skyAt(q, u, v, asp, hor);
        }
        const float gv = (v - hor) / std::max(0.05f, 1.0f - hor);
        Rgb c = mixc(rgb(0.42f, 0.60f, 0.38f), rgb(0.20f, 0.38f, 0.22f), gv);
        // perspective: rows compress toward the horizon
        // Flowers stand upright, so each must stay ROUND on screen while the
        // rows still crowd toward the horizon: x scales with 1/z, and y uses
        // the integral of that same scale (a log), not z itself. Using z for
        // both stretched every flower into a horizontal dash.
        const float depth = 1.0f / (0.06f + gv);
        const float gx = (u - 0.5f) * asp * depth * 16.0f, gy = std::log(0.06f + gv) * 16.0f;
        const float cxi = std::floor(gx), cyi = std::floor(gy);
        float best = 0.0f; uint32_t bestH = 0;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            const uint32_t hsh = (uint32_t)(int32_t)(cxi + i) * 73856093u ^ (uint32_t)(int32_t)(cyi + j) * 19349663u ^ P.seed;
            if (hash1(hsh) > 0.30f + 0.5f * P.bdDetail) continue;
            const float px = cxi + i + hash1(hsh + 1u), py = cyi + j + hash1(hsh + 2u);
            const float rr = 0.28f + 0.30f * hash1(hsh + 3u);
            const float d = std::sqrt((gx - px) * (gx - px) + (gy - py) * (gy - py));
            const float cv = saturate((rr - d) / 0.12f);
            if (cv > best) { best = cv; bestH = hsh; }
        }
        if (best > 0.0f) {
            const float pick = hash1(bestH + 9u);
            Rgb fc = P.bdBot;
            if (pick > 0.66f) fc = mixc(P.bdBot, rgb(1, 1, 1), 0.75f);
            else if (pick > 0.40f) fc = rgb(P.bdBot.b * 0.6f + 0.1f, P.bdBot.g * 0.5f, P.bdBot.r * 0.9f + 0.1f);
            c = mixc(c, fc, best);
        }
        // haze the far rows into the sky
        return mixc(mixc(P.bdTop, rgb(1, 1, 1), 0.5f), c, smoothstepf(0.0f, 0.22f, gv));
    }
    case BD_DUSK: {
        const float k = saturate(v / std::max(0.05f, P.bdHorizon + 0.25f));
        Rgb c = mixc(P.bdTop, P.bdBot, k * k);
        const float x = u * asp;
        const float n = fbm2(x * 2.4f + 5.0f + P.time * 0.015f, v * 4.2f, P.seed + 83u);
        const float n2 = fbm2(x * 6.5f, v * 9.0f, P.seed + 89u);
        const float cov = smoothstepf(0.45f, 0.68f, n * 0.7f + n2 * 0.3f) * P.bdDetail;
        const float dx = (u - P.lx) * asp, dy = v - P.ly;
        const float lit = std::exp(-(dx * dx + dy * dy) * 5.0f);
        Rgb cl = mulc(c, 0.35f);
        cl = rgb(cl.r + P.lightColor.r * lit * 0.55f, cl.g + P.lightColor.g * lit * 0.55f, cl.b + P.lightColor.b * lit * 0.55f);
        c = mixc(c, cl, cov);
        return rgb(c.r + P.lightColor.r * lit * 0.25f, c.g + P.lightColor.g * lit * 0.25f, c.b + P.lightColor.b * lit * 0.25f);
    }
    case BD_LAYER:
        if (layer) return layerAt(*layer, saturate(u), saturate(v), 0);
        return mixc(P.bdTop, P.bdBot, v);
    default: break;
    }
    return rgb(1, 1, 1);
}

// --------------------------------------------------------- foreground ----
// Coverage of the out-of-focus occluder, before its blur. u, v already carry
// the near-plane camera transform.
inline float fgMaskAt(const Params& P, float u, float v, float asp) {
    const float sc = 1.0f / std::max(0.2f, P.fgScale);
    const float x = u * asp, y = v;
    switch (P.fgMode) {
    case FG_CANOPY: {
        const float n = fbm2(x * 3.5f * sc + 11.0f, y * 3.5f * sc + 3.0f, P.seed + 101u);
        const float leaf = fbm2(x * 15.0f * sc, y * 15.0f * sc, P.seed + 107u);
        const float band = 1.0f - smoothstepf(0.04f, 0.50f, v);
        const float side = std::max(1.0f - smoothstepf(0.0f, 0.34f, u), smoothstepf(0.82f, 1.0f, u) * 0.5f);
        const float bot = smoothstepf(0.74f, 1.0f, v) * (1.0f - smoothstepf(0.30f, 0.62f, u));
        const float m = std::max(band, std::max(side * 0.9f, bot));
        // weighted so the noise still opens gaps inside the band: leaves
        // against a sky are clusters with light between them, not a lid
        return smoothstepf(0.50f, 0.60f, n * 0.78f + leaf * 0.30f + m * 0.50f - 0.20f);
    }
    case FG_FOLIAGE: {
        const float lump = fbm2(x * 9.0f * sc, y * 9.0f * sc, P.seed + 113u);
        const float leaf = fbm2(x * 26.0f * sc, y * 26.0f * sc, P.seed + 127u);
        // a round bush left of centre, the way the reference frames its field
        const float bx = 0.13f * asp, by = 0.42f;
        const float lobes = fbm2(x * 3.2f * sc + 4.0f, y * 3.2f * sc + 9.0f, P.seed + 117u);
        const float db = std::sqrt((x - bx) * (x - bx) + (y - by) * (y - by) * 1.2f)
                       - lump * 0.10f - (lobes - 0.5f) * 0.22f - leaf * 0.03f;
        float m = smoothstepf(0.23f, 0.19f, db);
        const float stem = smoothstepf(0.035f, 0.022f, std::fabs(x - bx - 0.01f)) * smoothstepf(0.45f, 0.55f, v);
        m = std::max(m, stem);
        // tree crown, top right
        const float tx = 0.92f * asp, ty = 0.04f;
        const float dt = std::sqrt((x - tx) * (x - tx) + (y - ty) * (y - ty)) - lump * 0.16f - leaf * 0.05f;
        m = std::max(m, smoothstepf(0.34f, 0.29f, dt));
        // ground line
        m = std::max(m, smoothstepf(0.90f, 0.96f, v + lump * 0.06f));
        return m;
    }
    case FG_TRUNK: {
        const float tx = 0.07f * asp + (vnoise1(v * 3.0f, P.seed + 131u) - 0.5f) * 0.05f;
        const float halfw = 0.055f + 0.035f * v;
        float m = smoothstepf(halfw, halfw - 0.012f, std::fabs(x - tx));
        const float n = fbm2(x * 3.5f * sc + 11.0f, y * 3.5f * sc + 3.0f, P.seed + 101u);
        const float leaf = fbm2(x * 15.0f * sc, y * 15.0f * sc, P.seed + 107u);
        const float band = 1.0f - smoothstepf(0.03f, 0.34f, v);
        m = std::max(m, smoothstepf(0.50f, 0.60f, n * 0.72f + leaf * 0.28f + band * 0.66f - 0.26f));
        return m;
    }
    case FG_FLOWERS: {
        // Two sizes of bloom on a bank that climbs on the left. Each bloom is a
        // lumpy five-petal outline rather than a disc: a row of discs reads as
        // a bunch of grapes once it is blurred.
        float best = 0.0f;
        for (int layer = 0; layer < 2; ++layer) {
            const float cell = (layer == 0 ? 0.160f : 0.090f) / sc;
            const float gx = x / cell, gy = y / cell;
            const float cxi = std::floor(gx), cyi = std::floor(gy);
            for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                const uint32_t hsh = (uint32_t)(int32_t)(cxi + i) * 83492791u ^ (uint32_t)(int32_t)(cyi + j) * 2654435761u
                                   ^ (P.seed + 139u + (uint32_t)layer * 977u);
                if (hash1(hsh + 8u) < 0.25f) continue;
                const float px = (cxi + i + hash1(hsh + 1u)) * cell, py = (cyi + j + hash1(hsh + 2u)) * cell;
                const float line = 0.80f - 0.24f * (1.0f - smoothstepf(0.0f, 0.45f, px / asp))
                                 + 0.07f * hash1(hsh + 5u) + (layer == 1 ? -0.05f : 0.0f);
                if (py < line) continue;
                const float ddx = x - px, ddy = y - py;
                const float ang = std::atan2(ddy, ddx) + hash1(hsh + 6u) * 6.28f;
                const float rr = cell * (0.34f + 0.34f * hash1(hsh + 3u)) * (0.78f + 0.22f * std::cos(ang * 5.0f));
                const float d = std::sqrt(ddx * ddx + ddy * ddy);
                best = std::max(best, saturate((rr - d) / (cell * 0.10f)) * (0.72f + 0.28f * hash1(hsh + 7u)));
            }
        }
        return best;
    }
    default: break;
    }
    return 0.0f;
}

// ---------------------------------------------------------- lightning ----
struct Seg { float x0, y0, x1, y1, w; };

inline void boltRec(std::vector<Seg>& out, float x0, float y0, float x1, float y1,
                    float disp, int depth, uint32_t seed, float w, bool branches) {
    if (depth <= 0) { Seg s; s.x0 = x0; s.y0 = y0; s.x1 = x1; s.y1 = y1; s.w = w; out.push_back(s); return; }
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy) + 1e-4f;
    const float nx = -dy / len, ny = dx / len;
    const float off = (hash1(seed) - 0.5f) * 2.0f * disp;
    const float mx = (x0 + x1) * 0.5f + nx * off, my = (y0 + y1) * 0.5f + ny * off;
    // the width wanders along the bolt, so it swells and pinches like a drawn one
    const float wa = clampf(w * (0.80f + 0.42f * hash1(seed + 71u)), w * 0.5f, w * 1.5f);
    const float wb = clampf(w * (0.80f + 0.42f * hash1(seed + 73u)), w * 0.5f, w * 1.5f);
    boltRec(out, x0, y0, mx, my, disp * 0.52f, depth - 1, seed * 2654435761u + 1u, wa, branches);
    boltRec(out, mx, my, x1, y1, disp * 0.52f, depth - 1, seed * 2246822519u + 7u, wb, branches);
    if (branches && depth >= 3 && hash1(seed + 91u) > 0.62f) {
        const float ba = (hash1(seed + 93u) - 0.5f) * 1.6f;
        const float bl = len * (0.35f + 0.4f * hash1(seed + 95u));
        const float ca = std::cos(ba), sa = std::sin(ba);
        const float bx = mx + (dx / len * ca - dy / len * sa) * bl;
        const float by = my + (dx / len * sa + dy / len * ca) * bl;
        boltRec(out, mx, my, bx, by, disp * 0.45f, depth - 2, seed * 3266489917u + 13u, w * 0.55f, false);
    }
}

inline void stampSeg(Plane& p, const Seg& s) {
    const float r = s.w + 1.5f;
    const int xa = std::max(0, (int)std::floor(std::min(s.x0, s.x1) - r));
    const int xb = std::min(p.w - 1, (int)std::ceil(std::max(s.x0, s.x1) + r));
    const int ya = std::max(0, (int)std::floor(std::min(s.y0, s.y1) - r));
    const int yb = std::min(p.h - 1, (int)std::ceil(std::max(s.y0, s.y1) + r));
    const float dx = s.x1 - s.x0, dy = s.y1 - s.y0;
    const float l2 = dx * dx + dy * dy + 1e-6f;
    for (int y = ya; y <= yb; ++y) {
        float* row = p.row(y);
        for (int x = xa; x <= xb; ++x) {
            const float t = saturate((((float)x - s.x0) * dx + ((float)y - s.y0) * dy) / l2);
            const float qx = s.x0 + dx * t - (float)x, qy = s.y0 + dy * t - (float)y;
            const float cv = saturate(s.w - std::sqrt(qx * qx + qy * qy) + 0.5f);
            if (cv > row[x]) row[x] = cv;
        }
    }
}

inline void stampDot(Pl3& acc, float cx, float cy, float r, Rgb c) {
    if (r < 0.3f) r = 0.3f;
    const int xa = std::max(0, (int)(cx - r * 2.5f)), xb = std::min(acc.r.w - 1, (int)(cx + r * 2.5f) + 1);
    const int ya = std::max(0, (int)(cy - r * 2.5f)), yb = std::min(acc.r.h - 1, (int)(cy + r * 2.5f) + 1);
    const float inv = 1.0f / (r * r);
    for (int y = ya; y <= yb; ++y) {
        float* rr = acc.r.row(y); float* gg = acc.g.row(y); float* bb = acc.b.row(y);
        for (int x = xa; x <= xb; ++x) {
            const float d2 = (((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy)) * inv;
            const float k = std::exp(-d2 * 1.6f);
            rr[x] += c.r * k; gg[x] += c.g * k; bb[x] += c.b * k;
        }
    }
}

inline void stampChip(Plane& cov, float cx, float cy, float rx, float ry, float ang) {
    const float r = std::max(rx, ry) + 1.5f;
    const int xa = std::max(0, (int)(cx - r)), xb = std::min(cov.w - 1, (int)(cx + r) + 1);
    const int ya = std::max(0, (int)(cy - r)), yb = std::min(cov.h - 1, (int)(cy + r) + 1);
    const float ca = std::cos(ang), sa = std::sin(ang);
    for (int y = ya; y <= yb; ++y) {
        float* row = cov.row(y);
        for (int x = xa; x <= xb; ++x) {
            const float dx = (float)x - cx, dy = (float)y - cy;
            const float lx = (dx * ca + dy * sa) / rx, ly = (-dx * sa + dy * ca) / ry;
            // a chipped diamond, not an ellipse: flying debris has corners
            const float d = std::fabs(lx) * 0.75f + std::fabs(ly) * 0.75f + std::max(std::fabs(lx), std::fabs(ly)) * 0.45f;
            const float cv = saturate((1.0f - d) * std::min(rx, ry) + 0.5f);
            if (cv > row[x]) row[x] = cv;
        }
    }
}

// --------------------------------------------------------------- text ----
// One pseudo glyph: a few hashed strokes in a unit cell. fw is the pixel
// footprint in cell units, so strokes stay anti-aliased at any size.
inline float glyphCov(float gx, float gy, uint32_t h, int strokes, float fw) {
    if (gx < 0.0f || gx > 1.0f || gy < 0.0f || gy > 1.0f) return 0.0f;
    float cv = 0.0f;
    const float th = 0.085f;
    for (int i = 0; i < strokes; ++i) {
        const uint32_t hh = h * 2654435761u + (uint32_t)i * 40503u;
        const float a = hash1(hh + 1u), b0 = hash1(hh + 2u) * 0.5f, b1 = 0.5f + hash1(hh + 3u) * 0.5f;
        float d, span;
        if (hash1(hh) > 0.45f) {          // vertical stroke
            d = std::fabs(gx - (0.12f + a * 0.76f));
            span = saturate((gy - b0) / fw + 0.5f) * saturate((b1 - gy) / fw + 0.5f);
        } else {                          // horizontal stroke
            d = std::fabs(gy - (0.12f + a * 0.76f));
            span = saturate((gx - b0) / fw + 0.5f) * saturate((b1 - gx) / fw + 0.5f);
        }
        cv = std::max(cv, saturate((th - d) / fw + 0.5f) * span);
    }
    return cv;
}

// Rows of pseudo glyphs. lh = line height in px. Returns ink coverage.
inline float textRows(float x, float y, float lh, uint32_t seed, int strokes, float slant, float fill) {
    const float rowF = y / lh;
    const float row = std::floor(rowF);
    const float fy = rowF - row;
    const uint32_t rh = (uint32_t)(int32_t)row * 668265263u ^ seed;
    if (hash1((uint32_t)(int32_t)std::floor(row / 6.0f) * 374761393u ^ seed) < 0.5f && ((int)row % 6 + 6) % 6 == 5) return 0.0f;
    const float cw = lh * 0.52f;
    const float xs = x + (0.5f - fy) * lh * slant;
    const float colF = xs / cw;
    const float col = std::floor(colF);
    if (col < 0.0f) return 0.0f;
    const float lineLen = fill * (0.62f + 0.38f * hash1(rh + 5u));
    if (col * cw > lineLen) return 0.0f;
    const uint32_t gh = rh ^ ((uint32_t)(int32_t)col * 2246822519u);
    if (hash1(gh + 17u) < 0.17f) return 0.0f;                // word space
    const float gx = (colF - col) / 0.80f;
    const float gy = (fy - 0.18f) / 0.64f;
    return glyphCov(gx, gy, gh, strokes, 1.0f / (lh * 0.64f));
}

inline float textMaskAt(const Params& P, float px, float py, int W, int H) {
    const float u1 = (float)H / 1080.0f;
    const float sc = std::max(0.2f, P.textScale);
    float x0 = 0.04f * W, x1 = 0.96f * W;
    if (P.textSide == 1) x1 = 0.42f * W;
    else if (P.textSide == 2) x0 = 0.58f * W;
    if (px < x0 || px > x1) return 0.0f;
    const float bw = x1 - x0;
    switch (P.textMode) {
    case TXT_PARAGRAPH: {
        const float lh = 15.0f * u1 * sc;
        if (py < 0.16f * H || py > 0.86f * H) return 0.0f;
        return textRows(px - x0, py - 0.16f * H, lh, P.seed + 211u, 3, 0.28f, bw);
    }
    case TXT_NEWSPRINT: {
        // big faded headline letters under two columns of small print, all of
        // it eaten away by a blotch mask so it reads as a transfer, not a page
        // Two columns of small print under a looser run of larger print, all
        // of it eaten away by a blotch mask so it reads as a transfer, not a
        // page. (Display-size letters cannot be faked with strokes: at 150 px
        // the pseudo glyphs read as blocks. Real headline type goes through
        // the Text Layer.)
        const float blot = fbm2(px / (float)H * 3.1f + 2.0f, py / (float)H * 3.1f, P.seed + 223u);
        const float keep = smoothstepf(0.36f, 0.58f, blot);
        const float mid = textRows(px - x0, py + 7.0f * u1, 27.0f * u1 * sc, P.seed + 227u, 3, 0.2f, bw) * 0.5f;
        const float colW = bw * 0.47f;
        const float lx = std::fmod(px - x0, bw * 0.5f);
        const float sm = (lx < colW) ? textRows(lx, py, 12.0f * u1 * sc, P.seed + 229u + (uint32_t)((px - x0) / (bw * 0.5f)), 3, 0.0f, colW) : 0.0f;
        return std::max(mid, sm * 0.9f) * keep;
    }
    case TXT_VERTICAL: {
        // columns read top to bottom: swap the axes and use denser, squarer cells
        const float lh = 34.0f * u1 * sc;
        const float colsX = (P.textSide == 2) ? (px - x0) : (x1 - px);
        if (colsX > lh * 3.4f) return 0.0f;
        return textRows(py - 0.08f * H, colsX, lh, P.seed + 233u, 5, 0.0f, 0.78f * H);
    }
    default: break;
    }
    return 0.0f;
}

// ------------------------------------------------------------- render ----
inline void render(const Img& src, Img& dst, const Params& Pin, int W, int H,
                   const Img* bdL, const Img* matteL, const Img* fgL, const Img* textL) {
    Params P = Pin;
    const float u1 = (float)H / 1080.0f;          // 1 "reference pixel"
    const float asp = (float)W / (float)H;
    const float cx = (float)W * 0.5f, cy = (float)H * 0.5f;
    const size_t N = (size_t)W * H;
    const float lpx = P.lx * (float)W, lpy = P.ly * (float)H;

    // ---- 1. source: unpremultiplied colour + alpha ----------------------
    Pl3 S; S.init(W, H);
    Plane SA; SA.init(W, H);
    size_t thin = 0;
    for (int y = 0; y < H; ++y) {
        const PF_Pixel* s = src.row(y);
        float* r = S.r.row(y); float* g = S.g.row(y); float* b = S.b.row(y); float* a = SA.row(y);
        for (int x = 0; x < W; ++x) {
            const float al = s[x].alpha / 255.0f;
            a[x] = al;
            if (al < 0.98f) ++thin;
            if (al > 0.004f) {
                const float inv = 1.0f / (al * 255.0f);
                r[x] = saturate(s[x].red * inv); g[x] = saturate(s[x].green * inv); b[x] = saturate(s[x].blue * inv);
            } else { r[x] = g[x] = b[x] = 1.0f; }
        }
    }
    const bool srcHasAlpha = thin > N / 200;

    // ---- 2. subject matte ------------------------------------------------
    Plane M; M.init(W, H);
    int key = P.keyMode;
    if (key == KEY_LAYER && !matteL) key = KEY_AUTO;
    if (key == KEY_AUTO) key = srcHasAlpha ? KEY_ALPHA : KEY_PAPER;
    if (key == KEY_ALPHA) {
        M.v = SA.v;
    } else if (key == KEY_LAYER) {
        for (int y = 0; y < H; ++y) {
            float* m = M.row(y);
            for (int x = 0; x < W; ++x) {
                float a = 1.0f;
                const Rgb c = layerAt(*matteL, (float)x / (float)(W - 1), (float)y / (float)(H - 1), &a);
                m[x] = (a < 0.999f) ? a : lumc(c);
            }
        }
    } else if (key == KEY_PAPER) {
        // Paper is the near-white, near-neutral area CONNECTED TO THE FRAME
        // EDGE. A flood from the border keeps whites the ink encloses (a shirt,
        // a face) inside the subject, which a plain luma key cannot do.
        std::vector<uint8_t> cand(N), bg(N, 0);
        for (int y = 0; y < H; ++y) {
            const float* r = S.r.row(y); const float* g = S.g.row(y); const float* b = S.b.row(y);
            for (int x = 0; x < W; ++x) {
                const float mx = std::max(r[x], std::max(g[x], b[x]));
                const float mn = std::min(r[x], std::min(g[x], b[x]));
                cand[(size_t)y * W + x] = (mn >= P.paperWhite && (mx - mn) < 0.14f) ? 1 : 0;
            }
        }
        std::vector<int> stack; stack.reserve(N / 8 + 16);
        auto push = [&](int x, int y) {
            const size_t i = (size_t)y * W + x;
            if (cand[i] && !bg[i]) { bg[i] = 1; stack.push_back((int)i); }
        };
        for (int x = 0; x < W; ++x) { push(x, 0); push(x, H - 1); }
        for (int y = 0; y < H; ++y) { push(0, y); push(W - 1, y); }
        while (!stack.empty()) {
            const int i = stack.back(); stack.pop_back();
            const int x = i % W, y = i / W;
            if (x > 0) push(x - 1, y);
            if (x < W - 1) push(x + 1, y);
            if (y > 0) push(x, y - 1);
            if (y < H - 1) push(x, y + 1);
        }
        size_t nbg = 0;
        for (size_t i = 0; i < N; ++i) { M.v[i] = bg[i] ? 0.0f : 1.0f; nbg += bg[i]; }
        // No paper to speak of means the panel is a full-bleed drawing: treat
        // the whole frame as subject rather than keying specks out of it.
        if (nbg < N / 50) std::fill(M.v.begin(), M.v.end(), 1.0f);
    } else {
        std::fill(M.v.begin(), M.v.end(), 1.0f);
    }
    if (key == KEY_PAPER || key == KEY_LAYER) {
        if (P.choke != 0.0f) {
            blurPlane(M, std::fabs(P.choke) * u1 + 0.5f);
            const float c0 = P.choke > 0.0f ? 0.62f : 0.20f;
            for (size_t i = 0; i < N; ++i) M.v[i] = smoothstepf(c0, c0 + 0.18f, M.v[i]);
        }
        blurPlane(M, std::max(0.5f, P.keySoft * u1));
    }

    // ---- 3. tone ----------------------------------------------------------
    Pl3 T; T.init(W, H);
    {
        const float crush = clampf(P.inkBlack, -0.5f, 0.9f) * 0.30f;
        for (size_t i = 0; i < N; ++i) {
            const float r = S.r.v[i], g = S.g.v[i], b = S.b.v[i];
            float L = lum(r, g, b);
            float Lc = saturate((L - crush) / std::max(0.05f, 1.0f - crush));
            Rgb t = rgb(r, g, b);
            if (P.toneMode == TONE_DUO) t = mixc(P.shColor, P.hiColor, Lc);
            else if (P.toneMode == TONE_TRI)
                t = (Lc < 0.5f) ? mixc(P.shColor, P.midColor, Lc * 2.0f) : mixc(P.midColor, P.hiColor, Lc * 2.0f - 1.0f);
            if (P.toneMode != TONE_OFF && P.keepColor > 0.0f) {
                // a coloured panel keeps its own hue: scale the tone by the
                // source's chroma ratio, weighted by how saturated it was
                const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
                const float sat = (mx > 1e-4f) ? (mx - mn) / mx : 0.0f;
                const float k = saturate(P.keepColor * smoothstepf(0.06f, 0.30f, sat));
                const float inv = 1.0f / std::max(0.04f, L);
                const float tl = lumc(t);
                t = mixc(t, rgb(saturate(r * inv * tl), saturate(g * inv * tl), saturate(b * inv * tl)), k);
            }
            const float a = (P.toneMode == TONE_OFF) ? 0.0f : saturate(P.toneAmt);
            T.r.v[i] = mixf(r, t.r, a); T.g.v[i] = mixf(g, t.g, a); T.b.v[i] = mixf(b, t.b, a);
        }
    }
    if (P.output == OUT_MATTE || P.output == OUT_TONED) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                d[x].alpha = 255;
                if (P.output == OUT_MATTE) { d[x].red = d[x].green = d[x].blue = to8(M.v[i]); }
                else { d[x].red = to8(T.r.v[i]); d[x].green = to8(T.g.v[i]); d[x].blue = to8(T.b.v[i]); }
            }
        }
        return;
    }

    // ---- 4. camera: warp the subject plane --------------------------------
    const Camera cam = buildCamera(P, W, H);
    Pl3 O; O.init(W, H);          // working picture, output space
    Plane TM; TM.init(W, H);      // subject matte, output space
    if (cam.midP.identity) {
        O.r.v = T.r.v; O.g.v = T.g.v; O.b.v = T.b.v; TM.v = M.v;
    } else {
        for (int y = 0; y < H; ++y) {
            float* r = O.r.row(y); float* g = O.g.row(y); float* b = O.b.row(y); float* m = TM.row(y);
            for (int x = 0; x < W; ++x) {
                float sx, sy; xfApply(cam.midP, cx, cy, (float)x, (float)y, sx, sy);
                r[x] = samplePlane(T.r, sx, sy); g[x] = samplePlane(T.g, sx, sy);
                b[x] = samplePlane(T.b, sx, sy); m[x] = samplePlane(M, sx, sy);
            }
        }
    }
    const bool haveBd = (P.bdMode != BD_NONE) && !(P.bdMode == BD_LAYER && !bdL);
    const bool opaque = haveBd || !srcHasAlpha;

    // ---- 5. backdrop on the far plane, light wrap, backlight --------------
    Pl3 B;
    if (haveBd) {
        B.init(W, H);
        const float ex = std::pow(2.0f, P.bdExposure);
        for (int y = 0; y < H; ++y) {
            float* r = B.r.row(y); float* g = B.g.row(y); float* b = B.b.row(y);
            for (int x = 0; x < W; ++x) {
                float sx, sy; xfApply(cam.farP, cx, cy, (float)x, (float)y, sx, sy);
                const Rgb c = backdropAt(P, sx / (float)W, sy / (float)H, asp, bdL);
                r[x] = c.r * ex; g[x] = c.g * ex; b[x] = c.b * ex;
            }
        }
        blur3(B, P.bdBlur * u1);
    }
    if (P.output == OUT_BACKDROP) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                d[x].alpha = 255;
                d[x].red = to8(haveBd ? B.r.v[i] : 1.0f); d[x].green = to8(haveBd ? B.g.v[i] : 1.0f);
                d[x].blue = to8(haveBd ? B.b.v[i] : 1.0f);
            }
        }
        return;
    }
    if (haveBd) {
        // what the backdrop throws onto the subject: the backdrop, masked to
        // where the subject is NOT, blurred across the silhouette
        Pl3 Wp; Plane Wk; Wk.init(W, H);
        const bool needWrap = (P.wrap > 0.0f || P.backlight > 0.0f);
        if (needWrap) {
            Wp.init(W, H);
            for (size_t i = 0; i < N; ++i) {
                const float k = 1.0f - TM.v[i];
                Wp.r.v[i] = B.r.v[i] * k; Wp.g.v[i] = B.g.v[i] * k; Wp.b.v[i] = B.b.v[i] * k; Wk.v[i] = k;
            }
            const float wr = 22.0f * u1;
            blur3(Wp, wr); blurWide(Wk, wr);
        }
        for (size_t i = 0; i < N; ++i) {
            const float m = TM.v[i];
            float r = O.r.v[i], g = O.g.v[i], b = O.b.v[i];
            if (needWrap) {
                const float k = Wk.v[i];
                // backlight: the interior falls off, the edge keeps its light
                const float dim = 1.0f - P.backlight * 0.42f * (1.0f - k);
                r *= dim; g *= dim; b *= dim;
                const float wa = saturate(P.wrap) * 0.9f;
                r = 1.0f - (1.0f - r) * (1.0f - Wp.r.v[i] * wa);
                g = 1.0f - (1.0f - g) * (1.0f - Wp.g.v[i] * wa);
                b = 1.0f - (1.0f - b) * (1.0f - Wp.b.v[i] * wa);
            }
            O.r.v[i] = mixf(B.r.v[i], r, m); O.g.v[i] = mixf(B.g.v[i], g, m); O.b.v[i] = mixf(B.b.v[i], b, m);
        }
    }

    // ---- 6. focus falloff --------------------------------------------------
    if (P.defocus > 0.0f) {
        Pl3 D; D.init(W, H);
        D.r.v = O.r.v; D.g.v = O.g.v; D.b.v = O.b.v;
        blur3(D, P.defocus * 14.0f * u1);
        for (int y = 0; y < H; ++y) {
            const float v = (float)y / (float)H;
            const float wv = smoothstepf(P.focusRange * 0.45f, P.focusRange + 0.25f, std::fabs(v - P.focusY));
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                // the backdrop is already soft; the subject keeps a sharp core
                const float k = wv * (0.55f + 0.45f * (1.0f - TM.v[i]));
                O.r.v[i] = mixf(O.r.v[i], D.r.v[i], k); O.g.v[i] = mixf(O.g.v[i], D.g.v[i], k);
                O.b.v[i] = mixf(O.b.v[i], D.b.v[i], k);
            }
        }
    }

    // ---- 7. foreground occluder on the near plane -------------------------
    Plane FG;
    const bool haveFg = (P.fgMode != FG_NONE) && P.fgAmt > 0.0f && !(P.fgMode == FG_LAYER && !fgL);
    if (haveFg) {
        FG.init(W, H);
        Pl3 FC; const bool layerFg = (P.fgMode == FG_LAYER);
        if (layerFg) FC.init(W, H);
        for (int y = 0; y < H; ++y) {
            float* f = FG.row(y);
            for (int x = 0; x < W; ++x) {
                float sx, sy; xfApply(cam.nearP, cx, cy, (float)x, (float)y, sx, sy);
                if (layerFg) {
                    float a = 0.0f;
                    const Rgb c = layerAt(*fgL, saturate(sx / (float)W), saturate(sy / (float)H), &a);
                    f[x] = a; const size_t i = (size_t)y * W + x;
                    FC.r.v[i] = c.r; FC.g.v[i] = c.g; FC.b.v[i] = c.b;
                } else {
                    f[x] = fgMaskAt(P, sx / (float)W, sy / (float)H, asp);
                }
            }
        }
        const float fb = (P.fgMode == FG_FLOWERS ? 14.0f : 13.0f) * P.fgBlur * u1;
        blurWide(FG, fb);
        if (layerFg) blur3(FC, fb);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            const float k = saturate(FG.v[i] * P.fgAmt);
            Rgb c = P.fgColor;
            if (layerFg) {
                const float inv = 1.0f / std::max(0.02f, FG.v[i]);
                c = rgb(saturate(FC.r.v[i] * inv), saturate(FC.g.v[i] * inv), saturate(FC.b.v[i] * inv));
            } else if (P.fgMode == FG_FLOWERS) {
                // light and shade across the bank: deep between the blooms,
                // lifted toward white on their tops
                const float n = fbm2((float)x / (float)H * 13.0f, (float)y / (float)H * 13.0f, P.seed + 149u);
                const float n2 = fbm2((float)x / (float)H * 4.0f + 3.0f, (float)y / (float)H * 4.0f, P.seed + 151u);
                c = mixc(mulc(c, 0.50f), mixc(c, rgb(1, 1, 1), 0.38f), smoothstepf(0.30f, 0.72f, n * 0.6f + n2 * 0.4f));
            }
            O.r.v[i] = mixf(O.r.v[i], c.r, k); O.g.v[i] = mixf(O.g.v[i], c.g, k); O.b.v[i] = mixf(O.b.v[i], c.b, k);
        }
    }
    // ---- 7b. ink mass ------------------------------------------------------
    // Goes on BEFORE the light and energy passes: in the reference the red
    // orb and its glow sit on top of the dark mass, not under it.
    if (P.inkMass > 0.0f) {
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            const float u = (float)x / (float)W, v = (float)y / (float)H;
            const float side = (P.textSide == 2) ? smoothstepf(0.42f, 1.0f, u) : smoothstepf(0.58f, 0.0f, u);
            const float n = fbm2(u * asp * 2.4f + 6.0f, v * 2.4f + 2.0f, P.seed + 501u);
            const float n2 = fbm2(u * asp * 9.0f, v * 9.0f, P.seed + 509u);
            float m = smoothstepf(0.50f, 0.58f, n * 0.62f + n2 * 0.20f + side * 0.75f - 0.18f);
            // splatter: droplets thrown ahead of the edge
            const float cell = 0.035f;
            const float gx = u * asp / cell, gy = v / cell;
            const uint32_t hsh = (uint32_t)(int32_t)std::floor(gx) * 73856093u ^ (uint32_t)(int32_t)std::floor(gy) * 19349663u ^ (P.seed + 521u);
            if (hash1(hsh) < 0.20f * side + 0.02f) {
                const float px = std::floor(gx) + 0.2f + 0.6f * hash1(hsh + 1u), py = std::floor(gy) + 0.2f + 0.6f * hash1(hsh + 2u);
                const float rr = 0.06f + 0.22f * hash1(hsh + 3u) * hash1(hsh + 4u);
                const float d = std::sqrt((gx - px) * (gx - px) + (gy - py) * (gy - py));
                m = std::max(m, saturate((rr - d) * cell * (float)H + 0.5f));
            }
            const float k = m * saturate(P.inkMass);
            // not a flat black: worn patches of aged paper show through it
            const float worn = smoothstepf(0.52f, 0.74f, fbm2(u * asp * 5.5f + 1.0f, v * 5.5f + 7.0f, P.seed + 523u) * 0.7f + n2 * 0.3f);
            const Rgb ink = mixc(mulc(P.shColor, 0.6f), rgb(0.50f, 0.43f, 0.33f), worn * 0.75f);
            O.r.v[i] = mixf(O.r.v[i], ink.r, k); O.g.v[i] = mixf(O.g.v[i], ink.g, k); O.b.v[i] = mixf(O.b.v[i], ink.b, k);
        }
    }
    if (P.output == OUT_PLANES) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                const float n = haveFg ? saturate(FG.v[i]) : 0.0f;
                d[x].alpha = 255; d[x].red = to8(n); d[x].green = to8(TM.v[i] * (1.0f - n));
                d[x].blue = to8((1.0f - TM.v[i]) * (1.0f - n));
            }
        }
        return;
    }

    // ---- 8. light pass ------------------------------------------------------
    Pl3 Lt; Lt.init(W, H);
    const bool needLight = (P.rays > 0.0f || P.streak > 0.0f || P.ghost > 0.0f || P.shafts > 0.0f);
    if (needLight) {
        if (P.rays > 0.0f) {
            // bright-pass, quarter res, smeared away from the light
            const int qw = std::max(2, W / 4), qh = std::max(2, H / 4);
            Plane q; q.init(qw, qh); Plane rq; rq.init(qw, qh);
            for (int y = 0; y < qh; ++y) for (int x = 0; x < qw; ++x) {
                const int sx = std::min(W - 1, x * 4 + 2), sy = std::min(H - 1, y * 4 + 2);
                const size_t i = (size_t)sy * W + sx;
                const float L = lum(O.r.v[i], O.g.v[i], O.b.v[i]);
                q.at(x, y) = smoothstepf(0.72f, 0.98f, L) * (1.0f - 0.6f * TM.v[i]);
            }
            const float qlx = lpx / 4.0f, qly = lpy / 4.0f;
            const int NS = 22;
            const float reach = 0.55f * P.rayLen;
            for (int y = 0; y < qh; ++y) for (int x = 0; x < qw; ++x) {
                float acc = 0.0f;
                for (int s = 0; s < NS; ++s) {
                    const float k = (float)s / (float)NS * reach;
                    acc += samplePlane(q, (float)x + (qlx - (float)x) * k, (float)y + (qly - (float)y) * k) * (1.0f - (float)s / (float)NS);
                }
                rq.at(x, y) = acc / (float)NS * 2.0f;
            }
            blurPlane(rq, 1.5f);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                const float dx = ((float)x - lpx) / (float)H, dy = ((float)y - lpy) / (float)H;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float ang = std::atan2(dy, dx);
                // drawn shafts: an angular comb that fades with distance, so a
                // flat white sky still throws visible rays
                // Broad and soft: these are shafts through haze, and a sharp
                // comb drew hard spokes across the occluder. They also do not
                // light the near silhouette, which is in front of the haze.
                const float comb = std::pow(vnoise1(ang * 5.0f + 40.0f, P.seed + 301u), 2.0f) * 0.8f
                                 + std::pow(vnoise1(ang * 11.0f + 7.0f, P.seed + 307u), 2.0f) * 0.35f;
                const float fall = std::exp(-d * 1.9f / std::max(0.2f, P.rayLen)) * smoothstepf(0.0f, 0.10f, d);
                const float occl = haveFg ? (1.0f - 0.85f * saturate(FG.v[i] * P.fgAmt)) : 1.0f;
                const float v = (samplePlane(rq, (float)x / 4.0f, (float)y / 4.0f) + comb * fall * 0.50f) * P.rays * occl;
                Lt.r.v[i] += P.lightColor.r * v; Lt.g.v[i] += P.lightColor.g * v; Lt.b.v[i] += P.lightColor.b * v;
            }
        }
        if (P.streak > 0.0f) {
            const float len = 0.42f * P.streakLen * (float)H;
            const float th = 1.6f * u1;
            for (int y = 0; y < H; ++y) {
                const float dy = std::fabs((float)y - lpy);
                if (dy > 60.0f * u1) continue;
                const float line = std::exp(-dy / th) + 0.20f * std::exp(-dy / (th * 7.0f));
                for (int x = 0; x < W; ++x) {
                    const size_t i = (size_t)y * W + x;
                    const float dx = ((float)x - lpx) / len;
                    const float along = 1.0f / (1.0f + dx * dx * 3.0f);
                    const float core = std::exp(-(dx * dx * 60.0f + dy * dy / (th * th * 30.0f)));
                    const float v = (line * along + core * 1.4f) * P.streak;
                    Lt.r.v[i] += mixf(P.streakColor.r, 1.0f, core) * v;
                    Lt.g.v[i] += mixf(P.streakColor.g, 1.0f, core) * v;
                    Lt.b.v[i] += mixf(P.streakColor.b, 1.0f, core) * v;
                }
            }
        }
        if (P.ghost > 0.0f) {
            // rainbow ring mirrored through the frame centre
            const float gx = cx + (cx - lpx) * 0.55f, gy = cy + (cy - lpy) * 0.55f;
            const float r0 = 0.085f * (float)H, tw = 0.022f * (float)H;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float d = std::sqrt(((float)x - gx) * ((float)x - gx) + ((float)y - gy) * ((float)y - gy));
                const float e = (d - r0) / tw;
                if (e < -2.2f || e > 2.2f) continue;
                const float band = std::exp(-e * e * 1.4f);
                const float hue = saturate(e * 0.25f + 0.5f);
                const Rgb c = rgb(saturate(1.5f - std::fabs(hue - 0.80f) * 4.0f),
                                  saturate(1.5f - std::fabs(hue - 0.50f) * 4.0f),
                                  saturate(1.5f - std::fabs(hue - 0.20f) * 4.0f));
                // only the arc facing the light is bright
                const float ax = ((float)x - gx) / (d + 1e-3f), ay = ((float)y - gy) / (d + 1e-3f);
                const float tl = std::sqrt((lpx - gx) * (lpx - gx) + (lpy - gy) * (lpy - gy)) + 1e-3f;
                const float face = saturate(0.35f + 0.65f * (ax * (lpx - gx) / tl + ay * (lpy - gy) / tl));
                const float v = band * face * P.ghost * 0.55f;
                const size_t i = (size_t)y * W + x;
                Lt.r.v[i] += c.r * v; Lt.g.v[i] += c.g * v; Lt.b.v[i] += c.b * v;
            }
        }
        if (P.shafts > 0.0f) {
            const float ca = std::cos(P.shaftAngle), sa = std::sin(P.shaftAngle);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float px = ((float)x - lpx) / (float)H, py = ((float)y - lpy) / (float)H;
                const float along = px * ca + py * sa;      // distance down the beam
                const float across = -px * sa + py * ca;
                const float st = smoothstepf(0.50f, 0.78f, vnoise1(across * 5.5f + 20.0f, P.seed + 331u))
                               + 0.5f * smoothstepf(0.60f, 0.85f, vnoise1(across * 14.0f, P.seed + 337u));
                const float fall = std::exp(-std::fabs(along) * 0.55f) * (0.45f + 0.55f * saturate(1.0f - std::fabs(across) * 0.9f));
                const float dustN = 0.7f + 0.6f * fbm2((float)x / (float)H * 5.0f, (float)y / (float)H * 5.0f + P.time * 0.1f, P.seed + 347u);
                const float v = (st * 0.95f + 0.12f) * fall * dustN * P.shafts;
                const size_t i = (size_t)y * W + x;
                Lt.r.v[i] += P.shaftColor.r * v; Lt.g.v[i] += P.shaftColor.g * v; Lt.b.v[i] += P.shaftColor.b * v;
            }
        }
    }
    if (P.output == OUT_LIGHT) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                d[x].alpha = 255; d[x].red = to8(Lt.r.v[i]); d[x].green = to8(Lt.g.v[i]); d[x].blue = to8(Lt.b.v[i]);
            }
        }
        return;
    }
    if (needLight) for (size_t i = 0; i < N; ++i) {
        // screen: a ray over white stays white, over black shows its colour
        O.r.v[i] = 1.0f - (1.0f - saturate(O.r.v[i])) * (1.0f - saturate(Lt.r.v[i]));
        O.g.v[i] = 1.0f - (1.0f - saturate(O.g.v[i])) * (1.0f - saturate(Lt.g.v[i]));
        O.b.v[i] = 1.0f - (1.0f - saturate(O.b.v[i])) * (1.0f - saturate(Lt.b.v[i]));
    }

    // ---- 9. energy fx --------------------------------------------------------
    Pl3 E; E.init(W, H);
    const float fxa = saturate(P.fxAmt);
    const float fsc = std::max(0.2f, P.fxScale);
    if (P.fxMode != FX_NONE && fxa > 0.0f) {
        const uint32_t flick = (uint32_t)std::floor(P.time * 12.0f * P.fxSpeed + 1000.0f);
        auto addBolts = [&](int count, float width, float jag, bool vertical, bool thickFire) {
            Plane core; core.init(W, H);
            std::vector<Seg> segs;
            for (int k = 0; k < count; ++k) {
                const uint32_t bs = P.seed * 9781u + (uint32_t)k * 7919u + flick * 104729u;
                float x0, y0, x1, y1;
                if (vertical) {
                    x0 = (0.08f + 0.84f * hash1(bs + 1u)) * (float)W; y0 = -12.0f;
                    x1 = x0 + (hash1(bs + 2u) - 0.5f) * 0.55f * (float)W; y1 = (float)H + 12.0f;
                } else {
                    x0 = -12.0f; y0 = lpy + (hash1(bs + 1u) - 0.5f) * 0.25f * (float)H;
                    x1 = (float)W + 12.0f; y1 = lpy + (hash1(bs + 2u) - 0.5f) * 0.45f * (float)H;
                }
                segs.clear();
                boltRec(segs, x0, y0, x1, y1, jag * (float)H, thickFire ? 5 : 7, bs + 17u, width * u1 * fsc, !thickFire);
                for (size_t s = 0; s < segs.size(); ++s) stampSeg(core, segs[s]);
            }
            Plane g1; g1.init(W, H); g1.v = core.v; blurWide(g1, (thickFire ? 9.0f : 5.0f) * u1 * fsc);
            Plane g2; g2.init(W, H); g2.v = core.v; blurWide(g2, (thickFire ? 34.0f : 26.0f) * u1 * fsc);
            for (size_t i = 0; i < N; ++i) {
                const float c = core.v[i], a = g1.v[i], b = g2.v[i];
                if (thickFire) {
                    // yellow heart, orange body, red halo: the bolt is a shape,
                    // not a line, so the core carries the hot colour itself
                    const Rgb hot = rgb(1.0f, 0.96f, 0.62f);
                    const float heart = smoothstepf(0.55f, 1.0f, a);
                    E.r.v[i] += (mixf(P.fxA.r, hot.r, heart) * c + P.fxB.r * a * 0.9f + P.fxB.r * b * 1.6f) * fxa;
                    E.g.v[i] += (mixf(P.fxA.g, hot.g, heart) * c + P.fxB.g * a * 0.9f + P.fxB.g * b * 1.6f) * fxa;
                    E.b.v[i] += (mixf(P.fxA.b, hot.b, heart) * c + P.fxB.b * a * 0.9f + P.fxB.b * b * 1.6f) * fxa;
                } else {
                    E.r.v[i] += (c * 1.0f + P.fxB.r * a * 1.2f + P.fxA.r * (a * 1.4f + b * 2.6f)) * fxa;
                    E.g.v[i] += (c * 1.0f + P.fxB.g * a * 1.2f + P.fxA.g * (a * 1.4f + b * 2.6f)) * fxa;
                    E.b.v[i] += (c * 1.0f + P.fxB.b * a * 1.2f + P.fxA.b * (a * 1.4f + b * 2.6f)) * fxa;
                }
            }
        };
        if (P.fxMode == FX_FIRE) {
            const float tt = P.time * P.fxSpeed;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                const float u = (float)x / (float)W, v = (float)y / (float)H;
                // Flames are tall: the field is stretched in y and rises, and the
                // threshold is high enough to leave BODIES of fire with dark
                // between them. A low threshold gives red cloud, not fire.
                const float fx = u * asp * 3.0f / fsc, fy = v * 1.7f / fsc;
                const float w1 = fbm2(fx * 1.3f + 3.0f, fy * 1.3f + tt * 0.9f, P.seed + 401u);
                const float n = fbm2(fx * 2.0f + (w1 - 0.5f) * 1.6f, fy * 2.0f + tt * 1.8f, P.seed + 409u);
                const float n2 = fbm2(fx * 5.5f + (w1 - 0.5f) * 2.4f, fy * 5.5f + tt * 3.4f, P.seed + 419u);
                const float bias = 0.50f * smoothstepf(0.30f, 1.0f, v) + 0.40f * smoothstepf(0.45f, 1.0f, std::fabs(u - 0.5f) * 2.0f);
                float F = saturate(((n * 0.68f + n2 * 0.32f) - 0.60f + bias * 0.34f) * 4.2f);
                F *= (1.0f - 0.70f * TM.v[i]);           // the figure stays readable
                Rgb c;
                if (F < 0.30f) c = mulc(P.fxB, F / 0.30f);
                else if (F < 0.62f) c = mixc(P.fxB, P.fxA, (F - 0.30f) / 0.32f);
                else c = mixc(P.fxA, rgb(1.0f, 0.97f, 0.78f), (F - 0.62f) / 0.38f);
                E.r.v[i] += c.r * fxa * 1.2f; E.g.v[i] += c.g * fxa * 1.2f; E.b.v[i] += c.b * fxa * 1.2f;
            }
        } else if (P.fxMode == FX_LIGHTNING) {
            addBolts(4, 2.2f, 0.16f, true, false);
        } else if (P.fxMode == FX_FIREBOLTS) {
            addBolts(4, 15.0f, 0.13f, true, true);
        } else if (P.fxMode == FX_NEON) {
            // the silhouette and the drawing's own heavy lines become the tube
            Plane edge; edge.init(W, H);
            for (int y = 1; y < H - 1; ++y) for (int x = 1; x < W - 1; ++x) {
                const float gx = TM.at(x + 1, y) - TM.at(x - 1, y), gy = TM.at(x, y + 1) - TM.at(x, y - 1);
                edge.at(x, y) = saturate(std::sqrt(gx * gx + gy * gy) * 2.2f);
            }
            blurPlane(edge, 1.2f * u1);
            for (size_t i = 0; i < N; ++i) edge.v[i] = saturate(edge.v[i] * 2.4f);
            Plane g1; g1.init(W, H); g1.v = edge.v; blurWide(g1, 7.0f * u1 * fsc);
            Plane g2; g2.init(W, H); g2.v = edge.v; blurWide(g2, 30.0f * u1 * fsc);
            for (size_t i = 0; i < N; ++i) {
                const float c = edge.v[i], a = g1.v[i], b = g2.v[i];
                E.r.v[i] += (c * 0.95f + P.fxA.r * (a * 2.2f) + P.fxB.r * b * 2.6f) * fxa;
                E.g.v[i] += (c * 0.80f + P.fxA.g * (a * 2.2f) + P.fxB.g * b * 2.6f) * fxa;
                E.b.v[i] += (c * 0.75f + P.fxA.b * (a * 2.2f) + P.fxB.b * b * 2.6f) * fxa;
            }
            addBolts(2, 1.8f, 0.10f, false, false);
        } else if (P.fxMode == FX_EXPLOSION) {
            const float grow = 0.55f + 0.45f * saturate(P.time / 0.22f);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float dx = ((float)x - lpx) / (float)H, dy = ((float)y - lpy) / (float)H;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float ang = std::atan2(dy, dx);
                const float rr = 0.22f * fsc * grow * (1.0f + 0.30f * (vnoise1(ang * 3.0f + P.time * 2.0f * P.fxSpeed, P.seed + 431u) - 0.5f)
                                                        + 0.12f * (vnoise1(ang * 11.0f, P.seed + 433u) - 0.5f));
                const float core = std::exp(-(d / rr) * (d / rr) * 1.1f);
                const float streaks = std::pow(vnoise1(ang * 16.0f, P.seed + 439u), 4.0f) * std::exp(-d * 3.0f) * 0.9f;
                const float I = core * 1.7f + streaks;
                Rgb c;
                if (I > 1.0f) c = mixc(P.fxA, rgb(1, 1, 0.94f), saturate(I - 1.0f) * 1.6f);
                else c = mixc(mulc(P.fxB, I * 1.4f), P.fxA, saturate(I * I));
                const float k = saturate(I) * fxa;
                const size_t i = (size_t)y * W + x;
                E.r.v[i] += c.r * k * 1.25f; E.g.v[i] += c.g * k * 1.25f; E.b.v[i] += c.b * k * 1.25f;
            }
        } else if (P.fxMode == FX_ORB) {
            const float r0 = 0.085f * fsc;
            const float pulse = 0.92f + 0.08f * std::sin(P.time * 9.0f * P.fxSpeed);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float dx = ((float)x - lpx) / (float)H, dy = ((float)y - lpy) / (float)H;
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d > r0 * 6.0f) continue;
                const float ang = std::atan2(dy, dx);
                const float aa = 1.5f / (float)H;
                const float disc = smoothstepf(r0 + aa, r0 - aa, d);
                const float inner = 1.0f - 0.55f * std::exp(-std::pow((d - r0 * 0.55f) / (r0 * 0.07f), 2.0f))
                                         - 0.35f * std::exp(-std::pow((d - r0 * 0.25f) / (r0 * 0.07f), 2.0f));
                const float glow = std::exp(-(d / r0) * (d / r0) * 0.45f) * 0.75f;
                auto ringAt = [&](float rr) { return std::exp(-std::pow((d - rr) / (r0 * 0.022f + aa), 2.0f)); };
                const float sp = std::fabs(fractf(ang * 8.0f / (2.0f * kPI) + 0.5f) - 0.5f) * (2.0f * kPI / 8.0f) * d;
                const float spoke = std::exp(-std::pow(sp / (r0 * 0.018f + aa), 2.0f)) *
                                    smoothstepf(r0 * 1.65f, r0 * 1.75f, d) * smoothstepf(r0 * 2.45f, r0 * 2.35f, d);
                const float lines = (ringAt(r0 * 1.7f) + ringAt(r0 * 2.4f) * 0.8f + spoke * 0.8f) * 0.8f;
                const float core = disc * inner * pulse;
                const Rgb hot = mixc(P.fxA, rgb(1, 1, 1), 0.12f);
                const size_t i = (size_t)y * W + x;
                // The orb is an OBJECT, so it goes on with normal blending and
                // stains the ground around it. Purely additive, a red orb on a
                // white page added up to white and was not there at all.
                const float ov = saturate(disc * fxa);
                const float stain = saturate((glow * 0.75f + lines * 0.8f) * fxa);
                O.r.v[i] = mixf(mixf(O.r.v[i], O.r.v[i] * P.fxA.r, stain), hot.r * (0.55f + 0.45f * inner), ov);
                O.g.v[i] = mixf(mixf(O.g.v[i], O.g.v[i] * P.fxA.g, stain), hot.g * (0.55f + 0.45f * inner), ov);
                O.b.v[i] = mixf(mixf(O.b.v[i], O.b.v[i] * P.fxA.b, stain), hot.b * (0.55f + 0.45f * inner), ov);
                E.r.v[i] += (hot.r * core * 0.35f + P.fxA.r * (glow + lines) * 0.55f + P.fxB.r * glow * 0.4f) * fxa;
                E.g.v[i] += (hot.g * core * 0.35f + P.fxA.g * (glow + lines) * 0.55f + P.fxB.g * glow * 0.4f) * fxa;
                E.b.v[i] += (hot.b * core * 0.35f + P.fxA.b * (glow + lines) * 0.55f + P.fxB.b * glow * 0.4f) * fxa;
            }
        }
    }
    if (P.output == OUT_FX) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                d[x].alpha = 255; d[x].red = to8(E.r.v[i]); d[x].green = to8(E.g.v[i]); d[x].blue = to8(E.b.v[i]);
            }
        }
        return;
    }
    if (P.fxMode != FX_NONE && fxa > 0.0f) for (size_t i = 0; i < N; ++i) {
        float r = O.r.v[i], g = O.g.v[i], b = O.b.v[i];
        if (P.fxMode == FX_FIRE) {
            // firelight: the plate sinks and warms before the flame goes on
            const float L = lum(r, g, b);
            r = mixf(r, L * 0.80f, 0.35f * fxa); g = mixf(g, L * 0.52f, 0.35f * fxa); b = mixf(b, L * 0.44f, 0.35f * fxa);
        }
        // additive with a shoulder, so a bolt core clips to white cleanly
        r = r + E.r.v[i] * (1.0f - 0.25f * saturate(r));
        g = g + E.g.v[i] * (1.0f - 0.25f * saturate(g));
        b = b + E.b.v[i] * (1.0f - 0.25f * saturate(b));
        O.r.v[i] = fin(r); O.g.v[i] = fin(g); O.b.v[i] = fin(b);
    }

    // ---- 10. impact frames ----------------------------------------------------
    if (P.impMode != IMP_NONE) {
        const float fpsv = std::max(1.0f, P.fps);
        const float f0 = P.impTime * fpsv, fc = P.time * fpsv;
        if (fc >= f0 - 0.001f && fc < f0 + P.impFrames - 0.001f) {
            const int fi = (int)std::floor(fc - f0 + 0.001f);
            for (size_t i = 0; i < N; ++i) {
                const float L = lum(O.r.v[i], O.g.v[i], O.b.v[i]);
                float r, g, b;
                if (P.impMode == IMP_RED) {
                    if (L > P.impThresh + 0.18f) { r = g = b = 1.0f; }
                    else if (L > P.impThresh - 0.12f) { r = 0.86f; g = 0.10f; b = 0.12f; }
                    else { r = 0.03f; g = 0.03f; b = 0.07f; }
                } else {
                    float bw = L > P.impThresh ? 1.0f : 0.0f;
                    if (P.impMode == IMP_INVERT && (fi & 1) == 0) bw = 1.0f - bw;
                    r = g = b = bw;
                }
                O.r.v[i] = r; O.g.v[i] = g; O.b.v[i] = b;
            }
        }
    }

    // ---- 11. overlays -----------------------------------------------------------
    if (P.textAmt > 0.0f || P.halftone > 0.0f || P.paperGrain > 0.0f) {
        const float ht = 7.0f * u1;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            const float u = (float)x / (float)W, v = (float)y / (float)H;
            float r = O.r.v[i], g = O.g.v[i], b = O.b.v[i];
            if (P.halftone > 0.0f) {
                const float L = lum(r, g, b);
                const float rx = ((float)x + (float)y) * 0.7071f / ht, ry = ((float)x - (float)y) * 0.7071f / ht;
                const float dxh = fractf(rx) - 0.5f, dyh = fractf(ry) - 0.5f;
                const float rad = 0.62f * std::sqrt(saturate(0.75f - L)) * smoothstepf(0.85f, 0.45f, L);
                const float dot = saturate((rad - std::sqrt(dxh * dxh + dyh * dyh)) * ht + 0.5f);
                const float k = 1.0f - dot * 0.55f * P.halftone;
                r *= k; g *= k; b *= k;
            }
            if (P.textAmt > 0.0f && P.textMode != TXT_NONE) {
                float tcov = 0.0f;
                if (P.textMode == TXT_LAYER) {
                    if (textL) { float a = 0.0f; const Rgb c = layerAt(*textL, u, v, &a); tcov = (a < 0.999f) ? a : (1.0f - lumc(c)); }
                } else tcov = textMaskAt(P, (float)x, (float)y, W, H);
                if (tcov > 0.0f) {
                    // dark print on light ground, pale print on dark ground
                    const float L = lum(r, g, b);
                    const float lite = smoothstepf(0.38f, 0.52f, L);
                    const Rgb tc = mixc(mixc(P.hiColor, rgb(1, 1, 1), 0.5f), mulc(P.shColor, 0.8f), lite);
                    const float k = tcov * saturate(P.textAmt) * mixf(0.75f, 1.0f, lite);
                    r = mixf(r, tc.r, k); g = mixf(g, tc.g, k); b = mixf(b, tc.b, k);
                }
            }
            if (P.paperGrain > 0.0f) {
                const float n = fbm2((float)x / (3.0f * u1 + 1.0f), (float)y / (3.0f * u1 + 1.0f), P.seed + 541u);
                const float fib = vnoise2((float)x / (22.0f * u1 + 1.0f), (float)y / (2.0f * u1 + 1.0f), P.seed + 547u);
                const float k = 1.0f - P.paperGrain * 0.16f * (0.6f * (1.0f - n) + 0.4f * (1.0f - fib));
                r *= k; g *= k; b *= k * 0.985f;
            }
            O.r.v[i] = r; O.g.v[i] = g; O.b.v[i] = b;
        }
    }

    // ---- 12. particles ------------------------------------------------------------
    if (P.ptMode != PT_NONE && P.ptAmt > 0.0f) {
        const int count = (int)clampf(((P.ptMode == PT_DUST) ? 150.0f : (P.ptMode == PT_EMBERS ? 120.0f : 46.0f)) * P.ptCount, 0.0f, 1500.0f);
        if (P.ptMode == PT_DUST || P.ptMode == PT_EMBERS) {
            Pl3 A; A.init(W, H);
            for (int k = 0; k < count; ++k) {
                const uint32_t hs = P.seed * 31337u + (uint32_t)k * 2654435761u;
                const float z = hash1(hs + 1u);
                float px = hash1(hs + 2u), py = hash1(hs + 3u);
                float size = (0.7f + 2.6f * z * z) * P.ptSize * u1;
                float a;
                if (P.ptMode == PT_DUST) {
                    px += (vnoise1(P.time * 0.25f + hash1(hs + 4u) * 20.0f, hs) - 0.5f) * 0.05f;
                    py += -P.time * 0.008f * (0.3f + z) + (vnoise1(P.time * 0.2f + 9.0f, hs + 5u) - 0.5f) * 0.03f;
                    a = (0.35f + 0.65f * z) * (0.45f + 0.55f * std::sin(P.time * (2.0f + 5.0f * hash1(hs + 6u)) + hash1(hs + 7u) * 6.28f));
                    if (hash1(hs + 8u) > 0.86f) size *= 3.2f, a *= 0.35f;   // a near, soft bokeh mote
                } else {
                    const float sp = 0.10f + 0.22f * hash1(hs + 4u);
                    py = fractf(py - P.time * sp);
                    px += std::sin(P.time * (1.0f + 2.0f * hash1(hs + 5u)) + hash1(hs + 6u) * 6.28f) * 0.02f + (1.0f - py) * (hash1(hs + 9u) - 0.5f) * 0.10f;
                    a = (0.5f + 0.5f * z) * smoothstepf(0.0f, 0.15f, py) * (0.6f + 0.4f * std::sin(P.time * 20.0f + (float)k));
                    size *= 0.8f;
                }
                px = fractf(px); py = fractf(py);
                if (a <= 0.01f) continue;
                stampDot(A, px * (float)W, py * (float)H, size, mulc(P.ptColor, a * P.ptAmt * 1.3f));
                if (P.ptMode == PT_DUST && hash1(hs + 10u) > 0.90f) {
                    // four-point glint on a few of the brightest motes
                    const float gl = size * 5.0f;
                    for (int s = -4; s <= 4; ++s) {
                        if (s == 0) continue;
                        const float f = 1.0f - std::fabs((float)s) / 5.0f;
                        const Rgb gc = mulc(P.ptColor, a * P.ptAmt * 0.35f * f);
                        stampDot(A, px * (float)W + (float)s * gl / 4.0f, py * (float)H, size * 0.45f, gc);
                        stampDot(A, px * (float)W, py * (float)H + (float)s * gl / 4.0f, size * 0.45f, gc);
                    }
                }
            }
            for (size_t i = 0; i < N; ++i) {
                O.r.v[i] = 1.0f - (1.0f - saturate(O.r.v[i])) * (1.0f - saturate(A.r.v[i]));
                O.g.v[i] = 1.0f - (1.0f - saturate(O.g.v[i])) * (1.0f - saturate(A.g.v[i]));
                O.b.v[i] = 1.0f - (1.0f - saturate(O.b.v[i])) * (1.0f - saturate(A.b.v[i]));
            }
        } else {
            Plane C; C.init(W, H);
            for (int k = 0; k < count; ++k) {
                const uint32_t hs = P.seed * 27644437u + (uint32_t)k * 2246822519u;
                const float z = hash1(hs + 1u);
                float px, py;
                if (P.ptMode == PT_PETALS) {
                    px = fractf(hash1(hs + 2u) + P.time * (0.03f + 0.05f * z));
                    py = fractf(hash1(hs + 3u) + P.time * (0.02f + 0.04f * z) + std::sin(P.time * 1.5f + (float)k) * 0.01f);
                } else {
                    // thrown outward from the light point
                    const float ang = hash1(hs + 2u) * 6.2832f;
                    const float dist = (0.08f + 0.55f * hash1(hs + 3u)) * (0.55f + 0.45f * saturate(P.time * 1.5f) + P.time * 0.05f);
                    px = P.lx + std::cos(ang) * dist / asp; py = P.ly + std::sin(ang) * dist;
                }
                if (px < -0.05f || px > 1.05f || py < -0.05f || py > 1.05f) continue;
                const float sz = (2.5f + 9.0f * z * z) * P.ptSize * u1 * (P.ptMode == PT_PETALS ? 0.8f : 1.0f);
                stampChip(C, px * (float)W, py * (float)H, sz, sz * (0.45f + 0.4f * hash1(hs + 5u)),
                          hash1(hs + 6u) * 6.28f + P.time * (hash1(hs + 7u) - 0.5f) * 3.0f);
            }
            blurPlane(C, 0.8f * u1);
            for (size_t i = 0; i < N; ++i) {
                const float k = saturate(C.v[i] * P.ptAmt * 1.2f);
                O.r.v[i] = mixf(O.r.v[i], P.ptColor.r, k); O.g.v[i] = mixf(O.g.v[i], P.ptColor.g, k);
                O.b.v[i] = mixf(O.b.v[i], P.ptColor.b, k);
            }
        }
    }

    if (P.output != OUT_PREFINISH) {
        // ---- 13. finish -------------------------------------------------------------
        if (P.bloom > 0.0f) {
            Pl3 Bl; Bl.init(W, H);
            for (size_t i = 0; i < N; ++i) {
                const float L = lum(O.r.v[i], O.g.v[i], O.b.v[i]);
                const float k = smoothstepf(0.62f, 1.0f, L);
                Bl.r.v[i] = O.r.v[i] * k; Bl.g.v[i] = O.g.v[i] * k; Bl.b.v[i] = O.b.v[i] * k;
            }
            blur3(Bl, 26.0f * P.bloomRadius * u1);
            for (size_t i = 0; i < N; ++i) {
                const float a = P.bloom * 0.75f;
                O.r.v[i] = 1.0f - (1.0f - saturate(O.r.v[i])) * (1.0f - saturate(Bl.r.v[i] * a));
                O.g.v[i] = 1.0f - (1.0f - saturate(O.g.v[i])) * (1.0f - saturate(Bl.g.v[i] * a));
                O.b.v[i] = 1.0f - (1.0f - saturate(O.b.v[i])) * (1.0f - saturate(Bl.b.v[i] * a));
            }
        }
        if (P.diffusion > 0.0f) {
            Pl3 Df; Df.init(W, H);
            Df.r.v = O.r.v; Df.g.v = O.g.v; Df.b.v = O.b.v;
            blur3(Df, 16.0f * u1);
            const float a = saturate(P.diffusion) * 0.55f;
            for (size_t i = 0; i < N; ++i) {
                O.r.v[i] = mixf(O.r.v[i], 1.0f - (1.0f - saturate(O.r.v[i])) * (1.0f - saturate(Df.r.v[i])), a);
                O.g.v[i] = mixf(O.g.v[i], 1.0f - (1.0f - saturate(O.g.v[i])) * (1.0f - saturate(Df.g.v[i])), a);
                O.b.v[i] = mixf(O.b.v[i], 1.0f - (1.0f - saturate(O.b.v[i])) * (1.0f - saturate(Df.b.v[i])), a);
            }
        }
        {
            const float ex = std::pow(2.0f, P.exposure);
            const float con = 1.0f + P.contrast;
            const float satk = 1.0f + P.saturation;
            const float bar = saturate(P.letterbox) * 0.14f * (float)H;
            const uint32_t gf = (uint32_t)std::floor(P.time * 24.0f + 500.0f);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                float r = O.r.v[i] * ex, g = O.g.v[i] * ex, b = O.b.v[i] * ex;
                r = (r - 0.5f) * con + 0.5f; g = (g - 0.5f) * con + 0.5f; b = (b - 0.5f) * con + 0.5f;
                const float L = lum(r, g, b);
                r = L + (r - L) * satk; g = L + (g - L) * satk; b = L + (b - L) * satk;
                if (P.vignette > 0.0f) {
                    const float dx = ((float)x - cx) / cx, dy = ((float)y - cy) / cy;
                    const float k = smoothstepf(0.35f, 1.35f, std::sqrt(dx * dx + dy * dy)) * saturate(P.vignette);
                    r = mixf(r, P.vigColor.r, k); g = mixf(g, P.vigColor.g, k); b = mixf(b, P.vigColor.b, k);
                }
                if (P.grain > 0.0f) {
                    const float n = hash2((uint32_t)x + (uint32_t)y * 7919u, P.seed + gf * 131u) - 0.5f;
                    r += n * P.grain * 2.0f; g += n * P.grain * 2.0f; b += n * P.grain * 2.0f;
                }
                if ((float)y < bar || (float)y > (float)H - 1.0f - bar) { r = g = b = 0.0f; }
                O.r.v[i] = fin(r); O.g.v[i] = fin(g); O.b.v[i] = fin(b);
            }
        }
        if (P.fringe > 0.0f) {
            // lateral colour: red sampled a little larger, blue a little smaller
            Plane Rc = O.r, Bc = O.b;
            const float k = P.fringe * 0.0042f;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float dx = (float)x - cx, dy = (float)y - cy;
                const size_t i = (size_t)y * W + x;
                O.r.v[i] = samplePlane(Rc, cx + dx * (1.0f - k), cy + dy * (1.0f - k));
                O.b.v[i] = samplePlane(Bc, cx + dx * (1.0f + k), cy + dy * (1.0f + k));
            }
        }

        // ---- 14. transition in / out ---------------------------------------------------
        float kin = 0.0f, kout = 0.0f;
        if (P.trIn != TR_NONE && P.trInDur > 0.0f) kin = 1.0f - saturate(P.time / P.trInDur);
        if (P.trOut != TR_NONE && P.trOutDur > 0.0f) kout = saturate((P.time - (P.length - P.trOutDur)) / P.trOutDur);
        for (int pass = 0; pass < 2; ++pass) {
            const int mode = pass == 0 ? P.trIn : P.trOut;
            const float k = pass == 0 ? kin : kout;
            if (mode == TR_NONE || k <= 0.0f) continue;
            if (mode == TR_WHITE || mode == TR_BLACK) {
                const float target = (mode == TR_WHITE) ? 1.0f : 0.0f;
                if (mode == TR_WHITE) blur3(O, k * 26.0f * u1);
                const float a = std::pow(k, 1.4f);
                for (size_t i = 0; i < N; ++i) {
                    O.r.v[i] = mixf(O.r.v[i], target, a); O.g.v[i] = mixf(O.g.v[i], target, a); O.b.v[i] = mixf(O.b.v[i], target, a);
                }
            } else if (mode == TR_WHIP) {
                const int rad = (int)(k * 150.0f * u1);
                boxBlurH(O.r, rad); boxBlurH(O.g, rad); boxBlurH(O.b, rad);
                boxBlurH(O.r, rad / 2); boxBlurH(O.g, rad / 2); boxBlurH(O.b, rad / 2);
                Pl3 C2; C2.r = O.r; C2.g = O.g; C2.b = O.b;
                const float sh = k * k * 0.30f * (float)W * (pass == 0 ? 1.0f : -1.0f);
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    const size_t i = (size_t)y * W + x;
                    O.r.v[i] = samplePlane(C2.r, (float)x + sh, (float)y);
                    O.g.v[i] = samplePlane(C2.g, (float)x + sh, (float)y);
                    O.b.v[i] = samplePlane(C2.b, (float)x + sh, (float)y);
                }
            } else if (mode == TR_ZOOM) {
                Pl3 C2; C2.r = O.r; C2.g = O.g; C2.b = O.b;
                const int NS = 14;
                const float reach = k * 0.32f;
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    const float dx = (float)x - cx, dy = (float)y - cy;
                    float ar = 0, ag = 0, ab = 0;
                    for (int s = 0; s < NS; ++s) {
                        const float f = 1.0f - reach * (float)s / (float)NS;
                        ar += samplePlane(C2.r, cx + dx * f, cy + dy * f);
                        ag += samplePlane(C2.g, cx + dx * f, cy + dy * f);
                        ab += samplePlane(C2.b, cx + dx * f, cy + dy * f);
                    }
                    const size_t i = (size_t)y * W + x;
                    const float wht = std::pow(k, 1.6f);
                    O.r.v[i] = mixf(ar / (float)NS, 1.0f, wht); O.g.v[i] = mixf(ag / (float)NS, 1.0f, wht);
                    O.b.v[i] = mixf(ab / (float)NS, 1.0f, wht);
                }
            } else if (mode == TR_INK) {
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    const float u = (float)x / (float)W, v = (float)y / (float)H;
                    const float n = fbm2(u * asp * 3.0f + 4.0f, v * 3.0f, P.seed + 601u) * 0.7f
                                  + fbm2(u * asp * 12.0f, v * 12.0f, P.seed + 607u) * 0.3f;
                    // sweeps in from the right the way the reference's splat does
                    const float m = smoothstepf(0.0f, 0.06f, k * 1.5f - n * 0.6f - (1.0f - u) * 0.75f);
                    const size_t i = (size_t)y * W + x;
                    O.r.v[i] = mixf(O.r.v[i], 0.02f, m); O.g.v[i] = mixf(O.g.v[i], 0.02f, m); O.b.v[i] = mixf(O.b.v[i], 0.03f, m);
                }
            }
        }
    }

    // ---- 15. write out --------------------------------------------------------------
    const float mixv = saturate(P.mix);
    for (int y = 0; y < H; ++y) {
        PF_Pixel* d = dst.row(y);
        const PF_Pixel* s = src.row(y);
        for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            float r = saturate(fin(O.r.v[i])), g = saturate(fin(O.g.v[i])), b = saturate(fin(O.b.v[i]));
            float a = opaque ? 1.0f : saturate(TM.v[i]);
            // premultiply, then mix against the untouched input
            r *= a; g *= a; b *= a;
            if (mixv < 1.0f) {
                r = mixf(s[x].red / 255.0f, r, mixv); g = mixf(s[x].green / 255.0f, g, mixv);
                b = mixf(s[x].blue / 255.0f, b, mixv); a = mixf(s[x].alpha / 255.0f, a, mixv);
            }
            d[x].alpha = to8(a); d[x].red = to8(r); d[x].green = to8(g); d[x].blue = to8(b);
        }
    }
}

} // namespace medit
} // namespace ztfx
