#pragma once

// ZT Anime Smoke — shape-layer smoke architecture.
//
// This models what an animator does by hand in AE: build a handful of clean
// CLOSED vector silhouettes (shape layers), push each one through one or two
// large coherent Wave-Warp-style deformation fields with different wavelength /
// amplitude / phase / direction, and stack them with flat cel fills. The
// complexity comes from overlap and phase offset, never from noise, particles,
// or circular lobes.
//
// A heightfield y=f(x) can never overhang; every form here is a closed contour
// P(s) displaced by a vector field, so a 45-degree semicircle wave folds crests
// over themselves exactly like the reference screenshots.
//
// Self-contained on purpose: ZT Sakuga (Codex-owned) and ZT Anime Smoke
// (Claude-owned) are separate plugins with separate engines. Do not include
// ZTFX_SakugaCore.h here.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ztfx::animesmoke {

constexpr float kPi = 3.14159265358979323846f;

inline float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) {
    const float t = clamp01((x - a) / std::max(1.0e-6f, b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float ease_out_cubic(float x) {
    x = clamp01(x);
    const float q = 1.0f - x;
    return 1.0f - q * q * q;
}

inline uint32_t mix_bits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
inline float random01(uint32_t id) {
    return static_cast<float>(mix_bits(id) & 0x00ffffffu) / 16777215.0f;
}

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec2 a) { return std::sqrt(dot(a, a)); }

struct Rgb8 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

struct Image {
    int width = 0;
    int height = 0;
    std::vector<Rgb8> pixels;

    Image() = default;
    Image(int w, int h, Rgb8 clear = {}) { reset(w, h, clear); }
    void reset(int w, int h, Rgb8 clear = {}) {
        width = std::max(0, w);
        height = std::max(0, h);
        pixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height), clear);
    }
    Rgb8& at(int x, int y) { return pixels[static_cast<size_t>(y) * width + x]; }
    const Rgb8& at(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x]; }
};

// ---------------------------------------------------------------- wave field

enum class WaveShape {
    Sine = 0,
    Semicircle,   // repeated same-sign arcs, sharp cusp notches between crests
    Circle,       // alternating-sign arcs
    Triangle,
    Saw,
    Crest         // peaky top, shallow trough (drawn-wave asymmetry)
};

// Profile value for a wave coordinate given in cycles. Range [-1, 1];
// Semicircle stays in [0, 1] (one-sided bumps, like AE's Semicircle type).
inline float wave_profile(WaveShape shape, float u) {
    const float f = u - std::floor(u);
    switch (shape) {
        case WaveShape::Semicircle: {
            const float z = f * 2.0f - 1.0f;
            return std::sqrt(std::max(0.0f, 1.0f - z * z));
        }
        case WaveShape::Circle: {
            const float z = f * 2.0f - 1.0f;
            const float arc = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const int cell = static_cast<int>(std::floor(u));
            return (cell & 1) ? -arc : arc;
        }
        case WaveShape::Triangle:
            return 1.0f - 4.0f * std::fabs(f - 0.5f);
        case WaveShape::Saw:
            return 2.0f * f - 1.0f;
        case WaveShape::Crest: {
            const float s = std::sin(2.0f * kPi * f);
            return s >= 0.0f ? std::pow(s, 0.55f) : -0.45f * std::pow(-s, 1.4f);
        }
        case WaveShape::Sine:
        default:
            return std::sin(2.0f * kPi * f);
    }
}

struct ShapeWave {
    bool enabled = true;
    WaveShape shape = WaveShape::Semicircle;
    float height = 120.0f;     // displacement amplitude, px
    float width = 300.0f;      // wavelength, px
    float direction = 0.0f;    // radians; wave travels along this axis,
                               // displacement is perpendicular to it
    float phase = 0.0f;        // cycles
    float speed = 0.0f;        // cycles per second
    float cell_variation = 0.12f; // seeded per-period amplitude variation
};

// Displacement of world point p under wave w at time t (seconds).
// Per-cell amplitude variation is interpolated across the period so profiles
// that are non-zero at cell borders stay continuous.
inline Vec2 wave_displacement(const ShapeWave& w, Vec2 p, float t, uint32_t seed) {
    if (!w.enabled || w.height == 0.0f) return {};
    const Vec2 dir{std::cos(w.direction), std::sin(w.direction)};
    const Vec2 perp{-dir.y, dir.x};
    const float wavelength = std::max(4.0f, w.width);
    const float u = dot(p, dir) / wavelength + w.phase + w.speed * t;
    const int cell = static_cast<int>(std::floor(u));
    const float f = u - std::floor(u);
    const float v0 = random01(seed ^ mix_bits(static_cast<uint32_t>(cell) * 668265263u));
    const float v1 = random01(seed ^ mix_bits(static_cast<uint32_t>(cell + 1) * 668265263u));
    const float blend = f * f * (3.0f - 2.0f * f);
    const float variation = 1.0f + (lerp(v0, v1, blend) * 2.0f - 1.0f) * w.cell_variation;
    return perp * (w.height * variation * wave_profile(w.shape, u));
}

// ---------------------------------------------------------------- base forms

enum class BaseForm {
    Strip = 0,    // wide rounded band (ocean-wave masses, ground smoke)
    Column,       // tall rounded band
    Capsule,      // stadium
    Blob,         // seeded asymmetric closed contour (NOT a scalloped cloud)
    Ribbon,       // filled tapered band around a curved centerline (tendrils,
                  // trails, wind streams, gust sheets) — root at local (-hw, 0)
    Spiral,       // filled ribbon around a spiral centerline (curl smoke,
                  // vortex) — centred on local origin
    Wedge         // rounded sector from an apex (impact bursts) — apex at
                  // local (-hw, 0), opening toward +x
};

enum class AnchorMode {
    None = 0,
    Bottom,       // base sits still, crests roll (ground / wave masses)
    Top,
    Left,
    Right,
    BothEnds,     // pinned left+right, middle waves
    Center
};

struct ShapeLayer {
    BaseForm form = BaseForm::Strip;
    Vec2 center{0.0f, 0.0f};
    float width = 400.0f;
    float height = 200.0f;
    float rotation = 0.0f;         // radians
    float corner_radius = -1.0f;   // <0 → auto (0.18 * min dimension)
    float irregularity = 0.10f;    // Blob harmonic amplitude
    uint32_t seed = 1u;
    int samples = 520;

    // Ribbon / Spiral / Wedge shaping. Ignored by the box/blob forms.
    float bend = 0.0f;        // total centerline curvature over the length, rad
    float s_bend = 0.0f;      // S-curve secondary bend, rad
    float hook_bend = 0.0f;   // extra bend concentrated at the tip, rad
    float taper = 0.85f;      // 0 none .. 1 tip pinches to nothing
    float swell = 1.0f;       // mid-width multiplier (>1 = thick belly)
    float turns = 1.6f;       // Spiral: revolutions from outer tail to tip
    float wedge_angle = 0.5f; // Wedge: half opening angle, rad

    ShapeWave waves[3];

    AnchorMode anchor = AnchorMode::None;
    float anchor_softness = 0.55f; // fraction of the relevant dimension

    Rgb8 fill{200, 200, 202};

    bool shadow = false;           // cel shadow: same contour, contracted,
    Rgb8 shadow_color{140, 140, 144};
    float shadow_scale = 0.90f;    // offset, re-phased, clipped to the parent
    Vec2 shadow_offset{10.0f, 16.0f};
    float shadow_phase = 0.25f;    // extra cycles on every wave
};

// Close a varying-width band around a centerline into one filled contour:
// walk the +normal side forward, the -normal side backward. `widths` are FULL
// widths at each centerline sample.
inline std::vector<Vec2> ribbon_from_centerline(
    const std::vector<Vec2>& center, const std::vector<float>& widths) {
    std::vector<Vec2> contour;
    const size_t n = center.size();
    if (n < 2 || widths.size() != n) return contour;
    contour.reserve(n * 2);
    std::vector<Vec2> normal(n);
    for (size_t i = 0; i < n; ++i) {
        const Vec2 a = center[i > 0 ? i - 1 : 0];
        const Vec2 b = center[i + 1 < n ? i + 1 : n - 1];
        const Vec2 tangent = b - a;
        const float len = std::max(1.0e-5f, length(tangent));
        normal[i] = {-tangent.y / len, tangent.x / len};
    }
    for (size_t i = 0; i < n; ++i)
        contour.push_back(center[i] + normal[i] * (widths[i] * 0.5f));
    for (size_t i = n; i-- > 0;)
        contour.push_back(center[i] - normal[i] * (widths[i] * 0.5f));
    return contour;
}

// Root→mid→tip full-width profile shared by ribbon-like forms.
inline float ribbon_width(float u, float root, float swell, float taper) {
    const float mid = root * std::max(0.05f, swell);
    const float tip = root * std::max(0.02f, 1.0f - taper);
    const float body = u < 0.55f
        ? lerp(root, mid, smoothstep(0.0f, 0.55f, u))
        : lerp(mid, tip, smoothstep(0.55f, 1.0f, u));
    // ease the root open so ribbons never end in a square cut
    return body * (0.30f + 0.70f * smoothstep(0.0f, 0.12f, u));
}

// Base contour in local space (centred on origin, unrotated), y-down.
inline std::vector<Vec2> base_contour(const ShapeLayer& layer) {
    std::vector<Vec2> points;
    const int n = std::max(64, layer.samples);
    points.reserve(static_cast<size_t>(n));
    const float hw = std::max(2.0f, layer.width * 0.5f);
    const float hh = std::max(2.0f, layer.height * 0.5f);

    if (layer.form == BaseForm::Ribbon) {
        // Curved tapered band: root at (-hw, 0) heading +x. length = width,
        // root full-width = height. Heading accumulates bend + S-curve +
        // tip hook; the closed contour is the +/- width offset of that path.
        const int m = std::max(24, n / 4);
        std::vector<Vec2> center;
        std::vector<float> widths;
        center.reserve(m + 1); widths.reserve(m + 1);
        const float len = 2.0f * hw;
        const float step = len / (float)m;
        Vec2 p{-hw, 0.0f};
        for (int i = 0; i <= m; ++i) {
            const float u = (float)i / (float)m;
            center.push_back(p);
            widths.push_back(ribbon_width(u, 2.0f * hh, layer.swell, layer.taper));
            const float heading = layer.bend * u
                + layer.s_bend * std::sin(2.0f * kPi * u) * 0.5f
                + layer.hook_bend * smoothstep(0.70f, 1.0f, u);
            p = p + Vec2{std::cos(heading), std::sin(heading)} * step;
        }
        return ribbon_from_centerline(center, widths);
    }
    if (layer.form == BaseForm::Spiral) {
        // Calligraphic curl: spiral centerline from outer tail to inner tip.
        // Outer radius = hw, tail width = height, tip pinches by taper.
        const int m = std::max(48, n / 3);
        std::vector<Vec2> center;
        std::vector<float> widths;
        center.reserve(m + 1); widths.reserve(m + 1);
        const float total = std::max(0.25f, layer.turns) * 2.0f * kPi;
        for (int i = 0; i <= m; ++i) {
            const float u = (float)i / (float)m;
            const float angle = total * u;
            const float radius = lerp(hw, hw * 0.10f, u * u * (3.0f - 2.0f * u));
            center.push_back({radius * std::cos(angle), radius * std::sin(angle)});
            widths.push_back(ribbon_width(u, 2.0f * hh, layer.swell, layer.taper));
        }
        return ribbon_from_centerline(center, widths);
    }
    if (layer.form == BaseForm::Wedge) {
        // Rounded sector: apex at (-hw, 0) opening toward +x, bulged cap.
        const float half = std::max(0.05f, layer.wedge_angle);
        const float len = 2.0f * hw;
        const int cap = std::max(12, n / 6);
        const int edge = std::max(6, n / 12);
        points.reserve((size_t)(cap + 2 * edge + 1));
        const Vec2 apex{-hw, 0.0f};
        for (int i = 0; i <= edge; ++i) {          // lower edge out
            const float u = (float)i / (float)edge;
            const float r = len * u * (0.92f + 0.08f * u);
            points.push_back(apex + Vec2{std::cos(-half), std::sin(-half)} * r);
        }
        for (int i = 1; i < cap; ++i) {            // bulged cap arc
            const float u = (float)i / (float)cap;
            const float angle = lerp(-half, half, u);
            const float bulge = 1.0f + 0.18f * std::sin(kPi * u);
            points.push_back(apex + Vec2{std::cos(angle), std::sin(angle)} * (len * bulge));
        }
        for (int i = edge; i >= 1; --i) {          // upper edge back
            const float u = (float)i / (float)edge;
            const float r = len * u * (0.92f + 0.08f * u);
            points.push_back(apex + Vec2{std::cos(half), std::sin(half)} * r);
        }
        points.push_back(apex);
        return points;
    }
    if (layer.form == BaseForm::Blob) {
        // Low-order seeded harmonics: deliberate asymmetry, not noise.
        float amp[4], pha[4];
        for (int k = 0; k < 4; ++k) {
            const uint32_t id = mix_bits(layer.seed + static_cast<uint32_t>(k) * 374761393u);
            amp[k] = layer.irregularity * (1.0f / (1.0f + k)) * (0.6f + 0.8f * random01(id));
            pha[k] = random01(id + 7u) * 2.0f * kPi;
        }
        for (int i = 0; i < n; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
            float r = 1.0f;
            for (int k = 0; k < 4; ++k) r += amp[k] * std::sin((k + 2) * a + pha[k]);
            points.push_back({hw * r * std::cos(a), hh * r * std::sin(a)});
        }
    } else {
        float radius = layer.corner_radius >= 0.0f
                     ? layer.corner_radius : 0.18f * std::min(hw, hh) * 2.0f;
        if (layer.form == BaseForm::Capsule) radius = std::min(hw, hh);
        radius = std::min(radius, std::min(hw, hh) - 0.01f);
        const float sw = hw - radius; // straight half-extents
        const float sh = hh - radius;
        const float straight = 4.0f * (sw + sh);
        const float arcs = 2.0f * kPi * radius;
        const float total = straight + arcs;
        // Walk the perimeter clockwise from the top-left straight start.
        struct Piece { int kind; Vec2 a; Vec2 b; Vec2 c; float a0; float len; };
        const Piece pieces[8] = {
            {0, {-sw, -hh}, { sw, -hh}, {}, 0.0f, 2.0f * sw},                       // top
            {1, {}, {}, { sw, -sh}, -kPi * 0.5f, 0.25f * arcs},                     // top-right
            {0, { hw, -sh}, { hw,  sh}, {}, 0.0f, 2.0f * sh},                       // right
            {1, {}, {}, { sw,  sh}, 0.0f, 0.25f * arcs},                            // bottom-right
            {0, { sw,  hh}, {-sw,  hh}, {}, 0.0f, 2.0f * sw},                       // bottom
            {1, {}, {}, {-sw,  sh}, kPi * 0.5f, 0.25f * arcs},                      // bottom-left
            {0, {-hw,  sh}, {-hw, -sh}, {}, 0.0f, 2.0f * sh},                       // left
            {1, {}, {}, {-sw, -sh}, kPi, 0.25f * arcs}                              // top-left
        };
        for (int i = 0; i < n; ++i) {
            float d = total * static_cast<float>(i) / static_cast<float>(n);
            for (const Piece& piece : pieces) {
                if (d > piece.len) { d -= piece.len; continue; }
                if (piece.kind == 0) {
                    const float t = piece.len > 0.0f ? d / piece.len : 0.0f;
                    points.push_back({lerp(piece.a.x, piece.b.x, t),
                                      lerp(piece.a.y, piece.b.y, t)});
                } else {
                    const float t = piece.len > 0.0f ? d / piece.len : 0.0f;
                    const float angle = piece.a0 + t * kPi * 0.5f;
                    points.push_back({piece.c.x + radius * std::cos(angle),
                                      piece.c.y + radius * std::sin(angle)});
                }
                break;
            }
        }
    }
    return points;
}

// Anchor mask from LOCAL coordinates: 0 at the pinned edge, 1 elsewhere.
inline float anchor_mask(const ShapeLayer& layer, Vec2 local) {
    const float hw = std::max(2.0f, layer.width * 0.5f);
    const float hh = std::max(2.0f, layer.height * 0.5f);
    const float soft = std::max(0.05f, layer.anchor_softness);
    switch (layer.anchor) {
        case AnchorMode::Bottom:   return smoothstep(0.0f, soft * 2.0f * hh, hh - local.y);
        case AnchorMode::Top:      return smoothstep(0.0f, soft * 2.0f * hh, local.y + hh);
        case AnchorMode::Left:     return smoothstep(0.0f, soft * 2.0f * hw, local.x + hw);
        case AnchorMode::Right:    return smoothstep(0.0f, soft * 2.0f * hw, hw - local.x);
        case AnchorMode::BothEnds: return smoothstep(0.0f, soft * hw, local.x + hw)
                                        * smoothstep(0.0f, soft * hw, hw - local.x);
        case AnchorMode::Center:   return smoothstep(0.0f, soft * std::min(hw, hh),
                                                     length(local));
        case AnchorMode::None:
        default:                   return 1.0f;
    }
}

// Full deformed world-space contour for a layer at time t.
// extra_phase / contract / offset implement the shadow variant.
inline std::vector<Vec2> deformed_contour(
    const ShapeLayer& layer, float t, float extra_phase = 0.0f,
    float contract = 1.0f, Vec2 offset = {}) {
    std::vector<Vec2> local = base_contour(layer);
    if (contract != 1.0f) {
        for (Vec2& v : local) v = v * contract;
    }
    const float cr = std::cos(layer.rotation);
    const float sr = std::sin(layer.rotation);
    std::vector<Vec2> world;
    world.reserve(local.size());
    for (const Vec2 v : local) {
        const Vec2 rotated{v.x * cr - v.y * sr, v.x * sr + v.y * cr};
        const Vec2 p = layer.center + rotated + offset;
        Vec2 displaced = p;
        const float mask = anchor_mask(layer, v);
        for (int w = 0; w < 3; ++w) {
            ShapeWave wave = layer.waves[w];
            wave.phase += extra_phase;
            displaced = displaced + wave_displacement(
                wave, p, t, layer.seed + static_cast<uint32_t>(w) * 2654435761u) * mask;
        }
        world.push_back(displaced);
    }
    return world;
}

// ------------------------------------------------------------ scanline fill

// Even-odd scanline fill into a byte mask. Handles concave and
// self-intersecting contours; far faster than per-pixel point-in-polygon.
inline void fill_mask(std::vector<uint8_t>& mask, int width, int height,
                      const std::vector<Vec2>& poly) {
    if (poly.size() < 3 || width <= 0 || height <= 0) return;
    float min_y = poly[0].y, max_y = poly[0].y;
    for (const Vec2 v : poly) { min_y = std::min(min_y, v.y); max_y = std::max(max_y, v.y); }
    const int y0 = std::max(0, static_cast<int>(std::floor(min_y)));
    const int y1 = std::min(height - 1, static_cast<int>(std::ceil(max_y)));
    std::vector<float> hits;
    for (int y = y0; y <= y1; ++y) {
        const float fy = static_cast<float>(y) + 0.5f;
        hits.clear();
        const size_t n = poly.size();
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const Vec2 a = poly[j];
            const Vec2 b = poly[i];
            if ((a.y > fy) == (b.y > fy)) continue;
            hits.push_back(a.x + (b.x - a.x) * (fy - a.y) / (b.y - a.y));
        }
        std::sort(hits.begin(), hits.end());
        for (size_t k = 0; k + 1 < hits.size(); k += 2) {
            const int x0 = std::max(0, static_cast<int>(std::ceil(hits[k] - 0.5f)));
            const int x1 = std::min(width - 1, static_cast<int>(std::floor(hits[k + 1] - 0.5f)));
            if (x0 > x1) continue;
            std::fill(mask.begin() + static_cast<size_t>(y) * width + x0,
                      mask.begin() + static_cast<size_t>(y) * width + x1 + 1,
                      static_cast<uint8_t>(1));
        }
    }
}

// --------------------------------------------------------------- rendering

struct ShapeRenderStats {
    int shapes_drawn = 0;
    int covered_pixels = 0;
    Vec2 coverage_centroid{};
};

// Paint layers back-to-front with flat fills; each layer's optional cel
// shadow is clipped to that layer's own silhouette.
inline ShapeRenderStats render_shape_layers(
    const std::vector<ShapeLayer>& layers, float t, Image& output,
    Rgb8 background, bool debug_shapes = false) {
    ShapeRenderStats stats;
    if (output.width <= 0 || output.height <= 0) return stats;
    for (Rgb8& pixel : output.pixels) pixel = background;
    const size_t plane = output.pixels.size();
    std::vector<uint8_t> body(plane), shadow(plane), covered(plane, 0);

    static const Rgb8 kDebugFills[8] = {
        {214, 84, 84}, {84, 168, 214}, {110, 200, 120}, {222, 190, 90},
        {186, 110, 214}, {90, 205, 195}, {230, 140, 90}, {150, 150, 220}};

    int index = 0;
    for (const ShapeLayer& layer : layers) {
        std::fill(body.begin(), body.end(), static_cast<uint8_t>(0));
        fill_mask(body, output.width, output.height, deformed_contour(layer, t));
        const Rgb8 fill = debug_shapes ? kDebugFills[index & 7] : layer.fill;
        for (size_t i = 0; i < plane; ++i) {
            if (body[i]) { output.pixels[i] = fill; covered[i] = 1; }
        }
        if (layer.shadow && !debug_shapes) {
            std::fill(shadow.begin(), shadow.end(), static_cast<uint8_t>(0));
            fill_mask(shadow, output.width, output.height,
                      deformed_contour(layer, t, layer.shadow_phase,
                                       layer.shadow_scale, layer.shadow_offset));
            for (size_t i = 0; i < plane; ++i) {
                if (body[i] && shadow[i]) output.pixels[i] = layer.shadow_color;
            }
        }
        ++stats.shapes_drawn;
        ++index;
    }

    double sum_x = 0.0, sum_y = 0.0;
    for (size_t i = 0; i < plane; ++i) {
        if (!covered[i]) continue;
        ++stats.covered_pixels;
        sum_x += static_cast<double>(i % static_cast<size_t>(output.width));
        sum_y += static_cast<double>(i / static_cast<size_t>(output.width));
    }
    if (stats.covered_pixels > 0) {
        stats.coverage_centroid = {
            static_cast<float>(sum_x / stats.covered_pixels),
            static_cast<float>(sum_y / stats.covered_pixels)};
    }
    return stats;
}

// ------------------------------------------------------------ style recipes

// Matches the plugin's Style popup 1:1 (1-based).
enum class SmokeStyle {
    RollingMass = 1, WaveBank, GroundBand, ImpactBurst, TendrilBlast,
    CurlSmoke, Column, TrailWisp, WindStream, WindVortex, GustSheet,
    // v1.2 — every style stages start→end through SmokeRecipe::progress
    MushroomCloud, ShockwaveRing, GroundBurst, RisingPuffs, BurstTrail,
    DashCloud, BreathPuff, SteamVent, SpiralAscent, CloudDrift, WaveCrash,
    TwinCurls, GustPass, SwirlPath, VortexSpinUp, SlashWake, TornadoColumn,
    ExplosionBloom, DissipatingCloud, FogLayer
};

inline Rgb8 mix_rgb(Rgb8 a, Rgb8 b, float t) {
    return {static_cast<uint8_t>(lerp((float)a.r, (float)b.r, t) + 0.5f),
            static_cast<uint8_t>(lerp((float)a.g, (float)b.g, t) + 0.5f),
            static_cast<uint8_t>(lerp((float)a.b, (float)b.b, t) + 0.5f)};
}

// Everything the recipe builder needs, host-independent. The plugin fills
// this from AE params; the offline harness fills it directly. Pixel-valued
// fields are already in render-buffer pixels (ds applied by the caller).
struct SmokeRecipe {
    SmokeStyle style = SmokeStyle::RollingMass;
    Vec2 center{384.0f, 238.0f};
    float scale = 360.0f;
    int layer_count = 3;
    uint32_t seed = 77u;

    float base_phase = 0.0f;   // cycles, includes any auto-phase time term
    float t_shape = 0.0f;      // stepped seconds (per-layer speed offsets)
    float speed = 0.15f;
    bool auto_phase = true;

    float engine_dir = kPi - kPi * 0.25f; // wave-field travel axis, rad
    float dir_screen = 0.0f;              // screen-space travel direction, rad

    WaveShape wave_a_shape = WaveShape::Semicircle;
    float wave_a_height = 110.0f;
    float wave_a_width = 260.0f;
    bool wave_b_on = true;
    WaveShape wave_b_shape = WaveShape::Circle;
    float wave_b_height = 42.0f;
    float wave_b_width = 150.0f;
    float wave_b_phase = -0.35f;   // cycles

    float layer_phase = 0.3333f;   // cycles per layer
    float layer_speed = 0.30f;     // fraction per layer
    float spacing = 45.0f;

    int pinning_override = 0;      // 0 = per style, else AnchorMode value + 1

    Rgb8 fill_back{160, 163, 170};
    Rgb8 fill_front{236, 235, 229};
    bool shadow_on = true;
    float shadow_amount = 0.16f;

    float form_length = 1.6f;      // fraction of scale
    float tip_taper = 0.85f;
    float curl_turns = 1.6f;

    // Start→end lifecycle. 0 = nothing yet, ~0.55 = fully developed,
    // 1 = thin remnants. Deterministic and reversible (spec item 31).
    float progress = 1.0f;

    float frame_width = 768.0f;    // for frame-spanning strips
};

inline std::vector<ShapeLayer> build_smoke_layers(const SmokeRecipe& r) {
    std::vector<ShapeLayer> layers;
    const int layer_count = std::max(1, std::min(6, r.layer_count));
    layers.reserve(layer_count);
    const float S = std::max(8.0f, r.scale);
    const float cx = r.center.x, cy = r.center.y;

    for (int i = 0; i < layer_count; ++i) {
        const float depth = layer_count > 1
            ? (float)i / (float)(layer_count - 1) : 1.0f;
        const uint32_t layer_seed = mix_bits(r.seed + (uint32_t)i * 2246822519u);

        ShapeLayer layer;
        layer.seed = layer_seed;
        layer.fill = mix_rgb(r.fill_back, r.fill_front, depth);

        const float phase_i = r.base_phase
            + (float)i * r.layer_phase
            + (random01(layer_seed) - 0.5f) * 0.06f
            + (r.auto_phase ? r.t_shape * r.speed * r.layer_speed * (float)i : 0.0f);

        layer.waves[0].enabled = true;
        layer.waves[0].shape = r.wave_a_shape;
        layer.waves[0].height = r.wave_a_height;
        layer.waves[0].width = r.wave_a_width;
        layer.waves[0].direction = r.engine_dir
            + (random01(layer_seed + 3u) - 0.5f) * 0.10f;
        layer.waves[0].phase = phase_i;
        layer.waves[0].speed = 0.0f;   // time baked into phase (stepped)
        layer.waves[0].cell_variation = 0.24f;

        layer.waves[1].enabled = r.wave_b_on;
        layer.waves[1].shape = r.wave_b_shape;
        layer.waves[1].height = r.wave_b_height;
        layer.waves[1].width = r.wave_b_width;
        layer.waves[1].direction = r.engine_dir
            + (random01(layer_seed + 5u) - 0.5f) * 0.14f;
        layer.waves[1].phase = phase_i * 1.7f + r.wave_b_phase + (float)i * 0.13f
            + (r.auto_phase ? r.t_shape * r.speed * 0.9f : 0.0f);
        layer.waves[1].speed = 0.0f;
        layer.waves[1].cell_variation = 0.15f;
        layer.waves[2].enabled = false;

        // ---- lifecycle ----------------------------------------------------
        // p: composition progress. q: this layer's own life (staggered birth).
        // Styles may override q (e.g. rising puff trains) or fold qgrow into
        // their own placement when the shape's centre depends on its length —
        // those set grew_in_case so the generic envelope doesn't double-scale.
        const float p = clamp01(r.progress);
        const float expand = ease_out_cubic(p);
        const float birth = (float)i * 0.05f + random01(layer_seed + 41u) * 0.05f;
        float q = clamp01((p - birth) / std::max(0.2f, 1.0f - birth));
        float qgrow = ease_out_cubic(clamp01(q / 0.55f));
        bool grew_in_case = false;
        const Vec2 dirv{std::cos(r.dir_screen), std::sin(r.dir_screen)};
        (void)expand; (void)dirv;

        switch (r.style) {
            case SmokeStyle::WaveBank: {
                layer.form = BaseForm::Strip;
                layer.center = {cx, cy + depth * r.spacing * (float)(layer_count - 1)};
                layer.width = r.frame_width * 2.5f;
                layer.height = S * 0.9f;
                layer.anchor = AnchorMode::Bottom;
                layer.anchor_softness = 0.70f;
                break;
            }
            case SmokeStyle::GroundBand: {
                layer.form = BaseForm::Strip;
                layer.center = {
                    cx + (random01(layer_seed + 9u) - 0.5f) * 0.4f * S,
                    cy + depth * r.spacing * 0.5f * (float)(layer_count - 1)};
                layer.width = r.frame_width * 2.5f;
                layer.height = S * 0.35f;
                layer.waves[0].height *= 0.45f;
                layer.waves[1].height *= 0.45f;
                layer.anchor = AnchorMode::Bottom;
                layer.anchor_softness = 0.60f;
                break;
            }
            case SmokeStyle::ImpactBurst: {
                // Core mass + uneven sectors. Never a star: apexes are pushed
                // off-centre, lengths differ wildly, some sectors are stubs.
                if (i == 0) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.15f;
                    layer.center = {cx, cy};
                    layer.width = S * 0.75f;
                    layer.height = S * 0.60f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.45f;
                    layer.waves[0].height *= 0.60f;
                    layer.waves[1].height *= 0.60f;
                    break;
                }
                layer.form = BaseForm::Wedge;
                const float sector = 2.0f * kPi * (float)i / (float)layer_count
                    + (random01(layer_seed + 21u) - 0.5f) * 1.1f;
                const float len_bias = random01(layer_seed + 23u);
                float L = S * r.form_length
                        * (0.30f + 1.20f * len_bias * len_bias);
                if (random01(layer_seed + 35u) < 0.18f) L *= 0.35f; // stub puff
                L *= 0.20f + 0.80f * qgrow;      // burst grows outward
                grew_in_case = true;
                const float apex_push = S * (0.08f + 0.14f * random01(layer_seed + 37u));
                layer.rotation = sector;
                layer.width = L;
                layer.height = L * 0.5f;
                layer.wedge_angle = 0.16f + 0.44f * random01(layer_seed + 27u);
                layer.center = {
                    cx + std::cos(sector) * (L * 0.5f + apex_push),
                    cy + std::sin(sector) * (L * 0.5f + apex_push)};
                layer.anchor = AnchorMode::Left;   // apex stays pinned
                layer.anchor_softness = 0.45f;
                layer.waves[0].height *= 0.55f;
                layer.waves[1].height *= 0.55f;
                break;
            }
            case SmokeStyle::TendrilBlast: {
                layer.form = BaseForm::Ribbon;
                const float sector = 2.0f * kPi * (float)i / (float)layer_count
                    + (random01(layer_seed + 21u) - 0.5f) * 0.9f;
                const float L = S * r.form_length
                              * (0.75f + 0.55f * random01(layer_seed + 23u))
                              * (0.20f + 0.80f * qgrow);   // whips extend
                grew_in_case = true;
                const float sign = random01(layer_seed + 25u) < 0.5f ? -1.0f : 1.0f;
                layer.rotation = sector;
                layer.width = L;
                layer.height = S * 0.22f * (0.75f + 0.5f * random01(layer_seed + 27u));
                layer.bend = sign * (0.35f + 0.65f * random01(layer_seed + 29u));
                layer.s_bend = -sign * 0.40f * random01(layer_seed + 31u);
                layer.hook_bend = sign * (0.5f + 0.9f * random01(layer_seed + 33u));
                layer.taper = r.tip_taper;
                layer.swell = 1.25f;
                const float root_push = S * (0.10f + 0.10f * random01(layer_seed + 35u));
                layer.center = {
                    cx + std::cos(sector) * (L * 0.5f + root_push),
                    cy + std::sin(sector) * (L * 0.5f + root_push)};
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.40f;
                layer.waves[0].height *= 0.35f;
                layer.waves[1].height *= 0.40f;
                break;
            }
            case SmokeStyle::CurlSmoke: {
                layer.form = BaseForm::Spiral;
                layer.turns = r.curl_turns
                    * (0.85f + 0.35f * random01(layer_seed + 21u));
                layer.rotation = random01(layer_seed + 23u) * 2.0f * kPi;
                const float R = S * (0.40f + 0.35f * random01(layer_seed + 25u));
                layer.width = 2.0f * R;
                layer.height = S * 0.30f * (0.8f + 0.4f * random01(layer_seed + 27u));
                layer.taper = r.tip_taper;
                layer.swell = 1.2f;
                layer.center = {
                    cx + (random01(layer_seed + 29u) - 0.5f) * (0.8f * S + r.spacing),
                    cy + (random01(layer_seed + 31u) - 0.5f) * (0.5f * S + r.spacing * 0.5f)};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.35f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::Column: {
                const float rise = S * 0.5f + r.spacing;
                const float lift = (float)i * rise * 0.55f;
                if (i == 0) {
                    layer.form = BaseForm::Strip;
                    layer.center = {cx, cy};
                    layer.width = S * 2.4f;
                    layer.height = S * 0.6f;
                    layer.anchor = AnchorMode::Bottom;
                    layer.anchor_softness = 0.65f;
                } else if (i == layer_count - 1 && layer_count > 2) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.13f;
                    layer.center = {
                        cx + (random01(layer_seed + 21u) - 0.5f) * 0.25f * S,
                        cy - lift};
                    layer.width = S * (0.95f + 0.25f * random01(layer_seed + 23u));
                    layer.height = layer.width * 0.72f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                } else {
                    layer.form = BaseForm::Strip;
                    layer.center = {
                        cx + (random01(layer_seed + 25u) - 0.5f) * 0.15f * S,
                        cy - lift};
                    layer.width = S * (0.62f - 0.04f * (float)i);
                    layer.height = S * 1.15f;
                    layer.anchor = AnchorMode::Bottom;
                    layer.anchor_softness = 0.80f;
                    layer.waves[0].height *= 0.6f;
                    layer.waves[1].height *= 0.7f;
                }
                break;
            }
            case SmokeStyle::TrailWisp: {
                layer.form = BaseForm::Ribbon;
                const float heading = r.dir_screen + kPi;   // trail points back
                const float L = S * r.form_length;
                const float mid = (float)(layer_count - 1) * 0.5f;
                const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                layer.rotation = heading
                    + (random01(layer_seed + 21u) - 0.5f) * 0.24f;
                layer.width = L * (0.8f + 0.35f * random01(layer_seed + 23u))
                            * (0.25f + 0.75f * qgrow);     // wisp lengthens
                grew_in_case = true;
                layer.height = S * 0.11f * (1.0f - 0.10f * (float)i);
                layer.bend = sign * 0.22f * random01(layer_seed + 25u);
                layer.s_bend = sign * (0.45f + 0.45f * random01(layer_seed + 27u));
                layer.hook_bend = sign * 0.45f;
                layer.taper = r.tip_taper;
                layer.swell = 1.1f;
                const Vec2 perp{-std::sin(heading), std::cos(heading)};
                layer.center = Vec2{cx, cy}
                    + Vec2{std::cos(layer.rotation), std::sin(layer.rotation)}
                        * (layer.width * 0.5f)
                    + perp * (((float)i - mid) * (r.spacing * 0.55f + S * 0.06f));
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::WindStream: {
                layer.form = BaseForm::Ribbon;
                const float mid = (float)(layer_count - 1) * 0.5f;
                const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                layer.rotation = r.dir_screen
                    + (random01(layer_seed + 21u) - 0.5f) * 0.18f;
                layer.width = S * r.form_length * 2.1f;
                layer.height = S * 0.085f;                // thin root...
                layer.swell = 3.6f;                       // ...fat belly...
                layer.taper = std::max(r.tip_taper, 0.94f); // ...thin tip
                layer.bend = sign * 0.28f * random01(layer_seed + 23u);
                layer.s_bend = sign * (0.65f + 0.45f * random01(layer_seed + 25u));
                layer.hook_bend = sign * 0.30f;
                const Vec2 perp{-std::sin(layer.rotation), std::cos(layer.rotation)};
                const Vec2 along{std::cos(layer.rotation), std::sin(layer.rotation)};
                layer.center = Vec2{cx, cy}
                    + perp * (((float)i - mid) * (r.spacing * 1.2f + S * 0.12f))
                    + along * ((random01(layer_seed + 27u) - 0.5f) * 0.5f * S);
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.50f;
                layer.waves[1].height *= 0.55f;
                break;
            }
            case SmokeStyle::WindVortex: {
                // Few open swirl arms, staggered radii — not a tight rose.
                layer.form = BaseForm::Spiral;
                layer.turns = std::max(0.7f, r.curl_turns * 0.60f)
                    + 0.25f * random01(layer_seed + 21u);
                layer.rotation = 2.0f * kPi * (float)i / (float)layer_count
                    + (random01(layer_seed + 29u) - 0.5f) * 1.0f;
                const float R = S * (0.40f + 0.30f * depth
                    + 0.28f * random01(layer_seed + 31u));
                layer.width = 2.0f * R;
                layer.height = S * 0.11f * (0.85f + 0.3f * random01(layer_seed + 23u));
                layer.taper = std::max(r.tip_taper, 0.93f);
                layer.swell = 1.6f;
                layer.center = {
                    cx + (random01(layer_seed + 25u) - 0.5f) * 0.10f * S,
                    cy + (random01(layer_seed + 27u) - 0.5f) * 0.10f * S};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.30f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.30f;
                break;
            }
            case SmokeStyle::GustSheet: {
                layer.form = BaseForm::Ribbon;
                const float arc = 1.5f + 0.7f * random01(layer_seed + 21u);
                layer.bend = arc;
                layer.s_bend = 0.0f;
                layer.hook_bend = 0.35f;
                layer.rotation = r.dir_screen - arc * 0.5f
                    + (random01(layer_seed + 23u) - 0.5f) * 0.2f;
                layer.width = S * r.form_length * 1.5f;
                layer.height = S * 0.10f;
                layer.swell = 3.0f;
                layer.taper = std::max(r.tip_taper, 0.93f);
                const Vec2 perp{-std::sin(r.dir_screen), std::cos(r.dir_screen)};
                const float mid = (float)(layer_count - 1) * 0.5f;
                layer.center = Vec2{cx, cy}
                    + perp * (((float)i - mid) * (r.spacing + S * 0.10f));
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.40f;
                layer.waves[1].height *= 0.45f;
                break;
            }
            case SmokeStyle::MushroomCloud: {
                // Stem column that stretches up; cap masses spread at the top.
                const float rise = S * (0.55f + 0.95f * expand);
                if (i == 0) {
                    layer.form = BaseForm::Strip;
                    layer.width = S * 0.42f;
                    layer.height = S * (0.55f + 0.95f * expand);
                    layer.center = {cx, cy - layer.height * 0.45f};
                    layer.anchor = AnchorMode::Bottom;
                    layer.anchor_softness = 0.78f;
                    layer.waves[0].height *= 0.45f;
                    layer.waves[1].height *= 0.55f;
                } else {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.13f;
                    const float u = layer_count > 2
                        ? ((float)(i - 1) / (float)(layer_count - 2) - 0.5f) : 0.0f;
                    layer.center = {
                        cx + u * S * (0.55f + 0.75f * expand)
                           + (random01(layer_seed + 21u) - 0.5f) * 0.18f * S,
                        cy - rise + (random01(layer_seed + 23u) - 0.5f) * 0.20f * S};
                    layer.width = S * (0.62f + 0.28f * random01(layer_seed + 25u))
                                * (0.8f + 0.45f * expand);
                    layer.height = layer.width * 0.72f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                }
                break;
            }
            case SmokeStyle::ShockwaveRing: {
                // Expanding drawn ring: one-turn spiral ribbon = brushy annulus.
                layer.form = BaseForm::Spiral;
                layer.turns = 1.0f;
                layer.rotation = random01(layer_seed + 21u) * 2.0f * kPi;
                const float R = S * (0.15f + 1.30f * expand)
                              * (1.0f + 0.10f * (float)i);
                layer.width = 2.0f * R;
                layer.height = S * 0.11f * (1.0f - 0.4f * expand);
                layer.taper = 0.60f;
                layer.swell = 1.0f;
                layer.center = {cx, cy};
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.25f;
                layer.waves[1].height *= 0.30f;
                grew_in_case = true;     // radius carries the growth
                break;
            }
            case SmokeStyle::GroundBurst: {
                // Low lateral burst: dust band + wedges kicked left and right.
                if (i == 0) {
                    layer.form = BaseForm::Strip;
                    layer.center = {cx, cy};
                    layer.width = S * 2.2f * (0.35f + 0.65f * expand);
                    layer.height = S * 0.30f;
                    layer.anchor = AnchorMode::Bottom;
                    layer.anchor_softness = 0.60f;
                    layer.waves[0].height *= 0.40f;
                    layer.waves[1].height *= 0.45f;
                    grew_in_case = true;
                    break;
                }
                layer.form = BaseForm::Wedge;
                const float side = ((i & 1) == 0) ? 0.0f : kPi;
                const float sector = side + (random01(layer_seed + 21u) - 0.5f) * 0.42f
                                   - 0.10f;   // slight upward bias
                const float L = S * r.form_length
                              * (0.45f + 0.75f * random01(layer_seed + 23u))
                              * (0.20f + 0.80f * qgrow);
                grew_in_case = true;
                layer.rotation = sector;
                layer.width = L;
                layer.height = L * 0.5f;
                layer.wedge_angle = 0.14f + 0.30f * random01(layer_seed + 27u);
                layer.center = {cx + std::cos(sector) * L * 0.55f,
                                cy + std::sin(sector) * L * 0.55f};
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.45f;
                layer.waves[0].height *= 0.5f;
                layer.waves[1].height *= 0.5f;
                break;
            }
            case SmokeStyle::RisingPuffs: {
                // A train of small masses released upward, oldest dying first.
                q = clamp01(p * 1.25f - (float)i / (float)(layer_count + 1));
                layer.form = BaseForm::Blob;
                layer.irregularity = 0.15f;
                layer.width = S * (0.34f + 0.22f * random01(layer_seed + 21u));
                layer.height = layer.width * 0.80f;
                layer.center = {
                    cx + (random01(layer_seed + 23u) - 0.5f) * 0.35f * S
                       + std::sin(q * 5.0f + (float)i) * 0.06f * S,
                    cy - ease_out_cubic(q) * S * 1.65f};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.45f;
                layer.waves[0].height *= 0.55f;
                layer.waves[1].height *= 0.55f;
                break;
            }
            case SmokeStyle::BurstTrail: {
                // Projectile: head mass out front, ribbons streaming behind.
                const float dist = S * (0.25f + 1.55f * expand);
                if (i == layer_count - 1) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.14f;
                    layer.center = {cx + dirv.x * dist, cy + dirv.y * dist};
                    layer.width = S * 0.62f;
                    layer.height = S * 0.50f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                    break;
                }
                layer.form = BaseForm::Ribbon;
                const float L = dist * (0.55f + 0.35f * random01(layer_seed + 21u));
                grew_in_case = true;
                layer.rotation = r.dir_screen
                    + (random01(layer_seed + 23u) - 0.5f) * 0.22f;
                layer.width = L;
                layer.height = S * 0.13f * (1.0f - 0.12f * (float)i);
                const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                layer.bend = sign * 0.25f * random01(layer_seed + 25u);
                layer.s_bend = sign * 0.40f;
                layer.hook_bend = sign * 0.35f;
                layer.taper = r.tip_taper;
                layer.swell = 1.2f;
                layer.center = {cx + std::cos(layer.rotation) * L * 0.5f,
                                cy + std::sin(layer.rotation) * L * 0.5f};
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.40f;
                layer.waves[0].height *= 0.35f;
                layer.waves[1].height *= 0.40f;
                break;
            }
            case SmokeStyle::DashCloud: {
                // Launch cloud at the start mark plus speed ribbons along it.
                if (i < 2 && layer_count > 2) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.15f;
                    layer.center = {
                        cx - dirv.x * 0.15f * S
                           + (random01(layer_seed + 21u) - 0.5f) * 0.22f * S,
                        cy - dirv.y * 0.15f * S
                           + (random01(layer_seed + 23u) - 0.5f) * 0.22f * S};
                    layer.width = S * (0.55f + 0.20f * random01(layer_seed + 25u));
                    layer.height = layer.width * 0.75f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                    break;
                }
                layer.form = BaseForm::Ribbon;
                const float L = S * r.form_length
                              * (0.45f + 0.85f * expand)
                              * (0.8f + 0.3f * random01(layer_seed + 21u));
                grew_in_case = true;
                const float mid = (float)(layer_count - 1) * 0.5f;
                layer.rotation = r.dir_screen
                    + (random01(layer_seed + 23u) - 0.5f) * 0.12f;
                layer.width = L;
                layer.height = S * 0.09f;
                layer.swell = 2.2f;
                layer.taper = std::max(r.tip_taper, 0.92f);
                layer.s_bend = (((i & 1) == 0) ? 1.0f : -1.0f) * 0.35f;
                const Vec2 perp{-std::sin(layer.rotation), std::cos(layer.rotation)};
                layer.center = Vec2{cx, cy}
                    + Vec2{std::cos(layer.rotation), std::sin(layer.rotation)}
                        * (S * 0.30f + L * 0.5f)
                    + perp * (((float)i - mid) * S * 0.14f);
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::BreathPuff: {
                // Cone of breath from a point, spreading and thinning away.
                layer.form = BaseForm::Ribbon;
                const float spread = (random01(layer_seed + 21u) - 0.5f)
                                   * (0.55f + 0.45f * expand);
                const float L = S * (0.45f + 1.05f * expand)
                              * (0.8f + 0.35f * random01(layer_seed + 23u));
                grew_in_case = true;
                layer.rotation = r.dir_screen + spread;
                layer.width = L;
                layer.height = S * 0.12f * (1.0f + 0.8f * expand);
                layer.swell = 1.9f;
                layer.taper = std::max(r.tip_taper, 0.90f);
                layer.bend = spread * 0.8f;
                layer.hook_bend = spread * 0.6f;
                layer.center = {cx + std::cos(layer.rotation) * L * 0.5f,
                                cy + std::sin(layer.rotation) * L * 0.5f};
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.30f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::SteamVent: {
                // Narrow fast wisp train from a vent.
                q = clamp01(p * 1.4f - (float)i * 0.12f);
                layer.form = BaseForm::Ribbon;
                const float L = S * (0.35f + 0.85f * ease_out_cubic(q));
                grew_in_case = true;
                layer.rotation = -kPi * 0.5f
                    + (random01(layer_seed + 21u) - 0.5f) * 0.30f;
                layer.width = L;
                layer.height = S * 0.10f * (0.8f + 0.4f * random01(layer_seed + 23u));
                layer.s_bend = (((i & 1) == 0) ? 1.0f : -1.0f)
                             * (0.5f + 0.4f * random01(layer_seed + 25u));
                layer.hook_bend = 0.4f;
                layer.taper = std::max(r.tip_taper, 0.88f);
                layer.swell = 1.5f;
                layer.center = {
                    cx + (random01(layer_seed + 27u) - 0.5f) * 0.12f * S
                       + std::cos(layer.rotation) * L * 0.5f,
                    cy + std::sin(layer.rotation) * L * 0.5f};
                layer.anchor = AnchorMode::Left;
                layer.anchor_softness = 0.30f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::SpiralAscent: {
                // Curls climbing a rising path, released one after another.
                q = clamp01(p * 1.2f - (float)i * 0.09f);
                layer.form = BaseForm::Spiral;
                layer.turns = r.curl_turns * (0.75f + 0.3f * random01(layer_seed + 21u));
                layer.rotation = random01(layer_seed + 23u) * 2.0f * kPi;
                const float R = S * (0.24f + 0.14f * random01(layer_seed + 25u))
                              * (0.7f + 0.5f * ease_out_cubic(q));
                grew_in_case = true;
                layer.width = 2.0f * R;
                layer.height = S * 0.16f;
                layer.taper = r.tip_taper;
                layer.swell = 1.3f;
                layer.center = {
                    cx + (random01(layer_seed + 27u) - 0.5f) * 0.5f * S,
                    cy - ease_out_cubic(q) * S * 1.55f};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.30f;
                break;
            }
            case SmokeStyle::CloudDrift: {
                // Long bank drifting through frame; enters, crosses, thins out.
                layer.form = BaseForm::Strip;
                const float travel = (expand * 2.0f - 1.0f) * r.frame_width * 0.35f;
                layer.center = {
                    cx + travel + (random01(layer_seed + 21u) - 0.5f) * 0.4f * S,
                    cy + depth * r.spacing * (float)(layer_count - 1)
                       + (random01(layer_seed + 23u) - 0.5f) * 0.15f * S};
                layer.width = r.frame_width * (1.2f + 0.5f * random01(layer_seed + 25u));
                layer.height = S * 0.48f;
                layer.corner_radius = S * 0.20f;
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.45f;
                layer.waves[1].height *= 0.50f;
                break;
            }
            case SmokeStyle::WaveCrash: {
                // One big crest that builds and curls over as Progress runs.
                layer.form = BaseForm::Strip;
                layer.center = {cx, cy + depth * r.spacing * (float)(layer_count - 1)};
                layer.width = r.frame_width * 2.5f;
                layer.height = S * 0.9f;
                layer.anchor = AnchorMode::Bottom;
                layer.anchor_softness = 0.70f;
                layer.waves[0].height *= 0.45f + 1.15f * expand;   // crest builds
                layer.waves[0].width *= 1.0f - 0.22f * expand;     // and tightens
                layer.waves[1].height *= 0.8f + 0.6f * expand;
                break;
            }
            case SmokeStyle::TwinCurls: {
                // Two opposed calligraphic rolls, optional bridging mass.
                if (i == layer_count - 1 && layer_count > 2) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.12f;
                    layer.center = {cx, cy + 0.10f * S};
                    layer.width = S * 0.85f;
                    layer.height = S * 0.55f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                    layer.waves[0].height *= 0.5f;
                    layer.waves[1].height *= 0.5f;
                    break;
                }
                layer.form = BaseForm::Spiral;
                const float side = ((i & 1) == 0) ? -1.0f : 1.0f;
                layer.turns = r.curl_turns * (0.9f + 0.2f * random01(layer_seed + 21u));
                layer.rotation = (side < 0.0f ? kPi : 0.0f)
                    + (random01(layer_seed + 23u) - 0.5f) * 0.5f;
                const float R = S * (0.38f + 0.14f * random01(layer_seed + 25u));
                layer.width = 2.0f * R;
                layer.height = S * 0.26f;
                layer.taper = r.tip_taper;
                layer.swell = 1.25f;
                layer.center = {cx + side * S * (0.30f + 0.28f * expand), cy};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.35f;
                layer.waves[1].height *= 0.35f;
                break;
            }
            case SmokeStyle::GustPass: {
                // Wind stream sweeping THROUGH the frame over Progress.
                layer.form = BaseForm::Ribbon;
                const float mid = (float)(layer_count - 1) * 0.5f;
                const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                layer.rotation = r.dir_screen
                    + (random01(layer_seed + 21u) - 0.5f) * 0.16f;
                layer.width = S * r.form_length * 1.9f;
                layer.height = S * 0.085f;
                layer.swell = 3.4f;
                layer.taper = std::max(r.tip_taper, 0.94f);
                layer.s_bend = sign * (0.6f + 0.4f * random01(layer_seed + 23u));
                layer.hook_bend = sign * 0.3f;
                const Vec2 perp{-std::sin(layer.rotation), std::cos(layer.rotation)};
                const Vec2 along{std::cos(layer.rotation), std::sin(layer.rotation)};
                layer.center = Vec2{cx, cy}
                    + along * ((expand * 2.0f - 1.0f) * r.frame_width * 0.8f
                               + (random01(layer_seed + 25u) - 0.5f) * 0.4f * S)
                    + perp * (((float)i - mid) * (r.spacing * 1.1f + S * 0.10f));
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.50f;
                layer.waves[1].height *= 0.55f;
                break;
            }
            case SmokeStyle::SwirlPath: {
                // A stream that starts straight and coils up as it ends.
                layer.form = BaseForm::Ribbon;
                const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                layer.rotation = r.dir_screen
                    + (random01(layer_seed + 21u) - 0.5f) * 0.3f;
                layer.width = S * r.form_length * 1.7f;
                layer.height = S * 0.10f;
                layer.bend = sign * (0.4f + 2.9f * expand);        // straight→coil
                layer.s_bend = sign * 0.3f * (1.0f - expand);
                layer.hook_bend = sign * 0.8f * expand;
                layer.taper = std::max(r.tip_taper, 0.90f);
                layer.swell = 1.6f;
                const Vec2 perp{-std::sin(layer.rotation), std::cos(layer.rotation)};
                const float mid = (float)(layer_count - 1) * 0.5f;
                layer.center = Vec2{cx, cy}
                    + perp * (((float)i - mid) * (r.spacing * 0.8f + S * 0.08f));
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.35f;
                layer.waves[1].height *= 0.40f;
                break;
            }
            case SmokeStyle::VortexSpinUp: {
                // Straight streams that wind into a vortex as Progress runs.
                layer.form = BaseForm::Spiral;
                layer.turns = 0.30f + (r.curl_turns + 0.6f) * expand
                    + 0.2f * random01(layer_seed + 21u);
                layer.rotation = 2.0f * kPi * (float)i / (float)layer_count
                    + expand * 2.4f;                                // spins up
                const float R = S * (0.45f + 0.25f * depth);
                layer.width = 2.0f * R;
                layer.height = S * 0.11f;
                layer.taper = std::max(r.tip_taper, 0.92f);
                layer.swell = 1.5f;
                layer.center = {cx, cy};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.30f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.30f;
                break;
            }
            case SmokeStyle::SlashWake: {
                // Crescent sheet sweeping its arc across the frame.
                layer.form = BaseForm::Ribbon;
                const float arc = 1.5f + 0.6f * random01(layer_seed + 21u);
                layer.bend = arc;
                layer.hook_bend = 0.35f;
                layer.rotation = r.dir_screen - arc * 0.5f
                    + (expand - 0.5f) * 1.8f                        // the sweep
                    + (random01(layer_seed + 23u) - 0.5f) * 0.15f;
                layer.width = S * r.form_length * 1.4f;
                layer.height = S * 0.10f;
                layer.swell = 2.8f;
                layer.taper = std::max(r.tip_taper, 0.93f);
                const Vec2 perp{-std::sin(r.dir_screen), std::cos(r.dir_screen)};
                const float mid = (float)(layer_count - 1) * 0.5f;
                layer.center = Vec2{cx, cy}
                    + perp * (((float)i - mid) * (r.spacing * 0.8f + S * 0.08f));
                layer.anchor = AnchorMode::None;
                layer.waves[0].height *= 0.40f;
                layer.waves[1].height *= 0.45f;
                break;
            }
            case SmokeStyle::TornadoColumn: {
                // Stacked swirl bands climbing as the funnel forms.
                if (i == 0) {
                    layer.form = BaseForm::Strip;
                    layer.center = {cx, cy};
                    layer.width = S * 1.6f * (0.4f + 0.6f * expand);
                    layer.height = S * 0.26f;
                    layer.anchor = AnchorMode::Bottom;
                    layer.anchor_softness = 0.60f;
                    layer.waves[0].height *= 0.40f;
                    layer.waves[1].height *= 0.45f;
                    grew_in_case = true;
                    break;
                }
                layer.form = BaseForm::Spiral;
                const float level = (float)i / (float)(layer_count - 1);
                layer.turns = 1.1f + 0.3f * random01(layer_seed + 21u);
                layer.rotation = level * 5.0f + expand * 3.0f;      // twist
                const float R = S * (0.20f + 0.26f * level);
                layer.width = 2.0f * R;
                layer.height = S * 0.13f;
                layer.taper = std::max(r.tip_taper, 0.90f);
                layer.swell = 1.4f;
                layer.center = {
                    cx + (random01(layer_seed + 23u) - 0.5f) * 0.08f * S,
                    cy - level * S * (0.45f + 1.05f * expand)};
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.35f;
                layer.waves[0].height *= 0.30f;
                layer.waves[1].height *= 0.30f;
                break;
            }
            case SmokeStyle::ExplosionBloom: {
                // Staged morph (spec item 32): wedges → rolling masses → thin
                // remnant ribbons, each family living on its own clock.
                const int role = i % 3;
                if (role == 0) {
                    layer.form = BaseForm::Wedge;
                    q = clamp01(p / 0.45f) * (1.0f - smoothstep(0.35f, 0.62f, p));
                    if (q <= 0.001f) { q = 0.0f; break; }
                    const float sector = 2.0f * kPi * (float)i / (float)layer_count
                        + (random01(layer_seed + 21u) - 0.5f) * 1.0f;
                    const float L = S * (0.5f + 0.9f * random01(layer_seed + 23u))
                                  * ease_out_cubic(clamp01(p / 0.40f));
                    grew_in_case = true;
                    layer.rotation = sector;
                    layer.width = L;
                    layer.height = L * 0.5f;
                    layer.wedge_angle = 0.18f + 0.36f * random01(layer_seed + 25u);
                    layer.center = {cx + std::cos(sector) * L * 0.55f,
                                    cy + std::sin(sector) * L * 0.55f};
                    layer.anchor = AnchorMode::Left;
                    layer.waves[0].height *= 0.5f;
                    layer.waves[1].height *= 0.5f;
                } else if (role == 1) {
                    layer.form = BaseForm::Blob;
                    layer.irregularity = 0.14f;
                    q = clamp01((p - 0.18f) / 0.70f);
                    const float ang = 2.0f * kPi * (float)i / (float)layer_count;
                    const float dist = S * (0.30f + 0.55f * ease_out_cubic(q));
                    layer.center = {cx + std::cos(ang) * dist,
                                    cy + std::sin(ang) * dist};
                    layer.width = S * (0.70f + 0.30f * random01(layer_seed + 21u));
                    layer.height = layer.width * 0.72f;
                    layer.anchor = AnchorMode::Center;
                    layer.anchor_softness = 0.50f;
                } else {
                    layer.form = BaseForm::Ribbon;
                    q = clamp01((p - 0.45f) / 0.55f);
                    const float sector = 2.0f * kPi * (float)i / (float)layer_count
                        + (random01(layer_seed + 21u) - 0.5f) * 0.8f;
                    const float L = S * (0.8f + 0.9f * ease_out_cubic(q));
                    grew_in_case = true;
                    const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                    layer.rotation = sector;
                    layer.width = L;
                    layer.height = S * 0.12f;
                    layer.bend = sign * 0.7f;
                    layer.hook_bend = sign * 0.8f;
                    layer.taper = std::max(r.tip_taper, 0.90f);
                    layer.swell = 1.2f;
                    layer.center = {cx + std::cos(sector) * (L * 0.5f + 0.15f * S),
                                    cy + std::sin(sector) * (L * 0.5f + 0.15f * S)};
                    layer.anchor = AnchorMode::Left;
                    layer.waves[0].height *= 0.35f;
                    layer.waves[1].height *= 0.40f;
                }
                break;
            }
            case SmokeStyle::DissipatingCloud: {
                // A settled mass that lifts, stretches and tears apart.
                layer.form = BaseForm::Blob;
                layer.irregularity = 0.13f + 0.10f * expand;
                const float dx = (random01(layer_seed + 11u) - 0.5f)
                               * (0.35f * S + r.spacing) * (1.0f + 0.8f * expand);
                const float dy = (random01(layer_seed + 13u) - 0.5f)
                               * (0.28f * S + r.spacing * 0.6f);
                layer.center = {cx + dx, cy + dy - expand * 0.45f * S};
                layer.width = S * (1.05f + 0.25f * random01(layer_seed + 17u))
                            * (1.0f + 0.30f * expand);
                layer.height = layer.width
                             * (0.62f + 0.16f * random01(layer_seed + 19u))
                             * (1.0f - 0.45f * expand);            // flattens out
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.50f;
                grew_in_case = true;
                break;
            }
            case SmokeStyle::FogLayer: {
                // Very calm wide banks hugging a line; barely breathes.
                layer.form = BaseForm::Strip;
                layer.center = {
                    cx + (random01(layer_seed + 21u) - 0.5f) * 0.6f * S,
                    cy + (float)i * S * 0.14f};
                layer.width = r.frame_width * 3.0f;
                layer.height = S * 0.22f;
                layer.anchor = AnchorMode::Bottom;
                layer.anchor_softness = 0.90f;
                layer.waves[0].height *= 0.22f;
                layer.waves[1].height *= 0.25f;
                break;
            }
            case SmokeStyle::RollingMass:
            default: {
                layer.form = BaseForm::Blob;
                layer.irregularity = 0.13f;
                const float dx = (random01(layer_seed + 11u) - 0.5f)
                               * (0.35f * S + r.spacing);
                const float dy = (random01(layer_seed + 13u) - 0.5f)
                               * (0.28f * S + r.spacing * 0.6f);
                layer.center = {cx + dx, cy + dy};
                layer.width = S * (1.05f + 0.25f * random01(layer_seed + 17u));
                layer.height = layer.width
                             * (0.62f + 0.16f * random01(layer_seed + 19u));
                layer.anchor = AnchorMode::Center;
                layer.anchor_softness = 0.50f;
                break;
            }
        }

        // ---- generic start→end envelope -----------------------------------
        if (q <= 0.001f) continue;              // not born yet
        qgrow = ease_out_cubic(clamp01(q / 0.55f));
        const float decay = smoothstep(0.72f, 1.0f, q);
        const bool ribbonish = layer.form == BaseForm::Ribbon
                            || layer.form == BaseForm::Spiral;
        if (ribbonish) {
            if (!grew_in_case) layer.width *= 0.25f + 0.75f * qgrow;
            layer.height *= (0.35f + 0.65f * qgrow) * (1.0f - 0.75f * decay);
            layer.taper = clamp01(layer.taper + 0.5f * decay);
        } else {
            const float k = (grew_in_case ? 1.0f : qgrow)
                          * (1.0f - 0.38f * decay);
            layer.width *= k;
            layer.height *= k;
        }
        const float amp = (0.30f + 0.70f * qgrow) * (1.0f - 0.45f * decay);
        layer.waves[0].height *= amp;
        layer.waves[1].height *= amp;

        if (r.pinning_override > 0) {
            layer.anchor = (AnchorMode)(r.pinning_override - 1);
        }

        if (r.shadow_on) {
            layer.shadow = true;
            const float k = 1.0f - r.shadow_amount;
            layer.shadow_color = {
                (uint8_t)(layer.fill.r * k), (uint8_t)(layer.fill.g * k),
                (uint8_t)(layer.fill.b * k)};
            layer.shadow_scale = 0.90f;
            layer.shadow_offset = {0.05f * S, 0.065f * S};
            layer.shadow_phase = 0.40f;
        }
        layers.push_back(layer);
    }
    return layers;
}

// RGBA target for host rendering: straight color + coverage alpha, no
// background — the plugin composites it over the input itself.
struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<Rgb8> color;
    std::vector<uint8_t> alpha;

    void reset(int w, int h) {
        width = std::max(0, w);
        height = std::max(0, h);
        const size_t plane = static_cast<size_t>(width) * static_cast<size_t>(height);
        color.assign(plane, Rgb8{});
        alpha.assign(plane, 0);
    }
};

inline ShapeRenderStats render_shape_layers_rgba(
    const std::vector<ShapeLayer>& layers, float t, RgbaImage& output,
    bool debug_shapes = false) {
    ShapeRenderStats stats;
    if (output.width <= 0 || output.height <= 0) return stats;
    const size_t plane = output.color.size();
    std::vector<uint8_t> body(plane), shadow(plane);

    static const Rgb8 kDebugFills[8] = {
        {214, 84, 84}, {84, 168, 214}, {110, 200, 120}, {222, 190, 90},
        {186, 110, 214}, {90, 205, 195}, {230, 140, 90}, {150, 150, 220}};

    int index = 0;
    for (const ShapeLayer& layer : layers) {
        std::fill(body.begin(), body.end(), static_cast<uint8_t>(0));
        fill_mask(body, output.width, output.height, deformed_contour(layer, t));
        const Rgb8 fill = debug_shapes ? kDebugFills[index & 7] : layer.fill;
        for (size_t i = 0; i < plane; ++i) {
            if (body[i]) { output.color[i] = fill; output.alpha[i] = 255; }
        }
        if (layer.shadow && !debug_shapes) {
            std::fill(shadow.begin(), shadow.end(), static_cast<uint8_t>(0));
            fill_mask(shadow, output.width, output.height,
                      deformed_contour(layer, t, layer.shadow_phase,
                                       layer.shadow_scale, layer.shadow_offset));
            for (size_t i = 0; i < plane; ++i) {
                if (body[i] && shadow[i]) output.color[i] = layer.shadow_color;
            }
        }
        ++stats.shapes_drawn;
        ++index;
    }
    for (size_t i = 0; i < plane; ++i) stats.covered_pixels += output.alpha[i] != 0;
    return stats;
}

} // namespace ztfx::animesmoke
