/*
 * ZT 2D FX Studio -- hand-drawn 2D effects as presets you can pull apart.
 *
 * Eighty presets in eight families (Electric, Fire and Heat, Smoke and Dust,
 * Impact and Explosion, Slash and Speed, Liquid, Magic and Energy, Particles
 * and Ambient) plus Custom.  A preset is a recipe: a small stack of layers,
 * each a motion engine + a 1..4 tone cel fill + particles.  EVERY control in
 * this file is a multiplier or an offset on top of the recipe and is neutral
 * at its default, so any preset can be pushed a long way, and a recipe can be
 * refined later without breaking projects that use it.
 *
 * Everything visual lives in ZTFX_FXStudio2D.h (engine) and
 * ZTFX_FXStudio2D_Presets_*.h (recipes); tests/fxstudio2d_preview.cpp renders
 * the very same code.  This file only reads parameters and talks to After
 * Effects:
 *
 *   - PROGRESS IS SAMPLED AT THE START OF EACH HELD DRAWING (PF_CHECKOUT_PARAM
 *     at the held time).  Without that the shape boils on 2s while the motion
 *     slides at comp rate.
 *   - Motion Detection reads the input at an EARLIER time and compares it with
 *     this frame.  Both checkouts are checked in on every path (CheckedParam).
 *   - The buffer is expanded only as far as the drawing actually leaves the
 *     layer (FrameSetup measures the stamps; nothing is hard-coded).
 *
 * PARAMETER ORDER IS SHIPPED.  The table below generates the enum, so the two
 * cannot drift; new controls are APPENDED after the last topic, never inserted.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_FXStudio2D.h"
#include "ZTFX_FXStudio2D_Presets_Core.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztfx::fxs;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum { K_INPUT = 0, K_TOPIC, K_TOPIC_OPEN, K_END, K_FLOAT, K_POPUP, K_COLOR, K_POINT, K_ANGLE, K_CHECK };

#define MENU_PRESET   nullptr          /* filled from the registry at ParamsSetup */
#define MENU_PLAY     "Auto|Progress %|Loop"
#define MENU_RATE     "Preset (on 2s)|On 1s|On 2s|On 3s|On 4s"
#define MENU_FLIP     "None|Horizontal|Vertical|Both"
#define MENU_TONES    "Preset|1 Tone|2 Tones|3 Tones|4 Tones"
#define MENU_PON      "Preset|On|Off"
#define MENU_DIST     "Preset|Off|Heat Shimmer|Shock Ripple|Both"
#define MENU_PSHAPE   "Preset|" ZTFX_FXS_PSHAPE_MENU
#define MENU_PCOL     "Preset|Tone 1|Tone 2|Tone 3|Tone 4|Highlight|Custom"
#define MENU_MD       "Off|On"
#define MENU_VARIANT  "A|B|C|D"
#define MENU_LTONE    "Preset|Tone 1|Tone 2|Tone 3|Tone 4"
#define MENU_COMP     "Over Input|FX Only"
#define MENU_BLEND    "Normal|Add|Screen"
#define MENU_MATTE    "None|Inside Input Alpha|Outside Input Alpha"
#define MENU_ALPHA    "Union|Keep Input Alpha|FX Alpha"

/* X(id, kind, name, a, b, c, d, dflt, precision, menu)
 *   FLOAT  a,b = valid range   c,d = slider range
 *   POPUP  a = item count      dflt = 1-based default
 *   COLOR  a,b,c = r,g,b
 *   POINT  a,b = x%, y% (whole numbers)
 *   ANGLE  dflt = degrees      CHECK dflt = 0/1
 */
#define LAYER_SLOT(X, N, TXT, ENG)                                                                  \
    X(FX_L##N##_ENGINE, K_POPUP, "Layer " TXT " Engine", 11, 0, 0, 0, ENG, 0, ZTFX_FXS_ENGINE_MENU)  \
    X(FX_L##N##_VARIANT, K_POPUP, "Layer " TXT " Variant", 4, 0, 0, 0, 1, 0, MENU_VARIANT)           \
    X(FX_L##N##_COUNT, K_FLOAT, "Layer " TXT " Count", 1, 200, 1, 40, 8, 0, 0)                       \
    X(FX_L##N##_SIZE, K_FLOAT, "Layer " TXT " Size (%)", 5, 500, 10, 300, 100, 0, 0)                 \
    X(FX_L##N##_WIDTH, K_FLOAT, "Layer " TXT " Width (%)", 5, 500, 10, 300, 100, 0, 0)               \
    X(FX_L##N##_OFFX, K_FLOAT, "Layer " TXT " Offset X (%)", -400, 400, -200, 200, 0, 0, 0)          \
    X(FX_L##N##_OFFY, K_FLOAT, "Layer " TXT " Offset Y (%)", -400, 400, -200, 200, 0, 0, 0)          \
    X(FX_L##N##_DIR, K_ANGLE, "Layer " TXT " Direction", 0, 0, 0, 0, 0, 0, 0)                        \
    X(FX_L##N##_START, K_FLOAT, "Layer " TXT " Start (%)", 0, 100, 0, 100, 0, 0, 0)                  \
    X(FX_L##N##_END, K_FLOAT, "Layer " TXT " End (%)", 0, 100, 0, 100, 100, 0, 0)                    \
    X(FX_L##N##_TONE, K_POPUP, "Layer " TXT " Colour", 5, 0, 0, 0, 1, 0, MENU_LTONE)                 \
    X(FX_L##N##_DEPTH, K_FLOAT, "Layer " TXT " Depth (%)", -400, 400, -200, 200, 0, 0, 0)

#define FX_PARAMS(X)                                                                                \
    X(FX_INPUT, K_INPUT, "", 0, 0, 0, 0, 0, 0, 0)                                                   \
    /* ---------------------------------------------------- Preset and Playback */                  \
    X(FX_T_PLAY, K_TOPIC_OPEN, "Preset and Playback", 0, 0, 0, 0, 0, 0, 0)                          \
    X(FX_PRESET, K_POPUP, "Preset", 89, 0, 0, 0, 14, 0, MENU_PRESET)                                \
    X(FX_PLAY, K_POPUP, "Play Mode", 3, 0, 0, 0, 1, 0, MENU_PLAY)                                   \
    X(FX_PROGRESS, K_FLOAT, "Progress (%)", 0, 100, 0, 100, 50, 1, 0)                               \
    X(FX_DURATION, K_FLOAT, "Duration (frames, 0 = preset)", 0, 2000, 0, 120, 0, 0, 0)              \
    X(FX_START, K_FLOAT, "Start Delay (frames)", -2000, 20000, 0, 240, 0, 0, 0)                     \
    X(FX_SPEED, K_FLOAT, "Speed (%)", 5, 800, 10, 400, 100, 0, 0)                                   \
    X(FX_LOOPGAP, K_FLOAT, "Loop Gap (frames)", 0, 2000, 0, 120, 0, 0, 0)                           \
    X(FX_RATE, K_POPUP, "Drawing Rate", 5, 0, 0, 0, 1, 0, MENU_RATE)                                \
    X(FX_REDRAW, K_FLOAT, "Redraw Amount (%)", 0, 300, 0, 200, 100, 0, 0)                           \
    X(FX_STEPPROG, K_CHECK, "Step Progress To Drawings", 0, 0, 0, 0, 1, 0, 0)                       \
    X(FX_SEED, K_FLOAT, "Seed", 0, 10000, 0, 100, 7, 0, 0)                                          \
    X(FX_T_PLAY_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                                \
    /* -------------------------------------------------------------- Placement */                  \
    X(FX_T_PLACE, K_TOPIC, "Placement", 0, 0, 0, 0, 0, 0, 0)                                        \
    X(FX_POS, K_POINT, "Position", 50, 50, 0, 0, 0, 0, 0)                                           \
    X(FX_DEPTH, K_FLOAT, "Depth", -8000, 20000, -1500, 3000, 0, 0, 0)                               \
    X(FX_SCALE, K_FLOAT, "Scale (%)", 2, 2000, 10, 400, 100, 0, 0)                                  \
    X(FX_ROT, K_ANGLE, "Rotation", 0, 0, 0, 0, 0, 0, 0)                                             \
    X(FX_DIR, K_ANGLE, "Direction Offset", 0, 0, 0, 0, 0, 0, 0)                                     \
    X(FX_SPREAD, K_FLOAT, "Spread (%)", 0, 600, 0, 300, 100, 0, 0)                                  \
    X(FX_STRX, K_FLOAT, "Stretch X (%)", 5, 800, 20, 300, 100, 0, 0)                                \
    X(FX_STRY, K_FLOAT, "Stretch Y (%)", 5, 800, 20, 300, 100, 0, 0)                                \
    X(FX_FLIP, K_POPUP, "Flip", 4, 0, 0, 0, 1, 0, MENU_FLIP)                                        \
    X(FX_EMITW, K_FLOAT, "Emitter Width (%)", 0, 800, 0, 300, 100, 0, 0)                            \
    X(FX_T_PLACE_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                               \
    /* ------------------------------------------------------------------ Shape */                  \
    X(FX_T_SHAPE, K_TOPIC, "Shape", 0, 0, 0, 0, 0, 0, 0)                                            \
    X(FX_SIZE, K_FLOAT, "Size", 4, 6000, 20, 1200, 300, 0, 0)                                       \
    X(FX_LENGTH, K_FLOAT, "Length (%)", 5, 800, 20, 300, 100, 0, 0)                                 \
    X(FX_WIDTH, K_FLOAT, "Width (%)", 5, 800, 20, 300, 100, 0, 0)                                   \
    X(FX_TAPER, K_FLOAT, "Taper", -100, 100, -100, 100, 0, 0, 0)                                    \
    X(FX_ROUND, K_FLOAT, "Roundness", -100, 100, -100, 100, 0, 0, 0)                                \
    X(FX_BREAKUP, K_FLOAT, "Edge Break-Up (%)", 0, 800, 0, 400, 100, 0, 0)                          \
    X(FX_WOBBLE, K_FLOAT, "Hand Wobble (%)", 0, 800, 0, 400, 100, 0, 0)                             \
    X(FX_HOLES, K_FLOAT, "Holes", 0, 100, 0, 100, 0, 0, 0)                                          \
    X(FX_ASYM, K_FLOAT, "Asymmetry (%)", 0, 400, 0, 300, 100, 0, 0)                                 \
    X(FX_DETAIL, K_FLOAT, "Detail (%)", 0, 400, 0, 300, 100, 0, 0)                                  \
    X(FX_COUNT, K_FLOAT, "Element Count (%)", 10, 800, 10, 400, 100, 0, 0)                          \
    X(FX_CURL, K_FLOAT, "Curl (%)", -400, 400, -300, 300, 100, 0, 0)                                \
    X(FX_JAG, K_FLOAT, "Jaggedness (%)", 0, 400, 0, 300, 100, 0, 0)                                 \
    X(FX_T_SHAPE_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                               \
    /* ------------------------------------------------------------------ Tones */                  \
    X(FX_T_TONES, K_TOPIC, "Tones", 0, 0, 0, 0, 0, 0, 0)                                            \
    X(FX_PRESETCOL, K_CHECK, "Use Preset Colours", 0, 0, 0, 0, 1, 0, 0)                             \
    X(FX_TONECOUNT, K_POPUP, "Tone Count", 5, 0, 0, 0, 1, 0, MENU_TONES)                            \
    X(FX_TONE1, K_COLOR, "Tone 1 (outer)", 216, 50, 26, 0, 0, 0, 0)                                 \
    X(FX_TONE2, K_COLOR, "Tone 2", 255, 138, 30, 0, 0, 0, 0)                                        \
    X(FX_TONE3, K_COLOR, "Tone 3", 255, 216, 74, 0, 0, 0, 0)                                        \
    X(FX_TONE4, K_COLOR, "Tone 4 (core)", 255, 248, 216, 0, 0, 0, 0)                                \
    X(FX_HICOL, K_COLOR, "Highlight", 255, 255, 255, 0, 0, 0, 0)                                    \
    X(FX_BANDSHIFT, K_FLOAT, "Band Position", -60, 60, -50, 50, 0, 0, 0)                            \
    X(FX_BANDSPREAD, K_FLOAT, "Band Spread (%)", 10, 400, 20, 300, 100, 0, 0)                       \
    X(FX_INNERAMT, K_FLOAT, "Inner Shape Amount (%)", 0, 400, 0, 300, 100, 0, 0)                    \
    X(FX_CELLSIZE, K_FLOAT, "Inner Shape Size (%)", 10, 600, 20, 400, 100, 0, 0)                    \
    X(FX_HEAT, K_FLOAT, "Heat", -100, 100, -100, 100, 0, 0, 0)                                      \
    X(FX_CHIPS, K_FLOAT, "Highlight Chips (%)", 0, 400, 0, 300, 100, 0, 0)                          \
    X(FX_CHIPSIZE, K_FLOAT, "Chip Size (%)", 10, 600, 20, 400, 100, 0, 0)                           \
    X(FX_LIGHT, K_ANGLE, "Light Angle Offset", 0, 0, 0, 0, 0, 0, 0)                                 \
    X(FX_OUTLINE, K_POPUP, "Outline", 3, 0, 0, 0, 1, 0, MENU_PON)                                   \
    X(FX_OUTLINEW, K_FLOAT, "Outline Width (%)", 0, 800, 0, 500, 100, 0, 0)                         \
    X(FX_OUTLINECOL, K_COLOR, "Outline Colour", 16, 10, 20, 0, 0, 0, 0)                             \
    X(FX_INNERLINES, K_FLOAT, "Inner Lines (%)", 0, 600, 0, 400, 100, 0, 0)                         \
    X(FX_HUE, K_ANGLE, "Hue Shift", 0, 0, 0, 0, 0, 0, 0)                                            \
    X(FX_SAT, K_FLOAT, "Saturation (%)", 0, 300, 0, 200, 100, 0, 0)                                 \
    X(FX_BRIGHT, K_FLOAT, "Brightness (%)", 0, 300, 0, 200, 100, 0, 0)                              \
    X(FX_OPACITY, K_FLOAT, "Drawing Opacity (%)", 0, 100, 0, 100, 100, 0, 0)                        \
    X(FX_T_TONES_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                               \
    /* ---------------------------------------------------------- Glow and Look */                  \
    X(FX_T_LOOK, K_TOPIC, "Glow and Look", 0, 0, 0, 0, 0, 0, 0)                                     \
    X(FX_GLOW, K_FLOAT, "Glow Amount (%)", 0, 800, 0, 400, 100, 0, 0)                               \
    X(FX_GLOWR, K_FLOAT, "Glow Radius (%)", 0, 800, 0, 400, 100, 0, 0)                              \
    X(FX_GLOWCUSTOM, K_CHECK, "Use Glow Colour", 0, 0, 0, 0, 0, 0, 0)                               \
    X(FX_GLOWCOL, K_COLOR, "Glow Colour", 255, 160, 60, 0, 0, 0, 0)                                 \
    X(FX_BLOOM, K_FLOAT, "Core Bloom (%)", 0, 800, 0, 400, 100, 0, 0)                               \
    X(FX_BLOOMR, K_FLOAT, "Core Bloom Radius (%)", 0, 800, 0, 400, 100, 0, 0)                       \
    X(FX_POSTER, K_FLOAT, "Posterize Levels (0 = off)", 0, 32, 0, 16, 0, 0, 0)                      \
    X(FX_GRAIN, K_FLOAT, "Grain (%)", 0, 100, 0, 100, 0, 0, 0)                                      \
    X(FX_GRAINSIZE, K_FLOAT, "Grain Size", 1, 20, 1, 12, 2, 0, 0)                                   \
    X(FX_CHROMA, K_FLOAT, "Chromatic Edge", 0, 60, 0, 30, 0, 1, 0)                                  \
    X(FX_CHROMAANG, K_ANGLE, "Chromatic Angle", 0, 0, 0, 0, 90, 0, 0)                               \
    X(FX_FLICKER, K_FLOAT, "Flicker (%)", 0, 100, 0, 100, 0, 0, 0)                                  \
    X(FX_SOFT, K_FLOAT, "Soften", 0, 40, 0, 20, 0, 1, 0)                                            \
    X(FX_T_LOOK_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                                \
    /* ------------------------------------------------------------- Distortion */                  \
    X(FX_T_DIST, K_TOPIC, "Distortion", 0, 0, 0, 0, 0, 0, 0)                                        \
    X(FX_DISTMODE, K_POPUP, "Distort Plate", 5, 0, 0, 0, 1, 0, MENU_DIST)                           \
    X(FX_DISTAMT, K_FLOAT, "Distortion Amount (%)", 0, 1000, 0, 500, 100, 0, 0)                     \
    X(FX_DISTRAD, K_FLOAT, "Distortion Radius (%)", 0, 1000, 0, 500, 100, 0, 0)                     \
    X(FX_SHIMSCALE, K_FLOAT, "Shimmer Scale (%)", 10, 800, 20, 500, 100, 0, 0)                      \
    X(FX_SHIMSPEED, K_FLOAT, "Shimmer Speed (%)", 0, 800, 0, 400, 100, 0, 0)                        \
    X(FX_RIPW, K_FLOAT, "Ripple Width (%)", 10, 800, 20, 500, 100, 0, 0)                            \
    X(FX_RIPCOUNT, K_FLOAT, "Ripple Rings", 1, 6, 1, 6, 1, 0, 0)                                    \
    X(FX_T_DIST_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                                \
    /* -------------------------------------------------------------- Particles */                  \
    X(FX_T_PART, K_TOPIC, "Particles", 0, 0, 0, 0, 0, 0, 0)                                         \
    X(FX_PMODE, K_POPUP, "Outer Particles", 3, 0, 0, 0, 1, 0, MENU_PON)                             \
    X(FX_PCOUNT, K_FLOAT, "Particle Count (%)", 0, 1000, 0, 500, 100, 0, 0)                         \
    X(FX_PSIZE, K_FLOAT, "Particle Size (%)", 5, 1000, 10, 500, 100, 0, 0)                          \
    X(FX_PSPEED, K_FLOAT, "Particle Speed (%)", 0, 1000, 0, 500, 100, 0, 0)                         \
    X(FX_PSPREAD, K_FLOAT, "Particle Spread (%)", 0, 600, 0, 300, 100, 0, 0)                        \
    X(FX_PGRAV, K_FLOAT, "Particle Gravity", -400, 400, -300, 300, 0, 0, 0)                         \
    X(FX_PDRAG, K_FLOAT, "Particle Drag", -400, 400, -300, 300, 0, 0, 0)                            \
    X(FX_PSHAPE, K_POPUP, "Particle Shape", 8, 0, 0, 0, 1, 0, MENU_PSHAPE)                          \
    X(FX_PTRAIL, K_FLOAT, "Particle Trail (%)", 0, 1000, 0, 500, 100, 0, 0)                         \
    X(FX_PLIFE, K_FLOAT, "Particle Life (%)", 5, 400, 10, 300, 100, 0, 0)                           \
    X(FX_PSIZEVAR, K_FLOAT, "Particle Size Variation (%)", 0, 300, 0, 200, 100, 0, 0)               \
    X(FX_PSPIN, K_FLOAT, "Particle Spin (%)", 0, 1000, 0, 500, 100, 0, 0)                           \
    X(FX_PSTARTR, K_FLOAT, "Particle Start Radius", 0, 400, 0, 300, 0, 0, 0)                        \
    X(FX_PTWINKLE, K_FLOAT, "Particle Twinkle (%)", 0, 100, 0, 100, 0, 0, 0)                        \
    X(FX_PCOLMODE, K_POPUP, "Particle Colour", 7, 0, 0, 0, 1, 0, MENU_PCOL)                         \
    X(FX_PCOL, K_COLOR, "Particle Custom Colour", 255, 226, 122, 0, 0, 0, 0)                        \
    X(FX_T_PART_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                                \
    /* -------------------------------------------------------- Inner Particles */                  \
    X(FX_T_INNER, K_TOPIC, "Inner Particles", 0, 0, 0, 0, 0, 0, 0)                                  \
    X(FX_IMODE, K_POPUP, "Inner Particles", 3, 0, 0, 0, 1, 0, MENU_PON)                             \
    X(FX_ICOUNT, K_FLOAT, "Inner Count (%)", 0, 1000, 0, 500, 100, 0, 0)                            \
    X(FX_ISIZE, K_FLOAT, "Inner Size (%)", 5, 1000, 10, 500, 100, 0, 0)                             \
    X(FX_ISPEED, K_FLOAT, "Inner Speed (%)", 0, 1000, 0, 500, 100, 0, 0)                            \
    X(FX_ISPREAD, K_FLOAT, "Inner Spread (%)", 0, 600, 0, 300, 100, 0, 0)                           \
    X(FX_ILIFE, K_FLOAT, "Inner Life (%)", 5, 400, 10, 300, 100, 0, 0)                              \
    X(FX_ISHAPE, K_POPUP, "Inner Shape", 8, 0, 0, 0, 1, 0, MENU_PSHAPE)                             \
    X(FX_ICOLMODE, K_POPUP, "Inner Colour", 7, 0, 0, 0, 1, 0, MENU_PCOL)                            \
    X(FX_ICOL, K_COLOR, "Inner Custom Colour", 255, 255, 255, 0, 0, 0, 0)                           \
    X(FX_T_INNER_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                               \
    /* ------------------------------------------------------- Motion Detection */                  \
    X(FX_T_MD, K_TOPIC, "Motion Detection", 0, 0, 0, 0, 0, 0, 0)                                    \
    X(FX_MDMODE, K_POPUP, "Detect Motion", 2, 0, 0, 0, 1, 0, MENU_MD)                               \
    X(FX_MDFOLLOW, K_CHECK, "Follow Motion", 0, 0, 0, 0, 1, 0, 0)                                   \
    X(FX_MDSENS, K_FLOAT, "Sensitivity (%)", 0, 1000, 0, 500, 100, 0, 0)                            \
    X(FX_MDTHRESH, K_FLOAT, "Threshold", 0, 100, 0, 100, 12, 0, 0)                                  \
    X(FX_MDSMOOTH, K_FLOAT, "Smoothing", 0, 100, 0, 100, 50, 0, 0)                                  \
    X(FX_MDMAX, K_FLOAT, "Max Emitters", 1, 8, 1, 8, 4, 0, 0)                                       \
    X(FX_MDBACK, K_FLOAT, "Compare Frames Back", 1, 24, 1, 12, 2, 0, 0)                             \
    X(FX_MDSCALE, K_FLOAT, "Emitter Scale (%)", 5, 400, 10, 300, 100, 0, 0)                         \
    X(FX_MDSHOW, K_CHECK, "Show Detected Motion", 0, 0, 0, 0, 0, 0, 0)                              \
    X(FX_T_MD_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                                  \
    /* ----------------------------------------------------------------- Layers */                  \
    X(FX_T_LAYERS, K_TOPIC, "Layers", 0, 0, 0, 0, 0, 0, 0)                                          \
    LAYER_SLOT(X, 1, "1", 1)                                                                        \
    LAYER_SLOT(X, 2, "2", 1)                                                                        \
    LAYER_SLOT(X, 3, "3", 1)                                                                        \
    X(FX_T_LAYERS_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                              \
    /* --------------------------------------------------------------- 3D Space */                  \
    X(FX_T_SPACE, K_TOPIC, "3D Space", 0, 0, 0, 0, 0, 0, 0)                                         \
    X(FX_USECAM, K_CHECK, "Use Comp Camera", 0, 0, 0, 0, 1, 0, 0)                                   \
    X(FX_FOCAL, K_FLOAT, "Focal Length (no camera)", 200, 4000, 300, 2000, 1200, 0, 0)              \
    X(FX_DEPTHLAYER, K_FLOAT, "Depth Layering (%)", 0, 1000, 0, 500, 100, 0, 0)                     \
    X(FX_PDEPTH, K_FLOAT, "Particle Depth (%)", 0, 1000, 0, 500, 100, 0, 0)                         \
    X(FX_FOG, K_FLOAT, "Depth Fog (%)", 0, 100, 0, 100, 0, 0, 0)                                    \
    X(FX_FOGCOL, K_COLOR, "Fog Colour", 128, 140, 166, 0, 0, 0, 0)                                  \
    X(FX_DOF, K_FLOAT, "Depth Of Field", 0, 100, 0, 100, 0, 0, 0)                                   \
    X(FX_FOCUS, K_FLOAT, "Focus Depth", -8000, 20000, -1500, 3000, 0, 0, 0)                         \
    X(FX_T_SPACE_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)                                               \
    /* --------------------------------------------------- Composite and Output */                  \
    X(FX_T_OUT, K_TOPIC_OPEN, "Composite and Output", 0, 0, 0, 0, 0, 0, 0)                          \
    X(FX_COMPOSITE, K_POPUP, "Composite", 2, 0, 0, 0, 1, 0, MENU_COMP)                              \
    X(FX_BLEND, K_POPUP, "FX Blend", 3, 0, 0, 0, 1, 0, MENU_BLEND)                                  \
    X(FX_FXOPACITY, K_FLOAT, "FX Opacity (%)", 0, 100, 0, 100, 100, 0, 0)                           \
    X(FX_MATTE, K_POPUP, "Matte", 3, 0, 0, 0, 1, 0, MENU_MATTE)                                     \
    X(FX_ALPHA, K_POPUP, "Output Alpha", 3, 0, 0, 0, 1, 0, MENU_ALPHA)                              \
    X(FX_MARGIN, K_FLOAT, "Extra Buffer Margin", 0, 2000, 0, 800, 0, 0, 0)                          \
    X(FX_T_OUT_END, K_END, "", 0, 0, 0, 0, 0, 0, 0)

#define X_ENUM(id, kind, name, a, b, c, d, dflt, prec, menu) id,
enum { FX_PARAMS(X_ENUM) FX_NUM_PARAMS };
#undef X_ENUM

struct ParamRow { int kind; const char* name; float a, b, c, d, dflt; int prec; const char* menu; };
#define X_ROW(id, kind, name, a, b, c, d, dflt, prec, menu) \
    { kind, name, (float)(a), (float)(b), (float)(c), (float)(d), (float)(dflt), prec, menu },
static const ParamRow kRows[FX_NUM_PARAMS] = { FX_PARAMS(X_ROW) };
#undef X_ROW

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT 2D FX Studio v%d.%d\rHand-drawn 2D effects: 80 presets in 8 families "
               "plus Custom and three design layers. Flat cel tones, drawn on 2s, "
               "placed in comp 3D. Every control modifies the chosen preset.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY
                         | PF_OutFlag_WIDE_TIME_INPUT
                         | PF_OutFlag_I_EXPAND_BUFFER;      // Glo = 4 + 2 + 512 = 518
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA;     // Glo2 = 2
    
// Enable the validated native build variants of this renderer.
    out_data->out_flags2 |= PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    for (int i = 1; i < FX_NUM_PARAMS; ++i) {
        const ParamRow& r = kRows[i];
        AEFX_CLR_STRUCT(def);
        switch (r.kind) {
            case K_TOPIC:      PF_ADD_TOPICX(r.name, PF_ParamFlag_START_COLLAPSED, i); break;
            case K_TOPIC_OPEN: PF_ADD_TOPIC(r.name, i); break;
            case K_END:        PF_END_TOPIC(i); break;
            case K_FLOAT:
                PF_ADD_FLOAT_SLIDERX(r.name, r.a, r.b, r.c, r.d, r.dflt,
                                     r.prec ? PF_Precision_TENTHS : PF_Precision_INTEGER, 0, 0, i);
                break;
            case K_POPUP: {
                // The Preset popup's items and count come from the registry.
                const char* menu = (i == FX_PRESET) ? fxsPresetMenu().c_str() : r.menu;
                const int count = (i == FX_PRESET) ? kFxsPopupCount : (int)r.a;
                const int dflt = (int)r.dflt;
                PF_ADD_POPUP(r.name, count, dflt, menu, i);
                break;
            }
            case K_COLOR: {
                const int cr = (int)r.a, cg = (int)r.b, cb = (int)r.c;
                PF_ADD_COLOR(r.name, cr, cg, cb, i);
                break;
            }
            case K_POINT: {
                const int px = (int)r.a, py = (int)r.b;
                PF_ADD_POINT(r.name, px, py, 0, i);
                break;
            }
            case K_ANGLE: {
                const int deg = (int)r.dflt;
                PF_ADD_ANGLE(r.name, deg, i);
                break;
            }
            case K_CHECK: {
                const int on = (int)r.dflt;
                PF_ADD_CHECKBOXX(r.name, on, 0, i);
                break;
            }
            default: break;
        }
    }
    out_data->num_params = FX_NUM_PARAMS;
    return PF_Err_NONE;
}

/* ------------------------------------------------------------ param readers */
static inline float fv(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline float pct(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value / 100.0f; }
static inline int   pv(PF_ParamDef* params[], int id) { return (int)params[id]->u.pd.value; }
static inline bool  bv(PF_ParamDef* params[], int id) { return params[id]->u.bd.value != 0; }
static inline float av(PF_ParamDef* params[], int id) { return (float)FIX_2_FLOAT(params[id]->u.ad.value); }
static inline Rgb   cv(PF_ParamDef* params[], int id) {
    const PF_Pixel c = params[id]->u.cd.value;
    return Rgb(c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f);
}

/*
 * A checked-out parameter that checks itself back in when it leaves scope, so
 * every path out of Render - including an early return and an exception -
 * returns it (guide gotcha 9).
 */
struct CheckedParam {
    PF_InData* in_data = nullptr;
    PF_ParamDef def;
    bool ok = false;
    CheckedParam(PF_InData* in, int index, A_long time) : in_data(in) {
        AEFX_CLR_STRUCT(def);
        const A_long step = in->time_step ? in->time_step : 1;
        ok = PF_CHECKOUT_PARAM(in, index, time, step, in->time_scale, &def) == PF_Err_NONE;
    }
    ~CheckedParam() { if (ok) PF_CHECKIN_PARAM(in_data, &def); }
    CheckedParam(const CheckedParam&);
    CheckedParam& operator=(const CheckedParam&);
};

/* Everything a frame needs, gathered from the parameters once.  FrameSetup and
 * Render both call this, so the margin is measured on exactly what is drawn. */
struct Gathered {
    FxsPreset P;
    FxsFrame  F;
    FxsUser   U;
    FxsLookUser LU;
    FxsDistUser DU;
    FxsCompP  C;
    bool custom = false;
    bool authored = false;
    int  shootOn = 2;
    float unitPx = 300.0f;
};

static void gather(PF_InData* in_data, PF_ParamDef* params[], int w, int h, int orgX, int orgY,
                   bool atRender, Gathered& G) {
    const float ds = dsx(in_data);
    FxsUser& U = G.U;

    // ---- which preset
    const int popup = pv(params, FX_PRESET);
    const int index = fxsPopupToIndex(popup);
    G.custom = index < 0;
    G.authored = fxsBuildPreset(index, G.P);

    // ---- shape
    U.length = pct(params, FX_LENGTH); U.width = pct(params, FX_WIDTH);
    U.taper = pct(params, FX_TAPER); U.round = pct(params, FX_ROUND);
    U.breakup = pct(params, FX_BREAKUP); U.wobble = pct(params, FX_WOBBLE);
    U.holes = pct(params, FX_HOLES);
    U.asym = pct(params, FX_ASYM); U.detail = pct(params, FX_DETAIL);
    U.count = pct(params, FX_COUNT); U.curl = pct(params, FX_CURL); U.jag = pct(params, FX_JAG);
    U.spread = pct(params, FX_SPREAD); U.emitW = pct(params, FX_EMITW);
    U.dirDeg = av(params, FX_DIR);
    U.redraw = pct(params, FX_REDRAW);
    // ---- tones
    U.presetColours = bv(params, FX_PRESETCOL);
    U.toneCount = pv(params, FX_TONECOUNT) - 1;
    U.tone[0] = cv(params, FX_TONE1); U.tone[1] = cv(params, FX_TONE2);
    U.tone[2] = cv(params, FX_TONE3); U.tone[3] = cv(params, FX_TONE4);
    U.hi = cv(params, FX_HICOL);
    U.bandShift = pct(params, FX_BANDSHIFT); U.bandSpread = pct(params, FX_BANDSPREAD);
    U.innerAmount = pct(params, FX_INNERAMT); U.cellSize = pct(params, FX_CELLSIZE);
    U.heat = pct(params, FX_HEAT) * 0.5f;
    U.chips = pct(params, FX_CHIPS); U.chipSize = pct(params, FX_CHIPSIZE);
    U.lightDeg = av(params, FX_LIGHT);
    U.outline = pv(params, FX_OUTLINE) - 1;
    U.outlineW = pct(params, FX_OUTLINEW); U.outlineCol = cv(params, FX_OUTLINECOL);
    U.innerLines = pct(params, FX_INNERLINES);
    U.hue = av(params, FX_HUE); U.sat = pct(params, FX_SAT); U.bright = pct(params, FX_BRIGHT);
    U.opacity = pct(params, FX_OPACITY);
    // ---- particles
    U.outerMode = pv(params, FX_PMODE) - 1;
    U.pCount = pct(params, FX_PCOUNT); U.pSize = pct(params, FX_PSIZE); U.pSpeed = pct(params, FX_PSPEED);
    U.pSpread = pct(params, FX_PSPREAD); U.pGravity = pct(params, FX_PGRAV); U.pDrag = pct(params, FX_PDRAG) * 3.0f;
    U.pShape = pv(params, FX_PSHAPE) - 1;
    U.pTrail = pct(params, FX_PTRAIL); U.pLife = pct(params, FX_PLIFE);
    U.pSizeVar = pct(params, FX_PSIZEVAR); U.pSpin = pct(params, FX_PSPIN);
    U.pStartR = pct(params, FX_PSTARTR); U.pTwinkle = pct(params, FX_PTWINKLE);
    U.pColour = pv(params, FX_PCOLMODE) - 1; U.pCustom = cv(params, FX_PCOL);
    U.pDepth = pct(params, FX_PDEPTH);
    U.innerMode = pv(params, FX_IMODE) - 1;
    U.iCount = pct(params, FX_ICOUNT); U.iSize = pct(params, FX_ISIZE); U.iSpeed = pct(params, FX_ISPEED);
    U.iSpread = pct(params, FX_ISPREAD); U.iLife = pct(params, FX_ILIFE);
    U.iShape = pv(params, FX_ISHAPE) - 1;
    U.iColour = pv(params, FX_ICOLMODE) - 1; U.iCustom = cv(params, FX_ICOL);
    U.depthLayering = pct(params, FX_DEPTHLAYER);
    // ---- design slots
    static const int slotBase[kFxsUserLayers] = { FX_L1_ENGINE, FX_L2_ENGINE, FX_L3_ENGINE };
    for (int s = 0; s < kFxsUserLayers; ++s) {
        const int b = slotBase[s];
        FxsUserLayer& L = U.slot[s];
        L.engine = pv(params, b) - 1;                                   // popup 1 = Off
        L.variant = pv(params, b + (FX_L1_VARIANT - FX_L1_ENGINE)) - 1;
        L.count = fv(params, b + (FX_L1_COUNT - FX_L1_ENGINE));
        L.size = pct(params, b + (FX_L1_SIZE - FX_L1_ENGINE));
        L.width = pct(params, b + (FX_L1_WIDTH - FX_L1_ENGINE));
        L.ox = pct(params, b + (FX_L1_OFFX - FX_L1_ENGINE));
        L.oy = pct(params, b + (FX_L1_OFFY - FX_L1_ENGINE));
        L.dir = av(params, b + (FX_L1_DIR - FX_L1_ENGINE));
        L.t0 = pct(params, b + (FX_L1_START - FX_L1_ENGINE));
        L.t1 = pct(params, b + (FX_L1_END - FX_L1_ENGINE));
        L.toneFrom = pv(params, b + (FX_L1_TONE - FX_L1_ENGINE)) - 1;
        L.z = pct(params, b + (FX_L1_DEPTH - FX_L1_ENGINE));
    }
    fxsApplyUser(G.P, U, G.custom);

    // ---- the drawing clock
    const int rate = pv(params, FX_RATE);
    G.shootOn = rate <= 1 ? 2 : rate - 1;                               // Preset = on 2s
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    const float fps = (in_data->time_scale && in_data->time_step > 0)
        ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;
    const float frame = (float)in_data->current_time / (float)step;
    const int play = pv(params, FX_PLAY);
    float progress = pct(params, FX_PROGRESS);
    if (atRender && play == PLAY_PROGRESS && G.shootOn > 1 && bv(params, FX_STEPPROG)) {
        // Progress as it was on the first frame of this held drawing.
        const A_long holdTicks = (A_long)G.shootOn * step;
        const A_long t0 = (in_data->current_time >= 0)
            ? (in_data->current_time / holdTicks) * holdTicks
            : -(((-in_data->current_time) + holdTicks - 1) / holdTicks) * holdTicks;
        if (t0 != in_data->current_time) {
            CheckedParam held(in_data, FX_PROGRESS, t0);
            if (held.ok) progress = (float)held.def.u.fs_d.value / 100.0f;
        }
    }
    const float dur = fv(params, FX_DURATION) > 0.5f ? fv(params, FX_DURATION) * 24.0f / fps : G.P.dur;
    const FxsClock ck = fxsClock(frame, fps, play, progress, dur, fv(params, FX_START),
                                 pct(params, FX_SPEED), G.shootOn, G.P.loop, fv(params, FX_LOOPGAP));

    // ---- placement
    FxsFrame& F = G.F;
    G.unitPx = fv(params, FX_SIZE) * pct(params, FX_SCALE) * ds;
    F.w = w; F.h = h; F.unitPx = G.unitPx;
    F.posX = (float)FIX_2_FLOAT(params[FX_POS]->u.td.x_value) + (float)orgX;
    F.posY = (float)FIX_2_FLOAT(params[FX_POS]->u.td.y_value) + (float)orgY;
    F.depthPx = fv(params, FX_DEPTH) * ds;
    F.rotRad = av(params, FX_ROT) * kPI / 180.0f;
    const int flip = pv(params, FX_FLIP);
    F.stretchX = pct(params, FX_STRX) * ((flip == 2 || flip == 4) ? -1.0f : 1.0f);
    F.stretchY = pct(params, FX_STRY) * ((flip == 3 || flip == 4) ? -1.0f : 1.0f);
    F.U = ck.U; F.clockSec = ck.clockSec; F.hold = ck.hold;
    F.seed = (uint32_t)(int)fv(params, FX_SEED) + 1u;
    F.fog = pct(params, FX_FOG); F.fogCol = cv(params, FX_FOGCOL);
    F.dofPx = pct(params, FX_DOF) * 30.0f * ds;
    F.focusPx = fv(params, FX_FOCUS) * ds;

    // ---- look
    FxsLookUser& LU = G.LU;
    LU.glow = pct(params, FX_GLOW); LU.glowRadius = pct(params, FX_GLOWR);
    LU.useGlowCol = bv(params, FX_GLOWCUSTOM); LU.glowCol = cv(params, FX_GLOWCOL);
    LU.bloom = pct(params, FX_BLOOM); LU.bloomRadius = pct(params, FX_BLOOMR);
    LU.posterize = (int)(fv(params, FX_POSTER) + 0.5f);
    LU.grain = pct(params, FX_GRAIN); LU.grainSizePx = std::max(1.0f, fv(params, FX_GRAINSIZE) * ds);
    LU.chromaPx = fv(params, FX_CHROMA) * ds; LU.chromaDeg = av(params, FX_CHROMAANG) - 90.0f;
    LU.flicker = pct(params, FX_FLICKER); LU.softPx = fv(params, FX_SOFT) * ds;

    // ---- distortion + composite
    FxsDistUser& DU = G.DU;
    DU.mode = pv(params, FX_DISTMODE) - 1;
    DU.amount = pct(params, FX_DISTAMT); DU.radius = pct(params, FX_DISTRAD);
    DU.shimmerScale = pct(params, FX_SHIMSCALE); DU.shimmerSpeed = pct(params, FX_SHIMSPEED);
    DU.rippleWidth = pct(params, FX_RIPW); DU.rippleCount = (int)(fv(params, FX_RIPCOUNT) + 0.5f);
    FxsCompP& C = G.C;
    C.fxOnly = pv(params, FX_COMPOSITE) == 2;
    C.blend = pv(params, FX_BLEND);
    C.opacity = pct(params, FX_FXOPACITY);
    C.matte = pv(params, FX_MATTE);
    C.alphaOut = pv(params, FX_ALPHA);
    C.U = ck.U; C.clockSec = ck.clockSec; C.cx = F.posX; C.cy = F.posY; C.seed = F.seed;
    fxsMakeDistort(G.P.look, DU, G.unitPx, C);
}

/*
 * Expand the buffer by exactly how far the drawing leaves the layer.  The
 * stamps are generated (not rasterised) and their bounds measured; glow and
 * distortion reach are added; the user's Extra Buffer Margin only ADDS.
 * Measured with the neutral camera: a camera move or Follow Motion that throws
 * the effect further out is what Extra Buffer Margin is for.
 */
static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef*) {
    const int lw = params[FX_INPUT]->u.ld.width, lh = params[FX_INPUT]->u.ld.height;
    const float ds = dsx(in_data);
    Gathered G;
    gather(in_data, params, lw, lh, 0, 0, false, G);
    G.F.cam = buildCamAE((float)lw, (float)lh, (float)lw, (float)lh, ds, dsy(in_data), false,
                         0, 0, 0, nullptr, nullptr, nullptr, 0.0f, fv(params, FX_FOCAL));
    float m = fv(params, FX_MARGIN) * ds;
    const FxsBounds b = fxsMeasure(G.P, G.F);
    if (b.any) {
        const FxsLookP K = fxsMakeLook(G.P.look, G.LU, G.unitPx, 1u, 0);
        const float halo = std::max(K.glow > 0.01f ? K.glowRadiusPx * 2.6f : 0.0f,
                                    K.bloom > 0.01f ? K.bloomRadiusPx * 2.6f : 0.0f)
                         + K.chromaPx + K.softPx * 2.0f + 2.0f;
        float over = 0.0f;
        over = std::max(over, -(b.x0 - halo));
        over = std::max(over, -(b.y0 - halo));
        over = std::max(over, (b.x1 + halo) - (float)lw);
        over = std::max(over, (b.y1 + halo) - (float)lh);
        m += std::max(0.0f, over);
    }
    m = clampf(m, 0.0f, 2000.0f * std::max(ds, 0.1f));
    const A_long mi = (A_long)(m + 0.5f);
    out_data->width  = lw + mi * 2;
    out_data->height = lh + mi * 2;
    out_data->origin.h = (A_short)std::min<A_long>(mi, 32767);
    out_data->origin.v = (A_short)std::min<A_long>(mi, 32767);
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[FX_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;
    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;

    Gathered G;
    gather(in_data, params, w, h, orgX, orgY, true, G);
    G.F.cam = readCamAE(in_data, (float)w, (float)h, fv(params, FX_FOCAL), bv(params, FX_USECAM));

    // ---- motion detection: this frame against an earlier one
    bool draw = true;
    Plane motionGrid;
    const bool showMotion = bv(params, FX_MDSHOW);
    if (pv(params, FX_MDMODE) == 2 && src.base) {
        const A_long step = in_data->time_step ? in_data->time_step : 1;
        const A_long back = (A_long)std::max(1.0f, fv(params, FX_MDBACK)) * step;
        CheckedParam prev(in_data, FX_INPUT, in_data->current_time - back);
        FxsMotionP M;
        M.sensitivity = pct(params, FX_MDSENS); M.threshold = pct(params, FX_MDTHRESH);
        M.smoothing = pct(params, FX_MDSMOOTH); M.maxEmitters = (int)(fv(params, FX_MDMAX) + 0.5f);
        M.follow = bv(params, FX_MDFOLLOW); M.scale = pct(params, FX_MDSCALE);
        float energy = 0.0f;
        if (prev.ok && prev.def.u.ld.data) {
            Img old; old.init(&prev.def.u.ld);
            energy = fxsDetectMotion(src, old, M, orgX, orgY, G.F.inst, showMotion ? &motionGrid : nullptr);
        }
        // Follow Motion with nothing moving stays where Position puts it;
        // emit-at-motion with nothing moving draws nothing.
        if (energy <= 0.0f && !M.follow) draw = false;
        if (!G.F.inst.empty()) { G.C.cx = G.F.inst[0].x; G.C.cy = G.F.inst[0].y; }
    }   // <- the earlier frame is checked in here, on every path

    FxsAcc acc;
    acc.init(w, h);
    if (draw) {
        fxsRender(G.P, G.F, acc);
        fxsApplyLook(acc, fxsMakeLook(G.P.look, G.LU, G.unitPx, G.F.seed, G.F.hold));
    }
    fxsComposite(src, dst, acc, orgX, orgY, G.C);      // writes every output pixel

    if (showMotion && motionGrid.w > 0 && src.w > 0 && src.h > 0) {
        for (int y = 0; y < h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const int sy = y - orgY;
            if (sy < 0 || sy >= src.h) continue;
            const int gy = std::min(motionGrid.h - 1, sy * motionGrid.h / src.h);
            for (int x = 0; x < w; ++x) {
                const int sx = x - orgX;
                if (sx < 0 || sx >= src.w) continue;
                const float e = motionGrid.at(std::min(motionGrid.w - 1, sx * motionGrid.w / src.w), gy);
                if (e <= 0.02f) continue;
                dp[x].red = to8x(dp[x].red + e * 200.0f);
                dp[x].alpha = to8x(dp[x].alpha + e * 200.0f);
            }
        }
    }
    (void)ds; (void)out_data;
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(
    PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE;
    ZTFX_LICENSE_GATE();
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:        err = About(in_data, out_data, params, output); break;
            case PF_Cmd_GLOBAL_SETUP: err = GlobalSetup(in_data, out_data, params, output); break;
            case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data, params, output); break;
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
