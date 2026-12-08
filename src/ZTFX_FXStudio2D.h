/*
 * ZTFX_FXStudio2D.h -- the engine behind "ZT 2D FX Studio".
 *
 * ONE EFFECT, EIGHTY PRESETS, ONE RENDERER.  A preset is a RECIPE: a short
 * stack of layers.  Each layer is one motion engine (what moves and how), one
 * tone setup (how the drawing is filled, in 1 to 4 flat cel tones), an edge
 * setup (how the silhouette is roughed up and torn), a timing window inside
 * the effect's life, and up to two particle systems (outer: thrown off the
 * shape; inner: pieces that live inside it).  Recipes are plain data
 * (FxsLayer / FxsPreset below) filled in by small builder functions in the
 * ZTFX_FXStudio2D_Presets_<Family>.h files; nothing in a preset file touches
 * this header.
 *
 * WHERE THIS COMES FROM
 *   ZTFX_Cel.h        included.  smaxK, easeSnap, segT, hash/noise (via
 *                     ZTFX_Common.h) are used as they are.
 *   ZTFX_FXBase2D.h   NOT included (its engines write a normalised 0..1 field
 *                     straight into a full-frame plane, with no tone data, no
 *                     paint order and no camera).  The MOTION IDEAS are copied
 *                     into this namespace and rebuilt on stamps: the stable +
 *                     per-hold random draw ("redraw"), the heading-turn bolt
 *                     walk and mid-run forks (engBranch), the curl-grows-as-f^2
 *                     tongue with a detaching top (engTongue), the path-driven
 *                     ribbon with a node count that follows the path
 *                     (engRibbon), even-slots-plus-jitter radial fans
 *                     (engRadial), the full-cycle life offsets of engShard, and
 *                     the "sustain runs off the drawing clock" rule.
 *   ZTFX_AnimeSmoke.h NOT included.  What the author liked there - closed shapes
 *                     pushed through large coherent wave-warp fields - is the
 *                     `wobble` domain warp every layer gets (fxsWarp below).
 *   ZTFX_Geo3D.h / ZTFX_CamAE.h  included; all camera placement goes through
 *                     g3Anchor / g3Project.
 *
 * HOW A LAYER IS DRAWN (the part that makes it read as drawn)
 *   1. The engine emits STAMPS in local units: discs, tapered capsules,
 *      ellipses, lenses, convex polygons, polar blobs.  Each stamp carries a
 *      true pixel signed distance (positive inside), an ALONG value (root to
 *      tip, head to tail) and a LIGHT value (lit side to shadow side).
 *   2. Stamps are transformed through the comp camera one anchor point at a
 *      time, so a stack of layers and a cloud of particles separate in depth.
 *   3. They are rasterised into a layer buffer under an OWNER rule: a painted
 *      stamp (FXS_PAINT) owns every pixel it covers, so overlapping lobes keep
 *      their own shading and a line can be drawn where one lobe sits on
 *      another - the cauliflower read.  Unpainted stamps fuse (deepest wins).
 *   4. One resolve pass turns distance into the drawing: wave-warp wobble,
 *      edge break-up, holes and end-of-life erosion, then the TONE COORDINATE
 *        t = heat + wDepth*depth + wAlong*(1-along) + wLight*light + wCell*cell
 *      cut into 1..4 flat tones at the band positions, with analytic
 *      anti-aliasing on every band edge, inner lines, highlight chips, inner
 *      particles and the outline.
 *   5. Layers composite back to front; the LOOK (glow, core bloom, posterize,
 *      grain, chromatic edge) and plate distortion are applied afterwards and
 *      never shape the drawing.
 *
 * UNITS.  Recipes are written in UNITS: 1.0 = the user's Size (300 px at
 * defaults).  Angles in recipes are degrees, 0 = up, clockwise (the AE angle
 * convention).  Times are fractions of the effect's life (0..1).  Everything
 * the engine receives in pixels has ALREADY been multiplied by the downsample
 * factor by the caller.
 *
 * Portable C++17: no threads, no file I/O, no platform headers.
 */

#pragma once

#include "ZTFX_Cel.h"
#include "ZTFX_Geo3D.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ztfx {
namespace fxs {

/* ========================================================================
 *  1. THE RECIPE FORMAT
 * ======================================================================== */

/* Motion engines.  The numbers are stored in saved projects through the user
 * Layer slots' popup, so this order is FIXED; add new engines at the end. */
enum FxsEngine {
    ENG_NONE = 0,   // no body; the layer is only its particles
    ENG_TONGUE,     // flame licks, aura spikes, splash crowns, drips
    ENG_PUFF,       // cauliflower smoke/dust/explosion masses made of lobes
    ENG_BOLT,       // lightning, cracks, tendrils
    ENG_RIBBON,     // slashes, trails, swooshes, beams, speed lines, spirals
    ENG_RADIAL,     // hit sparks, star bursts, streak fans, focus lines
    ENG_RING,       // shockwaves, ripples, broken arcs, domes
    ENG_BLOB,       // orbs, goo, flash frames, fireball cores
    ENG_SHARD,      // angular chunks: debris, ice, glass
    ENG_GLYPH,      // drawn circles with ticks, polygons and marks
    ENG_COUNT
};
#define ZTFX_FXS_ENGINE_MENU \
    "Off|Tongues (flame, crown)|Puffs (smoke, cloud)|Bolts (lightning, cracks)|" \
    "Ribbons (slash, trail)|Radial (spikes, streaks)|Rings (shockwave)|" \
    "Blob (orb, flash)|Shards (debris)|Glyph (circle)|Particles Only"

/* Particle shapes.  1-based: this is also the user popup order (after its
 * leading "Preset" entry), so it is FIXED too. */
enum FxsPShape {
    PSH_DOT = 1,     // round fleck
    PSH_STREAK,      // capsule stretched along its travel (the R3 spark)
    PSH_SHARD,       // small angular chip, tumbling
    PSH_DROPLET,     // round head with a tail pointing back along its travel
    PSH_PETAL,       // pointed leaf that flips as it falls
    PSH_STAR,        // four-point glint with unequal arms
    PSH_BUBBLE,      // thin ring with a highlight chip
    PSH_COUNT
};
#define ZTFX_FXS_PSHAPE_MENU "Dot|Streak Capsule|Shard|Droplet|Petal|Star|Bubble"

enum FxsEmit {
    EM_POINT = 0,   // everything starts at the layer origin
    EM_LINE,        // along a line through the origin, across the direction;
                    // emitW = half length (units)
    EM_RING,        // on a circle of radius emitW, pointing outward
    EM_DISC         // anywhere inside a circle of radius emitW
};

enum FxsBlend { BL_NORMAL = 0, BL_ADD };

struct Rgb {
    float r, g, b;
    Rgb() : r(1), g(1), b(1) {}
    Rgb(float R, float G, float B) : r(R), g(G), b(B) {}
};
// 0xRRGGBB, the way colours are written in the preset files.
inline Rgb hex(uint32_t v) {
    return Rgb(((v >> 16) & 255u) / 255.0f, ((v >> 8) & 255u) / 255.0f, (v & 255u) / 255.0f);
}
inline Rgb mixRgb(const Rgb& a, const Rgb& b, float t) {
    return Rgb(lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t));
}

/* ------------------------------------------------------------------ shape --
 * The shape numbers of one layer.  The SAME fields are read by every engine;
 * what each one means per engine is the table in AUTHORING.md section 3 and
 * the comment above each engine below.  Fields an engine does not read are
 * ignored, so copying a layer between engines is safe.
 */
struct FxsShape {
    int   variant = 0;     // engine sub-type, see the engine's comment
    int   count   = 1;     // primary elements: tongues, lobes, bolts, copies,
                           // spikes, rings, blobs, shards. 1..200
    float len     = 1.0f;  // main reach in units: tongue height, cluster
                           // radius, bolt length, ribbon length, spike length,
                           // ring radius, blob radius, shard throw. 0.05..4
    float wid     = 0.12f; // thickness in units: tongue half-width, lobe
                           // radius, bolt half-width, ribbon width, spike
                           // width, ring stroke, shard size. 0.004..1.5
    float taper   = 0.5f;  // 0 = blunt/even, 1 = long sharp points
    float round   = 0.5f;  // 0 = angular/pointed, 1 = soft/round ends
    float curl    = 0.4f;  // bend: tongue S-curl, ribbon curve, puff swirl,
                           // bolt bow. 0..1.5 (negative mirrors)
    float curlFreq = 1.0f; // waves along the length for curl. 0.3..3
    float spread  = 360.0f;// angular fan in DEGREES (360 = all the way round).
                           // TONGUE / BOLT / RIBBON copies want 10..60: set it
    float var     = 0.5f;  // size variation between elements. 0 = identical
                           // (never use 0: twinning reads as procedural), 1 = wild
    float jag     = 0.3f;  // angularity: bolt kink, ring radius wobble, blob
                           // outline variance, ribbon notch cuts. 0..1
    float sub     = 0.0f;  // secondary detail: detached flame tops, sub-lobes,
                           // forks, tear spikes, ring gaps, blob spikes. 0..1
    float inner   = 0.0f;  // inner radius / gap / scatter in units (engine)
    float arc     = 2.2f;  // RIBBON arc span in RADIANS; RING/GLYPH unused
    float turns   = 1.5f;  // RIBBON spiral turns
    float ecc     = 1.0f;  // vertical squash: 1 = circle, 0.3 = lying on the
                           // ground. RING, PUFF hole, BLOB, GLYPH, SHARD elongation
    float travel  = 0.5f;  // how far things move over the layer's life (engine)
    float rise    = 0.0f;  // drift against gravity, units over the life
    float gravity = 0.0f;  // fall, units over the life (SHARD, TONGUE drips)
    float spin    = 0.0f;  // turns over the life (SHARD tumble, GLYPH/RING turn)
    int   lobes   = 7;     // BLOB outline points, BOLT segments, RING arcs,
                           // GLYPH polygon sides. 3..24
    float asym    = 0.3f;  // lopsidedness: one side bigger/longer. 0 = even
                           // (avoid), 0.3 typical, 1 = very one-sided
};

/* ------------------------------------------------------------------- tone --
 * How the silhouette is filled.  col[0] is the OUTER / darkest tone, col[3]
 * the HOTTEST / innermost.  With tones = 2 only col[0] and col[1] are used.
 *
 * The tone coordinate t of a pixel is
 *     t = heat + wDepth*D + wAlong*(1-A) + wLight*L + wCell*C
 *   D  0 at the silhouette, 1 at `depth` units inside it  -> inner shapes that
 *      echo the outline (cel fire, energy, slashes)
 *   A  0 at the root/head of the stamp, 1 at its tip/tail -> hot root, cool tip
 *   L  0 on the shadow side, 1 on the lit side of each lobe (crescent shadows;
 *      for ribbons: 0 inner edge, 1 outer edge)
 *   C  a held cellular pattern, -0.5..1 (flake-shaped inner cel patches: the
 *      R4 explosion interior)
 * and the pixel gets tone 0 below band[0], 1 above band[0], 2 above band[1],
 * 3 above band[2].  Keep the weights summing to about 1.
 */
struct FxsTone {
    int   tones = 2;                 // 1..4 flat tones
    Rgb   col[4];                    // tone colours, outer -> core
    Rgb   hi;                        // highlight chip / particle core colour
    float band[3] = { 0.30f, 0.55f, 0.80f };   // band positions in t, rising
    float wDepth = 1.0f;             // weight of depth-inside-the-shape
    float depth  = 0.10f;            // units at which D reaches 1. 0.02..0.5
    float wAlong = 0.0f;             // weight of root-to-tip
    float wLight = 0.0f;             // weight of lit-side (lobes, ribbons)
    float wCell  = 0.0f;             // weight of the cellular inner patches
    float cell   = 0.14f;            // cell size in units. 0.04..0.5
    float heat0  = 0.0f;             // added to t at the layer's birth
    float heat1  = 0.0f;             // ... and at its death (negative = the hot
                                     // tones shrink to islands as it ages)
    float lightDir = 315.0f;         // where the light comes FROM, degrees
                                     // (0 = above, 315 = upper left)
    float chips  = 0.0f;             // highlight chips amount 0..1
    float chipSize = 1.0f;           // chip size multiplier
    float innerLine = 0.0f;          // line where one painted lobe overlaps
                                     // another, in px at Size 300. 0 = off, 1.5..3
    int   lineTone = 0;              // which tone colour that line uses, 0..3;
                                     // 4 = the outline colour
    bool  outline = false;           // drawn ink outline round the silhouette
    float outlineW = 0.008f;         // its width in units
    Rgb   outlineCol = Rgb(0.06f, 0.04f, 0.08f);
    float opacity = 1.0f;
    int   blend = BL_NORMAL;         // BL_ADD for pure light (flashes)
    bool  ghost = false;             // draws NOTHING visible; the layer only
                                     // feeds the plate-distortion mask (heat haze)
};

/* ------------------------------------------------------------------- edge --
 * What happens to the silhouette after the stamps are laid down.
 */
struct FxsEdge {
    float wobble = 0.010f;     // wave-warp amplitude in units: big coherent
                               // push that makes straight edges hand-drawn. 0..0.06
    float wobbleFreq = 3.0f;   // waves per unit. 1..8
    float breakup = 0.0f;      // small edge bite in units (rough, dry-brush
                               // edge). 0..0.04. Too much = fractal; keep low
    float breakupFreq = 14.0f; // bites per unit. 6..40
    float holes = 0.0f;        // holes torn inside the shape for its whole
                               // life. 0..1
    float erode = 0.0f;        // end-of-life break-up: after timing.breakAt the
                               // shape is eaten into pieces. 0 = just shrinks, 1 = heavy
    float holeSize = 0.16f;    // hole / erosion patch size in units. 0.05..0.5
};

/* ----------------------------------------------------------------- timing --
 * Where the layer lives inside the effect's life and how it is drawn in time.
 */
struct FxsTiming {
    float t0 = 0.0f;       // effect progress at which the layer is born
    float t1 = 1.0f;       // ... and at which it is gone
    float grow = 0.25f;    // fraction of the layer's own life spent reaching
                           // full size (fast attack: easeSnap)
    float breakAt = 0.55f; // fraction of its life where break-up / thinning starts
    bool  loop = false;    // sustained layer: its elements cycle on the drawing
                           // clock for as long as it is alive (fire, auras)
    float cycle = 1.0f;    // seconds per element cycle when loop is on
    float redraw = 0.5f;   // 0 = one shape warping, 1 = fully re-rolled each
                           // drawing. 0.3..0.7 for masses, 1 for lightning
    float expand = 0.0f;   // extra size gained over the life after `grow`
                           // (0.3 = ends 30% bigger)
    float driftX = 0.0f;   // the whole layer slides this far over its life,
    float driftY = 0.0f;   // in units (y negative = up)
};

/* -------------------------------------------------------------- particles --
 * One particle system.  Closed form in time, so it scrubs.
 */
struct FxsParticles {
    int   count = 0;         // 0 = off. 1..400
    int   shape = PSH_DOT;    // FxsPShape
    float size  = 0.03f;     // units
    float sizeVar = 0.6f;    // 0..1
    float speed = 1.0f;      // distance travelled over a particle's life, units.
                             // NEGATIVE = flies inward to the origin (charge-up)
    float speedVar = 0.6f;   // 0..1
    float spread = 360.0f;   // degrees round the layer direction
    float gravity = 0.0f;    // fall over the particle life, units (negative rises)
    float drag = 2.0f;       // 0 = constant speed, 4 = stops dead early
    float life = 0.6f;       // particle life as a fraction of the LAYER life
    float stagger = 0.25f;   // births are spread over this fraction of the layer life
    float trail = 1.0f;      // streak / droplet-tail length multiplier
    float spin = 1.0f;       // tumble rate (shard, petal, star)
    float startR = 0.0f;     // born on a circle this far from the origin, units
    int   tone = 3;          // colour: tone index 0..3 of the layer, 4 = highlight
    int   core = -1;         // second colour for a hot core / rim: -1 none,
                             // 0..3 tone, 4 = highlight
    float twinkle = 0.0f;    // 0..1 chance a particle is absent on a drawing
    float zSpread = 0.0f;    // depth scatter in units (parallax under a camera)
    bool  loop = false;      // births repeat forever on the drawing clock
    float cycle = 1.0f;      // seconds per particle cycle when loop is on
    bool  useCustom = false; // set by the user's Particle Colour = Custom
    Rgb   custom;
};

/* ------------------------------------------------------------------ layer -- */
struct FxsLayer {
    int   engine = ENG_NONE;
    float ox = 0.0f, oy = 0.0f;  // origin offset from the effect position, units
    float dir = 0.0f;            // direction in degrees, 0 = up, clockwise
    float z = 0.0f;              // depth offset in units: positive = farther.
                                 // Scaled by the user's Depth Layering
    int   emit = EM_POINT;       // FxsEmit
    float emitW = 0.0f;          // emitter half-length / radius, units
    FxsShape shape;
    FxsTone  tone;
    FxsEdge  edge;
    FxsTiming time;
    FxsParticles outer;          // thrown off the shape
    FxsParticles inner;          // live inside the shape (clipped to it)
};

/* ------------------------------------------------------------------- look --
 * Preset defaults for the look stage and plate distortion.  The user's Glow
 * and Look / Distortion controls multiply these.
 */
enum FxsDistort { DIS_NONE = 0, DIS_HEAT, DIS_RIPPLE, DIS_BOTH };

struct FxsLook {
    float glow = 0.6f;         // glow amount 0..2
    float glowRadius = 0.10f;  // units
    Rgb   glowCol;             // tint; set useGlowCol or it follows the drawing
    bool  useGlowCol = false;
    float bloom = 0.5f;        // core bloom: tight white-hot bloom on the
                               // hottest tone only. 0..2
    float bloomRadius = 0.03f; // units
    int   distort = DIS_NONE;  // plate distortion under the effect
    float distAmount = 0.0f;   // displacement in units (0.02 = 6 px at Size 300)
    float distRadius = 0.5f;   // reach of the distortion from the drawing, units
};

/* ----------------------------------------------------------------- preset -- */
static const int kFxsMaxLayers = 8;      // recipe layers
static const int kFxsUserLayers = 3;     // the Design-mode Layer slots

struct FxsPreset {
    const char* name = "";
    int   nLayers = 0;
    FxsLayer layer[kFxsMaxLayers + kFxsUserLayers];
    float dur = 24.0f;       // life in frames at 24 fps when Play Mode = Auto
    bool  loop = false;      // sustained effect (fire, aura): in Auto it grows in
                             // and then holds for ever; Progress 50% is the hold
    FxsLook look;

    // Add a layer and get it back to fill in.
    FxsLayer& add(int engine) {
        FxsLayer& L = layer[std::min(nLayers, kFxsMaxLayers + kFxsUserLayers - 1)];
        if (nLayers < kFxsMaxLayers + kFxsUserLayers) ++nLayers;
        L = FxsLayer();
        L.engine = engine;
        return L;
    }
};

typedef void (*FxsBuildFn)(FxsPreset&);

/* One slot of a family table.  `build` is null for a slot nobody has authored
 * yet: the name still appears in the popup (so the popup never changes once
 * shipped) and the slot renders nothing. */
struct FxsPresetEntry {
    const char* name;
    FxsBuildFn  build;
};

/* ------------------------------------------------------- tone conveniences --
 * Small helpers for preset authors.  They only fill fields; nothing here is
 * required.
 */
inline void fxsTones2(FxsTone& t, uint32_t outer, uint32_t core, float band) {
    t.tones = 2; t.col[0] = hex(outer); t.col[1] = hex(core); t.band[0] = band;
}
inline void fxsTones3(FxsTone& t, uint32_t c0, uint32_t c1, uint32_t c2,
                      float b0, float b1) {
    t.tones = 3; t.col[0] = hex(c0); t.col[1] = hex(c1); t.col[2] = hex(c2);
    t.band[0] = b0; t.band[1] = b1;
}
inline void fxsTones4(FxsTone& t, uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3,
                      float b0, float b1, float b2) {
    t.tones = 4; t.col[0] = hex(c0); t.col[1] = hex(c1); t.col[2] = hex(c2);
    t.col[3] = hex(c3); t.band[0] = b0; t.band[1] = b1; t.band[2] = b2;
}
inline void fxsFlat(FxsTone& t, uint32_t c) {
    t.tones = 1; t.col[0] = t.col[1] = t.col[2] = t.col[3] = hex(c);
}

/* ========================================================================
 *  2. USER MODIFIERS
 *  Every control of the plugin is a multiplier or an offset on the recipe,
 *  neutral at its default, so a refined recipe never breaks an old project.
 * ======================================================================== */
struct FxsUserLayer {
    int   engine = 0;        // 0 off, 1..ENG_COUNT-1 engine, ENG_COUNT = particles only
    int   variant = 0;
    float count = 6.0f;
    float size = 1.0f;       // multiplies len
    float width = 1.0f;      // multiplies wid
    float ox = 0.0f, oy = 0.0f;   // units
    float dir = 0.0f;        // degrees
    float t0 = 0.0f, t1 = 1.0f;
    int   toneFrom = 0;      // 0 = follow the preset's first layer, 1..4 = flat tone n
    float z = 0.0f;
};

struct FxsUser {
    // shape
    float length = 1.0f, width = 1.0f;
    float taper = 0.0f, round = 0.0f;         // offsets, -1..1
    float breakup = 1.0f, wobble = 1.0f;      // multipliers
    float holes = 0.0f;                       // added, 0..1
    float asym = 1.0f, detail = 1.0f, count = 1.0f, curl = 1.0f, jag = 1.0f;
    float spread = 1.0f;
    float emitW = 1.0f;
    float dirDeg = 0.0f;                      // added to every layer direction
    float redraw = 1.0f;
    // tones
    bool  presetColours = true;
    int   toneCount = 0;                      // 0 = preset, 1..4
    Rgb   tone[4];
    Rgb   hi;
    float bandShift = 0.0f;                   // added to every band
    float bandSpread = 1.0f;                  // bands scaled about 0.5
    float innerAmount = 1.0f;                 // multiplies wCell and the depth reach
    float cellSize = 1.0f;
    float heat = 0.0f;
    float chips = 1.0f, chipSize = 1.0f;
    float lightDeg = 0.0f;
    int   outline = 0;                        // 0 preset, 1 on, 2 off
    float outlineW = 1.0f;
    Rgb   outlineCol = Rgb(0.06f, 0.04f, 0.08f);
    float innerLines = 1.0f;
    float hue = 0.0f;                         // degrees
    float sat = 1.0f, bright = 1.0f;
    float opacity = 1.0f;
    // particles
    int   outerMode = 0;                      // 0 preset, 1 on (adds a default
                                              // system where the recipe has none), 2 off
    float pCount = 1.0f, pSize = 1.0f, pSpeed = 1.0f, pSpread = 1.0f;
    float pGravity = 0.0f, pDrag = 0.0f;      // added
    int   pShape = 0;                         // 0 preset, else FxsPShape
    float pTrail = 1.0f, pLife = 1.0f, pSizeVar = 1.0f, pSpin = 1.0f;
    float pStartR = 0.0f;                     // added, units
    float pTwinkle = 0.0f;                    // added
    int   pColour = 0;                        // 0 preset, 1..4 tone, 5 highlight, 6 custom
    Rgb   pCustom;
    float pDepth = 1.0f;                      // multiplies zSpread (adds 0.4 when > 1 on a flat system)
    int   innerMode = 0;
    float iCount = 1.0f, iSize = 1.0f, iSpeed = 1.0f, iLife = 1.0f, iSpread = 1.0f;
    int   iShape = 0;
    int   iColour = 0;
    Rgb   iCustom;
    // design slots
    FxsUserLayer slot[kFxsUserLayers];
    // 3D
    float depthLayering = 1.0f;
};

/* ========================================================================
 *  3. SMALL MATHS
 * ======================================================================== */
static const float kTau = 6.28318531f;

// Recipe degrees (0 = up, clockwise) -> radians in screen space (y down).
inline float degDir(float deg) { return (deg - 90.0f) * kPI / 180.0f; }

inline float easeOutCubic(float u) { const float m = 1.0f - saturate(u); return 1.0f - m * m * m; }
inline float easeInCubic(float u) { u = saturate(u); return u * u * u; }

struct Rnd {
    uint32_t s;
    explicit Rnd(uint32_t seed) : s(seed ? seed : 1u) {}
    float f() { s = s * 1664525u + 1013904223u; return hash1(s); }
    float f(float a, float b) { return a + (b - a) * f(); }
    float sym() { return f() * 2.0f - 1.0f; }
};

inline void rgb2hsv(const Rgb& c, float& h, float& s, float& v) {
    const float mx = std::max(c.r, std::max(c.g, c.b));
    const float mn = std::min(c.r, std::min(c.g, c.b));
    v = mx; const float d = mx - mn;
    s = mx > 1e-5f ? d / mx : 0.0f;
    if (d < 1e-5f) { h = 0.0f; return; }
    if (mx == c.r) h = (c.g - c.b) / d + (c.g < c.b ? 6.0f : 0.0f);
    else if (mx == c.g) h = (c.b - c.r) / d + 2.0f;
    else h = (c.r - c.g) / d + 4.0f;
    h /= 6.0f;
}
inline Rgb hsv2rgb(float h, float s, float v) {
    h = fractf(h) * 6.0f;
    const int i = (int)h; const float f = h - (float)i;
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i % 6) {
        case 0: return Rgb(v, t, p); case 1: return Rgb(q, v, p);
        case 2: return Rgb(p, v, t); case 3: return Rgb(p, q, v);
        case 4: return Rgb(t, p, v); default: return Rgb(v, p, q);
    }
}
inline Rgb gradeRgb(const Rgb& c, float hueDeg, float sat, float bright) {
    if (std::fabs(hueDeg) < 0.01f && std::fabs(sat - 1.0f) < 0.001f
        && std::fabs(bright - 1.0f) < 0.001f) return c;
    float h, s, v; rgb2hsv(c, h, s, v);
    Rgb o = hsv2rgb(h + hueDeg / 360.0f, saturate(s * sat), v);
    o.r = saturate(o.r * bright); o.g = saturate(o.g * bright); o.b = saturate(o.b * bright);
    return o;
}

/* ========================================================================
 *  4. STAMPS
 *  What the engines emit.  Local units going in; fxsXformList() turns the
 *  list into buffer pixels through the camera.
 * ======================================================================== */
enum { SK_DISC = 0, SK_CAPS, SK_ELLIPSE, SK_LENS, SK_POLY, SK_BLOB };
enum { CH_MAIN = 0, CH_CUT, CH_CHIP, CH_INNER };
enum {
    FXS_PAINT  = 1,   // owns every pixel it covers (later stamps sit on top)
    FXS_LIT    = 2,   // LIGHT = lit-side shading of a round lobe
    FXS_ACROSS = 4    // LIGHT = position across a capsule (0 one edge, 1 the other)
};

struct Stamp {
    uint8_t kind = SK_DISC, chan = CH_MAIN, flags = 0, n = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // anchor points
    float r0 = 0, r1 = 0;                   // radii
    float rot = 0;                          // radians (ellipse, lens, blob)
    float a0 = 0, a1 = 0;                   // ALONG at the two anchors
    float z = 0;                            // local depth offset, units
    float e[6] = { 0, 0, 0, 0, 0, 0 };      // extra (poly verts 3..5, blob data)
};

struct StampList {
    std::vector<Stamp> s;
    std::vector<float> aux;       // blob outline radii
    float lightX = -0.707f, lightY = -0.707f;   // unit vector TOWARD the light

    void clear() { s.clear(); aux.clear(); }

    Stamp& disc(float x, float y, float r, int flags = 0, int chan = CH_MAIN, float along = 0.0f) {
        Stamp t; t.kind = SK_DISC; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        t.x0 = x; t.y0 = y; t.r0 = r; t.a0 = t.a1 = along;
        s.push_back(t); return s.back();
    }
    Stamp& caps(float ax, float ay, float bx, float by, float ra, float rb,
                float alongA = 0.0f, float alongB = 1.0f, int flags = 0, int chan = CH_MAIN) {
        Stamp t; t.kind = SK_CAPS; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        t.x0 = ax; t.y0 = ay; t.x1 = bx; t.y1 = by; t.r0 = ra; t.r1 = rb;
        t.a0 = alongA; t.a1 = alongB;
        s.push_back(t); return s.back();
    }
    Stamp& ellipse(float x, float y, float rx, float ry, float rot,
                   int flags = 0, int chan = CH_MAIN, float along = 0.0f) {
        Stamp t; t.kind = SK_ELLIPSE; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        t.x0 = x; t.y0 = y; t.r0 = rx; t.r1 = ry; t.rot = rot; t.a0 = t.a1 = along;
        s.push_back(t); return s.back();
    }
    // Pointed leaf: half length a along `rot`, half width b.
    Stamp& lens(float x, float y, float a, float b, float rot,
                int flags = 0, int chan = CH_MAIN, float along = 0.0f) {
        Stamp t; t.kind = SK_LENS; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        t.x0 = x; t.y0 = y; t.r0 = a; t.r1 = std::max(b, a * 0.02f); t.rot = rot;
        t.a0 = t.a1 = along;
        s.push_back(t); return s.back();
    }
    // Convex polygon, 3..5 vertices, any winding.
    Stamp& poly(const float* xs, const float* ys, int n, int flags = 0,
                int chan = CH_MAIN, float along = 0.0f) {
        Stamp t; t.kind = SK_POLY; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        n = std::max(3, std::min(n, 5)); t.n = (uint8_t)n;
        t.x0 = xs[0]; t.y0 = ys[0]; t.x1 = xs[1]; t.y1 = ys[1];
        for (int i = 2; i < n; ++i) { t.e[(i - 2) * 2] = xs[i]; t.e[(i - 2) * 2 + 1] = ys[i]; }
        t.a0 = t.a1 = along;
        s.push_back(t); return s.back();
    }
    // Polar outline: n radius multipliers round the centre. sharp 0 = smooth
    // wobble, 1 = straight edges between the points (a drawn spiky flash).
    Stamp& blob(float x, float y, float R, float rot, const float* radii, int n,
                float sharp, float squash, int flags = 0, int chan = CH_MAIN) {
        Stamp t; t.kind = SK_BLOB; t.chan = (uint8_t)chan; t.flags = (uint8_t)flags;
        t.x0 = x; t.y0 = y; t.r0 = R; t.rot = rot;
        t.e[0] = (float)aux.size(); t.e[1] = (float)n; t.e[2] = sharp;
        t.e[3] = std::max(0.05f, squash);
        float mx = 0.0f;
        for (int i = 0; i < n; ++i) { aux.push_back(radii[i]); mx = std::max(mx, radii[i]); }
        t.r1 = R * mx;      // bounding radius
        s.push_back(t); return s.back();
    }
    void translate(size_t from, float dx, float dy, float dz) {
        for (size_t i = from; i < s.size(); ++i) {
            Stamp& t = s[i];
            t.x0 += dx; t.y0 += dy; t.z += dz;
            if (t.kind == SK_CAPS || t.kind == SK_POLY) { t.x1 += dx; t.y1 += dy; }
            if (t.kind == SK_POLY)
                for (int k = 0; k < (int)t.n - 2; ++k) { t.e[k * 2] += dx; t.e[k * 2 + 1] += dy; }
        }
    }
};

/* --------------------------------------------------------------- transform --
 * Local units -> comp 3D -> buffer pixels.  Positions are projected one
 * anchor at a time (so layouts foreshorten and particles parallax); sizes use
 * the projected scale at that anchor (shapes stay facing the lens).
 */
struct Xf {
    CamAE cam;
    V3    org;              // world point of the effect origin for this layer
    float k = 1.0f;         // world units per local unit
    float cr = 1.0f, sr = 0.0f;   // user rotation
    float sx = 1.0f, sy = 1.0f;   // user stretch / flip

    bool map(float lx, float ly, float lz, float& X, float& Y, float& s) const {
        const float ax = lx * sx, ay = ly * sy;
        const float rx = ax * cr - ay * sr, ry = ax * sr + ay * cr;
        const P3 p = g3Project(cam, V3(org.x + rx * k, org.y + ry * k, org.z + lz * k));
        if (!p.ok) return false;
        X = p.x; Y = p.y; s = p.scale * k * std::sqrt(std::fabs(sx * sy));
        return true;
    }
};

// Append `in` (local) to `out` (pixels). Stamps behind the camera are dropped.
inline void fxsXformList(const StampList& in, const Xf& xf, StampList& out) {
    const size_t auxBase = out.aux.size();
    out.aux.insert(out.aux.end(), in.aux.begin(), in.aux.end());
    out.lightX = in.lightX; out.lightY = in.lightY;
    for (size_t i = 0; i < in.s.size(); ++i) {
        Stamp t = in.s[i];
        float X, Y, s;
        if (!xf.map(t.x0, t.y0, t.z, X, Y, s)) continue;
        if (s > 60000.0f || s != s) continue;
        switch (t.kind) {
            case SK_CAPS: {
                float X1, Y1, s1;
                if (!xf.map(t.x1, t.y1, t.z, X1, Y1, s1)) continue;
                t.x1 = X1; t.y1 = Y1; t.r0 *= s; t.r1 *= s1;
                break;
            }
            case SK_POLY: {
                float X1, Y1, s1;
                if (!xf.map(t.x1, t.y1, t.z, X1, Y1, s1)) continue;
                t.x1 = X1; t.y1 = Y1;
                bool ok = true;
                for (int k = 0; k < (int)t.n - 2; ++k) {
                    float Xk, Yk, sk;
                    if (!xf.map(t.e[k * 2], t.e[k * 2 + 1], t.z, Xk, Yk, sk)) { ok = false; break; }
                    t.e[k * 2] = Xk; t.e[k * 2 + 1] = Yk;
                }
                if (!ok) continue;
                break;
            }
            case SK_ELLIPSE: case SK_LENS: case SK_BLOB: {
                // Carry the angle through by mapping a second point, which
                // handles rotation, flips and camera roll in one go.
                float X1, Y1, s1;
                const float c = std::cos(t.rot), sn = std::sin(t.rot);
                if (xf.map(t.x0 + c * 0.05f, t.y0 + sn * 0.05f, t.z, X1, Y1, s1))
                    t.rot = std::atan2(Y1 - Y, X1 - X);
                t.r0 *= s; t.r1 *= s;
                if (t.kind == SK_BLOB) t.e[0] += (float)auxBase;
                break;
            }
            default: t.r0 *= s; break;
        }
        t.x0 = X; t.y0 = Y;
        out.s.push_back(t);
    }
}

// Pixel bounds of a transformed stamp.
inline void fxsStampBounds(const Stamp& t, float& x0, float& y0, float& x1, float& y1) {
    switch (t.kind) {
        case SK_CAPS: {
            const float r = std::max(t.r0, t.r1);
            x0 = std::min(t.x0, t.x1) - r; x1 = std::max(t.x0, t.x1) + r;
            y0 = std::min(t.y0, t.y1) - r; y1 = std::max(t.y0, t.y1) + r;
            break;
        }
        case SK_POLY: {
            x0 = std::min(t.x0, t.x1); x1 = std::max(t.x0, t.x1);
            y0 = std::min(t.y0, t.y1); y1 = std::max(t.y0, t.y1);
            for (int k = 0; k < (int)t.n - 2; ++k) {
                x0 = std::min(x0, t.e[k * 2]); x1 = std::max(x1, t.e[k * 2]);
                y0 = std::min(y0, t.e[k * 2 + 1]); y1 = std::max(y1, t.e[k * 2 + 1]);
            }
            break;
        }
        case SK_BLOB: {
            const float r = t.r1;
            x0 = t.x0 - r; x1 = t.x0 + r; y0 = t.y0 - r; y1 = t.y0 + r;
            break;
        }
        default: {
            const float r = (t.kind == SK_DISC) ? t.r0 : std::max(t.r0, t.r1);
            x0 = t.x0 - r; x1 = t.x0 + r; y0 = t.y0 - r; y1 = t.y0 + r;
            break;
        }
    }
}

/* ========================================================================
 *  5. LAYER BUFFER, RASTER, RESOLVE
 * ======================================================================== */
struct LayerBuf {
    int x0 = 0, y0 = 0, w = 0, h = 0;      // region of the frame this covers
    Plane D;     // signed distance of the union, px, + inside
    Plane O;     // the owning stamp's OWN distance (for inner lines)
    Plane A;     // ALONG of the owner; reused as the tone coordinate
    Plane L;     // LIGHT of the owner
    Plane C;     // cut stamps (subtract)
    Plane H;     // highlight chips
    Plane P;     // inner particles
    Plane WX, WY;   // wave-warp offsets
    bool hasC = false, hasH = false, hasP = false, hasW = false;
};

static const float kFxsFar = -1.0e6f;

// Signed distance of one transformed stamp at (qx, qy). Also returns ALONG
// and LIGHT.  Positive inside, in pixels.
inline float fxsStampDist(const Stamp& t, const StampList& list, float qx, float qy,
                          float& along, float& light) {
    along = t.a0; light = 0.5f;
    switch (t.kind) {
        case SK_DISC: {
            const float dx = qx - t.x0, dy = qy - t.y0;
            const float d = t.r0 - std::sqrt(dx * dx + dy * dy);
            if ((t.flags & FXS_LIT) && d > -2.0f) {
                // Lit side = an offset disc; what is left over is the shadow
                // crescent, which is how a cel lobe is actually drawn.
                const float ox = dx - list.lightX * t.r0 * 0.20f;
                const float oy = dy - list.lightY * t.r0 * 0.20f;
                const float k = std::sqrt(ox * ox + oy * oy) / std::max(0.5f, t.r0);
                light = saturate(0.5f + (0.84f - k) * 0.9f);
            }
            return d;
        }
        case SK_CAPS: {
            const float vx = t.x1 - t.x0, vy = t.y1 - t.y0;
            const float L2 = vx * vx + vy * vy;
            float u = 0.0f;
            if (L2 > 1e-6f) u = saturate(((qx - t.x0) * vx + (qy - t.y0) * vy) / L2);
            const float cx = t.x0 + vx * u, cy = t.y0 + vy * u;
            const float dx = qx - cx, dy = qy - cy;
            const float r = lerpf(t.r0, t.r1, u);
            along = lerpf(t.a0, t.a1, u);
            if (t.flags & FXS_ACROSS) {
                const float side = (vx * (qy - t.y0) - vy * (qx - t.x0))
                                 / std::max(1e-3f, std::sqrt(L2));
                light = saturate(0.5f + 0.5f * side / std::max(0.5f, r));
            }
            return r - std::sqrt(dx * dx + dy * dy);
        }
        case SK_ELLIPSE: {
            const float c = std::cos(t.rot), s = std::sin(t.rot);
            const float dx = qx - t.x0, dy = qy - t.y0;
            const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
            const float rx = std::max(0.3f, t.r0), ry = std::max(0.3f, t.r1);
            const float k0 = std::sqrt((lx / rx) * (lx / rx) + (ly / ry) * (ly / ry));
            const float k1 = std::sqrt((lx / (rx * rx)) * (lx / (rx * rx))
                                     + (ly / (ry * ry)) * (ly / (ry * ry)));
            if (k1 < 1e-6f) return std::min(rx, ry);
            if (t.flags & FXS_LIT) {
                const float ox = dx - list.lightX * ry * 0.20f, oy = dy - list.lightY * ry * 0.20f;
                const float ex = (ox * c + oy * s) / rx, ey = (-ox * s + oy * c) / ry;
                light = saturate(0.5f + (0.84f - std::sqrt(ex * ex + ey * ey)) * 0.9f);
            }
            return k0 * (1.0f - k0) / k1;
        }
        case SK_LENS: {
            const float c = std::cos(t.rot), s = std::sin(t.rot);
            const float dx = qx - t.x0, dy = qy - t.y0;
            const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
            const float a = std::max(0.3f, t.r0), b = std::max(0.15f, std::min(t.r1, a));
            const float R = (a * a + b * b) / (2.0f * b);
            const float off = R - b;
            const float d1 = R - std::sqrt(lx * lx + (ly + off) * (ly + off));
            const float d2 = R - std::sqrt(lx * lx + (ly - off) * (ly - off));
            along = saturate(0.5f + 0.5f * lx / a);
            light = saturate(0.5f + 0.5f * ly / b);
            return std::min(d1, d2);
        }
        case SK_POLY: {
            float xs[5], ys[5];
            const int n = t.n;
            xs[0] = t.x0; ys[0] = t.y0; xs[1] = t.x1; ys[1] = t.y1;
            for (int i = 2; i < n; ++i) { xs[i] = t.e[(i - 2) * 2]; ys[i] = t.e[(i - 2) * 2 + 1]; }
            float area2 = 0.0f;
            for (int i = 0; i < n; ++i) {
                const int j = (i + 1) % n;
                area2 += xs[i] * ys[j] - xs[j] * ys[i];
            }
            const float sgn = area2 >= 0.0f ? 1.0f : -1.0f;
            float dmin = 1.0e9f;
            for (int i = 0; i < n; ++i) {
                const int j = (i + 1) % n;
                const float ex = xs[j] - xs[i], ey = ys[j] - ys[i];
                const float len = std::sqrt(ex * ex + ey * ey);
                if (len < 1e-4f) continue;
                dmin = std::min(dmin, sgn * (ex * (qy - ys[i]) - ey * (qx - xs[i])) / len);
            }
            return dmin > 1.0e8f ? kFxsFar : dmin;
        }
        default: {   // SK_BLOB
            const float c = std::cos(t.rot), s = std::sin(t.rot);
            const float dx = qx - t.x0, dy = qy - t.y0;
            const float lx = dx * c + dy * s, ly = (-dx * s + dy * c) / t.e[3];
            const int n = std::max(3, (int)t.e[1]);
            const float* rad = &list.aux[(size_t)t.e[0]];
            float ang = std::atan2(ly, lx);
            if (ang < 0.0f) ang += kTau;
            const float step = kTau / (float)n;
            float fi = ang / step;
            int i0 = (int)fi; if (i0 >= n) i0 = n - 1;
            const float f = fi - (float)i0;
            const int i1 = (i0 + 1) % n;
            const float ra = rad[i0] * t.r0, rb = rad[i1] * t.r0;
            const float rho = std::sqrt(lx * lx + ly * ly);
            // smooth: eased radius between the two points
            const float fs = f * f * (3.0f - 2.0f * f);
            const float dSmooth = lerpf(ra, rb, fs) - rho;
            along = saturate(rho / std::max(1.0f, t.r1));
            if (t.e[2] < 0.02f) return dSmooth;
            // sharp: true distance to the chord between the two points
            const float a0 = (float)i0 * step, a1 = a0 + step;
            const float p0x = std::cos(a0) * ra, p0y = std::sin(a0) * ra;
            const float p1x = std::cos(a1) * rb, p1y = std::sin(a1) * rb;
            const float ex = p1x - p0x, ey = p1y - p0y;
            const float el = std::max(1e-3f, std::sqrt(ex * ex + ey * ey));
            const float dChord = (ex * (ly - p0y) - ey * (lx - p0x)) / el;
            return lerpf(dSmooth, dChord, saturate(t.e[2]));
        }
    }
}

// Lay a transformed list into a layer buffer.
inline void fxsRaster(const StampList& list, LayerBuf& B, float pad) {
    for (size_t i = 0; i < list.s.size(); ++i) {
        const Stamp& t = list.s[i];
        float fx0, fy0, fx1, fy1;
        fxsStampBounds(t, fx0, fy0, fx1, fy1);
        const float pd = (t.chan == CH_MAIN) ? pad : 2.0f;
        int x0 = (int)std::floor(fx0 - pd) - B.x0, x1 = (int)std::ceil(fx1 + pd) - B.x0;
        int y0 = (int)std::floor(fy0 - pd) - B.y0, y1 = (int)std::ceil(fy1 + pd) - B.y0;
        if (x1 < 0 || y1 < 0 || x0 >= B.w || y0 >= B.h) continue;
        x0 = std::max(x0, 0); y0 = std::max(y0, 0);
        x1 = std::min(x1, B.w - 1); y1 = std::min(y1, B.h - 1);
        Plane* target = (t.chan == CH_CUT) ? &B.C : (t.chan == CH_CHIP) ? &B.H
                      : (t.chan == CH_INNER) ? &B.P : nullptr;
        const bool paint = (t.flags & FXS_PAINT) != 0;
        for (int y = y0; y <= y1; ++y) {
            float* dRow = B.D.row(y);
            float* oRow = B.O.row(y);
            float* aRow = B.A.row(y);
            float* lRow = B.L.row(y);
            float* tRow = target ? target->row(y) : nullptr;
            const float* wx = B.hasW ? B.WX.row(y) : nullptr;
            const float* wy = B.hasW ? B.WY.row(y) : nullptr;
            const float py = (float)(y + B.y0) + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                float qx = (float)(x + B.x0) + 0.5f, qy = py;
                if (wx) { qx += wx[x]; qy += wy[x]; }
                float al, li;
                const float d = fxsStampDist(t, list, qx, qy, al, li);
                if (tRow) { if (d > tRow[x]) tRow[x] = d; continue; }
                if (d > dRow[x] || (paint && d > 0.0f)) { aRow[x] = al; lRow[x] = li; oRow[x] = d; }
                if (d > dRow[x]) dRow[x] = d;
            }
        }
    }
}

// Held cellular pattern, -0.5..1: a per-cell value, pulled down at cell
// borders so neighbouring cells of the same tone still separate.
inline float fxsCell(float x, float y, uint32_t seed) {
    const float xi = std::floor(x), yi = std::floor(y);
    float f1 = 9.0f, f2 = 9.0f; uint32_t id = 0;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            const uint32_t cx = (uint32_t)(int32_t)(xi + (float)ox);
            const uint32_t cy = (uint32_t)(int32_t)(yi + (float)oy);
            const uint32_t cid = (cx * 73856093u) ^ (cy * 19349663u) ^ (seed * 83492791u);
            const float px = xi + (float)ox + 0.15f + 0.7f * hash1(cid);
            const float py = yi + (float)oy + 0.15f + 0.7f * hash1(cid + 17u);
            // Anisotropic metric: flakes, not bubbles.
            const float dx = (x - px), dy = (y - py) * 1.35f;
            const float d = dx * dx + dy * dy;
            if (d < f1) { f2 = f1; f1 = d; id = cid; }
            else if (d < f2) f2 = d;
        }
    }
    const float edge = std::sqrt(f2) - std::sqrt(f1);
    return hash1(id + 5u) - 0.5f * (1.0f - smoothstepf(0.0f, 0.16f, edge));
}

struct FxsAcc {
    int w = 0, h = 0;
    Plane R, G, B, A;     // premultiplied FX
    Plane M;              // hot mask (hottest tone / highlights), for core bloom
    Plane Dm;             // everything drawn, ghosts included: plate-distortion mask
    void init(int W, int H) { w = W; h = H; R.init(W, H); G.init(W, H); B.init(W, H); A.init(W, H); M.init(W, H); Dm.init(W, H); }
};

struct ResolveCtx {
    FxsTone T;
    FxsEdge E;
    float unit = 300.0f;         // px per unit at this layer
    float u = 0.5f;              // layer life 0..1
    float brk = 0.0f;            // 0..1 break-up progress
    uint32_t seed = 1u, holdSeed = 1u;
    float redraw = 0.5f;
    float cx = 0.0f, cy = 0.0f;  // pattern origin, px
    float fog = 0.0f; Rgb fogCol;
    float blurPx = 0.0f;         // depth-of-field blur
    Rgb   innerCol;
    float lineScale = 1.0f;      // px scale for innerLine (unit / 300)
};

/*
 * Rasterise a transformed stamp list as one layer and composite it into acc.
 * This is the single place a drawing is turned into pixels; bodies, outer
 * particles and design slots all come through here, which is what keeps them
 * looking like one hand drew them.
 */
inline void fxsDrawLayer(const StampList& list, const ResolveCtx& R, FxsAcc& acc) {
    if (list.s.empty()) return;
    const FxsTone& T = R.T;
    const FxsEdge& E = R.E;
    const float ow = T.outline ? std::max(0.0f, T.outlineW * R.unit) : 0.0f;
    const float wobPx = std::max(0.0f, E.wobble * R.unit);
    const float bkPx = std::max(0.0f, E.breakup * R.unit);
    const float pad = ow + wobPx * 1.6f + 3.0f + R.blurPx * 3.0f;

    // ---- bounds
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    bool hasC = false, hasH = false, hasP = false, any = false;
    for (size_t i = 0; i < list.s.size(); ++i) {
        const Stamp& t = list.s[i];
        if (t.chan == CH_CUT) { hasC = true; continue; }
        if (t.chan == CH_CHIP) { hasH = true; continue; }
        if (t.chan == CH_INNER) { hasP = true; continue; }
        float x0, y0, x1, y1;
        fxsStampBounds(t, x0, y0, x1, y1);
        bx0 = std::min(bx0, x0); by0 = std::min(by0, y0);
        bx1 = std::max(bx1, x1); by1 = std::max(by1, y1);
        any = true;
    }
    if (!any) return;
    LayerBuf B;
    B.x0 = std::max(0, (int)std::floor(std::max(bx0 - pad, -1.0e6f)));
    B.y0 = std::max(0, (int)std::floor(std::max(by0 - pad, -1.0e6f)));
    const int ex = std::min(acc.w, (int)std::ceil(std::min(bx1 + pad, 1.0e6f)) + 1);
    const int ey = std::min(acc.h, (int)std::ceil(std::min(by1 + pad, 1.0e6f)) + 1);
    B.w = ex - B.x0; B.h = ey - B.y0;
    if (B.w <= 0 || B.h <= 0) return;

    B.D.init(B.w, B.h); std::fill(B.D.v.begin(), B.D.v.end(), kFxsFar);
    B.O.init(B.w, B.h); B.A.init(B.w, B.h); B.L.init(B.w, B.h);
    if (hasC) { B.C.init(B.w, B.h); std::fill(B.C.v.begin(), B.C.v.end(), kFxsFar); B.hasC = true; }
    if (hasH) { B.H.init(B.w, B.h); std::fill(B.H.v.begin(), B.H.v.end(), kFxsFar); B.hasH = true; }
    if (hasP) { B.P.init(B.w, B.h); std::fill(B.P.v.begin(), B.P.v.end(), kFxsFar); B.hasP = true; }

    // ---- wave warp: two crossed sine fields per axis, re-phased per drawing.
    // Large and coherent on purpose; this is the "push the shape through a
    // wave warp" move, not noise.
    if (wobPx > 0.05f) {
        B.WX.init(B.w, B.h); B.WY.init(B.w, B.h); B.hasW = true;
        const float fq = kTau * std::max(0.2f, E.wobbleFreq) / std::max(8.0f, R.unit);
        const float mixH = saturate(R.redraw * 0.8f);
        float ph[4];
        for (int k = 0; k < 4; ++k)
            ph[k] = kTau * lerpf(hash2(R.seed, 40u + (uint32_t)k),
                                 hash2(R.holdSeed, 60u + (uint32_t)k), mixH);
        for (int y = 0; y < B.h; ++y) {
            float* wx = B.WX.row(y); float* wy = B.WY.row(y);
            const float py = (float)(y + B.y0) - R.cy;
            const float sy1 = std::sin(py * fq + ph[0]);
            for (int x = 0; x < B.w; ++x) {
                const float px = (float)(x + B.x0) - R.cx;
                wx[x] = wobPx * (0.7f * sy1 + 0.45f * std::sin((px * 0.6f + py * 0.8f) * fq * 1.7f + ph[1]));
                wy[x] = wobPx * (0.7f * std::sin(px * fq + ph[2])
                               + 0.45f * std::sin((px * 0.8f - py * 0.6f) * fq * 1.7f + ph[3]));
            }
        }
    }

    fxsRaster(list, B, pad);

    // ---- pass 1: final distance and tone coordinate
    const uint32_t boilSeed = R.seed * 7919u + (R.redraw > 0.15f ? R.holdSeed : 0u);
    const float fb = std::max(2.0f, E.breakupFreq) / std::max(8.0f, R.unit);
    const float holeF = 1.0f / std::max(4.0f, E.holeSize * R.unit);
    const float holeS = std::max(4.0f, E.holeSize * R.unit) * 1.1f;
    const float holesK = saturate(E.holes);
    const float erodeK = std::max(0.0f, E.erode) * std::pow(saturate(R.brk), 1.4f);
    const bool needHole = holesK > 0.005f || erodeK > 0.002f;
    const float holeThr = 1.0f - 0.72f * holesK;
    const float depthPx = std::max(1.5f, T.depth * R.unit);
    const float cellF = 1.0f / std::max(4.0f, T.cell * R.unit);
    const float heat = lerpf(T.heat0, T.heat1, saturate(R.u));
    const bool useCell = std::fabs(T.wCell) > 0.002f && T.tones > 1;
    // The inner patches hold for a few drawings, then are redrawn.
    const uint32_t cellSeed = R.seed * 31u + (uint32_t)((R.holdSeed / 977u) / 3u) * 131u;
    const float holeOx = hash2(R.seed, 91u) * 64.0f, holeOy = hash2(R.seed, 92u) * 64.0f;

    for (int y = 0; y < B.h; ++y) {
        float* dRow = B.D.row(y);
        float* aRow = B.A.row(y);
        const float* lRow = B.L.row(y);
        const float* cRow = B.hasC ? B.C.row(y) : nullptr;
        const float py = (float)(y + B.y0) - R.cy;
        for (int x = 0; x < B.w; ++x) {
            float d = dRow[x];
            if (d < -pad - 2.0f) { aRow[x] = 0.0f; continue; }
            const float px = (float)(x + B.x0) - R.cx;
            if (cRow && -cRow[x] < d) d = -cRow[x];
            if (bkPx > 0.05f) {
                const float nz = vnoise2(px * fb + 31.0f, py * fb + 17.0f, boilSeed) * 0.7f
                               + vnoise2(px * fb * 2.3f, py * fb * 2.3f, boilSeed + 5u) * 0.3f;
                d -= bkPx * nz * 2.0f;
            }
            if (needHole && d > -1.0f) {
                const float hv = vnoise2(px * holeF + holeOx, py * holeF + holeOy, R.seed + 3u) * 0.68f
                               + vnoise2(px * holeF * 2.1f + holeOy, py * holeF * 2.1f + holeOx, R.seed + 9u) * 0.32f;
                if (holesK > 0.005f) {
                    const float hd = (holeThr - hv) * holeS * 2.2f;
                    if (hd < d) d = hd;
                }
                if (erodeK > 0.002f) d -= erodeK * R.unit * 0.55f * (0.20f + hv);
            }
            dRow[x] = d;
            float t = heat;
            if (T.tones > 1 && d > -1.0f) {
                t += T.wDepth * saturate(d / depthPx)
                   + T.wAlong * (1.0f - aRow[x])
                   + T.wLight * lRow[x];
                if (useCell) t += T.wCell * fxsCell(px * cellF, py * cellF, cellSeed);
            }
            aRow[x] = t;
        }
    }

    // ---- pass 2: colour, into a local premultiplied tile
    Plane tr, tg, tb, ta, tm;
    tr.init(B.w, B.h); tg.init(B.w, B.h); tb.init(B.w, B.h); ta.init(B.w, B.h); tm.init(B.w, B.h);
    const int nt = std::max(1, std::min(T.tones, 4));
    const float lw = T.innerLine * R.lineScale;
    const Rgb lineCol = (T.lineTone >= 4) ? T.outlineCol : T.col[std::max(0, std::min(T.lineTone, 3))];
    const float op = saturate(T.opacity);
    for (int y = 0; y < B.h; ++y) {
        const float* dRow = B.D.row(y);
        const float* tRow = B.A.row(y);
        const float* tUp = B.A.row(std::max(y - 1, 0));
        const float* tDn = B.A.row(std::min(y + 1, B.h - 1));
        const float* dUp = B.D.row(std::max(y - 1, 0));
        const float* dDn = B.D.row(std::min(y + 1, B.h - 1));
        const float* oRow = B.O.row(y);
        const float* hRow = B.hasH ? B.H.row(y) : nullptr;
        const float* pRow = B.hasP ? B.P.row(y) : nullptr;
        for (int x = 0; x < B.w; ++x) {
            const float d = dRow[x];
            const float aOut = saturate(d + ow + 0.5f);
            if (aOut <= 0.0f) continue;
            const float aIn = saturate(d + 0.5f);
            Rgb c = T.col[0];
            float hot = 0.0f;
            if (nt > 1) {
                const int xm = std::max(x - 1, 0), xp = std::min(x + 1, B.w - 1);
                const float t = tRow[x];
                float gx = 0.0f, gy = 0.0f;
                if (dRow[xm] > -0.5f && dRow[xp] > -0.5f) gx = (tRow[xp] - tRow[xm]) * 0.5f;
                if (dUp[x] > -0.5f && dDn[x] > -0.5f) gy = (tDn[x] - tUp[x]) * 0.5f;
                const float g = std::max(1e-4f, std::sqrt(gx * gx + gy * gy));
                for (int k = 0; k < nt - 1; ++k) {
                    const float cov = saturate(0.5f + (t - T.band[k]) / g);
                    if (cov > 0.0f) c = mixRgb(c, T.col[k + 1], cov);
                    if (k == nt - 2) hot = cov;
                }
            }
            if (lw > 0.05f) {
                const float lc = saturate(lw - oRow[x] + 0.5f) * saturate(d - oRow[x] - 1.0f);
                if (lc > 0.0f) c = mixRgb(c, lineCol, lc);
            }
            if (pRow && pRow[x] > -0.5f) {
                const float pc = saturate(pRow[x] + 0.5f) * saturate(d - 0.5f);
                if (pc > 0.0f) c = mixRgb(c, R.innerCol, pc);
            }
            if (hRow && hRow[x] > -0.5f) {
                const float hc = saturate(hRow[x] + 0.5f) * saturate(d - 0.5f);
                if (hc > 0.0f) { c = mixRgb(c, T.hi, hc); hot = std::max(hot, hc); }
            }
            float a = aIn;
            if (ow > 0.0f) { c = mixRgb(T.outlineCol, c, aIn); a = aOut; hot *= aIn; }
            if (R.fog > 0.001f) c = mixRgb(c, R.fogCol, saturate(R.fog));
            a *= T.ghost ? 1.0f : op;
            const size_t k = (size_t)y * B.w + x;
            tr.v[k] = c.r * a; tg.v[k] = c.g * a; tb.v[k] = c.b * a; ta.v[k] = a;
            tm.v[k] = hot * a;
        }
    }
    if (R.blurPx > 0.6f) {
        blurPlane(tr, R.blurPx); blurPlane(tg, R.blurPx); blurPlane(tb, R.blurPx);
        blurPlane(ta, R.blurPx); blurPlane(tm, R.blurPx);
    }

    // ---- composite the tile
    for (int y = 0; y < B.h; ++y) {
        const size_t ko = (size_t)(y + B.y0) * acc.w + B.x0;
        const size_t ki = (size_t)y * B.w;
        for (int x = 0; x < B.w; ++x) {
            const float a = ta.v[ki + x];
            if (a <= 0.0005f) continue;
            const size_t k = ko + x;
            if (a > acc.Dm.v[k]) acc.Dm.v[k] = a;
            if (T.ghost) continue;
            if (T.blend == BL_ADD) {
                acc.R.v[k] += tr.v[ki + x]; acc.G.v[k] += tg.v[ki + x]; acc.B.v[k] += tb.v[ki + x];
                acc.A.v[k] = 1.0f - (1.0f - acc.A.v[k]) * (1.0f - a);
            } else {
                const float ia = 1.0f - a;
                acc.R.v[k] = tr.v[ki + x] + acc.R.v[k] * ia;
                acc.G.v[k] = tg.v[ki + x] + acc.G.v[k] * ia;
                acc.B.v[k] = tb.v[ki + x] + acc.B.v[k] * ia;
                acc.A.v[k] = a + acc.A.v[k] * ia;
                acc.M.v[k] *= ia;
            }
            acc.M.v[k] = std::max(acc.M.v[k], tm.v[ki + x]);
        }
    }
}

/* ========================================================================
 *  6. MOTION ENGINES
 *  Each engine reads one FxsLayer (through LCtx) and emits stamps in local
 *  units, y down, origin at the layer origin.  None of them shade or colour.
 * ======================================================================== */
struct LCtx {
    const FxsLayer* L = nullptr;
    FxsShape S;                 // the layer's shape after user modifiers
    float u = 0.5f;             // layer life 0..1 (stepped to the drawing rate)
    float clock = 0.0f;         // seconds, stepped to the drawing rate
    float env = 1.0f;           // size envelope: fast attack over `grow`, then expand
    float brk = 0.0f;           // 0..1 break-up progress after breakAt
    uint32_t seed = 1u, hseed = 1u;
    float redraw = 0.5f;
    float dirRad = -1.5707963f;
    float chips = 0.0f, chipSize = 1.0f;
    StampList* out = nullptr;

    // A value that is stable for this element when redraw is 0 and completely
    // re-rolled every drawing when redraw is 1.  THE mechanism behind "it was
    // drawn again" (copied from ZTFX_FXBase2D.h).
    float rd(uint32_t eid, uint32_t slot) const {
        const float stable = hash2(eid, slot);
        if (redraw <= 0.001f) return stable;
        const float perHold = hash2(eid ^ (hseed * 2246822519u), slot + 77u);
        return lerpf(stable, perHold, saturate(redraw));
    }
    // An element's own cycle position for sustained layers.
    float cyc(float offset, float rate = 1.0f) const {
        return fractf(clock / std::max(0.05f, L->time.cycle) * rate + offset);
    }
    float grow() const { return clampf(L->time.grow, 0.02f, 1.0f); }
    bool  loop() const { return L->time.loop; }
};

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Where element number `slot01` is born and which way it faces.
inline void fxsEmitAt(const LCtx& c, float slot01, float h2, float& ex, float& ey, float& ang) {
    const float w = c.L->emitW;
    ang = c.dirRad; ex = 0.0f; ey = 0.0f;
    switch (c.L->emit) {
        case EM_LINE: {
            const float o = (slot01 * 2.0f - 1.0f) * w;
            ex = -std::sin(c.dirRad) * o; ey = std::cos(c.dirRad) * o;
            break;
        }
        case EM_RING: {
            const float a = slot01 * kTau;
            ex = std::cos(a) * w; ey = std::sin(a) * w; ang = a;
            break;
        }
        case EM_DISC: {
            const float a = slot01 * kTau * 3.0f, r = std::sqrt(h2) * w;
            ex = std::cos(a) * r; ey = std::sin(a) * r;
            break;
        }
        default: break;
    }
}

/* ------------------------------------------------------------ 1. TONGUE ---
 * Flame licks, aura spikes, splash crowns, drips.
 *   count    tongues                    len    hero tongue height
 *   wid      half-width at the belly    taper  0 blunt .. 1 needle tip
 *   curl     S-curl of the spine (the wave travels UP the tongue with time)
 *   curlFreq waves along the spine      spread fan angle across the emitter
 *   var      height variation (one hero, the rest shorter)
 *   sub      how much of the top pinches off and rises as a detached piece
 *   rise     how far the detached piece travels
 *   inner    height of the base mass the tongues grow out of (0 = none)
 *   asym     lean: one side of the fan taller
 *   variant  0 flame (curled, detaching), 1 spike (straight, sharp),
 *            2 crown (bulb on every tip, drop flies off: liquid)
 * Emit along EM_LINE for a fire, EM_RING for an aura, EM_POINT for a burst.
 * ALONG = 0 at the root, 1 at the tip.
 */
inline void engTongue(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int n = clampi(S.count, 1, 200);
    const bool loop = c.loop();
    const int nodes = 13;
    for (int j = 0; j < n; ++j) {
        const uint32_t eid = c.seed * 2654435761u + (uint32_t)j * 40503u + 11u;
        const float hS = hash1(eid);
        float ph, g, neck;
        if (loop) { ph = c.cyc(hS); g = easeOutCubic(ph / 0.45f); neck = saturate((ph - 0.5f) / 0.5f); }
        else { ph = c.u; g = easeSnap(saturate(ph / c.grow())); neck = c.brk; }

        const float slot = ((float)j + 0.5f + (c.rd(eid, 2u) - 0.5f) * 0.7f) / (float)n;
        const float cen = slot * 2.0f - 1.0f;
        float ex, ey, ang;
        fxsEmitAt(c, slot, hS, ex, ey, ang);
        const float spr = S.spread * kPI / 180.0f;
        float fan = (c.L->emit == EM_RING) ? (c.rd(eid, 3u) - 0.5f) * spr
                                           : cen * spr * 0.5f + (c.rd(eid, 3u) - 0.5f) * spr * 0.25f;
        float hw = 1.0f - S.var * 0.78f * c.rd(eid, 1u);
        if (c.L->emit != EM_RING) hw *= 1.0f - 0.50f * std::pow(std::fabs(cen), 1.4f);
        hw *= 1.0f + S.asym * 0.6f * cen;
        hw = std::max(hw, 0.10f);
        // a one-shot tongue sinks back and thins away during break-up
        const float fall = loop ? (1.0f - 0.2f * neck) : (1.0f - 0.85f * std::pow(c.brk, 1.5f));
        const float H = S.len * hw * g * c.env * fall;
        const float W = S.wid * (0.62f + 0.62f * c.rd(eid, 4u)) * (0.45f + 0.55f * g) * c.env
                      * (loop ? 1.0f : (1.0f - c.brk));
        if (H < 0.004f || W < 0.0008f) continue;

        const float dx = std::cos(ang + fan), dy = std::sin(ang + fan);
        const float px = -dy, py = dx;
        const float wph = hS * kTau - ph * kTau * (loop ? 1.0f : 0.6f);
        const bool cuts = S.sub > 0.01f && neck > 0.01f && S.variant != 1;
        const float fcut = cuts ? 1.0f - 0.5f * neck * saturate(S.sub * 1.4f) : 2.0f;
        const float lift = S.rise * neck * (0.6f + 0.8f * hS);
        const float sgn = hS < 0.5f ? -1.0f : 1.0f;
        const float tp = 0.5f + 1.3f * saturate(S.taper);
        const float profCut = std::pow(std::max(0.0f, 1.0f - std::min(fcut, 1.0f)), tp) + 0.25f;

        float nx[16], ny[16], nr[16];
        for (int k = 0; k < nodes; ++k) {
            const float f = (float)k / (float)(nodes - 1);
            float lat = 0.0f;
            if (S.variant != 1) {
                lat = S.curl * W * 2.6f * std::pow(f, 1.3f)
                        * std::sin(kTau * S.curlFreq * 0.8f * f + wph)
                    + sgn * S.curl * W * 1.6f * f * f * f * f;
            }
            const float prof = std::pow(std::max(0.0f, 1.0f - f), tp)
                             * (0.70f + 0.50f * std::sin(kPI * saturate(f / 0.55f)));
            float r, extra = 0.0f;
            if (f <= fcut) {
                r = W * prof;
                if (cuts) r *= saturate((fcut - f) / 0.14f + (1.0f - neck));
            } else {
                const float g2 = (f - fcut) / std::max(1e-3f, 1.0f - fcut);
                r = W * 1.9f * profCut * std::pow(g2, 0.55f) * std::pow(1.0f - g2, 1.25f) * (1.0f - 0.55f * neck);
                extra = lift;
            }
            nx[k] = ex + dx * (H * f + extra) + px * lat;
            ny[k] = ey + dy * (H * f + extra) + py * lat;
            nr[k] = std::max(r, 0.0f);
            if (k > 0) {
                const float fp = (float)(k - 1) / (float)(nodes - 1);
                if (fp <= fcut && f > fcut) continue;      // the gap
                if (nr[k - 1] < 0.0006f && nr[k] < 0.0006f) continue;
                o.caps(nx[k - 1], ny[k - 1], nx[k], ny[k], nr[k - 1], nr[k], fp, f);
            }
        }
        if (S.variant == 2) {
            // crown: a bulb on the tip; past the pinch it flies off as a drop
            const int kt = nodes - 3;
            const float br = W * (0.34f + 0.40f * S.round) * (0.7f + 0.6f * hS) * (1.0f - 0.6f * neck);
            const float fly = S.rise * neck;
            if (br > 0.001f)
                o.disc(nx[kt] + dx * fly, ny[kt] + dy * fly + S.gravity * neck * neck, br, 0, CH_MAIN, 0.9f);
        }
        if (c.chips > 0.01f && hash2(eid, 31u) < c.chips) {
            const int k0 = 1, k1 = 5;
            const float off = W * 0.32f * sgn;
            o.caps(nx[k0] + px * off, ny[k0] + py * off, nx[k1] + px * off * 0.6f, ny[k1] + py * off * 0.6f,
                   W * 0.03f * c.chipSize, W * 0.10f * c.chipSize, 0, 0, 0, CH_CHIP);
        }
    }
    if (S.inner > 0.001f && S.variant != 1) {
        const float a = c.dirRad;
        const float g = loop ? 1.0f : easeSnap(saturate(c.u / c.grow()));
        const float rx = (c.L->emit == EM_LINE ? c.L->emitW * 0.80f : 0.0f) + S.wid * 0.9f;
        o.ellipse(std::cos(a) * S.inner * 0.25f, std::sin(a) * S.inner * 0.25f,
                  rx * c.env * (0.5f + 0.5f * g), S.inner * c.env * g * (1.0f - 0.7f * (loop ? 0.0f : c.brk)),
                  a + kPI * 0.5f, 0, CH_MAIN, 0.0f);
    }
}

/* -------------------------------------------------------------- 2. PUFF ---
 * Cauliflower masses: smoke, dust, explosion clouds, steam.
 * Every lobe is PAINTED and LIT, so each keeps its own crescent shadow and a
 * line can be drawn where it sits on its neighbour (tone.innerLine).  Use
 * tone.wLight = 1 for the classic two-tone lobe.
 *   count    lobes                      len    cluster radius / plume length
 *   wid      lobe radius                var    lobe size variation
 *   sub      small lobes peeking from behind each big one
 *   jag      torn wisp tails on the outer lobes
 *   inner    variant 0: a hole opens in the centre to this fraction of len
 *            (smoke ring); variant 1: sideways scatter of the stream
 *   ecc      vertical squash of the cluster (ground rings)
 *   rise     drift upward over the life  curl  swirl / stream wobble
 *   spread   360 = all round; less = a fan about the direction
 *   asym     the cluster is pushed toward the direction
 *   variant  0 burst cluster, 1 stream along the direction (plume, trail,
 *            steam; also what loop uses), 2 roll along the EM_LINE emitter
 * LIGHT = lit side of each lobe.  ALONG = 0.
 */
inline void engPuff(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int n = clampi(S.count, 1, 120);
    const bool loop = c.loop();
    const float dx = std::cos(c.dirRad), dy = std::sin(c.dirRad);
    const float px = -dy, py = dx;
    const float travelE = easeOutCubic(c.u * 1.5f);
    const float spr = S.spread * kPI / 180.0f;
    struct Lobe { float x, y, r, key, ang; uint32_t id; };
    std::vector<Lobe> lobes;
    lobes.reserve((size_t)n);
    for (int j = 0; j < n; ++j) {
        const uint32_t eid = c.seed * 2246822519u + (uint32_t)j * 2654435761u + 5u;
        const float hS = hash1(eid);
        const float h1 = c.rd(eid, 1u), h2 = c.rd(eid, 2u), h3 = c.rd(eid, 3u);
        const float slot = ((float)j + 0.5f) / (float)n;
        Lobe lb; lb.id = eid;
        if (S.variant == 1 || loop) {
            float ph;
            if (loop) ph = c.cyc(hS);
            else { const float birth = hS * 0.5f; ph = (c.u - birth) / (1.0f - birth); }
            if (ph <= 0.0f || ph >= 1.0f) continue;
            // a sustained stream grows in by REACH (the column climbs), not by
            // scaling every lobe up from a dot
            const float reach = loop ? easeOutCubic(saturate(c.u / c.grow())) * (1.0f - c.brk) : 1.0f;
            if (loop && ph > reach + 0.02f) continue;
            const float dist = S.len * std::pow(ph, 0.75f);
            const float lat = (h1 - 0.5f) * 2.0f * (S.inner + S.wid * 0.6f) * (0.25f + 0.75f * ph)
                            + S.curl * S.wid * 1.5f * std::sin(ph * kTau * S.curlFreq + hS * kTau);
            float ex, ey, ea;
            fxsEmitAt(c, hash2(eid, 9u), h3, ex, ey, ea);
            lb.x = ex + dx * dist + px * lat;
            lb.y = ey + dy * dist + py * lat - S.rise * ph;
            lb.r = S.wid * (1.0f - S.var * 0.6f * h2) * (0.40f + 0.75f * ph)
                 * (1.0f - smoothstepf(0.70f, 1.0f, ph)) * smoothstepf(0.0f, 0.10f, ph)
                 * (loop ? (1.0f + c.L->time.expand * c.u) : c.env * (1.0f - 0.8f * c.brk * (1.0f - ph)));
            lb.key = -ph; lb.ang = c.dirRad;
        } else if (S.variant == 2) {
            const float cen = slot * 2.0f - 1.0f + (h3 - 0.5f) / (float)n;
            const float die = 1.0f - smoothstepf(lerpf(c.L->time.breakAt, 1.0f, 0.55f * hS), 1.0f, c.u);
            const float along = cen * c.L->emitW * (0.35f + 0.65f * travelE);
            const float up = S.len * h1 * (0.25f + 0.75f * travelE);
            lb.x = px * along + dx * up; lb.y = py * along + dy * up - S.rise * c.u * hS;
            lb.r = S.wid * (1.0f - S.var * 0.6f * h2) * c.env * die;
            lb.key = h1; lb.ang = c.dirRad + cen * 0.9f;
        } else {
            float ang = (S.spread >= 359.0f)
                ? slot * kTau + (h3 - 0.5f) * kTau / (float)n * 1.2f + S.curl * c.u * 1.2f
                : c.dirRad + (slot - 0.5f + (h3 - 0.5f) / (float)n) * spr;
            float rho = S.len * (0.22f + 0.78f * std::sqrt(h1)) * (0.30f + 0.70f * travelE);
            rho *= 1.0f + S.asym * 0.5f * std::cos(ang - c.dirRad);
            if (j == 0) rho *= 0.12f;
            const float die = 1.0f - smoothstepf(lerpf(c.L->time.breakAt, 1.0f, 0.55f * hS), 1.0f, c.u);
            lb.r = S.wid * (j == 0 ? 1.25f : (1.0f - S.var * 0.65f * h2)) * c.env * die;
            lb.x = std::cos(ang) * rho;
            lb.y = std::sin(ang) * rho * S.ecc - S.rise * c.u * (0.4f + 0.8f * hS);
            lb.key = rho; lb.ang = ang;
        }
        if (lb.r < 0.004f) continue;
        lobes.push_back(lb);
    }
    std::stable_sort(lobes.begin(), lobes.end(),
                     [](const Lobe& a, const Lobe& b) { return a.key > b.key; });

    // torn tails first, so every lobe sits on top of them
    if (S.jag > 0.01f) {
        for (size_t i = 0; i < lobes.size(); ++i) {
            const Lobe& lb = lobes[i];
            if (hash2(lb.id, 21u) > S.jag) continue;
            const float h = c.rd(lb.id, 22u);
            const float sg = hash2(lb.id, 23u) < 0.5f ? -1.0f : 1.0f;
            const float ox = std::cos(lb.ang), oy = std::sin(lb.ang);
            const float qx = -oy * sg, qy = ox * sg;
            const float r = lb.r;
            const float x0 = lb.x + ox * r * 0.5f, y0 = lb.y + oy * r * 0.5f;
            const float x1 = lb.x + ox * r * 1.25f + qx * r * 0.25f, y1 = lb.y + oy * r * 1.25f + qy * r * 0.25f;
            const float x2 = lb.x + ox * r * (1.45f + 0.5f * h) + qx * r * 0.70f;
            const float y2 = lb.y + oy * r * (1.45f + 0.5f * h) + qy * r * 0.70f;
            const float x3 = x2 + ox * r * 0.25f + qx * r * (0.55f + 0.5f * h);
            const float y3 = y2 + oy * r * 0.25f + qy * r * (0.55f + 0.5f * h);
            o.caps(x0, y0, x1, y1, r * 0.34f, r * 0.20f, 0, 0);
            o.caps(x1, y1, x2, y2, r * 0.20f, r * 0.09f, 0, 0);
            o.caps(x2, y2, x3, y3, r * 0.09f, r * 0.006f, 0, 0);
        }
    }
    for (size_t i = 0; i < lobes.size(); ++i) {
        const Lobe& lb = lobes[i];
        const int ns = (int)(S.sub * 3.2f + hash2(lb.id, 12u));
        for (int k = 0; k < ns; ++k) {
            const uint32_t sid = lb.id + (uint32_t)(k + 1) * 7919u;
            const float a = lb.ang + (c.rd(sid, 5u) - 0.5f) * 2.6f;
            const float rr = lb.r * (0.34f + 0.30f * c.rd(sid, 6u));
            o.disc(lb.x + std::cos(a) * lb.r * 0.80f, lb.y + std::sin(a) * lb.r * 0.80f, rr,
                   FXS_PAINT | FXS_LIT);
        }
        o.disc(lb.x, lb.y, lb.r, FXS_PAINT | FXS_LIT);
        if (c.chips > 0.01f && hash2(lb.id, 33u) < c.chips) {
            const float cx = lb.x + o.lightX * lb.r * 0.50f, cy = lb.y + o.lightY * lb.r * 0.50f;
            o.lens(cx, cy, lb.r * 0.34f * c.chipSize, lb.r * 0.07f * c.chipSize,
                   std::atan2(o.lightY, o.lightX) + kPI * 0.5f, 0, CH_CHIP);
        }
    }
    if (S.inner > 0.001f && S.variant == 0 && !loop) {
        const float hr = S.inner * S.len * smoothstepf(0.2f, 0.75f, c.u) * (0.3f + 0.7f * travelE);
        if (hr > 0.004f) o.ellipse(0.0f, -S.rise * c.u * 0.6f, hr, hr * S.ecc, 0.0f, 0, CH_CUT);
    }
}

/* -------------------------------------------------------------- 3. BOLT ---
 * Lightning, cracks, tendrils.  Long straight runs joined by short sharp
 * kinks, thick at the root, hair-thin at the ends, forks off the middle.
 * Set time.redraw = 1 so the bolt is a new drawing every hold.
 *   count    bolts                      len    length
 *   wid      half-width at the root     taper  how fast it thins
 *   jag      kink angle                 lobes  segments per bolt (6..14)
 *   sub      fork amount                spread fan of the bolts
 *   var      length variation           curl   overall bow
 *   variant  0 strike (free end), 1 arc pinned at both ends: runs from the
 *            origin to origin + direction*len, 2 crawl: like 0 but wanders
 * While breaking up it thins and is broken into dashes.  ALONG = 0 root, 1 tip.
 */
inline void engBolt(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    struct Seg { float x, y, ang, len, wid, f0; int depth, segs; uint32_t id; };
    std::vector<Seg> stack;
    const int nb = clampi(S.count, 1, 40);
    const float vis = c.loop() ? 1.0f : easeSnap(saturate(c.u / c.grow()));
    const float thin = 1.0f - 0.75f * c.brk;
    const float spr = S.spread * kPI / 180.0f;
    const int segsMain = clampi(S.lobes, 4, 24);
    const float dashP = c.loop() ? 0.0f : c.brk * 0.75f;

    for (int j = 0; j < nb; ++j) {
        const uint32_t bid = c.seed * 71u + (uint32_t)j * 2654435761u + 3u;
        const float slot = ((float)j + 0.5f) / (float)nb;
        float ex, ey, ang;
        fxsEmitAt(c, slot, c.rd(bid, 2u), ex, ey, ang);
        ang += (c.rd(bid, 3u) - 0.5f) * spr;
        const float L = S.len * (1.0f - S.var * 0.6f * c.rd(bid, 4u)) * c.env;
        if (S.variant == 1) {
            // pinned arc: both ends fixed, the middle wanders
            const float ax = std::cos(ang), ay = std::sin(ang);
            const float qx = -ay, qy = ax;
            float lx = ex, ly = ey, lr = S.wid * 0.55f * thin;
            const float flip = c.rd(bid, 5u) < 0.5f ? -1.0f : 1.0f;
            // Uneven steps along the run: long straights joined by short kinks.
            // A regular step with alternating offsets is a sawtooth, and a
            // sawtooth is the one thing drawn lightning never is.
            float wk[24], wsum = 0.0f;
            for (int k = 0; k < segsMain; ++k) {
                wk[k] = (k & 1) ? 0.25f + 0.5f * c.rd(bid + (uint32_t)k * 131u, 9u)
                                : 0.8f + 1.3f * c.rd(bid + (uint32_t)k * 131u, 9u);
                wsum += wk[k];
            }
            float acc = 0.0f, offPrev = 0.0f;
            for (int k = 1; k <= segsMain; ++k) {
                const uint32_t nid = bid + (uint32_t)k * 2246822519u;
                acc += wk[k - 1];
                const float f = (float)k / (float)segsMain;
                const float along = acc / wsum;
                const float envl = std::pow(std::sin(kPI * along), 0.6f);
                // a short step jumps sideways, a long one mostly keeps its side
                const float jump = (k & 1) ? 1.0f : 0.35f;
                float offRaw = offPrev * (1.0f - jump) * 0.8f
                             + ((c.rd(nid, 2u) - 0.5f) * S.jag * 0.30f * jump * flip
                                + S.curl * 0.35f * ((k & 1) ? 0.3f : 1.0f)) * L;
                offPrev = offRaw;
                const float off = offRaw * envl;
                const float x = ex + ax * L * along + qx * off, y = ey + ay * L * along + qy * off;
                const float r = S.wid * (0.50f + 0.50f * envl) * (0.75f + 0.5f * c.rd(nid, 3u)) * thin;
                const float fp = (float)(k - 1) / (float)segsMain;
                if (fp < vis && !(dashP > 0.0f && hash2(nid, c.hseed + 7u) < dashP))
                    o.caps(lx, ly, x, y, lr, r, fp, f);
                if (S.sub > 0.02f && k > 1 && k < segsMain - 1 && c.rd(nid, 4u) < S.sub * 0.40f && f < vis) {
                    Seg b; b.x = x; b.y = y;
                    b.ang = ang + (c.rd(nid, 5u) < 0.5f ? -1.0f : 1.0f) * (0.5f + 0.7f * c.rd(nid, 7u));
                    b.len = L * (0.18f + 0.25f * c.rd(nid, 8u)); b.wid = r * 0.6f;
                    b.f0 = 0.3f; b.depth = 1; b.segs = std::max(3, segsMain / 2); b.id = nid + 99u;
                    stack.push_back(b);
                }
                lx = x; ly = y; lr = r;
            }
            continue;
        }
        Seg s; s.x = ex; s.y = ey; s.ang = ang; s.len = L; s.wid = S.wid; s.f0 = 0.0f;
        s.depth = 0; s.segs = segsMain; s.id = bid;
        stack.push_back(s);
    }

    size_t guard = 0;
    while (!stack.empty() && guard++ < 600) {
        const Seg s = stack.back(); stack.pop_back();
        if (s.len < 0.01f || s.wid < 0.0006f) continue;
        const int n = std::max(3, s.segs);
        float wsum = 0.0f, wk[24];
        for (int k = 0; k < n; ++k) {
            const uint32_t nid = s.id + (uint32_t)(k + 1) * 2246822519u;
            wk[k] = (k & 1) ? 0.30f + 0.5f * c.rd(nid, 9u) : 0.9f + 0.9f * c.rd(nid, 9u);
            wsum += wk[k];
        }
        const float ax = std::cos(s.ang), ay = std::sin(s.ang);
        const float flip = c.rd(s.id, 5u) < 0.5f ? -1.0f : 1.0f;
        float x = s.x, y = s.y, acc = 0.0f;
        float pr = s.wid * thin;
        const float wander = (S.variant == 2) ? 1.7f : 1.0f;
        for (int k = 0; k < n; ++k) {
            const uint32_t nid = s.id + (uint32_t)(k + 1) * 2246822519u;
            const float fp = acc / wsum;
            acc += wk[k];
            const float f = acc / wsum;
            const float kink = (((k & 1) ? 1.0f : -1.0f) * flip * S.jag * 0.85f * (0.4f + 0.6f * c.rd(nid, 1u))
                              + (c.rd(nid, 2u) - 0.5f) * S.jag * 1.2f) * wander;
            const float lat = (x - s.x) * (-ay) + (y - s.y) * ax;
            const float pull = -std::atan2(lat, s.len * 0.30f) * (S.variant == 2 ? 0.4f : 0.9f);
            const float a = s.ang + kink + pull + (s.depth == 0 ? S.curl * (f - 0.5f) * 1.2f : 0.0f);
            const float sl = s.len * wk[k] / wsum;
            const float nx = x + std::cos(a) * sl, ny = y + std::sin(a) * sl;
            const float nr = std::max(s.wid * std::pow(std::max(0.0f, 1.0f - 0.9f * f), 0.6f + S.taper)
                                      * (0.8f + 0.4f * c.rd(nid, 3u)) * thin, 0.0f);
            const float gp = s.f0 + (1.0f - s.f0) * fp, gf = s.f0 + (1.0f - s.f0) * f;
            if (gp < vis && !(dashP > 0.0f && hash2(nid, c.hseed + 7u) < dashP)) {
                float tx = nx, ty = ny, tr = nr;
                if (gf > vis) {   // the growing end
                    const float q = (vis - gp) / std::max(1e-4f, gf - gp);
                    tx = lerpf(x, nx, q); ty = lerpf(y, ny, q); tr = pr * 0.2f;
                }
                o.caps(x, y, tx, ty, pr, tr, gp, gf);
            }
            if (s.depth < 2 && S.sub > 0.02f && k >= 1 && k < n - 1 && gf < vis
                && c.rd(nid, 4u) < S.sub * 0.42f) {
                Seg b; b.x = nx; b.y = ny;
                b.ang = a + (c.rd(nid, 5u) < 0.5f ? -1.0f : 1.0f) * (0.45f + 0.6f * c.rd(nid, 7u));
                b.len = s.len * (1.0f - f) * (0.35f + 0.45f * c.rd(nid, 8u)) + s.len * 0.06f;
                b.wid = nr * 0.62f; b.f0 = gf; b.depth = s.depth + 1;
                b.segs = std::max(3, n / 2); b.id = nid + 99u;
                stack.push_back(b);
            }
            x = nx; y = ny; pr = nr;
        }
    }
}

/* ------------------------------------------------------------ 4. RIBBON ---
 * Slashes, sword trails, swooshes, beams, speed lines, spirals.  One tapered
 * stroke swept along a path.  The stroke is the part of the path between a
 * HEAD that shoots forward during `grow` and a TAIL that chases it after
 * breakAt, so it draws on and wipes off like a smear, never fades.
 *   count    copies                     len    path length
 *   wid      stroke width at the belly  taper  0 fat ends .. 1 long needle ends
 *   round    blunter ends               curl   bend (variant 2), bow
 *   arc      span in radians (variant 1) turns  spiral turns (variant 3)
 *   ecc      squash of the arc toward the direction (perspective slashes)
 *   sub      tear spikes: thin strokes that peel off and trail behind the
 *            tail - the torn end of a drawn slash
 *   jag      notch cuts: wedges cut into the tail so it splits into prongs
 *   travel   how much of the path the tail eats by the end (1 = wipes off
 *            completely, 0 = the stroke stays whole and just thins)
 *   spread   angular scatter between copies   inner  sideways scatter of copies
 *   var      length / width / start-time variation between copies
 *   variant  0 straight from the origin along the direction, 1 crescent arc
 *            centred on the origin and bulging toward the direction,
 *            2 curving trail from the origin, 3 spiral round the origin
 * ALONG = 0 at the tail end of the stroke, 1 at the head.  LIGHT = across the
 * stroke (use tone.wLight to put the hot tone on one edge).
 */
inline void fxsRibbonPt(const FxsShape& S, float f, float L, float ang, float hS, float W,
                        float& x, float& y) {
    const float dx = std::cos(ang), dy = std::sin(ang);
    const float qx = -dy, qy = dx;
    switch (S.variant) {
        case 1: {
            const float span = std::max(0.3f, S.arc);
            const float R = L / span;
            const float da = (f - 0.5f) * span;
            x = qx * std::sin(da) * R + dx * (std::cos(da) - 1.0f) * R * S.ecc;
            y = qy * std::sin(da) * R + dy * (std::cos(da) - 1.0f) * R * S.ecc;
            break;
        }
        case 2: {
            const float bend = S.curl * L * 0.45f * f * f
                             + S.curl * W * 2.0f * std::sin(f * 4.1f * S.curlFreq + hS * kTau);
            x = dx * L * f + qx * bend; y = dy * L * f + qy * bend;
            break;
        }
        case 3: {
            const float a = ang + f * S.turns * kTau;
            const float R = L * (0.12f + 0.88f * f);
            x = std::cos(a) * R; y = std::sin(a) * R * S.ecc;
            break;
        }
        default: {
            const float bow = S.curl * L * 0.25f * std::sin(kPI * saturate(f));
            x = dx * L * f + qx * bow; y = dy * L * f + qy * bow;
            break;
        }
    }
}

inline void engRibbon(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int n = clampi(S.count, 1, 160);
    int nodes = 14;
    if (S.variant == 3)      nodes = (int)clampf(18.0f + S.turns * 24.0f, 18.0f, 110.0f);
    else if (S.variant == 1) nodes = (int)clampf(16.0f + S.arc * 10.0f, 16.0f, 56.0f);
    else if (S.variant == 2) nodes = 26;
    const float spr = S.spread * kPI / 180.0f;
    const float brkAt = c.L->time.breakAt;
    for (int j = 0; j < n; ++j) {
        const uint32_t eid = c.seed * 97u + (uint32_t)j * 2654435761u + 1u;
        const float hS = hash1(eid);
        const float hA = c.rd(eid, 1u), hB = c.rd(eid, 2u), hC = c.rd(eid, 3u), hD = c.rd(eid, 4u);
        float uj;
        if (c.loop()) uj = c.cyc(hS);
        else {
            const float delay = (n > 1) ? hS * S.var * 0.45f : 0.0f;
            uj = (c.u - delay) / (1.0f - delay);
        }
        if (uj <= 0.0f || uj >= 1.0f) continue;
        const float head = easeSnap(saturate(uj / c.grow()));
        const float tail = saturate(S.travel) * smoothstepf(brkAt * 0.6f, 1.0f, uj) * head;
        if (head - tail < 0.02f) continue;
        const float thin = 1.0f - 0.65f * smoothstepf(brkAt, 1.0f, uj);

        const float slot = ((float)j + 0.5f) / (float)n;
        float ex, ey, ang;
        fxsEmitAt(c, slot, hD, ex, ey, ang);
        if (n > 1) ang += (hC - 0.5f) * spr;
        ex += -std::sin(ang) * (hD - 0.5f) * 2.0f * S.inner;
        ey += std::cos(ang) * (hD - 0.5f) * 2.0f * S.inner;

        const float L = S.len * (1.0f - S.var * 0.5f * hA) * c.env;
        const float W = S.wid * (1.0f - S.var * 0.4f * hB) * c.env * thin;
        if (L < 0.01f || W < 0.001f) continue;

        const float pk = 0.60f;
        const float tpw = 0.55f + 2.6f * saturate(S.taper);
        float lx = 0, ly = 0, lr = 0;
        for (int k = 0; k < nodes; ++k) {
            const float g = (float)k / (float)(nodes - 1);
            const float f = tail + (head - tail) * g;
            float x, y;
            fxsRibbonPt(S, f, L, ang, hS, W, x, y);
            x += ex; y += ey;
            const float gp = g < pk ? 0.5f * g / pk : 0.5f + 0.5f * (g - pk) / (1.0f - pk);
            float p = std::pow(std::max(0.0f, std::sin(kPI * gp)), tpw);
            // round above 0.5 blunts the ends; 0.5 and below leaves them needle sharp
            p = lerpf(p, std::pow(std::max(0.0f, std::sin(kPI * gp)), 0.25f), saturate((S.round - 0.5f) * 2.0f) * 0.7f);
            const float r = W * 0.5f * p;
            if (k > 0) o.caps(lx, ly, x, y, lr, r, (float)(k - 1) / (float)(nodes - 1), g, FXS_ACROSS);
            lx = x; ly = y; lr = r;
        }

        // tear spikes: thin strokes on the same path, peeling off behind the tail
        const int nSp = (int)(S.sub * 7.0f + 0.5f);
        for (int q = 0; q < nSp; ++q) {
            const uint32_t sid = eid + (uint32_t)(q + 1) * 40503u;
            const float off = (std::pow(c.rd(sid, 1u), 0.8f) - 0.45f) * W * 0.95f;
            const float g0 = -0.30f * c.rd(sid, 2u) - 0.02f;
            const float g1 = g0 + 0.30f + 0.45f * c.rd(sid, 3u);
            const float sw = W * (0.035f + 0.085f * c.rd(sid, 4u));
            const int sn = 9;
            float sx0 = 0, sy0 = 0, sr0 = 0;
            for (int k = 0; k < sn; ++k) {
                const float t = (float)k / (float)(sn - 1);
                const float g = lerpf(g0, g1, t);
                const float f = tail + (head - tail) * g;
                float x, y, x2, y2;
                fxsRibbonPt(S, f, L, ang, hS, W, x, y);
                fxsRibbonPt(S, f + 0.01f, L, ang, hS, W, x2, y2);
                float tx = x2 - x, ty = y2 - y;
                const float tl = std::max(1e-5f, std::sqrt(tx * tx + ty * ty));
                tx /= tl; ty /= tl;
                // offsets shrink into the body toward the head so the spike MERGES
                const float oo = off * (1.0f - 0.35f * t);
                x += ex - ty * oo; y += ey + tx * oo;
                const float r = sw * std::pow(std::sin(kPI * (0.08f + 0.92f * t) * 0.999f), 0.7f) * (t > 0.6f ? 1.0f : 0.4f + t);
                if (k > 0) o.caps(sx0, sy0, x, y, sr0, r, saturate(g), saturate(g));
                sx0 = x; sy0 = y; sr0 = r;
            }
        }
        // notch cuts: long wedges opened from the tail end
        const int nNo = (int)(S.jag * 5.0f + 0.5f);
        for (int q = 0; q < nNo; ++q) {
            const uint32_t sid = eid + (uint32_t)(q + 1) * 7919u + 17u;
            const float off = (c.rd(sid, 1u) - 0.5f) * W * 0.62f;
            const float g1 = 0.22f + 0.40f * c.rd(sid, 2u);
            const int sn = 7;
            float sx0 = 0, sy0 = 0, sr0 = 0;
            for (int k = 0; k < sn; ++k) {
                const float t = (float)k / (float)(sn - 1);
                const float g = lerpf(-0.05f, g1, t);
                const float f = tail + (head - tail) * g;
                float x, y, x2, y2;
                fxsRibbonPt(S, f, L, ang, hS, W, x, y);
                fxsRibbonPt(S, f + 0.01f, L, ang, hS, W, x2, y2);
                float tx = x2 - x, ty = y2 - y;
                const float tl = std::max(1e-5f, std::sqrt(tx * tx + ty * ty));
                tx /= tl; ty /= tl;
                x += ex - ty * off; y += ey + tx * off;
                const float r = W * 0.075f * (1.0f - t);
                if (k > 0) o.caps(sx0, sy0, x, y, sr0, r, 0, 0, 0, CH_CUT);
                sx0 = x; sy0 = y; sr0 = r;
            }
        }
        // highlight chips: short bright streaks riding inside the stroke
        if (c.chips > 0.01f) {
            const int nCh = (int)(c.chips * 4.0f + 0.5f);
            for (int q = 0; q < nCh; ++q) {
                const uint32_t sid = eid + (uint32_t)(q + 1) * 1237u + 29u;
                const float off = (c.rd(sid, 1u) - 0.35f) * W * 0.45f;
                const float g0 = 0.25f + 0.40f * c.rd(sid, 2u);
                const float g1 = g0 + 0.12f + 0.22f * c.rd(sid, 3u);
                const int sn = 6;
                float sx0 = 0, sy0 = 0, sr0 = 0;
                for (int k = 0; k < sn; ++k) {
                    const float t = (float)k / (float)(sn - 1);
                    const float g = lerpf(g0, g1, t);
                    const float f = tail + (head - tail) * g;
                    float x, y, x2, y2;
                    fxsRibbonPt(S, f, L, ang, hS, W, x, y);
                    fxsRibbonPt(S, f + 0.01f, L, ang, hS, W, x2, y2);
                    float tx = x2 - x, ty = y2 - y;
                    const float tl = std::max(1e-5f, std::sqrt(tx * tx + ty * ty));
                    tx /= tl; ty /= tl;
                    x += ex - ty * off; y += ey + tx * off;
                    const float r = W * 0.055f * c.chipSize * std::sin(kPI * t);
                    if (k > 0) o.caps(sx0, sy0, x, y, sr0, r, 0, 0, 0, CH_CHIP);
                    sx0 = x; sy0 = y; sr0 = r;
                }
            }
        }
    }
}

/* ------------------------------------------------------------ 5. RADIAL ---
 * Hit sparks, star bursts, streak fans, focus lines.  Marks thrown from a
 * point: they shoot out during `grow`, then the INNER end chases the outer one
 * so each mark detaches, flies and is gone - it never fades.
 *   count    marks                      len    mark length
 *   wid      mark width                 inner  gap radius round the origin
 *   spread   360 = all round            var    length variation (plus a
 *            built-in long/short alternation)
 *   travel   how far each mark flies outward over its life, in mark lengths
 *   asym     strength of one dominant diagonal axis (the classic hit cross)
 *   taper    streak tail thinning
 *   variant  0 spike (kite: sharp tip, short shoulder), 1 streak (round-ended
 *            capsule), 2 wedge (flares outward: muzzle), 3 needle (pointed both ends)
 * ALONG = per-mark random value (use tone.wAlong to vary tones between marks).
 */
inline void engRadial(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int n = clampi(S.count, 1, 200);
    const float span = clampf(S.spread, 0.0f, 360.0f) * kPI / 180.0f;
    for (int j = 0; j < n; ++j) {
        const uint32_t eid = c.seed * 131u + (uint32_t)j * 2654435761u + 7u;
        const float hS = hash1(eid);
        const float uj = c.loop() ? c.cyc(hS) : c.u;
        const float slot = ((float)j + 0.5f) / (float)n;
        const float a = (span >= 6.2f ? slot * kTau + c.dirRad : c.dirRad + (slot - 0.5f) * span)
                      + (c.rd(eid, 3u) - 0.5f) * (span / (float)n) * 0.9f;
        float Lj = S.len * (1.0f - S.var * 0.8f * c.rd(eid, 1u));
        if (j & 1) Lj *= 0.62f;
        Lj *= std::max(0.15f, 1.0f + S.asym * 1.2f
                       * (std::pow(std::fabs(std::cos(a - c.dirRad - 0.6f)), 3.0f) - 0.3f));
        const float E = easeSnap(saturate(uj / c.grow()));
        const float fly = Lj * S.travel * uj;
        const float rOut = (S.inner + fly + Lj * E) * c.env;
        const float rIn  = (S.inner + fly + Lj * E * smoothstepf(0.10f, 1.0f, uj)) * c.env;
        if (rOut - rIn < 0.004f) continue;
        const float W = S.wid * (0.55f + 0.7f * c.rd(eid, 2u)) * c.env
                      * (1.0f - 0.5f * smoothstepf(0.5f, 1.0f, uj));
        const float dx = std::cos(a), dy = std::sin(a);
        const float qx = -dy, qy = dx;
        float ex, ey, ea;
        fxsEmitAt(c, hash2(eid, 9u), hash2(eid, 10u), ex, ey, ea);
        if (c.L->emit == EM_RING) { ex = 0.0f; ey = 0.0f; }
        const float ix = ex + dx * rIn, iy = ey + dy * rIn;
        const float ox = ex + dx * rOut, oy = ey + dy * rOut;
        switch (S.variant) {
            case 1:
                o.caps(ix, iy, ox, oy, W * 0.5f * (1.0f - 0.6f * saturate(S.taper)), W * 0.5f, hS, hS);
                break;
            case 2: {
                const float xs[3] = { ix, ox + qx * W, ox - qx * W };
                const float ys[3] = { iy, oy + qy * W, oy - qy * W };
                o.poly(xs, ys, 3, 0, CH_MAIN, hS);
                break;
            }
            case 3:
                o.lens((ix + ox) * 0.5f, (iy + oy) * 0.5f, (rOut - rIn) * 0.5f, W * 0.5f, a, 0, CH_MAIN, hS);
                break;
            default: {
                const float sh = 0.16f + 0.10f * c.rd(eid, 5u);
                const float mx = ix + (ox - ix) * sh, my = iy + (oy - iy) * sh;
                const float xs[4] = { ox, mx + qx * W * 0.5f, ix, mx - qx * W * 0.5f };
                const float ys[4] = { oy, my + qy * W * 0.5f, iy, my - qy * W * 0.5f };
                o.poly(xs, ys, 4, 0, CH_MAIN, hS);
                break;
            }
        }
    }
}

/* -------------------------------------------------------------- 6. RING ---
 * Shockwaves, ripples, broken arcs, domes.  Never a perfect circle: the radius
 * wobbles, the stroke weight varies round the sweep, and it breaks into arcs
 * with pointed ends as it ages.
 *   count    rings (each later one delayed by `travel`)
 *   len      final radius               wid    stroke width at birth
 *   ecc      vertical squash (0.3 = on the ground)
 *   jag      radius wobble              var    stroke weight variation
 *   sub      how much of the ring is gaps (grows with age)
 *   lobes    how many arcs it breaks into
 *   spread   360 = full ring, 180 = dome centred on the direction
 *   spin     turns over the life        travel delay between successive rings
 *   variant  0 expanding (shockwave: fast then slow, thinning),
 *            1 static (stays at len, breathes), 2 contracting (charge-up)
 * ALONG = position round the sweep.
 */
inline void engRing(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int nr = clampi(S.count, 1, 12);
    const float spanR = (S.spread >= 359.0f) ? kTau : S.spread * kPI / 180.0f;
    const int steps = (spanR >= 6.2f) ? 60 : 36;
    for (int i = 0; i < nr; ++i) {
        const uint32_t rid = c.seed * 167u + (uint32_t)i * 2246822519u + 13u;
        float ui;
        if (S.variant == 1) ui = c.u;
        else if (c.loop()) ui = c.cyc((float)i / (float)nr);
        else {
            const float delay = (float)i * S.travel * 0.25f;
            ui = (c.u - delay) / std::max(0.05f, 1.0f - delay);
        }
        if (ui <= 0.0f || ui >= 1.0f) continue;
        float R, T;
        if (S.variant == 1) {
            R = S.len * c.env * (1.0f - 0.2f * (float)i);
            T = S.wid * (1.0f - 0.7f * c.brk) * easeSnap(saturate(c.u / c.grow()));
        } else if (S.variant == 2) {
            R = S.len * (1.0f - 0.92f * easeInQuad(ui));
            T = S.wid * std::pow(std::sin(kPI * ui), 0.5f);
        } else {
            R = S.len * (0.08f + 0.92f * easeOutCubic(ui)) * (1.0f + c.L->time.expand * ui);
            T = S.wid * std::pow(1.0f - ui, 0.8f);
        }
        if (R < 0.004f || T < 0.0006f) continue;
        const float turn = (c.loop() && S.variant == 1) ? c.clock / std::max(0.05f, c.L->time.cycle) : ui;
        const float a0 = (spanR >= 6.2f ? hash1(rid) * kTau : c.dirRad - spanR * 0.5f) + S.spin * kTau * turn;
        const uint32_t hs = rid + (c.redraw > 0.15f ? c.hseed * 31u : 0u);
        const float gapThr = 1.0f - S.sub * (0.25f + 0.75f * ui);
        const float arcs = (float)std::max(2, S.lobes);
        float lx = 0, ly = 0, lt = 0;
        for (int k = 0; k <= steps; ++k) {
            const float fr = (float)k / (float)steps;
            const float th = a0 + spanR * fr;
            const float wob = 1.0f + S.jag * 0.22f * (vnoise1(fr * 5.0f + (float)i * 3.0f, hs) - 0.5f) * 2.0f;
            const float x = std::cos(th) * R * wob, y = std::sin(th) * R * wob * S.ecc;
            float gate = 1.0f;
            if (S.sub > 0.01f) {
                const float gn = vnoise1(fr * arcs + (float)i * 7.0f, rid + 3u);
                gate = smoothstepf(gapThr, gapThr - 0.16f, gn);
            }
            if (spanR < 6.2f) gate *= std::pow(std::sin(kPI * fr), 0.5f);
            const float t = T * 0.5f * (1.0f + S.var * (vnoise1(fr * 9.0f + 9.0f, hs + 9u) - 0.5f) * 1.5f) * gate;
            if (k > 0 && (lt > 0.0008f || t > 0.0008f))
                o.caps(lx, ly, x, y, lt, t, (float)(k - 1) / (float)steps, fr);
            lx = x; ly = y; lt = t;
        }
    }
}

/* -------------------------------------------------------------- 7. BLOB ---
 * Orbs, goo, fireball cores, flash frames.  A closed outline drawn from a few
 * points round a centre: smooth for a mass, straight-edged and wildly uneven
 * for a flash.
 *   count    blobs (extra ones scatter within `inner`)
 *   len      radius                     ecc    vertical squash
 *   lobes    outline points (5..12)     jag    how uneven the smooth outline is
 *   sub      spikes: 0 = none, 1 = long uneven spikes (the spiky first frame)
 *   round    1 = spikes with soft valleys, 0 = razor straight edges
 *   asym     spikes longer toward the direction
 *   travel   the blob moves this far along the direction over the life
 *   spin     turns over the life
 *   variant  0 mass (grows, holds, shrinks away during break-up),
 *            1 flash (full size at once, collapses fast: a 2-3 drawing event),
 *            2 pulse (breathes on the drawing clock; use with loop)
 * ALONG = 0 at the centre, 1 at the rim.
 */
inline void engBlob(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int nb = clampi(S.count, 1, 24);
    const float dx = std::cos(c.dirRad), dy = std::sin(c.dirRad);
    for (int i = 0; i < nb; ++i) {
        const uint32_t bid = c.seed * 193u + (uint32_t)i * 2654435761u + 19u;
        const float hS = hash1(bid);
        float R;
        if (S.variant == 1)      R = S.len * (0.75f + 0.25f * easeSnap(saturate(c.u / c.grow())))
                                     * (1.0f - 0.9f * smoothstepf(c.L->time.breakAt * 0.6f, 1.0f, c.u));
        else if (S.variant == 2) R = S.len * c.env * (1.0f + 0.08f * std::sin(kTau * c.cyc(hS))) * (1.0f - c.brk);
        else                     R = S.len * c.env * (1.0f - c.brk * c.brk);
        if (i > 0) R *= 0.35f + 0.45f * hS;
        if (R < 0.004f) continue;
        float x = dx * S.travel * c.u, y = dy * S.travel * c.u;
        if (i > 0) {
            const float a = hS * kTau, rr = std::sqrt(hash2(bid, 2u)) * S.inner;
            x += std::cos(a) * rr; y += std::sin(a) * rr;
        }
        float radii[48];
        int m; float sharp = 0.0f;
        const int n = clampi(S.lobes, 3, 24);
        const float rot = hS * kTau + S.spin * kTau * c.u + (c.rd(bid, 3u) - 0.5f) * 0.5f;
        if (S.sub > 0.02f) {
            m = n * 2; sharp = 1.0f - saturate(S.round) * 0.75f;
            for (int k = 0; k < m; ++k) {
                const uint32_t kid = bid + (uint32_t)(k + 1) * 40503u;
                if (k & 1) radii[k] = 0.50f + 0.28f * c.rd(kid, 1u);
                else {
                    const float th = rot + (float)k / (float)m * kTau;
                    radii[k] = 1.0f + S.sub * (0.25f + 1.7f * std::pow(c.rd(kid, 1u), 1.7f))
                                    * std::max(0.3f, 1.0f + S.asym * std::cos(th - c.dirRad));
                }
            }
            // normalise so `len` stays the reach of the longest spike
            float mx = 0.0f;
            for (int k = 0; k < m; ++k) mx = std::max(mx, radii[k]);
            for (int k = 0; k < m; ++k) radii[k] /= mx;
        } else {
            m = n;
            for (int k = 0; k < m; ++k)
                radii[k] = 1.0f - S.jag * 0.55f * c.rd(bid + (uint32_t)(k + 1) * 40503u, 1u);
        }
        o.blob(x, y, R, rot, radii, m, sharp, S.ecc);
        if (c.chips > 0.01f && i == 0) {
            const float cr = R * (S.sub > 0.02f ? 0.30f : 0.62f);
            o.lens(x + o.lightX * cr * 0.62f, y + o.lightY * cr * 0.62f, cr * 0.42f * c.chipSize,
                   cr * 0.11f * c.chipSize, std::atan2(o.lightY, o.lightX) + kPI * 0.5f, 0, CH_CHIP);
            o.disc(x + o.lightX * cr * 0.30f - o.lightY * cr * 0.55f,
                   y + o.lightY * cr * 0.30f + o.lightX * cr * 0.55f, cr * 0.07f * c.chipSize, 0, CH_CHIP);
        }
    }
}

/* ------------------------------------------------------------- 8. SHARD ---
 * Debris, ice, glass: angular convex chunks thrown from the emitter, tumbling.
 *   count    chunks                     len    throw distance
 *   wid      chunk size                 var    size variation
 *   ecc      1 = chunky, 0.3 = slivers  spread fan about the direction
 *   gravity  fall over the life         rise   lift over the life
 *   spin     tumble turns over the life
 * ALONG = per-chunk random value.
 */
inline void engShard(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const int n = clampi(S.count, 1, 200);
    const float span = clampf(S.spread, 0.0f, 360.0f) * kPI / 180.0f;
    for (int j = 0; j < n; ++j) {
        const uint32_t eid = c.seed * 211u + (uint32_t)j * 2654435761u + 23u;
        const float hS = hash1(eid);
        const float hA = c.rd(eid, 1u), hJ = c.rd(eid, 2u);
        float uj;
        if (c.loop()) uj = c.cyc(hS);
        else { const float d = hS * 0.15f; uj = (c.u - d) / (1.0f - d); }
        if (uj <= 0.0f || uj >= 1.0f) continue;
        const float life = smoothstepf(0.0f, 0.06f, uj) * (1.0f - smoothstepf(0.6f, 1.0f, uj));
        const float slot = ((float)j + 0.5f) / (float)n;
        const float a = (span >= 6.2f ? slot * kTau : c.dirRad + (slot - 0.5f) * span)
                      + (hJ - 0.5f) * (span / (float)n) * 0.9f;
        float ex, ey, ea;
        fxsEmitAt(c, hash2(eid, 9u), hash2(eid, 10u), ex, ey, ea);
        const float dist = S.len * easeOutCubic(uj) * (0.3f + 0.7f * hA);
        const float px = ex + std::cos(a) * dist;
        const float py = ey + std::sin(a) * dist + S.gravity * uj * uj - S.rise * uj;
        const float sz = S.wid * (1.0f - S.var * 0.7f * c.rd(eid, 6u)) * life * c.env;
        if (sz < 0.002f) continue;
        const int sides = 3 + (int)(hash2(eid, 3u) * 2.99f);
        const float rot = hS * kTau + S.spin * kTau * uj * (hJ < 0.5f ? -1.0f : 1.0f);
        const float cr = std::cos(rot), sr = std::sin(rot);
        float xs[5], ys[5];
        for (int k = 0; k < sides; ++k) {
            const float ka = ((float)k + (hash2(eid + (uint32_t)k * 7u, 4u) - 0.5f) * 0.5f) / (float)sides * kTau;
            const float kr = sz * (0.6f + 0.55f * hash2(eid + (uint32_t)k * 7u, 5u));
            const float lx = std::cos(ka) * kr, ly = std::sin(ka) * kr * clampf(S.ecc, 0.15f, 1.0f);
            xs[k] = px + lx * cr - ly * sr; ys[k] = py + lx * sr + ly * cr;
        }
        o.poly(xs, ys, sides, FXS_PAINT, CH_MAIN, hA);
    }
}

/* ------------------------------------------------------------- 9. GLYPH ---
 * A drawn circle: rings, an inscribed polygon or star, tick marks and small
 * abstract marks.  It draws itself on round the sweep during `grow`.
 *   len      radius                     wid    line weight
 *   count    concentric rings (1..3)    lobes  polygon sides (0 = none)
 *   inner    polygon / inner ring radius as a fraction of len
 *   sub      tick marks round the rim   spin   turns over the life (or per
 *            cycle with loop)           ecc    vertical squash
 *   variant  0 rings + polygon, 1 rings + star polygon, 2 rings + marks
 * ALONG = position along each stroke.
 */
inline void engGlyph(const LCtx& c) {
    const FxsShape& S = c.S; StampList& o = *c.out;
    const float R = S.len * c.env;
    const float lw = S.wid * 0.5f * (1.0f - 0.8f * c.brk);
    if (R < 0.01f || lw < 0.0005f) return;
    const float draw = c.loop() ? 1.0f : easeOutCubic(saturate(c.u / c.grow()));
    const float rot = c.dirRad + S.spin * kTau * (c.loop() ? c.clock / std::max(0.05f, c.L->time.cycle) : c.u);
    const float ecc = S.ecc;
    const uint32_t hs = c.seed * 7u + (c.redraw > 0.15f ? c.hseed : 0u);
    auto arc = [&](float rr, float a0, float span, float w, uint32_t id) {
        const int st = std::max(6, (int)(span * 9.0f));
        float lx = 0, ly = 0, lt = 0;
        for (int k = 0; k <= st; ++k) {
            const float fr = (float)k / (float)st;
            const float th = a0 + span * fr;
            const float x = std::cos(th) * rr, y = std::sin(th) * rr * ecc;
            const float t = w * (0.75f + 0.5f * vnoise1(fr * 7.0f + (float)id, hs + id))
                          * std::pow(std::sin(kPI * (0.03f + 0.94f * fr)), 0.25f);
            if (k > 0) o.caps(lx, ly, x, y, lt, t, (float)(k - 1) / (float)st, fr);
            lx = x; ly = y; lt = t;
        }
    };
    auto line = [&](float x0, float y0, float x1, float y1, float w) {
        const float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
        o.caps(x0, y0 * ecc, mx, my * ecc, w * 0.45f, w, 0.0f, 0.5f);
        o.caps(mx, my * ecc, x1, y1 * ecc, w, w * 0.45f, 0.5f, 1.0f);
    };
    const int rings = clampi(S.count, 1, 3);
    const float inR = (S.inner > 0.01f) ? S.inner : 0.80f;
    for (int i = 0; i < rings; ++i) {
        const float rr = (i == 0) ? R : (i == 1 ? R * 0.90f : R * inR);
        const float gap = (i == 0) ? 0.10f : 0.0f;
        const float span = (kTau - gap) * draw;
        arc(rr, rot * (i == 1 ? -1.0f : 1.0f) + (float)i * 1.3f, span, lw * (i == 1 ? 0.6f : 1.0f), (uint32_t)i);
    }
    const int sides = S.lobes;
    if (sides >= 3 && S.variant != 2) {
        const float rp = R * inR;
        const int skip = (S.variant == 1 && sides >= 5) ? 2 : 1;
        for (int k = 0; k < sides; ++k) {
            if (draw < (float)(k + 1) / (float)sides * 0.9f) break;
            const float a0 = -rot * 0.5f + (float)k / (float)sides * kTau;
            const float a1 = -rot * 0.5f + (float)(k + skip) / (float)sides * kTau;
            line(std::cos(a0) * rp, std::sin(a0) * rp, std::cos(a1) * rp, std::sin(a1) * rp, lw * 0.8f);
        }
    }
    const int nt = (int)(S.sub * 24.0f + 0.5f);
    for (int k = 0; k < nt; ++k) {
        const float fr = (float)k / (float)nt;
        if (fr > draw) break;
        const float a = rot + fr * kTau;
        const float r0 = R * ((k % 3 == 0) ? 0.905f : 0.93f), r1 = R * 0.985f;
        line(std::cos(a) * r0, std::sin(a) * r0, std::cos(a) * r1, std::sin(a) * r1, lw * 0.55f);
    }
    if (S.variant == 2) {
        const int m = clampi(S.lobes, 3, 16);
        for (int k = 0; k < m; ++k) {
            const float fr = ((float)k + 0.5f) / (float)m;
            if (fr > draw) break;
            const uint32_t gid = c.seed * 977u + (uint32_t)k * 40503u;
            const float a = -rot * 0.6f + fr * kTau;
            const float cx = std::cos(a) * R * 0.76f, cy = std::sin(a) * R * 0.76f;
            const float gs = R * 0.085f;
            const float ca = std::cos(a + kPI * 0.5f), sa = std::sin(a + kPI * 0.5f);
            const int strokes = 2 + (int)(hash2(gid, 1u) * 2.99f);
            for (int q = 0; q < strokes; ++q) {
                const float ux0 = (hash2(gid, 10u + (uint32_t)q) - 0.5f) * 2.0f * gs;
                const float uy0 = (hash2(gid, 20u + (uint32_t)q) - 0.5f) * 2.0f * gs;
                const float ux1 = (hash2(gid, 30u + (uint32_t)q) - 0.5f) * 2.0f * gs;
                const float uy1 = (hash2(gid, 40u + (uint32_t)q) - 0.5f) * 2.0f * gs;
                line(cx + ux0 * ca - uy0 * sa, cy + ux0 * sa + uy0 * ca,
                     cx + ux1 * ca - uy1 * sa, cy + ux1 * sa + uy1 * ca, lw * 0.6f);
            }
        }
    }
}

/* ---------------------------------------------------------- PARTICLES -----
 * Closed form in time.  `chan` is CH_MAIN for outer particles (they are
 * their own layer) and CH_INNER for inner particles (clipped to the body).
 */
inline void fxsEmitParticles(const LCtx& c, const FxsParticles& Q, int chan) {
    if (Q.count <= 0) return;
    StampList& o = *c.out;
    const int n = clampi(Q.count, 1, 600);
    const float span = clampf(Q.spread, 0.0f, 360.0f) * kPI / 180.0f;
    const float life = clampf(Q.life, 0.03f, 1.0f);
    const float stag = clampf(Q.stagger, 0.0f, 1.0f - life * 0.2f);
    const bool core = Q.core >= 0 && chan == CH_MAIN;
    for (int i = 0; i < n; ++i) {
        const uint32_t pid = c.seed * 389u + (uint32_t)i * 2654435761u + (uint32_t)chan * 977u + 41u;
        const float h0 = hash1(pid), h1 = hash2(pid, 1u), h2 = hash2(pid, 2u), h3 = hash2(pid, 3u);
        const float h4 = hash2(pid, 4u), h5 = hash2(pid, 5u);
        float tl;
        if (Q.loop) tl = fractf(c.clock / std::max(0.05f, Q.cycle) + h0);
        else tl = (c.u - h0 * stag) / life;
        if (tl <= 0.0f || tl >= 1.0f) continue;
        if (Q.twinkle > 0.001f && hash2(pid, c.hseed + 13u) < Q.twinkle) continue;
        const float slot = ((float)i + 0.5f) / (float)n;
        const float a = (span >= 6.2f ? slot * kTau : c.dirRad + (slot - 0.5f) * span)
                      + (h1 - 0.5f) * (span / (float)n) * 3.0f;
        float ex, ey, ea;
        fxsEmitAt(c, h2, h3, ex, ey, ea);
        const float dx = std::cos(a), dy = std::sin(a);
        const float sp = std::fabs(Q.speed) * (1.0f - clampf(Q.speedVar, 0.0f, 0.95f) * h4);
        const float dr = std::max(0.0f, Q.drag);
        float g, gd;
        if (dr > 0.05f) {
            const float den = 1.0f - std::exp(-dr);
            g = (1.0f - std::exp(-dr * tl)) / den; gd = dr * std::exp(-dr * tl) / den;
        } else { g = tl; gd = 1.0f; }
        float dist, vr;
        if (Q.speed < 0.0f) { dist = Q.startR + sp * (1.0f - g); vr = -sp * gd; }   // inward
        else { dist = Q.startR + sp * g; vr = sp * gd; }
        const float x = ex + dx * dist, y = ey + dy * dist + Q.gravity * tl * tl;
        float vx = dx * vr, vy = dy * vr + 2.0f * Q.gravity * tl;
        const float vl = std::sqrt(vx * vx + vy * vy);
        if (vl > 1e-5f) { vx /= vl; vy /= vl; } else { vx = dx; vy = dy; }
        const float se = smoothstepf(0.0f, 0.08f, tl) * std::pow(1.0f - smoothstepf(0.55f, 1.0f, tl), 0.8f);
        const float sz = Q.size * (1.0f - clampf(Q.sizeVar, 0.0f, 0.95f) * h5) * se;
        if (sz < 0.0012f) continue;
        const float z = (hash2(pid, 6u) - 0.5f) * 2.0f * Q.zSpread;
        const size_t first = o.s.size();
        switch (Q.shape) {
            case PSH_STREAK: {
                const float len = std::max(sz * 1.6f, vl * Q.trail * 0.16f);
                o.caps(x - vx * len, y - vy * len, x, y, sz * 0.36f, sz * 0.5f, 0, 0, 0, chan);
                if (core) o.caps(x - vx * len * 0.5f, y - vy * len * 0.5f, x, y, sz * 0.12f, sz * 0.24f, 0, 0, 0, CH_CHIP);
                break;
            }
            case PSH_SHARD: {
                const int sides = 3 + (int)(hash2(pid, 7u) * 1.99f);
                const float rot = h0 * kTau + Q.spin * tl * 7.0f * (h1 < 0.5f ? -1.0f : 1.0f);
                float xs[5], ys[5];
                for (int k = 0; k < sides; ++k) {
                    const float ka = rot + ((float)k + (hash2(pid + (uint32_t)k, 8u) - 0.5f) * 0.5f) / (float)sides * kTau;
                    const float kr = sz * (0.6f + 0.6f * hash2(pid + (uint32_t)k, 9u));
                    xs[k] = x + std::cos(ka) * kr; ys[k] = y + std::sin(ka) * kr * 0.7f;
                }
                o.poly(xs, ys, sides, FXS_PAINT, chan);
                break;
            }
            case PSH_DROPLET: {
                const float tailL = sz * (0.9f + 1.3f * Q.trail * saturate(vl * 0.8f));
                o.caps(x - vx * tailL, y - vy * tailL, x, y, sz * 0.04f, sz * 0.40f, 0, 0, 0, chan);
                o.disc(x, y, sz * 0.5f, 0, chan);
                if (core) o.disc(x + vx * sz * 0.06f, y + vy * sz * 0.06f, sz * 0.30f, 0, CH_CHIP);
                break;
            }
            case PSH_PETAL: {
                const float flip = std::fabs(std::cos(Q.spin * tl * 9.0f + h0 * kTau));
                const float rot = h0 * kTau + Q.spin * tl * 3.0f * (h1 < 0.5f ? -1.0f : 1.0f);
                o.lens(x, y, sz, sz * (0.10f + 0.36f * flip), rot, 0, chan);
                if (core) o.lens(x, y, sz * 0.8f, sz * 0.035f, rot, 0, CH_CHIP);
                break;
            }
            case PSH_STAR: {
                // unequal arms and a small tilt: a drawn glint, not a symbol
                const float tilt = (h1 - 0.5f) * 0.5f;
                const float pulse = 0.7f + 0.3f * std::sin(tl * kTau * (1.0f + Q.spin));
                o.lens(x, y, sz * pulse, sz * 0.13f, tilt + kPI * 0.5f, 0, chan);
                o.lens(x, y, sz * (0.45f + 0.25f * h3) * pulse, sz * 0.10f, tilt, 0, chan);
                o.disc(x, y, sz * 0.16f, 0, chan);
                if (core) o.disc(x, y, sz * 0.10f, 0, CH_CHIP);
                break;
            }
            case PSH_BUBBLE: {
                const int st = 14;
                const float wob = h0 * kTau;
                float lx = 0, ly = 0, lt = 0;
                for (int k = 0; k <= st; ++k) {
                    const float th = (float)k / (float)st * kTau;
                    const float rr = sz * (1.0f + 0.06f * std::sin(th * 2.0f + wob + tl * 9.0f));
                    const float bx = x + std::cos(th) * rr, by = y + std::sin(th) * rr;
                    const float t = sz * (0.07f + 0.06f * (0.5f + 0.5f * std::cos(th - 2.2f)));
                    if (k > 0) o.caps(lx, ly, bx, by, lt, t, 0, 0, 0, chan);
                    lx = bx; ly = by; lt = t;
                }
                o.caps(x - sz * 0.50f, y - sz * 0.30f, x - sz * 0.22f, y - sz * 0.56f, sz * 0.05f, sz * 0.09f, 0, 0, 0, chan);
                break;
            }
            default:
                o.disc(x, y, sz * 0.5f, 0, chan);
                if (core) o.disc(x, y, sz * 0.28f, 0, CH_CHIP);
                break;
        }
        for (size_t k = first; k < o.s.size(); ++k) o.s[k].z += z;
    }
}

inline void fxsRunEngine(const LCtx& c) {
    switch (c.L->engine) {
        case ENG_TONGUE: engTongue(c); break;
        case ENG_PUFF:   engPuff(c);   break;
        case ENG_BOLT:   engBolt(c);   break;
        case ENG_RIBBON: engRibbon(c); break;
        case ENG_RADIAL: engRadial(c); break;
        case ENG_RING:   engRing(c);   break;
        case ENG_BLOB:   engBlob(c);   break;
        case ENG_SHARD:  engShard(c);  break;
        case ENG_GLYPH:  engGlyph(c);  break;
        default: break;
    }
}

/* ========================================================================
 *  7. APPLYING THE USER'S CONTROLS TO A RECIPE
 * ======================================================================== */

// A sensible starting layer for each engine.  Used by the Design-mode Layer
// slots, and a handy base for preset authors:  FxsLayer& a = P.add(ENG_PUFF);
// a = fxsDefaultLayer(ENG_PUFF, 0);
inline FxsLayer fxsDefaultLayer(int engine, int variant) {
    FxsLayer L; L.engine = engine; L.shape.variant = variant;
    FxsShape& S = L.shape; FxsTone& T = L.tone;
    fxsTones3(T, 0xC8551E, 0xFF9A2E, 0xFFE9A0, 0.34f, 0.72f);
    T.hi = hex(0xFFFFFF);
    switch (engine) {
        case ENG_TONGUE:
            S.count = 7; S.len = 1.0f; S.wid = 0.085f; S.taper = 0.55f; S.curl = 0.55f;
            S.curlFreq = 1.2f; S.spread = 34.0f; S.var = 0.6f; S.sub = 0.55f; S.rise = 0.22f;
            S.inner = 0.10f; L.emit = EM_LINE; L.emitW = 0.22f; L.oy = 0.35f;
            T.depth = 0.07f; T.wDepth = 0.7f; T.wAlong = 0.3f;
            L.time.loop = true; L.time.cycle = 0.9f; L.time.redraw = 0.45f; L.time.breakAt = 0.8f;
            break;
        case ENG_PUFF:
            S.count = 9; S.len = 0.42f; S.wid = 0.20f; S.var = 0.5f; S.sub = 0.6f; S.jag = 0.3f;
            S.spread = 360.0f; S.rise = 0.08f;
            fxsTones3(T, 0x8E9098, 0xC9CBD2, 0xF2F3F6, 0.30f, 0.52f);
            T.wDepth = 0.0f; T.wLight = 1.0f; T.innerLine = 2.0f; T.lineTone = 0;
            L.edge.erode = 0.5f; L.time.redraw = 0.35f;
            break;
        case ENG_BOLT:
            S.count = 2; S.len = 1.2f; S.wid = 0.022f; S.jag = 0.55f; S.sub = 0.5f; S.spread = 24.0f;
            S.lobes = 9; S.taper = 0.5f;
            fxsTones2(T, 0x7FB8FF, 0xFFFFFF, 0.45f); T.depth = 0.012f;
            L.time.redraw = 1.0f; L.time.grow = 0.12f; L.edge.wobble = 0.0f;
            break;
        case ENG_RIBBON:
            S.variant = variant ? variant : 1;
            S.count = 1; S.len = 1.9f; S.wid = 0.34f; S.arc = 2.3f; S.taper = 0.5f; S.sub = 0.7f;
            S.jag = 0.5f; S.travel = 1.0f; S.ecc = 1.0f;
            fxsTones3(T, 0x18C83A, 0x39FF5A, 0xE9FFE0, 0.40f, 0.86f);
            T.wDepth = 0.55f; T.wLight = 0.45f; T.depth = 0.07f; T.chips = 0.6f;
            L.time.grow = 0.30f; L.time.breakAt = 0.45f;
            break;
        case ENG_RADIAL:
            S.count = 9; S.len = 0.9f; S.wid = 0.07f; S.inner = 0.06f; S.spread = 360.0f;
            S.var = 0.6f; S.travel = 0.3f; S.asym = 0.5f;
            fxsTones2(T, 0xFFD23C, 0xFFFFFF, 0.5f); T.depth = 0.03f;
            L.time.grow = 0.2f;
            break;
        case ENG_RING:
            S.count = 1; S.len = 1.0f; S.wid = 0.07f; S.ecc = 1.0f; S.jag = 0.4f; S.sub = 0.5f;
            S.lobes = 5; S.var = 0.6f; S.spread = 360.0f;
            fxsTones2(T, 0xDDE6FF, 0xFFFFFF, 0.5f); T.depth = 0.02f;
            break;
        case ENG_BLOB:
            S.count = 1; S.len = 0.45f; S.lobes = 7; S.jag = 0.35f; S.sub = 0.0f; S.ecc = 1.0f;
            T.depth = 0.16f;
            break;
        case ENG_SHARD:
            S.count = 14; S.len = 1.1f; S.wid = 0.09f; S.var = 0.7f; S.spread = 360.0f;
            S.gravity = 0.5f; S.spin = 1.2f; S.ecc = 0.7f;
            fxsTones2(T, 0x5C4A3F, 0x9C8674, 0.5f); T.wDepth = 0.0f; T.wAlong = 1.0f;
            L.edge.wobble = 0.0f;
            break;
        case ENG_GLYPH:
            S.count = 2; S.len = 0.8f; S.wid = 0.022f; S.lobes = 6; S.sub = 0.6f; S.spin = 0.2f;
            S.inner = 0.78f; S.ecc = 1.0f;
            fxsFlat(T, 0x9FE8FF);
            L.edge.wobble = 0.004f; L.time.grow = 0.5f;
            break;
        default: break;
    }
    return L;
}

inline FxsParticles fxsDefaultParticles() {
    FxsParticles Q;
    Q.count = 26; Q.shape = PSH_STREAK; Q.size = 0.035f; Q.speed = 1.4f; Q.spread = 360.0f;
    Q.gravity = 0.25f; Q.drag = 2.4f; Q.life = 0.55f; Q.stagger = 0.2f; Q.tone = 2; Q.core = 4;
    return Q;
}

// Fill tone colours the recipe did not set, so raising Tone Count always has
// something sensible to show.
inline void fxsCompleteTone(FxsTone& T) {
    const int n = clampi(T.tones, 1, 4);
    for (int k = n; k < 4; ++k) T.col[k] = mixRgb(T.col[n - 1], T.hi, (float)(k - n + 1) / (float)(5 - n));
    for (int k = 1; k < 3; ++k) if (T.band[k] <= T.band[k - 1]) T.band[k] = T.band[k - 1] + 0.12f;
}

inline void fxsApplyUserParticles(FxsParticles& Q, int mode, float count, float size, float speed,
                                  float spread, float life, int shape, const FxsUser& U, bool outer) {
    if (mode == 2) { Q.count = 0; return; }
    if (mode == 1 && Q.count <= 0) {
        Q = fxsDefaultParticles();
        if (!outer) { Q.count = 14; Q.shape = PSH_DOT; Q.size = 0.03f; Q.speed = 0.35f; Q.gravity = 0.0f; Q.tone = 4; Q.core = -1; }
    }
    if (Q.count <= 0) return;
    Q.count = clampi((int)((float)Q.count * count + 0.5f), 0, 600);
    Q.size *= size; Q.speed *= speed; Q.spread = clampf(Q.spread * spread, 0.0f, 360.0f);
    Q.life = clampf(Q.life * life, 0.03f, 1.0f);
    if (shape >= 1 && shape < PSH_COUNT) Q.shape = shape;
    if (outer) {
        Q.gravity += U.pGravity; Q.drag = std::max(0.0f, Q.drag + U.pDrag);
        Q.trail *= U.pTrail; Q.sizeVar = saturate(Q.sizeVar * U.pSizeVar); Q.spin *= U.pSpin;
        Q.startR = std::max(0.0f, Q.startR + U.pStartR);
        Q.twinkle = saturate(Q.twinkle + U.pTwinkle);
        Q.zSpread = Q.zSpread * U.pDepth + (U.pDepth > 1.0f ? (U.pDepth - 1.0f) * 0.4f : 0.0f);
    }
}

/*
 * Turn (recipe, user controls) into the recipe that is actually rendered.
 * Every control is neutral at its default, so this is the identity then.
 */
inline void fxsApplyUser(FxsPreset& P, const FxsUser& U, bool isCustom) {
    for (int i = 0; i < P.nLayers; ++i) {
        FxsLayer& L = P.layer[i];
        FxsShape& S = L.shape;
        S.len *= U.length; S.wid *= U.width;
        S.taper = clampf(S.taper + U.taper, 0.0f, 1.5f);
        S.round = clampf(S.round + U.round, 0.0f, 1.0f);
        S.curl *= U.curl; S.jag = clampf(S.jag * U.jag, 0.0f, 2.0f);
        S.sub = clampf(S.sub * U.detail, 0.0f, 1.5f);
        S.count = clampi((int)((float)S.count * U.count + 0.5f), 1, 200);
        if (S.spread < 359.0f) S.spread = clampf(S.spread * U.spread, 0.0f, 360.0f);
        S.asym = clampf(S.asym * U.asym, 0.0f, 2.0f);
        L.emitW *= U.emitW;
        L.dir += U.dirDeg;
        L.z *= U.depthLayering;
        L.time.redraw = saturate(L.time.redraw * U.redraw);
        L.edge.breakup *= U.breakup; L.edge.wobble *= U.wobble;
        L.edge.holes = saturate(L.edge.holes + U.holes);

        FxsTone& T = L.tone;
        fxsCompleteTone(T);
        if (!U.presetColours) {
            for (int k = 0; k < 4; ++k) T.col[k] = U.tone[k];
            T.hi = U.hi; T.outlineCol = U.outlineCol;
        }
        if (U.toneCount >= 1 && U.toneCount <= 4) T.tones = U.toneCount;
        for (int k = 0; k < 3; ++k)
            T.band[k] = 0.5f + (T.band[k] - 0.5f) * U.bandSpread + U.bandShift - (U.innerAmount - 1.0f) * 0.2f;
        T.wCell *= U.innerAmount; T.cell *= U.cellSize;
        T.heat0 += U.heat; T.heat1 += U.heat;
        T.chips = saturate(T.chips * U.chips); T.chipSize *= U.chipSize;
        T.lightDir += U.lightDeg;
        if (U.outline == 1) { T.outline = true; T.outlineCol = U.outlineCol; }
        else if (U.outline == 2) T.outline = false;
        T.outlineW *= U.outlineW; T.innerLine *= U.innerLines;
        for (int k = 0; k < 4; ++k) T.col[k] = gradeRgb(T.col[k], U.hue, U.sat, U.bright);
        T.hi = gradeRgb(T.hi, U.hue, U.sat, 1.0f);
        T.opacity = saturate(T.opacity * U.opacity);

        fxsApplyUserParticles(L.outer, (i == 0 || L.outer.count > 0) ? U.outerMode : (U.outerMode == 2 ? 2 : 0),
                              U.pCount, U.pSize, U.pSpeed, U.pSpread, U.pLife, U.pShape, U, true);
        fxsApplyUserParticles(L.inner, (i == 0 || L.inner.count > 0) ? U.innerMode : (U.innerMode == 2 ? 2 : 0),
                              U.iCount, U.iSize, U.iSpeed, U.iSpread, U.iLife, U.iShape, U, false);
        if (U.pColour >= 1 && U.pColour <= 5) { L.outer.tone = U.pColour - 1; }
        else if (U.pColour == 6) { L.outer.useCustom = true; L.outer.custom = U.pCustom; }
        if (U.iColour >= 1 && U.iColour <= 5) { L.inner.tone = U.iColour - 1; }
        else if (U.iColour == 6) { L.inner.useCustom = true; L.inner.custom = U.iCustom; }
    }
    // ---- the Design-mode slots
    bool anySlot = false;
    for (int s = 0; s < kFxsUserLayers; ++s) if (U.slot[s].engine > 0) anySlot = true;
    for (int s = 0; s < kFxsUserLayers; ++s) {
        FxsUserLayer us = U.slot[s];
        if (isCustom && !anySlot && s == 0 && P.nLayers == 0) us.engine = ENG_TONGUE;   // never an empty Custom
        if (us.engine <= 0 || P.nLayers >= kFxsMaxLayers + kFxsUserLayers) continue;
        const bool pOnly = us.engine >= ENG_COUNT;
        FxsLayer L = fxsDefaultLayer(pOnly ? ENG_NONE : us.engine, us.variant);
        if (us.variant > 0 || us.engine != ENG_RIBBON) L.shape.variant = us.variant;
        L.shape.count = clampi((int)us.count, 1, 200);
        L.shape.len *= us.size * U.length; L.shape.wid *= us.size * us.width * U.width;
        L.emitW *= us.size; L.shape.inner *= us.size; L.shape.rise *= us.size;
        L.ox += us.ox; L.oy = (us.engine == ENG_TONGUE ? L.oy * us.size : 0.0f) + us.oy;
        L.dir = us.dir + U.dirDeg; L.z = us.z * U.depthLayering;
        L.time.t0 = saturate(us.t0); L.time.t1 = std::max(L.time.t0 + 0.02f, saturate(us.t1));
        if (P.loop == false) L.time.loop = false;
        if (pOnly) { L.outer = fxsDefaultParticles(); L.outer.count = clampi((int)us.count * 4, 1, 600); L.outer.size *= us.size; L.outer.speed *= us.size; }
        if (us.toneFrom >= 1 && us.toneFrom <= 4) {
            const Rgb c = U.presetColours && P.nLayers > 0 ? P.layer[0].tone.col[us.toneFrom - 1] : U.tone[us.toneFrom - 1];
            L.tone.tones = 1; for (int k = 0; k < 4; ++k) L.tone.col[k] = c;
        } else if (P.nLayers > 0 && !pOnly) {
            const FxsTone& src = P.layer[0].tone;
            for (int k = 0; k < 4; ++k) L.tone.col[k] = src.col[k];
            L.tone.hi = src.hi; L.tone.tones = std::min(L.tone.tones, std::max(1, src.tones));
        } else if (!U.presetColours) {
            for (int k = 0; k < 4; ++k) L.tone.col[k] = U.tone[k];
            L.tone.hi = U.hi;
        }
        fxsCompleteTone(L.tone);
        L.tone.opacity = saturate(L.tone.opacity * U.opacity);
        P.layer[P.nLayers++] = L;
    }
}

/* ========================================================================
 *  8. THE DRAWING CLOCK
 *  Everything time-driven is quantised to the drawing rate here, once, so
 *  shape and motion step together (the single easiest thing to lose).
 * ======================================================================== */
enum FxsPlay { PLAY_AUTO = 1, PLAY_PROGRESS, PLAY_LOOP };

struct FxsClock {
    float U = 0.0f;         // effect progress 0..1; <=0 or >=1 draws nothing
    float clockSec = 0.0f;  // seconds, held
    int   hold = 0;         // drawing index
    float heldFrame = 0.0f; // the frame this drawing started on
};

// frame: comp frame number (float).  progress01: the Progress control already
// sampled AT THE HELD FRAME by the caller.  durFrames: life in frames at 24 fps.
inline FxsClock fxsClock(float frame, float fps, int playMode, float progress01, float durFrames,
                         float startFrame, float speed, int shootOn, bool presetLoop, float gapFrames) {
    FxsClock k;
    const float sh = (float)std::max(1, shootOn);
    k.heldFrame = std::floor(frame / sh + 1e-4f) * sh;
    k.hold = (int)(k.heldFrame / sh + 0.5f);
    k.clockSec = k.heldFrame / std::max(1.0f, fps);
    const float durF = std::max(1.0f, durFrames) * std::max(1.0f, fps) / 24.0f;
    const float t = (k.heldFrame - startFrame) * std::max(0.01f, speed);
    if (playMode == PLAY_PROGRESS) k.U = progress01;
    else if (playMode == PLAY_LOOP) {
        const float period = durF + std::max(0.0f, gapFrames);
        k.U = t < 0.0f ? 0.0f : std::fmod(t, period) / durF;
        if (presetLoop) k.U = t < 0.0f ? 0.0f : std::min(0.5f, t / durF);
    } else {
        // +1: the frame the effect starts on already shows its first drawing
        k.U = t < 0.0f ? 0.0f : (t + 1.0f) / (durF + 1.0f);
        if (presetLoop) k.U = std::min(k.U, 0.5f);
    }
    return k;
}

/* ========================================================================
 *  9. RENDER
 * ======================================================================== */
struct FxsInst { float x = 0, y = 0, scale = 1; };

struct FxsFrame {
    int   w = 0, h = 0;
    float unitPx = 300.0f;        // user Size * Scale * ds
    float posX = 0.0f, posY = 0.0f;   // effect position, buffer px
    float depthPx = 0.0f;         // effect depth, buffer px (+ = farther)
    float rotRad = 0.0f;
    float stretchX = 1.0f, stretchY = 1.0f;   // negative = flipped
    float U = 0.5f, clockSec = 0.0f;
    int   hold = 0;
    uint32_t seed = 1u;
    CamAE cam;
    float fog = 0.0f; Rgb fogCol = Rgb(0.5f, 0.55f, 0.65f);
    float dofPx = 0.0f;           // blur px per unit of depth away from focus
    float focusPx = 0.0f;         // focus plane, px relative to the layer plane
    std::vector<FxsInst> inst;    // motion emitters; empty = one at posX,posY
};

struct FxsBounds { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; bool any = false; };

template <class Sink>
inline void fxsWalkLayers(const FxsPreset& P, const FxsFrame& F, Sink& sink) {
    if (F.U <= 0.0f || F.U >= 1.0f || P.nLayers <= 0) return;
    int order[kFxsMaxLayers + kFxsUserLayers];
    for (int i = 0; i < P.nLayers; ++i) order[i] = i;
    std::stable_sort(order, order + P.nLayers,
                     [&](int a, int b) { return P.layer[a].z > P.layer[b].z; });
    std::vector<FxsInst> one;
    const std::vector<FxsInst>* insts = &F.inst;
    if (F.inst.empty()) { FxsInst d; d.x = F.posX; d.y = F.posY; d.scale = 1.0f; one.push_back(d); insts = &one; }
    const uint32_t holdSeed = (uint32_t)F.hold * 977u + 1u;
    StampList local, px;

    for (int oi = 0; oi < P.nLayers; ++oi) {
        const int li = order[oi];
        const FxsLayer& L = P.layer[li];
        const float span = L.time.t1 - L.time.t0;
        if (span < 1e-4f) continue;
        const float lu = (F.U - L.time.t0) / span;
        if (lu <= 0.0f || lu >= 1.0f) continue;

        LCtx c;
        c.L = &L; c.S = L.shape; c.u = lu; c.clock = F.clockSec;
        c.env = easeSnap(saturate(lu / clampf(L.time.grow, 0.02f, 1.0f))) * (1.0f + L.time.expand * lu);
        c.brk = smoothstepf(clampf(L.time.breakAt, 0.0f, 0.98f), 1.0f, lu);
        c.seed = F.seed * 7919u + (uint32_t)li * 104729u + 1u;
        c.hseed = holdSeed;
        c.redraw = L.time.redraw;
        c.dirRad = degDir(L.dir);
        c.chips = L.tone.chips; c.chipSize = L.tone.chipSize;
        const float la = degDir(L.tone.lightDir);
        const float offX = L.ox + L.time.driftX * lu, offY = L.oy + L.time.driftY * lu;

        for (int pass = 0; pass < 2; ++pass) {
            // pass 0: the body + inner particles.  pass 1: outer particles.
            local.clear();
            local.lightX = std::cos(la); local.lightY = std::sin(la);
            c.out = &local;
            if (pass == 0) {
                fxsRunEngine(c);
                if (!local.s.empty()) fxsEmitParticles(c, L.inner, CH_INNER);
            } else {
                fxsEmitParticles(c, L.outer, CH_MAIN);
            }
            if (local.s.empty()) continue;
            local.translate(0, offX, offY, 0.0f);

            px.clear();
            ResolveCtx R;
            bool first = true;
            for (size_t ii = 0; ii < insts->size(); ++ii) {
                const FxsInst& in = (*insts)[ii];
                Xf xf;
                xf.cam = F.cam;
                float wpp = 1.0f;
                xf.org = g3Anchor(F.cam, in.x, in.y, F.depthPx + L.z * F.unitPx, &wpp);
                xf.k = F.unitPx * in.scale * wpp;
                xf.cr = std::cos(F.rotRad); xf.sr = std::sin(F.rotRad);
                xf.sx = F.stretchX; xf.sy = F.stretchY;
                fxsXformList(local, xf, px);
                if (first) {
                    const P3 p = g3Project(F.cam, xf.org);
                    if (!p.ok) continue;
                    first = false;
                    R.unit = std::max(1.0f, p.scale * xf.k);
                    R.cx = p.x; R.cy = p.y;
                    const float rel = p.depth - F.cam.dist;
                    R.fog = F.fog * saturate(rel / std::max(1.0f, F.unitPx * 2.0f));
                    R.blurPx = F.dofPx * std::fabs(rel - F.focusPx) / std::max(1.0f, F.unitPx);
                }
            }
            if (px.s.empty() || first) continue;
            R.u = lu; R.brk = c.brk; R.seed = c.seed + (uint32_t)pass * 31u; R.holdSeed = holdSeed;
            R.redraw = c.redraw; R.fogCol = F.fogCol;
            R.lineScale = R.unit / 300.0f;
            if (pass == 0) {
                R.T = L.tone; R.E = L.edge;
                const int it = L.inner.tone;
                R.innerCol = L.inner.useCustom ? L.inner.custom
                           : (it >= 4) ? L.tone.hi : L.tone.col[clampi(it, 0, 3)];
            } else {
                const FxsParticles& Q = L.outer;
                FxsTone T;
                const Rgb pc = Q.useCustom ? Q.custom
                             : (Q.tone >= 4) ? L.tone.hi : L.tone.col[clampi(Q.tone, 0, 3)];
                T.tones = 1; for (int k = 0; k < 4; ++k) T.col[k] = pc;
                T.hi = (Q.core >= 4 || Q.core < 0) ? L.tone.hi : L.tone.col[clampi(Q.core, 0, 3)];
                T.opacity = L.tone.opacity; T.blend = L.tone.blend;
                R.T = T;
                R.E = FxsEdge(); R.E.wobble = 0.0f;
            }
            sink(px, R);
        }
    }
}

struct FxsDrawSink {
    FxsAcc* acc;
    void operator()(const StampList& px, const ResolveCtx& R) { fxsDrawLayer(px, R, *acc); }
};
struct FxsMeasureSink {
    FxsBounds b;
    void operator()(const StampList& px, const ResolveCtx& R) {
        const float pad = (R.T.outline ? R.T.outlineW * R.unit : 0.0f) + R.E.wobble * R.unit * 1.6f + 2.0f;
        for (size_t i = 0; i < px.s.size(); ++i) {
            if (px.s[i].chan != CH_MAIN) continue;
            float x0, y0, x1, y1;
            fxsStampBounds(px.s[i], x0, y0, x1, y1);
            b.x0 = std::min(b.x0, x0 - pad); b.y0 = std::min(b.y0, y0 - pad);
            b.x1 = std::max(b.x1, x1 + pad); b.y1 = std::max(b.y1, y1 + pad);
            b.any = true;
        }
    }
};

// Draw the (already user-applied) preset into acc as premultiplied planes.
// acc must be init()'d to the frame size.
inline void fxsRender(const FxsPreset& P, const FxsFrame& F, FxsAcc& acc) {
    FxsDrawSink s; s.acc = &acc;
    fxsWalkLayers(P, F, s);
}

// Where the drawing would land, without drawing it (FrameSetup margins).
inline FxsBounds fxsMeasure(const FxsPreset& P, const FxsFrame& F) {
    FxsMeasureSink s;
    fxsWalkLayers(P, F, s);
    return s.b;
}

/* ========================================================================
 * 10. LOOK  (after the drawing; never shapes it)
 * ======================================================================== */
struct FxsLookP {
    float glow = 0.0f, glowRadiusPx = 30.0f;
    bool  useGlowCol = false; Rgb glowCol;
    float bloom = 0.0f, bloomRadiusPx = 9.0f;
    int   posterize = 0;          // 0 = off, else levels per channel
    float grain = 0.0f, grainSizePx = 2.0f;
    float chromaPx = 0.0f, chromaRad = 0.0f;
    float flicker = 0.0f;
    float softPx = 0.0f;
    uint32_t seed = 1u; int hold = 0;
};

inline bool fxsAccBounds(const FxsAcc& acc, int& x0, int& y0, int& x1, int& y1) {
    x0 = acc.w; y0 = acc.h; x1 = -1; y1 = -1;
    for (int y = 0; y < acc.h; ++y) {
        const float* a = acc.A.row(y);
        int lo = -1, hi = -1;
        for (int x = 0; x < acc.w; ++x) if (a[x] > 0.0f) { lo = x; break; }
        if (lo < 0) continue;
        for (int x = acc.w - 1; x >= lo; --x) if (a[x] > 0.0f) { hi = x; break; }
        x0 = std::min(x0, lo); x1 = std::max(x1, hi);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    return x1 >= x0 && y1 >= y0;
}

inline float fxsPlaneBilin(const Plane& p, float x, float y) {
    x = clampf(x, 0.0f, (float)(p.w - 1)); y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - (float)x0, fy = y - (float)y0;
    return lerpf(lerpf(p.at(x0, y0), p.at(x1, y0), fx), lerpf(p.at(x0, y1), p.at(x1, y1), fx), fy);
}

inline void fxsApplyLook(FxsAcc& acc, const FxsLookP& K) {
    int bx0, by0, bx1, by1;
    if (!fxsAccBounds(acc, bx0, by0, bx1, by1)) return;
    const int w = acc.w, h = acc.h;

    if (K.softPx > 0.6f) {
        blurPlane(acc.R, K.softPx); blurPlane(acc.G, K.softPx); blurPlane(acc.B, K.softPx);
        blurPlane(acc.A, K.softPx);
    }
    if (K.posterize >= 2) {
        const float lv = (float)K.posterize - 1.0f;
        for (int y = by0; y <= by1; ++y) {
            for (int x = bx0; x <= bx1; ++x) {
                const size_t k = (size_t)y * w + x;
                const float a = acc.A.v[k];
                if (a <= 0.003f) continue;
                acc.R.v[k] = std::floor(saturate(acc.R.v[k] / a) * lv + 0.5f) / lv * a;
                acc.G.v[k] = std::floor(saturate(acc.G.v[k] / a) * lv + 0.5f) / lv * a;
                acc.B.v[k] = std::floor(saturate(acc.B.v[k] / a) * lv + 0.5f) / lv * a;
            }
        }
    }
    if (K.chromaPx > 0.2f) {
        const float cx = std::cos(K.chromaRad) * K.chromaPx, cy = std::sin(K.chromaRad) * K.chromaPx;
        const int pad = (int)std::ceil(K.chromaPx) + 1;
        const int x0 = std::max(0, bx0 - pad), x1 = std::min(w - 1, bx1 + pad);
        const int y0 = std::max(0, by0 - pad), y1 = std::min(h - 1, by1 + pad);
        const Plane r0 = acc.R, b0 = acc.B, a0 = acc.A;
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const size_t k = (size_t)y * w + x;
                acc.R.v[k] = fxsPlaneBilin(r0, (float)x - cx, (float)y - cy);
                acc.B.v[k] = fxsPlaneBilin(b0, (float)x + cx, (float)y + cy);
                const float as = std::max(fxsPlaneBilin(a0, (float)x - cx, (float)y - cy),
                                          fxsPlaneBilin(a0, (float)x + cx, (float)y + cy));
                acc.A.v[k] = std::max(a0.v[k], as * 0.85f);
            }
        }
        bx0 = x0; bx1 = x1; by0 = y0; by1 = y1;
    }

    const bool doGlow = K.glow > 0.01f && K.glowRadiusPx > 0.5f;
    const bool doBloom = K.bloom > 0.01f && K.bloomRadiusPx > 0.5f;
    if (doGlow || doBloom) {
        const float maxR = std::max(doGlow ? K.glowRadiusPx : 0.0f, doBloom ? K.bloomRadiusPx : 0.0f);
        const int pad = (int)(maxR * 2.6f) + 2;
        const int x0 = std::max(0, bx0 - pad), x1 = std::min(w - 1, bx1 + pad);
        const int y0 = std::max(0, by0 - pad), y1 = std::min(h - 1, by1 + pad);
        const int tw = x1 - x0 + 1, th = y1 - y0 + 1;
        Plane gr, gg, gb, hr, hg, hb;
        if (doGlow) { gr.init(tw, th); gg.init(tw, th); gb.init(tw, th); }
        if (doBloom) { hr.init(tw, th); hg.init(tw, th); hb.init(tw, th); }
        for (int y = 0; y < th; ++y) {
            const size_t ks = (size_t)(y + y0) * w + x0, kd = (size_t)y * tw;
            for (int x = 0; x < tw; ++x) {
                const float r = acc.R.v[ks + x], g = acc.G.v[ks + x], b = acc.B.v[ks + x];
                if (doGlow) {
                    if (K.useGlowCol) {
                        const float l = std::max(r, std::max(g, b));
                        gr.v[kd + x] = l * K.glowCol.r; gg.v[kd + x] = l * K.glowCol.g; gb.v[kd + x] = l * K.glowCol.b;
                    } else { gr.v[kd + x] = r; gg.v[kd + x] = g; gb.v[kd + x] = b; }
                }
                if (doBloom) {
                    const float m = acc.M.v[ks + x];
                    hr.v[kd + x] = lerpf(r, 1.0f, 0.5f) * m; hg.v[kd + x] = lerpf(g, 1.0f, 0.5f) * m;
                    hb.v[kd + x] = lerpf(b, 1.0f, 0.5f) * m;
                }
            }
        }
        if (doGlow) { blurPlane(gr, K.glowRadiusPx); blurPlane(gg, K.glowRadiusPx); blurPlane(gb, K.glowRadiusPx); }
        if (doBloom) { blurPlane(hr, K.bloomRadiusPx); blurPlane(hg, K.bloomRadiusPx); blurPlane(hb, K.bloomRadiusPx); }
        for (int y = 0; y < th; ++y) {
            const size_t ks = (size_t)(y + y0) * w + x0, kd = (size_t)y * tw;
            for (int x = 0; x < tw; ++x) {
                float ar = 0.0f, ag = 0.0f, ab = 0.0f;
                if (doGlow) { ar += gr.v[kd + x] * K.glow; ag += gg.v[kd + x] * K.glow; ab += gb.v[kd + x] * K.glow; }
                if (doBloom) { ar += hr.v[kd + x] * K.bloom * 0.55f; ag += hg.v[kd + x] * K.bloom * 0.55f; ab += hb.v[kd + x] * K.bloom * 0.55f; }
                if (ar + ag + ab <= 0.0004f) continue;
                const size_t k = ks + x;
                acc.R.v[k] = 1.0f - (1.0f - saturate(acc.R.v[k])) * (1.0f - saturate(ar));
                acc.G.v[k] = 1.0f - (1.0f - saturate(acc.G.v[k])) * (1.0f - saturate(ag));
                acc.B.v[k] = 1.0f - (1.0f - saturate(acc.B.v[k])) * (1.0f - saturate(ab));
                const float halo = saturate(std::max(ar, std::max(ag, ab)));
                acc.A.v[k] = 1.0f - (1.0f - saturate(acc.A.v[k])) * (1.0f - halo);
            }
        }
    }
    if (K.grain > 0.005f || K.flicker > 0.005f) {
        const uint32_t gs = K.seed * 2654435761u + (uint32_t)K.hold * 977u;
        const float fl = 1.0f + K.flicker * (hash1(gs + 5u) - 0.5f) * 1.2f;
        const float inv = 1.0f / std::max(1.0f, K.grainSizePx);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t k = (size_t)y * w + x;
                if (acc.A.v[k] <= 0.002f) continue;
                float m = fl;
                if (K.grain > 0.005f)
                    m *= 1.0f + K.grain * (hash2((uint32_t)((float)x * inv) + (uint32_t)((float)y * inv) * 7919u, gs) - 0.5f) * 0.9f;
                acc.R.v[k] *= m; acc.G.v[k] *= m; acc.B.v[k] *= m;
            }
        }
    }
}

/* ========================================================================
 * 11. COMPOSITE + PLATE DISTORTION
 * ======================================================================== */
enum FxsBlendOut { OUT_NORMAL = 1, OUT_ADD, OUT_SCREEN };
enum FxsMatte { MATTE_NONE = 1, MATTE_INSIDE, MATTE_OUTSIDE };
enum FxsAlphaOut { ALPHA_UNION = 1, ALPHA_INPUT, ALPHA_FX };

struct FxsCompP {
    bool  fxOnly = false;
    int   blend = OUT_NORMAL;
    float opacity = 1.0f;
    int   matte = MATTE_NONE;
    int   alphaOut = ALPHA_UNION;
    // plate distortion
    int   distort = DIS_NONE;
    float distAmountPx = 0.0f;
    float distRadiusPx = 150.0f;
    float shimmerScalePx = 26.0f;
    float shimmerSpeed = 1.0f;
    float rippleWidthPx = 30.0f;
    int   rippleCount = 1;
    float U = 0.5f, clockSec = 0.0f;
    float cx = 0.0f, cy = 0.0f;     // ripple centre, buffer px
    uint32_t seed = 1u;
};

/*
 * Write the result.  Every output pixel is written on every path.  src may be
 * offset by (orgX, orgY) when the effect expanded the buffer.
 */
inline void fxsComposite(const Img& src, Img& dst, const FxsAcc& acc, int orgX, int orgY,
                         const FxsCompP& C) {
    const int w = dst.w, h = dst.h;
    const bool heat = !C.fxOnly && (C.distort == DIS_HEAT || C.distort == DIS_BOTH) && C.distAmountPx > 0.05f;
    const bool ripple = !C.fxOnly && (C.distort == DIS_RIPPLE || C.distort == DIS_BOTH) && C.distAmountPx > 0.05f
                        && C.U > 0.0f && C.U < 1.0f;
    Plane mask;
    if (heat) {
        // the shimmer lives where the drawing is, spread out by the radius
        mask = acc.Dm;
        for (size_t k = 0; k < mask.v.size(); ++k) mask.v[k] = saturate(mask.v[k] * 1.5f);
        blurPlane(mask, std::max(1.0f, C.distRadiusPx * 0.35f));
    }
    const float sf = 1.0f / std::max(2.0f, C.shimmerScalePx);
    const float scroll = C.clockSec * C.shimmerSpeed * 2.2f;
    const float rw = std::max(2.0f, C.rippleWidthPx);
    const float rr = C.distRadiusPx * easeOutCubic(C.U);
    const float rAmp = C.distAmountPx * (1.0f - C.U) * 1.6f;
    const int rc = std::max(1, std::min(C.rippleCount, 6));
    const float op = saturate(C.opacity);

    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const size_t kr = (size_t)y * acc.w;
        for (int x = 0; x < w; ++x) {
            float fr = 0, fg = 0, fb = 0, fa = 0;
            if (x < acc.w && y < acc.h) {
                fr = acc.R.v[kr + x] * op; fg = acc.G.v[kr + x] * op; fb = acc.B.v[kr + x] * op;
                fa = saturate(acc.A.v[kr + x] * op);
            }
            float sxf = (float)(x - orgX), syf = (float)(y - orgY);
            const bool in = sxf >= 0 && syf >= 0 && sxf < (float)src.w && syf < (float)src.h;
            float sa = 0, sr = 0, sg = 0, sb = 0;
            if (in) {
                float ddx = 0.0f, ddy = 0.0f;
                if (heat) {
                    const float m = mask.v[kr + x];
                    if (m > 0.004f) {
                        ddx += (vnoise2((float)x * sf, (float)y * sf + scroll, C.seed + 11u) - 0.5f) * 2.0f * C.distAmountPx * m;
                        ddy += (vnoise2((float)x * sf + 19.0f, (float)y * sf * 0.7f + scroll, C.seed + 23u) - 0.5f) * 2.0f * C.distAmountPx * m * 0.6f;
                    }
                }
                if (ripple) {
                    const float ex = (float)x - C.cx, ey = (float)y - C.cy;
                    const float d = std::sqrt(ex * ex + ey * ey);
                    float push = 0.0f;
                    for (int q = 0; q < rc; ++q) {
                        const float rq = rr - (float)q * rw * 2.4f;
                        if (rq <= 0.0f) break;
                        const float z = (d - rq) / rw;
                        if (z > -3.0f && z < 3.0f) push += std::exp(-z * z) * z * 1.6f / (float)(q + 1);
                    }
                    if (push != 0.0f && d > 1e-3f) { ddx += ex / d * push * rAmp; ddy += ey / d * push * rAmp; }
                }
                if (ddx != 0.0f || ddy != 0.0f) {
                    float s4[4];
                    sampleBilinear(src, sxf + ddx, syf + ddy, s4);
                    sa = s4[0] / 255.0f; sr = s4[1] / 255.0f; sg = s4[2] / 255.0f; sb = s4[3] / 255.0f;
                } else {
                    const PF_Pixel* sp = src.row((int)syf) + (int)sxf;
                    sa = sp->alpha / 255.0f; sr = sp->red / 255.0f; sg = sp->green / 255.0f; sb = sp->blue / 255.0f;
                }
            }
            if (C.matte == MATTE_INSIDE) { fr *= sa; fg *= sa; fb *= sa; fa *= sa; }
            else if (C.matte == MATTE_OUTSIDE) { const float m = 1.0f - sa; fr *= m; fg *= m; fb *= m; fa *= m; }

            if (C.fxOnly) {
                dp[x].alpha = to8(fa);
                dp[x].red   = to8(fa > 0.001f ? fr / fa : 0.0f);
                dp[x].green = to8(fa > 0.001f ? fg / fa : 0.0f);
                dp[x].blue  = to8(fa > 0.001f ? fb / fa : 0.0f);
                continue;
            }
            // src is straight; work premultiplied, write straight
            const float pr = sr * sa, pg = sg * sa, pb = sb * sa;
            float orr, og, ob, oa;
            if (C.blend == OUT_ADD) { orr = pr + fr; og = pg + fg; ob = pb + fb; oa = 1.0f - (1.0f - sa) * (1.0f - fa); }
            else if (C.blend == OUT_SCREEN) {
                orr = 1.0f - (1.0f - saturate(pr)) * (1.0f - saturate(fr));
                og  = 1.0f - (1.0f - saturate(pg)) * (1.0f - saturate(fg));
                ob  = 1.0f - (1.0f - saturate(pb)) * (1.0f - saturate(fb));
                oa = 1.0f - (1.0f - sa) * (1.0f - fa);
            } else {
                const float ia = 1.0f - fa;
                orr = fr + pr * ia; og = fg + pg * ia; ob = fb + pb * ia; oa = fa + sa * ia;
            }
            if (C.alphaOut == ALPHA_INPUT) {
                // keep the plate's own alpha: the effect only shows on the plate
                const float k = oa > 0.001f ? sa / oa : 0.0f;
                orr *= k; og *= k; ob *= k; oa = sa;
            } else if (C.alphaOut == ALPHA_FX) {
                const float k = oa > 0.001f ? fa / oa : 0.0f;
                orr *= k; og *= k; ob *= k; oa = fa;
            }
            dp[x].alpha = to8(oa);
            dp[x].red   = to8(oa > 0.001f ? orr / oa : 0.0f);
            dp[x].green = to8(oa > 0.001f ? og / oa : 0.0f);
            dp[x].blue  = to8(oa > 0.001f ? ob / oa : 0.0f);
        }
    }
}

/* ========================================================================
 * 12. MOTION DETECTION
 *  Where did the footage move between an earlier frame and this one?  Luma
 *  difference pooled on a coarse grid, smoothed, then either one centroid
 *  (Follow Motion) or the strongest separated peaks (emit at motion).
 * ======================================================================== */
struct FxsMotionP {
    float sensitivity = 1.0f;   // gain on the difference
    float threshold = 0.12f;    // 0..1 energy below which a cell is still
    float smoothing = 0.5f;     // 0..1 spatial pooling
    int   maxEmitters = 4;      // 1..8
    bool  follow = true;        // one emitter at the centre of the motion
    float scale = 1.0f;         // size of each emitted instance
};

// cur and prev must be the same size.  Positions are returned in cur's pixel
// space plus (orgX, orgY).  Returns the total motion energy (0 = still).
inline float fxsDetectMotion(const Img& cur, const Img& prev, const FxsMotionP& M,
                             int orgX, int orgY, std::vector<FxsInst>& out, Plane* debugGrid = nullptr) {
    out.clear();
    if (!cur.base || !prev.base || cur.w != prev.w || cur.h != prev.h || cur.w < 8 || cur.h < 8) return 0.0f;
    const int gw = 48, gh = std::max(6, (int)(48.0f * (float)cur.h / (float)cur.w + 0.5f));
    Plane g; g.init(gw, gh);
    const float cwx = (float)cur.w / (float)gw, chy = (float)cur.h / (float)gh;
    const int step = std::max(1, (int)(cwx / 6.0f));
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            const int x0 = (int)((float)gx * cwx), x1 = std::min(cur.w, (int)((float)(gx + 1) * cwx));
            const int y0 = (int)((float)gy * chy), y1 = std::min(cur.h, (int)((float)(gy + 1) * chy));
            float sum = 0.0f; int cnt = 0;
            for (int y = y0; y < y1; y += step) {
                const PF_Pixel* a = cur.row(y); const PF_Pixel* b = prev.row(y);
                for (int x = x0; x < x1; x += step) {
                    sum += std::fabs(luma255(a + x) * (a[x].alpha / 255.0f) - luma255(b + x) * (b[x].alpha / 255.0f));
                    ++cnt;
                }
            }
            g.at(gx, gy) = cnt ? saturate(sum / (float)cnt / 255.0f * 6.0f * M.sensitivity) : 0.0f;
        }
    }
    if (M.smoothing > 0.02f) blurPlane(g, 0.6f + M.smoothing * 2.4f);
    if (debugGrid) *debugGrid = g;
    const float thr = saturate(M.threshold);
    float total = 0.0f, sx = 0.0f, sy = 0.0f;
    for (int gy = 0; gy < gh; ++gy)
        for (int gx = 0; gx < gw; ++gx) {
            const float e = g.at(gx, gy) - thr;
            if (e <= 0.0f) continue;
            total += e; sx += e * ((float)gx + 0.5f); sy += e * ((float)gy + 0.5f);
        }
    if (total <= 1e-5f) return 0.0f;
    if (M.follow) {
        FxsInst in; in.x = sx / total * cwx + (float)orgX; in.y = sy / total * chy + (float)orgY; in.scale = M.scale;
        out.push_back(in);
        return total;
    }
    const int want = clampi(M.maxEmitters, 1, 8);
    const float minSep = (float)gw / 7.0f;
    for (int q = 0; q < want; ++q) {
        float best = 0.0f; int bxg = -1, byg = -1;
        for (int gy = 0; gy < gh; ++gy)
            for (int gx = 0; gx < gw; ++gx) {
                const float e = g.at(gx, gy) - thr;
                if (e > best) { best = e; bxg = gx; byg = gy; }
            }
        if (bxg < 0) break;
        // refine to the weighted centre of the neighbourhood, then clear it
        float ws = 0.0f, wx = 0.0f, wy = 0.0f;
        for (int gy = std::max(0, byg - 1); gy <= std::min(gh - 1, byg + 1); ++gy)
            for (int gx = std::max(0, bxg - 1); gx <= std::min(gw - 1, bxg + 1); ++gx) {
                const float e = std::max(0.0f, g.at(gx, gy) - thr);
                ws += e; wx += e * ((float)gx + 0.5f); wy += e * ((float)gy + 0.5f);
            }
        FxsInst in;
        in.x = (ws > 0 ? wx / ws : (float)bxg + 0.5f) * cwx + (float)orgX;
        in.y = (ws > 0 ? wy / ws : (float)byg + 0.5f) * chy + (float)orgY;
        in.scale = M.scale * clampf(0.55f + best * 1.2f, 0.5f, 1.25f);
        out.push_back(in);
        for (int gy = 0; gy < gh; ++gy)
            for (int gx = 0; gx < gw; ++gx) {
                const float ddx = (float)(gx - bxg), ddy = (float)(gy - byg);
                if (ddx * ddx + ddy * ddy < minSep * minSep) g.at(gx, gy) = 0.0f;
            }
    }
    return total;
}

/* ========================================================================
 * 13. PRESET LOOK x USER LOOK  (shared by the plugin and the harness, so the
 *     two can never disagree about what a preset looks like at defaults)
 * ======================================================================== */
struct FxsLookUser {
    float glow = 1.0f, glowRadius = 1.0f;      // multipliers on the preset
    bool  useGlowCol = false; Rgb glowCol;     // set when Use Preset Colours is off
    float bloom = 1.0f, bloomRadius = 1.0f;
    int   posterize = 0;
    float grain = 0.0f, grainSizePx = 2.0f;    // px already multiplied by ds
    float chromaPx = 0.0f, chromaDeg = 0.0f;
    float flicker = 0.0f, softPx = 0.0f;
};
inline FxsLookP fxsMakeLook(const FxsLook& pl, const FxsLookUser& u, float unitPx, uint32_t seed, int hold) {
    FxsLookP K;
    K.glow = pl.glow * u.glow; K.glowRadiusPx = pl.glowRadius * unitPx * u.glowRadius;
    K.useGlowCol = u.useGlowCol || pl.useGlowCol;
    K.glowCol = u.useGlowCol ? u.glowCol : pl.glowCol;
    K.bloom = pl.bloom * u.bloom; K.bloomRadiusPx = pl.bloomRadius * unitPx * u.bloomRadius;
    K.posterize = u.posterize; K.grain = u.grain; K.grainSizePx = u.grainSizePx;
    K.chromaPx = u.chromaPx; K.chromaRad = u.chromaDeg * kPI / 180.0f;
    K.flicker = u.flicker; K.softPx = u.softPx; K.seed = seed; K.hold = hold;
    return K;
}

struct FxsDistUser {
    int   mode = 0;            // 0 preset, 1 off, 2 heat shimmer, 3 shock ripple, 4 both
    float amount = 1.0f, radius = 1.0f;        // multipliers
    float shimmerScale = 1.0f, shimmerSpeed = 1.0f, rippleWidth = 1.0f;
    int   rippleCount = 1;
};
inline void fxsMakeDistort(const FxsLook& pl, const FxsDistUser& u, float unitPx, FxsCompP& C) {
    int mode = pl.distort; float amt = pl.distAmount, rad = pl.distRadius;
    if (u.mode == 1) mode = DIS_NONE;
    else if (u.mode >= 2) {
        mode = u.mode == 2 ? DIS_HEAT : (u.mode == 3 ? DIS_RIPPLE : DIS_BOTH);
        if (amt <= 0.0f) amt = 0.02f;          // a preset with none still gets a usable default
        if (rad <= 0.0f) rad = 0.6f;
    }
    C.distort = mode;
    C.distAmountPx = amt * unitPx * u.amount;
    C.distRadiusPx = rad * unitPx * u.radius;
    C.shimmerScalePx = 0.085f * unitPx * u.shimmerScale;
    C.shimmerSpeed = u.shimmerSpeed;
    C.rippleWidthPx = 0.10f * unitPx * u.rippleWidth;
    C.rippleCount = u.rippleCount;
}

} // namespace fxs
} // namespace ztfx
