/*
 * ZTFX_HeavenLight.h - the renderer behind ZT Heaven Light.
 *
 * A heavenly sky built from separate passes, each with its own amount and its
 * own Output view, the way an editor fixes a composite one layer at a time:
 *
 *   Volumetric Clouds   ray-marched cumulus banks around a light (a funnel
 *                       of cloud opening onto the light, a back wall behind
 *                       it and a sea of cloud below), lit by the light itself
 *   God-Light Burst     radial shafts from the light, occluded by the clouds
 *                       in front of it (a screen-space march of the cloud
 *                       transmittance toward the light)
 *   Sparkles            4/6/8-point cross stars in 3D space, twinkling,
 *                       drifting, some defocused into bokeh
 *   Core Glow           the light itself: core, multi-scale halo, white-out
 *
 * Looks: Real (soft lit volume, warm core) and Manga (ink-edged clouds, AM
 * screentone, white burst rays cut through the tone - the dove panel).
 *
 * WHERE THE CLOUD MODEL CAME FROM
 * The density and lighting are a port of VolumetricCloudShader: a tileable
 * Perlin-Worley 128^3 noise bake (R = Perlin-Worley macro shape, G/B =
 * cellular erosion, A = warp), Nubis-style base-shape-then-erode density, a
 * multi-octave light march (direct + two softened scattering octaves) and a
 * dual-lobe Henyey-Greenstein phase with Beer-powder. Two things changed: the
 * weather/height model became a heaven layout around a point light, and the
 * light is a point inside the scene instead of a sun at infinity, so the inner
 * walls of the cloud funnel catch it and glow.
 *
 * ONE CLOUD MODEL, TWO BACKENDS
 * The density, lighting and march are written ONCE, in a subset of C++ that is
 * also valid HLSL, inside HL_DUAL(...). The macro compiles the code as C++ (the
 * CPU fallback) and also stringifies the very same tokens into the HLSL source
 * for the Direct3D 11 compute path. So the GPU and the CPU cannot drift apart:
 * they differ only in the noise volume resolution and the march resolution.
 * Rules inside HL_DUAL: no swizzles (use xyz()), no out-params, no attributes,
 * no preprocessor lines, float literals with f, only the helpers in `sh`.
 *
 * Everything is a pure function of (params, time, seed): scrubbing, RAM
 * preview and farm renders give identical frames.
 */

#ifndef ZTFX_HEAVENLIGHT_H
#define ZTFX_HEAVENLIGHT_H

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"
#include "ZTFX_Volume.h"
#include "ZTFX_Splat.h"
#ifdef _WIN32
#include "ZTFX_GpuCompute.h"
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

namespace ztfx {
namespace hl {

// ===================================================================== sh ===
// The C++ half of the HLSL subset the dual code is written in.
namespace sh {

using std::sqrt; using std::exp; using std::pow; using std::sin; using std::cos;
using std::floor; using std::ceil; using std::abs; using std::atan2;

struct float3 {
    float x, y, z;
    float3() : x(0), y(0), z(0) {}
    float3(float a, float b, float c) : x(a), y(b), z(c) {}
};
struct float4 {
    float x, y, z, w;
    float4() : x(0), y(0), z(0), w(0) {}
    float4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    float4(float3 v, float d) : x(v.x), y(v.y), z(v.z), w(d) {}
};

inline float3 operator+(float3 a, float3 b) { return float3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline float3 operator-(float3 a, float3 b) { return float3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline float3 operator*(float3 a, float3 b) { return float3(a.x * b.x, a.y * b.y, a.z * b.z); }
inline float3 operator/(float3 a, float3 b) { return float3(a.x / b.x, a.y / b.y, a.z / b.z); }
inline float3 operator*(float3 a, float s) { return float3(a.x * s, a.y * s, a.z * s); }
inline float3 operator*(float s, float3 a) { return float3(a.x * s, a.y * s, a.z * s); }
inline float3 operator/(float3 a, float s) { return float3(a.x / s, a.y / s, a.z / s); }
inline float3 operator+(float3 a, float s) { return float3(a.x + s, a.y + s, a.z + s); }
inline float3 operator-(float3 a, float s) { return float3(a.x - s, a.y - s, a.z - s); }
inline float3 operator-(float3 a) { return float3(-a.x, -a.y, -a.z); }
inline float4 operator+(float4 a, float4 b) { return float4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w); }
inline float4 operator*(float4 a, float s) { return float4(a.x * s, a.y * s, a.z * s, a.w * s); }

inline float3 xyz(float4 v) { return float3(v.x, v.y, v.z); }
inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(float3 a) { return std::sqrt(dot(a, a)); }
inline float3 normalize(float3 a) { const float l = length(a); return l > 1e-12f ? a / l : a; }
inline float3 cross(float3 a, float3 b) {
    return float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float frac(float v) { return v - std::floor(v); }
inline float3 frac(float3 v) { return float3(frac(v.x), frac(v.y), frac(v.z)); }
inline float3 floor(float3 v) { return float3(std::floor(v.x), std::floor(v.y), std::floor(v.z)); }
inline float min(float a, float b) { return a < b ? a : b; }
inline float max(float a, float b) { return a > b ? a : b; }
inline float clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float saturate(float v) { return clamp(v, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) {
    const float t = saturate((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float step(float e, float x) { return x >= e ? 1.0f : 0.0f; }

// CPU noise volume, RGBA interleaved, N^3, sampled like a D3D11 linear/wrap
// sampler so the two backends see the same field.
struct CpuVol { int n = 0; std::vector<float> v; };
inline const CpuVol*& cpuVol() { static const CpuVol* p = nullptr; return p; }

inline float4 hlTex(float3 p) {
    const CpuVol* V = cpuVol();
    if (!V || V->n <= 0) return float4(0.5f, 0.5f, 0.5f, 0.5f);
    const int n = V->n;
    const float fx = p.x * n - 0.5f, fy = p.y * n - 0.5f, fz = p.z * n - 0.5f;
    const float bx = std::floor(fx), by = std::floor(fy), bz = std::floor(fz);
    const float tx = fx - bx, ty = fy - by, tz = fz - bz;
    auto wrapi = [n](int i) { i %= n; return i < 0 ? i + n : i; };
    const int x0 = wrapi((int)bx), y0 = wrapi((int)by), z0 = wrapi((int)bz);
    const int x1 = (x0 + 1) % n, y1 = (y0 + 1) % n, z1 = (z0 + 1) % n;
    const float* d = V->v.data();
    auto at = [&](int x, int y, int z) { return d + (((size_t)z * n + y) * n + x) * 4; };
    float out[4];
    const float* c000 = at(x0, y0, z0); const float* c100 = at(x1, y0, z0);
    const float* c010 = at(x0, y1, z0); const float* c110 = at(x1, y1, z0);
    const float* c001 = at(x0, y0, z1); const float* c101 = at(x1, y0, z1);
    const float* c011 = at(x0, y1, z1); const float* c111 = at(x1, y1, z1);
    for (int k = 0; k < 4; ++k) {
        const float a = c000[k] + (c100[k] - c000[k]) * tx;
        const float b = c010[k] + (c110[k] - c010[k]) * tx;
        const float c = c001[k] + (c101[k] - c001[k]) * tx;
        const float e = c011[k] + (c111[k] - c011[k]) * tx;
        const float f = a + (b - a) * ty;
        const float g = c + (e - c) * ty;
        out[k] = f + (g - f) * tz;
    }
    return float4(out[0], out[1], out[2], out[3]);
}

#define HL_FN inline
// Compiles the code as C++ and keeps its tokens as HLSL source text. MSVC caps
// one string literal at 16 KB, so the model is split into several blocks.
#define HL_DUAL(NAME, ...) static const char* const NAME = #__VA_ARGS__; __VA_ARGS__

// ---------------------------------------------------------------- noise ----
HL_DUAL(kSrcNoise,

HL_FN float3 hlHash33(float3 p) {
    float3 q = frac(float3(p.x * 0.1031f, p.y * 0.1030f, p.z * 0.0973f));
    float d = dot(q, float3(q.y + 33.33f, q.x + 33.33f, q.z + 33.33f));
    q = q + float3(d, d, d);
    return frac(float3((q.x + q.y) * q.z, (q.x + q.x) * q.y, (q.y + q.x) * q.x));
}

HL_FN float3 hlWrap(float3 c, float P) { return c - floor(c / P) * P; }

HL_FN float hlRemap(float v, float a, float b) { return saturate((v - a) / max(b - a, 0.0001f)); }

HL_FN float hlGc(float3 i, float3 f, float P, float ox, float oy, float oz) {
    float3 o = float3(ox, oy, oz);
    float3 g = hlHash33(hlWrap(i + o, P) + float3(0.37f, 11.71f, 5.13f)) * 2.0f - 1.0f;
    return dot(g, f - o);
}

HL_FN float hlPerlin(float3 p, float P) {
    float3 i = floor(p);
    float3 f = p - i;
    float3 u = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    float a = hlGc(i, f, P, 0.0f, 0.0f, 0.0f);
    float b = hlGc(i, f, P, 1.0f, 0.0f, 0.0f);
    float c = hlGc(i, f, P, 0.0f, 1.0f, 0.0f);
    float d = hlGc(i, f, P, 1.0f, 1.0f, 0.0f);
    float e = hlGc(i, f, P, 0.0f, 0.0f, 1.0f);
    float g = hlGc(i, f, P, 1.0f, 0.0f, 1.0f);
    float h = hlGc(i, f, P, 0.0f, 1.0f, 1.0f);
    float k = hlGc(i, f, P, 1.0f, 1.0f, 1.0f);
    return lerp(lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y),
                lerp(lerp(e, g, u.x), lerp(h, k, u.x), u.y), u.z);
}

HL_FN float hlFbm(float3 p, float P, int oct) {
    float sum = 0.0f; float amp = 0.5f; float norm = 0.0f;
    for (int i = 0; i < oct; ++i) {
        sum += (hlPerlin(p, P) * 0.5f + 0.5f) * amp;
        norm += amp;
        p = p * 2.0f; P = P * 2.0f; amp *= 0.5f;
    }
    return sum / max(norm, 0.0001f);
}

HL_FN float hlWorley(float3 p, float P) {
    float3 l = floor(p);
    float3 f = p - l;
    float md = 8.0f;
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                float3 nb = float3((float)x, (float)y, (float)z);
                float3 ft = hlHash33(hlWrap(l + nb, P));
                float3 dd = nb + ft - f;
                md = min(md, dot(dd, dd));
            }
        }
    }
    return saturate(sqrt(md) * 0.86f);
}

HL_FN float4 hlBake(float3 uvw) {
    float perlin = saturate((hlFbm(uvw * 4.0f, 4.0f, 5) - 0.5f) * 2.05f + 0.5f);
    float c0 = 1.0f - hlWorley(uvw * 4.0f, 4.0f);
    float c1 = 1.0f - hlWorley(uvw * 8.0f + float3(5.3f, 2.4f, 1.1f), 8.0f);
    float c2 = 1.0f - hlWorley(uvw * 16.0f + float3(1.7f, 6.2f, 3.9f), 16.0f);
    float wf = c0 * 0.625f + c1 * 0.25f + c2 * 0.125f;
    float pw = hlRemap(perlin, 0.62f - wf * 0.65f, 1.0f);
    float d0 = 1.0f - hlWorley(uvw * 7.0f + float3(7.1f, 2.8f, 9.4f), 7.0f);
    float d1 = 1.0f - hlWorley(uvw * 14.0f + float3(2.3f, 8.7f, 5.1f), 14.0f);
    float d2 = 1.0f - hlWorley(uvw * 28.0f + float3(11.2f, 4.6f, 3.8f), 28.0f);
    float det = d0 * 0.625f + d1 * 0.25f + d2 * 0.125f;
    float micro = 1.0f - hlWorley(uvw * 20.0f + float3(5.7f, 13.1f, 7.4f), 20.0f);
    float ridged = 1.0f - abs(hlPerlin(uvw * 24.0f + float3(3.0f, 15.0f, 21.0f), 24.0f));
    float warp = hlFbm(uvw * 3.0f + float3(8.0f, 1.0f, 6.0f), 3.0f, 3);
    return float4(pw, saturate(det), saturate(micro * 0.68f + ridged * 0.32f), saturate(warp));
}

HL_FN float hlIGN(float x, float y) { return frac(52.9829189f * frac(0.06711056f * x + 0.00583715f * y)); }

)

// -------------------------------------------------------------- density ----
HL_DUAL(kSrcDensity,

struct HLC {
    float4 L;      /* xyz light (world px), w = U (layer height, px) */
    float4 Lc;     /* rgb light colour x intensity, w = light falloff radius (U) */
    float4 axis;   /* xyz tunnel axis (camera -> light), w = front extent (U) */
    float4 e1;     /* xyz horizontal basis, w = horizontal stretch of the opening */
    float4 e2;     /* xyz vertical basis, w = back extent (U) */
    float4 shape;  /* x open radius (U), y flare, z cover, w floor amount */
    float4 shape2; /* x floor top (U below light), y back wall, z wall softness (U), w side banks */
    float4 noise;  /* x base freq (per U), y detail ratio, z erosion, w density */
    float4 anim;   /* xyz wind (U), w evolve */
    float4 anim2;  /* x radial offset (U), y rise shift (U), z floor shift (U), w lift */
    float4 lit;    /* x forward g, y ambient strength, z extinction per U, w light steps */
    float4 amb;    /* rgb ambient colour, w silver lining gain */
    float4 haze;   /* rgb haze colour, w haze rate per U */
    float4 camP;   /* xyz camera position, w image distance */
    float4 camX;   /* xyz right axis, w cx */
    float4 camY;   /* xyz down axis, w cy */
    float4 camZ;   /* xyz forward axis, w march steps */
    float4 bmin;   /* xyz bound min */
    float4 bmax;   /* xyz bound max */
    float4 dims;   /* x width, y height, z pixel scale, w band row offset */
};

struct HLOut {
    float4 a;      /* premultiplied cloud radiance rgb, w = transmittance */
    float4 b;      /* x = transmittance in front of the light, y = mean depth (U), z = coverage */
};

HL_FN float hlDensity(HLC c, float3 pw, bool coarse) {
    float U = c.L.w;
    float3 p = pw + float3(0.0f, c.anim2.y * U, 0.0f);
    float3 d = (p - xyz(c.L)) / U;
    float ta = dot(d, xyz(c.axis));
    if (ta < -c.axis.w || ta > max(c.e2.w, c.shape2.w)) return 0.0f;
    float4 sw = hlTex(d * 0.19f + float3(0.11f, 0.53f, 0.29f) - xyz(c.anim) * 0.35f);
    float qx = dot(d, xyz(c.e1));
    float qy = dot(d, xyz(c.e2));
    float rq = sqrt(qx * qx + qy * qy);
    float rr = sqrt(qx * qx / (c.e1.w * c.e1.w) + qy * qy) + (sw.w - 0.5f) * 0.6f;

    float open = c.shape.x + c.anim2.x;
    float rOpen = open + max(-ta, 0.0f) * c.shape.y * max(c.shape.x, 0.2f);
    float wall = smoothstep(rOpen, rOpen + c.shape2.z, rr);
    float back = c.shape2.y * smoothstep(-0.1f, 0.9f, ta + (sw.x - 0.5f) * 0.7f)
               * smoothstep(open * 0.85f, open * 0.85f + 0.45f, rr);
    float banks = max(wall, back);
    float frontFade = smoothstep(-c.axis.w, -c.axis.w + 0.55f, ta);
    float backFade = 1.0f - smoothstep(c.e2.w - 0.35f, c.e2.w, ta);
    float floorTop = c.shape2.x + c.anim2.z;
    float fy = d.y - floorTop + (sw.w - 0.5f) * 0.5f + (sw.x - 0.5f) * 0.25f;
    float flo = c.shape.w * smoothstep(-0.32f, 0.22f, fy) * (1.0f - smoothstep(0.8f, 1.25f, fy))
              * (1.0f - smoothstep(c.shape2.w - 0.9f, c.shape2.w, ta));
    float s = max(banks * backFade, flo) * frontFade;
    if (s < 0.01f) return 0.0f;

    /* part: push the noise outward, r -> r - a(1 - exp(-r/k)); k >= 1.5a keeps the map
       monotonic, so clouds near the axis never fold into flat stretched shards */
    float pk = max(0.4f, c.anim2.x * 1.5f);
    float radial = c.anim2.x * (1.0f - exp(-rq / pk)) / max(rq, 0.0001f);
    float3 pn = d - (xyz(c.e1) * qx + xyz(c.e2) * qy) * radial - xyz(c.anim);
    float3 uvw = float3(pn.x, pn.y * 1.35f, pn.z) * c.noise.x;
    float4 wn = hlTex(uvw * 0.43f + float3(0.27f, 0.41f, 0.13f));
    uvw = uvw + float3(wn.w - 0.5f, (wn.z - 0.5f) * 0.3f, wn.w - wn.z) * 0.2f;
    float4 n = hlTex(uvw);
    float pwv = saturate((n.x - 0.40f) * 1.38f + 0.5f);
    float deep = smoothstep(rOpen, rOpen + 1.1f, rr);
    float cov = saturate(s * c.shape.z * lerp(0.72f, 1.22f, deep) + (wn.w - 0.5f) * 0.36f);
    float base = hlRemap(pwv, 1.0f - cov, 1.0f);
    base = max(base, smoothstep(0.82f, 1.0f, s * c.shape.z) * 0.55f * pwv);
    if (base <= 0.002f) return 0.0f;
    if (coarse) return base * c.noise.w;

    float3 ev = float3(c.anim.w, c.anim.w * 0.7f, -c.anim.w * 0.4f);
    float3 duv = uvw * c.noise.y + float3(0.37f, 0.37f, 0.37f) + ev;
    float4 dt = hlTex(duv);
    float4 mt = hlTex(duv * 1.91f + float3(0.17f, 0.43f, 0.71f) - ev * 0.5f);
    float erosion = dt.y * 0.42f + dt.z * 0.23f + mt.y * 0.20f + mt.z * 0.10f + n.z * 0.05f;
    float edgeW = 1.0f - smoothstep(0.42f, 0.96f, base);
    float dens = hlRemap(base, erosion * edgeW * c.noise.z * 0.72f, 1.0f);
    float cells = smoothstep(0.34f, 0.70f, dt.x * 0.46f + mt.x * 0.24f + n.x * 0.30f);
    float sculpt = hlRemap(base + (cells - 0.48f) * 0.34f, 0.10f, 0.88f);
    dens = lerp(dens, max(dens, sculpt), 0.45f);
    dens = smoothstep(0.085f, 0.56f, dens);
    return dens * c.noise.w;
}

)

// --------------------------------------------------------------- march ----
HL_DUAL(kSrcMarch,

HL_FN float hlHG(float g, float mu) {
    float gg = g * g;
    return (1.0f - gg) / (12.566371f * pow(max(1.0f + gg - 2.0f * g * mu, 0.0001f), 1.5f));
}

HL_FN float hlLightT(HLC c, float3 p, float3 ld, float dl) {
    float U = c.L.w;
    float reach = min(dl, 1.3f * U);
    int n = (int)c.lit.w;
    float od = 0.0f;
    float prev = 0.0f;
    for (int i = 0; i < n; ++i) {
        float u = ((float)i + 1.0f) / (float)n;
        float travel = reach * u * u;
        float seg = travel - prev;
        float3 q = p + ld * (prev + seg * 0.5f);
        od += hlDensity(c, q, i >= 2) * seg / U;
        prev = travel;
    }
    float ext = c.lit.z;
    return exp(-od * ext * 1.18f) * 0.61f + exp(-od * ext * 0.28f) * 0.29f
         + exp(-od * ext * 0.065f) * 0.10f;
}

HL_FN float3 hlShade(HLC c, float3 p, float3 rd, float d, float dtU) {
    float U = c.L.w;
    float3 toL = xyz(c.L) - p;
    float dl = length(toL);
    float3 ld = toL / max(dl, 0.001f);
    float Tl = hlLightT(c, p, ld, dl);
    float mu = dot(rd, ld);
    float phase = (hlHG(c.lit.x, mu) * 0.8f + hlHG(-0.25f, mu) * 0.2f) * 12.566371f;
    phase = lerp(1.0f, phase, c.amb.w);
    float dlU = dl / U / c.Lc.w;
    float fall = 1.0f / (1.0f + dlU * dlU);
    float powder = 1.0f - exp(-d * dtU * 4.4f);
    float pv = lerp(0.70f, 1.05f, mu * 0.5f + 0.5f);
    float up = hlDensity(c, p - float3(0.0f, 0.11f * U, 0.0f), true);
    float ao = exp(-up * 1.7f);
    float3 direct = xyz(c.Lc) * (Tl * phase * fall * lerp(0.58f, 1.14f, powder) * pv);
    float3 ambient = xyz(c.amb) * (c.lit.y * lerp(0.60f, 1.0f, ao) + c.anim2.w * Tl);
    return direct + ambient;
}

HL_FN float3 hlBox(float3 ro, float3 rd, float3 bmin, float3 bmax) {
    float ix = 1.0f / (rd.x >= 0.0f ? max(rd.x, 0.000001f) : min(rd.x, -0.000001f));
    float iy = 1.0f / (rd.y >= 0.0f ? max(rd.y, 0.000001f) : min(rd.y, -0.000001f));
    float iz = 1.0f / (rd.z >= 0.0f ? max(rd.z, 0.000001f) : min(rd.z, -0.000001f));
    float ax = (bmin.x - ro.x) * ix; float bx = (bmax.x - ro.x) * ix;
    float ay = (bmin.y - ro.y) * iy; float by = (bmax.y - ro.y) * iy;
    float az = (bmin.z - ro.z) * iz; float bz = (bmax.z - ro.z) * iz;
    float tmin = max(max(min(ax, bx), min(ay, by)), min(az, bz));
    float tmax = min(min(max(ax, bx), max(ay, by)), max(az, bz));
    tmin = max(tmin, 0.0f);
    return float3(tmin, tmax, tmax > tmin ? 1.0f : 0.0f);
}

HL_FN HLOut hlMarch(HLC c, float3 ro, float3 rd, float jit) {
    HLOut o;
    o.a = float4(0.0f, 0.0f, 0.0f, 1.0f);
    o.b = float4(1.0f, 0.0f, 0.0f, 0.0f);
    float3 bx = hlBox(ro, rd, xyz(c.bmin), xyz(c.bmax));
    if (bx.z < 0.5f) return o;
    float U = c.L.w;
    float ad = dot(rd, xyz(c.axis));
    float tl = 1000000000.0f;
    if (ad > 0.0001f) tl = dot(xyz(c.L) - ro, xyz(c.axis)) / ad;
    int n = (int)c.camZ.w;
    float dt0 = U * c.bmin.w;
    float dt = dt0;
    float t = bx.x + dt * jit;
    float T = 1.0f;
    float Tf = 1.0f;
    float3 acc = float3(0.0f, 0.0f, 0.0f);
    float dAcc = 0.0f;
    float wAcc = 0.0f;
    float ext = c.lit.z;
    float dtU = dt / U;
    for (int i = 0; i < n; ++i) {
        if (T < 0.006f || t > bx.y) break;
        dt = dt0 * (1.0f + max(t - bx.x, 0.0f) / (1.6f * U));
        dtU = dt / U;
        float3 p = ro + rd * t;
        float d = hlDensity(c, p, false) * smoothstep(0.10f, 0.55f, t / U);
        if (d > 0.001f) {
            float a = 1.0f - exp(-d * ext * dtU);
            float3 col = hlShade(c, p, rd, d, dtU);
            float hz = exp(-max(t - tl, 0.0f) / U * c.haze.w);
            col = lerp(xyz(c.haze), col, hz);
            acc = acc + col * (T * a);
            dAcc += (t / U) * T * a;
            wAcc += T * a;
            T *= 1.0f - a;
            if (t < tl) Tf *= 1.0f - a;
        }
        t += dt;
    }
    o.a = float4(acc, T);
    o.b = float4(Tf, wAcc > 0.0001f ? dAcc / wAcc : 0.0f, 1.0f - T, 0.0f);
    return o;
}

HL_FN HLOut hlPixel(HLC c, float sx, float sy, float jit) {
    float u = (sx - c.camX.w) / max(1.0f, c.camP.w);
    float v = (sy - c.camY.w) / max(1.0f, c.camP.w);
    float3 rd = normalize(xyz(c.camX) * u + xyz(c.camY) * v + xyz(c.camZ));
    return hlMarch(c, xyz(c.camP), rd, jit);
}

)

#undef HL_FN
} // namespace sh

// ------------------------------------------------------------ HLSL side ----
inline std::string hlslSource() {
    std::string s;
    s += "#define HL_FN\n"
         "#define HL_N 128\n"
         "Texture3D<float4> gNoise : register(t0);\n"
         "SamplerState gSamp : register(s0);\n"
         "float4 hlTex(float3 p) { return gNoise.SampleLevel(gSamp, p, 0.0f); }\n"
         "float3 xyz(float4 v) { return v.xyz; }\n";
    s += sh::kSrcNoise;   s += "\n";
    s += sh::kSrcDensity; s += "\n";
    s += sh::kSrcMarch;   s += "\n";
    s += "cbuffer CB : register(b0) { HLC gC; };\n"
         "RWTexture3D<unorm float4> gVol : register(u0);\n"
         "RWStructuredBuffer<float4> gOut : register(u0);\n"
         "[numthreads(4, 4, 4)]\n"
         "void CSBake(uint3 id : SV_DispatchThreadID) {\n"
         "  if (id.x >= HL_N || id.y >= HL_N || id.z >= HL_N) return;\n"
         "  float3 uvw = (float3(id) + 0.5f) / (float)HL_N;\n"
         "  gVol[id] = hlBake(uvw);\n"
         "}\n"
         "[numthreads(8, 8, 1)]\n"
         "void CSMarch(uint3 tid : SV_DispatchThreadID) {\n"
         "  int w = (int)gC.dims.x; int h = (int)gC.dims.y;\n"
         "  int x = (int)tid.x; int y = (int)tid.y + (int)gC.dims.w;\n"
         "  if (x >= w || y >= h) return;\n"
         "  float sub = gC.dims.z;\n"
         "  float sx = ((float)x + 0.5f) * sub; float sy = ((float)y + 0.5f) * sub;\n"
         "  HLOut o = hlPixel(gC, sx, sy, hlIGN(sx, sy));\n"
         "  uint idx = (uint)(y * w + x) * 2u;\n"
         "  gOut[idx] = o.a; gOut[idx + 1u] = o.b;\n"
         "}\n";
    return s;
}

// ------------------------------------------------------------ CPU volume ----
inline void parallelFor(int n, const std::function<void(int)>& fn) {
    if (n <= 0) return;
    int nt = (int)std::thread::hardware_concurrency();
    nt = std::max(1, std::min(nt, 32));
    if (nt == 1 || n < 4) { for (int i = 0; i < n; ++i) fn(i); return; }
    std::atomic<int> next(0);
    std::vector<std::thread> pool;
    for (int t = 0; t < nt; ++t)
        pool.emplace_back([&]() { for (int i; (i = next.fetch_add(1)) < n; ) fn(i); });
    for (auto& th : pool) th.join();
}

inline const sh::CpuVol& cpuNoiseVolume(int n = 64) {
    static std::mutex m;
    static sh::CpuVol vol;
    std::lock_guard<std::mutex> g(m);
    if (vol.n != n) {
        sh::CpuVol v; v.n = n; v.v.assign((size_t)n * n * n * 4, 0.0f);
        parallelFor(n, [&](int z) {
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
                const sh::float4 b = sh::hlBake(sh::float3((x + 0.5f) / n, (y + 0.5f) / n, (z + 0.5f) / n));
                float* d = &v.v[(((size_t)z * n + y) * n + x) * 4];
                d[0] = b.x; d[1] = b.y; d[2] = b.z; d[3] = b.w;
            }
        });
        vol = std::move(v);
    }
    return vol;
}

// ------------------------------------------------------------ GPU side ----
#ifdef _WIN32
class HeavenGpu {
public:
    bool available() {
        std::lock_guard<std::mutex> g(m_dev.lock());
        return !m_broken && m_dev.init();
    }
    const std::string& adapter() { return m_dev.adapter(); }
    const std::string& lastError() const { return m_err; }

    // out: w*h*8 floats (two float4 per pixel)
    bool march(const sh::HLC& cIn, int w, int h, std::vector<float>& out, std::string& err) {
        if (w <= 0 || h <= 0) { err = "empty"; return false; }
        std::lock_guard<std::mutex> g(m_dev.lock());
        if (m_broken) { err = m_err; return false; }
        if (!m_dev.init()) { err = m_dev.error(); return false; }
        if (!ensure(err)) { m_err = err; return false; }
        if (!m_dev.makeOutput(m_out, (size_t)w * h * 2, (UINT)(sizeof(float) * 4))) {
            err = "output buffer failed"; return false;
        }
        ID3D11DeviceContext* ctx = m_dev.ctx();
        sh::HLC c = cIn;
        c.dims = sh::float4((float)w, (float)h, cIn.dims.z, 0.0f);
        // Bands keep each submission short, so a slow card never trips the
        // Windows GPU watchdog on a heavy frame.
        const int band = std::max(16, std::min(h, (int)(196608 / std::max(1, w)) & ~7));
        UINT init = 0;
        for (int y0 = 0; y0 < h; y0 += band) {
            c.dims.w = (float)y0;
            if (!m_dev.makeConstants(&m_cb, &c, sizeof(c))) { err = "constants failed"; return false; }
            ctx->CSSetShader(m_csMarch, 0, 0);
            ctx->CSSetShaderResources(0, 1, &m_srv);
            ctx->CSSetSamplers(0, 1, &m_samp);
            ctx->CSSetConstantBuffers(0, 1, &m_cb);
            ctx->CSSetUnorderedAccessViews(0, 1, &m_out.uav, &init);
            const int rows = std::min(band, h - y0);
            ctx->Dispatch((UINT)((w + 7) / 8), (UINT)((rows + 7) / 8), 1);
            ctx->Flush();
        }
        ID3D11UnorderedAccessView* nu = 0;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, &init);
        ID3D11ShaderResourceView* ns = 0;
        ctx->CSSetShaderResources(0, 1, &ns);
        out.resize((size_t)w * h * 8);
        if (!m_dev.readback(m_out, out.data(), out.size() * sizeof(float))) {
            // A lost device does not come back inside this process: stay on the CPU.
            m_broken = true; m_err = "GPU readback failed (device lost?)";
            err = m_err; return false;
        }
        return true;
    }

private:
    bool ensure(std::string& err) {
        if (m_csMarch && m_srv) return true;
        const std::string src = hlslSource();
        if (!m_csBake) m_csBake = m_dev.compile(src.c_str(), "CSBake", err);
        if (!m_csBake) return false;
        if (!m_csMarch) m_csMarch = m_dev.compile(src.c_str(), "CSMarch", err);
        if (!m_csMarch) return false;
        ID3D11Device* dev = m_dev.dev();
        ID3D11DeviceContext* ctx = m_dev.ctx();
        if (!m_samp) {
            D3D11_SAMPLER_DESC sd; std::memset(&sd, 0, sizeof(sd));
            sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
            sd.MaxLOD = D3D11_FLOAT32_MAX;
            sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
            if (FAILED(dev->CreateSamplerState(&sd, &m_samp))) { err = "sampler failed"; return false; }
        }
        const int N = 128;
        D3D11_TEXTURE3D_DESC td; std::memset(&td, 0, sizeof(td));
        td.Width = td.Height = td.Depth = N;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_R16G16B16A16_UNORM;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        if (FAILED(dev->CreateTexture3D(&td, 0, &m_tex))) { err = "noise texture failed"; return false; }
        ID3D11UnorderedAccessView* uav = 0;
        if (FAILED(dev->CreateUnorderedAccessView(m_tex, 0, &uav))) { err = "noise uav failed"; return false; }
        UINT init = 0;
        ctx->CSSetShader(m_csBake, 0, 0);
        ctx->CSSetUnorderedAccessViews(0, 1, &uav, &init);
        ctx->Dispatch(N / 4, N / 4, N / 4);
        ID3D11UnorderedAccessView* nu = 0;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, &init);
        uav->Release();
        if (FAILED(dev->CreateShaderResourceView(m_tex, 0, &m_srv))) { err = "noise srv failed"; return false; }
        return true;
    }

    ztgpu::Device m_dev;
    ID3D11ComputeShader* m_csBake = 0;
    ID3D11ComputeShader* m_csMarch = 0;
    ID3D11Texture3D* m_tex = 0;
    ID3D11ShaderResourceView* m_srv = 0;
    ID3D11SamplerState* m_samp = 0;
    ID3D11Buffer* m_cb = 0;
    ztgpu::Buffer m_out;
    bool m_broken = false;
    std::string m_err;
};
inline HeavenGpu& heavenGpu() { static HeavenGpu g; return g; }
#endif

// =============================================================== params ====
enum Look     { LOOK_REAL = 1, LOOK_MANGA, LOOK_COUNT = 2 };
enum Mode     { MODE_DRIFT = 1, MODE_ROLL, MODE_PART, MODE_RISE, MODE_PULSE, MODE_COUNT = 5 };
enum View     { VIEW_ALL = 1, VIEW_CLOUDS, VIEW_BURST, VIEW_SPARKLES, VIEW_GLOW, VIEW_MATTE, VIEW_COUNT = 6 };
enum Comp     { COMP_REPLACE = 1, COMP_OVER, COMP_BEHIND, COMP_ONLY, COMP_COUNT = 4 };
enum Quality  { Q_DRAFT = 1, Q_NORMAL, Q_HIGH };
enum Renderer { R_AUTO = 1, R_CPU };
enum Points   { PTS_4 = 1, PTS_6, PTS_8, PTS_MIXED };

struct Params {
    int   look = LOOK_REAL;
    int   mode = MODE_PART;
    float progress = 1.0f;          // 0..1, what the mode reveals
    float speed = 1.0f;             // time-driven motion scale
    int   view = VIEW_ALL;
    int   comp = COMP_REPLACE;
    // light (buffer pixels; caller applies downsample)
    float lightX = 960.0f, lightY = 350.0f;
    float lightDist = 1500.0f;      // behind the layer plane
    float lightR = 1.0f, lightG = 0.93f, lightB = 0.80f;
    float lightAmt = 1.0f;
    // clouds
    float cloudsAmt = 1.0f;
    float cover = 0.55f;            // 0..1
    float open = 0.35f;             // 0..1
    float floorAmt = 0.6f;          // 0..1
    float billow = 1.0f;            // size scale
    float density = 1.0f;
    float erosion = 1.0f;
    float silver = 1.0f;
    float skyR = 0.67f, skyG = 0.76f, skyB = 0.93f;
    int   quality = Q_NORMAL;
    // burst
    float burstAmt = 1.0f;
    int   rayCount = 72;
    float rayLen = 1.0f;
    float raySharp = 0.6f;
    float rayAngle = 0.0f;          // radians
    // sparkles
    float sparkAmt = 1.0f;
    int   sparkCount = 90;
    int   sparkPts = PTS_MIXED;
    float sparkSize = 1.0f;
    float twinkle = 0.6f;
    float bokeh = 0.35f;
    // glow
    float glowAmt = 1.0f;
    float glowSize = 1.0f;
    float whiteOut = 0.4f;
    // render
    int   renderer = R_AUTO;
    uint32_t seed = 1;
    float toneSize = 1.0f;
    float inkLines = 1.0f;
};

struct Frame {
    int   w = 0, h = 0;             // buffer size
    float time = 0.0f;              // seconds
    CamAE cam;                      // the camera rendering this frame
    float layoutDist = 1778.0f;     // image distance that defines the neutral layout (buffer px)
};

struct Stats {
    bool usedGpu = false;
    std::string note;
    double marchMs = 0.0, totalMs = 0.0;
    int marchW = 0, marchH = 0;
};

// ============================================================== helpers ====
inline float hh(uint32_t a, uint32_t b) { return hash2(a * 2654435761u + 0x9E37u, b); }
inline float ease(float t) { t = saturate(t); return t * t * (3.0f - 2.0f * t); }
inline float softClip(float x) {
    if (x <= 0.78f) return std::max(0.0f, x);
    return 0.78f + 0.22f * (1.0f - std::exp(-(x - 0.78f) / 0.22f));
}
inline float heartbeat(float t) {
    const float ph = fractf(t / 1.15f) * 1.15f;
    return std::exp(-std::pow((ph - 0.10f) / 0.06f, 2.0f)) + 0.65f * std::exp(-std::pow((ph - 0.32f) / 0.07f, 2.0f));
}

// Mode-driven envelopes. Everything a mode does is collected here so the
// CPU composite and the volume constants agree.
struct Drive {
    float lightMul = 1.0f, burstLen = 1.0f, flash = 0.0f, glowMul = 1.0f;
    float radial = 0.0f, rise = 0.0f, floorShift = 0.0f;
    float windX = 0.0f, windZ = 0.0f, evolve = 0.0f, sparkFade = 1.0f, lift = 0.0f;
};

inline Drive makeDrive(const Params& P, float t) {
    Drive d;
    const float pe = ease(P.progress);
    const float ts = t * P.speed;
    const float openU = 0.26f + 0.80f * P.open;
    d.windX = ts * 0.030f;
    d.windZ = ts * 0.012f;
    d.evolve = ts * 0.018f;
    switch (P.mode) {
    case MODE_DRIFT:
        d.windX += ts * 0.085f + P.progress * 1.1f;
        break;
    case MODE_ROLL:
        d.radial = (1.0f - pe) * 2.4f;
        d.floorShift = (1.0f - pe) * 1.3f;
        d.lightMul = 0.75f + 0.25f * pe;
        d.sparkFade = saturate(pe * 1.4f);
        break;
    case MODE_PART:
        d.radial = (pe - 1.0f) * (openU + 0.55f);
        d.lightMul = lerpf(0.30f, 1.0f, pe);
        d.burstLen = lerpf(0.25f, 1.0f, ease(saturate(P.progress * 1.3f - 0.15f)));
        d.flash = std::exp(-std::pow((P.progress - 0.58f) / 0.13f, 2.0f));
        d.sparkFade = saturate(P.progress * 1.6f - 0.3f);
        break;
    case MODE_RISE:
        d.rise = (1.0f - pe) * 2.1f;
        d.lightMul = lerpf(0.45f, 1.0f, pe);
        d.burstLen = lerpf(0.55f, 1.0f, pe);
        d.sparkFade = saturate(pe * 1.3f);
        break;
    case MODE_PULSE: {
        const float hb = heartbeat(ts);
        d.lightMul = P.progress * (0.72f + 0.5f * hb);
        d.burstLen = 0.82f + 0.28f * hb;
        d.glowMul = 0.85f + 0.35f * hb;
        d.radial = 0.035f * hb;
        d.lift = 0.10f * hb;
        d.sparkFade = 0.5f + 0.5f * P.progress;
        break; }
    default: break;
    }
    return d;
}

// The neutral layout: where the light sits in the world.
struct Layout {
    sh::float3 L, N, axis, e1, e2;
    float U = 1080.0f, D = 1.0f;
};

inline Layout makeLayout(const Params& P, const Frame& F) {
    Layout lo;
    lo.U = (float)std::max(1, F.h);
    const float cx = F.w * 0.5f, cy = F.h * 0.5f;
    const float f = std::max(50.0f, F.layoutDist);
    lo.N = sh::float3(cx, cy, -f);
    const float s = (std::max(0.0f, P.lightDist) + f) / f;
    lo.L = sh::float3(cx + (P.lightX - cx) * s, cy + (P.lightY - cy) * s, std::max(0.0f, P.lightDist));
    sh::float3 ax = lo.L - lo.N;
    lo.D = sh::length(ax) / lo.U;
    lo.axis = sh::normalize(ax);
    sh::float3 e1 = sh::cross(sh::float3(0, 1, 0), lo.axis);   // y is down
    if (sh::length(e1) < 1e-3f) e1 = sh::float3(1, 0, 0);
    lo.e1 = sh::normalize(e1);
    lo.e2 = sh::normalize(sh::cross(lo.axis, lo.e1));
    if (lo.e2.y < 0) lo.e2 = -lo.e2;
    return lo;
}

inline sh::HLC makeConstants(const Params& P, const Frame& F, const Layout& lo, const Drive& dr,
                             int steps, int lightSteps, float pixScale, float stepU) {
    using sh::float4; using sh::float3;
    sh::HLC c;
    const float U = lo.U;
    const float li = P.lightAmt * dr.lightMul;
    c.L = float4(lo.L, U);
    c.Lc = float4(P.lightR * li * 1.7f, P.lightG * li * 1.7f, P.lightB * li * 1.7f, 1.6f);
    const float front = std::max(0.6f, lo.D * 0.78f);
    c.axis = float4(lo.axis, front);
    c.e1 = float4(lo.e1, 1.65f);
    const float back = 0.95f;
    const float kFloorBack = 4.2f;
    c.e2 = float4(lo.e2, back);
    const float openU = 0.26f + 0.80f * P.open;
    const float floorTop = lerpf(1.05f, 0.30f, P.floorAmt);
    c.shape = float4(openU, 0.50f, 0.20f + 0.62f * P.cover, smoothstepf(0.0f, 0.12f, P.floorAmt));
    c.shape2 = float4(floorTop, 0.40f, 0.38f, kFloorBack);
    const float bill = clampf(P.billow, 0.25f, 4.0f);
    c.noise = float4(0.46f / bill, 3.4f, P.erosion * 1.15f, 1.0f);
    const float sx = hh(P.seed, 11) * 37.0f, sy = hh(P.seed, 12) * 11.0f, sz = hh(P.seed, 13) * 23.0f;
    c.anim = float4(dr.windX + sx, sy, dr.windZ + sz, dr.evolve);
    c.anim2 = float4(dr.radial, dr.rise, dr.floorShift, dr.lift);
    const float g = clampf(0.30f + 0.32f * P.silver, 0.0f, 0.88f);
    c.lit = float4(g, P.look == LOOK_MANGA ? 1.0f : 0.86f, 15.0f * std::max(0.05f, P.density),
                   (float)lightSteps);
    const float ar = lerpf(P.skyR, 1.0f, 0.55f) * 0.94f, ag = lerpf(P.skyG, 1.0f, 0.55f) * 0.94f, ab = lerpf(P.skyB, 1.0f, 0.55f) * 0.98f;
    c.amb = float4(ar, ag, ab, clampf(P.silver, 0.0f, 2.0f) * 0.5f + 0.5f);
    c.haze = float4(lerpf(P.skyR, P.lightR, 0.5f) * 1.05f, lerpf(P.skyG, P.lightG, 0.5f) * 1.05f,
                    lerpf(P.skyB, P.lightB, 0.5f) * 1.05f, 0.55f);
    const CamAE& k = F.cam;
    c.camP = float4(k.px, k.py, k.pz, k.dist);
    c.camX = float4(k.xx, k.xy, k.xz, k.cx);
    c.camY = float4(k.yx, k.yy, k.yz, k.cy);
    c.camZ = float4(k.zx, k.zy, k.zz, (float)steps);
    // Bound: an oriented box in the tunnel frame, in SAMPLE space shifted back
    // by the rise so the box follows the clouds.
    float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
    const float up = 1.9f, down = floorTop + std::max(0.0f, dr.floorShift) + 1.3f;
    for (int i = 0; i < 8; ++i) {
        const float a = (i & 1) ? kFloorBack : -front;
        const float latX = (i & 1) ? 2.9f + 0.95f * kFloorBack : 2.9f;
        const float qx = (i & 2) ? latX : -latX;
        const float qy = (i & 4) ? down : -up - std::max(0.0f, -dr.floorShift);
        const float3 p = lo.L + (lo.axis * a + lo.e1 * qx + lo.e2 * qy) * U
                       - float3(0.0f, dr.rise * U, 0.0f);
        const float v[3] = { p.x, p.y, p.z };
        for (int k2 = 0; k2 < 3; ++k2) { mn[k2] = std::min(mn[k2], v[k2]); mx[k2] = std::max(mx[k2], v[k2]); }
    }
    c.bmin = float4(mn[0], mn[1], mn[2], stepU);
    c.bmax = float4(mx[0], mx[1], mx[2], 0.0f);
    c.dims = float4((float)F.w, (float)F.h, pixScale, 0.0f);
    return c;
}

// float RGBA plane set
struct Planes {
    int w = 0, h = 0;
    std::vector<float> r, g, b, a;
    void init(int W, int H) {
        w = W; h = H;
        const size_t n = (size_t)W * H;
        r.assign(n, 0.f); g.assign(n, 0.f); b.assign(n, 0.f); a.assign(n, 0.f);
    }
};

inline float bilin(const std::vector<float>& v, int w, int h, float x, float y) {
    x = clampf(x, 0.0f, (float)(w - 1)); y = clampf(y, 0.0f, (float)(h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - x0, fy = y - y0;
    const float a = v[(size_t)y0 * w + x0], b = v[(size_t)y0 * w + x1];
    const float c = v[(size_t)y1 * w + x0], d = v[(size_t)y1 * w + x1];
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

inline void blurVec(std::vector<float>& v, int w, int h, float sigma) {
    if (sigma < 0.5f) return;
    Plane p; p.w = w; p.h = h; p.v.swap(v);
    blurPlane(p, sigma);
    v.swap(p.v);
}

/*
 * A cross star with N arms. Arms taper to a point and alternate long/short
 * for the 8-point kind (the manga sparkle); a soft core sits in the middle.
 * The box covers the longest arm, and every term reaches zero inside it.
 */
inline void starSplat(Planes& S, float cx, float cy, float size, int pts, float rot,
                      float cr, float cg, float cb, float inten, float sc) {
    if (inten <= 0.004f || size < 0.8f) return;
    const int xa = std::max(0, (int)std::floor(cx - size - 2)), xb = std::min(S.w - 1, (int)std::ceil(cx + size + 2));
    const int ya = std::max(0, (int)std::floor(cy - size - 2)), yb = std::min(S.h - 1, (int)std::ceil(cy + size + 2));
    if (xa > xb || ya > yb) return;
    float ax[8], ay[8], al[8];
    for (int k = 0; k < pts && k < 8; ++k) {
        const float ang = rot + k * 2.0f * kPI / pts;
        ax[k] = std::cos(ang); ay[k] = std::sin(ang);
        al[k] = size * ((pts == 8 && (k & 1)) ? 0.48f : (pts == 6 ? 0.82f : 1.0f));
    }
    const float w0 = std::max(0.45f, size * 0.028f) + 0.35f * sc;
    const float core = std::max(0.8f, size * 0.07f);
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            const float r2 = dx * dx + dy * dy;
            if (r2 > size * size) continue;
            const float r = std::sqrt(r2);
            float v = std::exp(-r2 / (core * core)) + 0.22f * std::exp(-r / (size * 0.16f))
                    * (1.0f - r / size);
            for (int k = 0; k < pts && k < 8; ++k) {
                const float along = dx * ax[k] + dy * ay[k];
                if (along <= 0.0f || along >= al[k]) continue;
                const float perp = std::fabs(dx * ay[k] - dy * ax[k]);
                const float tap = 1.0f - along / al[k];
                const float wd = w0 * tap + 0.3f;
                v += std::exp(-(perp * perp) / (wd * wd)) * std::pow(tap, 1.7f);
            }
            const size_t i = (size_t)y * S.w + x;
            const float e = v * inten;
            S.r[i] += cr * e; S.g[i] += cg * e; S.b[i] += cb * e;
            S.a[i] = std::max(S.a[i], saturate(e));
        }
    }
}

// A defocused sparkle: a soft disc with a slightly brighter rim, the way a
// lens draws an out-of-focus point. Additive; reaches zero inside its box.
inline void bokehSplat(Planes& S, float cx, float cy, float rad, float cr, float cg, float cb, float inten) {
    if (inten <= 0.004f || rad < 0.8f) return;
    const int xa = std::max(0, (int)std::floor(cx - rad - 2)), xb = std::min(S.w - 1, (int)std::ceil(cx + rad + 2));
    const int ya = std::max(0, (int)std::floor(cy - rad - 2)), yb = std::min(S.h - 1, (int)std::ceil(cy + rad + 2));
    for (int y = ya; y <= yb; ++y) for (int x = xa; x <= xb; ++x) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        const float r = std::sqrt(dx * dx + dy * dy) / rad;
        if (r >= 1.0f) continue;
        const float edge = smoothstepf(1.0f, 0.86f, r);
        const float v = edge * (0.75f + 0.25f * smoothstepf(0.55f, 0.95f, r)) * inten;

        const size_t i = (size_t)y * S.w + x;
        S.r[i] += cr * v; S.g[i] += cg * v; S.b[i] += cb * v;
        S.a[i] = std::max(S.a[i], saturate(v));
    }
}

// AM screentone: dot coverage for a darkness 0..1 at 45 degrees.
inline float halftone(float dark, float x, float y, float cell) {
    if (dark <= 0.004f) return 0.0f;
    if (dark >= 0.985f) return 1.0f;
    const float k = 0.70710678f / cell;
    const float u = (x + y) * k, v = (x - y) * k;
    const float fu = fractf(u) - 0.5f, fv = fractf(v) - 0.5f;
    const float d = std::sqrt(fu * fu + fv * fv);
    // dots grow to touch at ~0.62 darkness and then invert into white holes
    float cov;
    if (dark < 0.62f) {
        const float rad = std::sqrt(dark / kPI);
        const float aa = 0.75f / cell;
        cov = smoothstepf(rad + aa, rad - aa, d);
        // tiny dots are smeared by the anti-aliasing: fade them in so a tone starts from paper white
        if (dark < 0.14f) cov *= dark / 0.14f;

    } else {
        const float hole = std::sqrt((1.0f - dark) / kPI);
        const float fu2 = fractf(u + 0.5f) - 0.5f, fv2 = fractf(v + 0.5f) - 0.5f;
        const float d2 = std::sqrt(fu2 * fu2 + fv2 * fv2);
        const float aa = 0.75f / cell;
        cov = 1.0f - smoothstepf(hole + aa, hole - aa, d2);
    }
    return cov;
}

// ============================================================= render ======
/*
 * render: src -> dst, both 8-bit ARGB worlds of the same size.
 * Returns false only if the frame could not be produced at all (never in
 * practice: the GPU path falls back to the CPU on any failure).
 */
inline bool render(const Img& src, const Img& dst, const Params& P, const Frame& F, Stats* st = nullptr) {
    using sh::float3;
    const auto t0 = std::chrono::steady_clock::now();
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0) return false;
    Frame Fr = F; Fr.w = w; Fr.h = h;
    const Layout lo = makeLayout(P, Fr);
    const Drive dr = makeDrive(P, F.time);
    const float U = lo.U;
    const float sc = h / 1080.0f;                 // "px @1080" scale
    const bool manga = P.look == LOOK_MANGA;
    const size_t N = (size_t)w * h;

    // ---------------------------------------------------------- clouds --
    std::vector<float> cR(N, 0.f), cG(N, 0.f), cB(N, 0.f), cT(N, 1.f), cTf(N, 1.f), cD(N, 0.f);
    bool usedGpu = false;
    std::string note;
    int mw = 0, mh = 0;
    double marchMs = 0.0;
    const bool needClouds = P.cloudsAmt > 0.001f || P.view == VIEW_MATTE;
    if (needClouds) {
        const auto m0 = std::chrono::steady_clock::now();
        bool gpuOk = false;
        std::vector<float> buf;
        int sub = 1;
#ifdef _WIN32
        if (P.renderer == R_AUTO) {
            sub = P.quality == Q_DRAFT ? 2 : 1;
            mw = (w + sub - 1) / sub; mh = (h + sub - 1) / sub;
            const int steps = P.quality == Q_DRAFT ? 110 : (P.quality == Q_HIGH ? 320 : 200);
            const int lsteps = P.quality == Q_DRAFT ? 4 : (P.quality == Q_HIGH ? 7 : 5);
            const float stepU = P.quality == Q_DRAFT ? 0.036f : (P.quality == Q_HIGH ? 0.013f : 0.02f);
            sh::HLC c = makeConstants(P, Fr, lo, dr, steps, lsteps, (float)sub, stepU);
            std::string err;
            gpuOk = heavenGpu().march(c, mw, mh, buf, err);
            if (gpuOk) note = "GPU: " + heavenGpu().adapter();
            else note = "CPU fallback: " + err;
        } else {
            note = "CPU: forced by Renderer";
        }
#else
        note = "CPU";
#endif
        if (!gpuOk) {
            sub = P.quality == Q_DRAFT ? 4 : (P.quality == Q_HIGH ? 2 : 3);
            sub = std::max(1, (int)std::round(sub * std::min(1.0f, sc * 1.0f) + 0.0f));
            if (h <= 400) sub = std::max(1, sub - 1);
            mw = (w + sub - 1) / sub; mh = (h + sub - 1) / sub;
            const int steps = P.quality == Q_DRAFT ? 64 : (P.quality == Q_HIGH ? 160 : 110);
            const int lsteps = P.quality == Q_DRAFT ? 3 : (P.quality == Q_HIGH ? 6 : 4);
            const float stepU = P.quality == Q_DRAFT ? 0.05f : (P.quality == Q_HIGH ? 0.022f : 0.032f);
            const sh::HLC c = makeConstants(P, Fr, lo, dr, steps, lsteps, (float)sub, stepU);
            const sh::CpuVol& vol = cpuNoiseVolume(64);
            sh::cpuVol() = &vol;
            buf.assign((size_t)mw * mh * 8, 0.0f);
            parallelFor(mh, [&](int y) {
                for (int x = 0; x < mw; ++x) {
                    const float sx = (x + 0.5f) * sub, sy = (y + 0.5f) * sub;
                    const sh::HLOut o = sh::hlPixel(c, sx, sy, sh::hlIGN(sx, sy));
                    float* d = &buf[((size_t)y * mw + x) * 8];
                    d[0] = o.a.x; d[1] = o.a.y; d[2] = o.a.z; d[3] = o.a.w;
                    d[4] = o.b.x; d[5] = o.b.y; d[6] = o.b.z; d[7] = o.b.w;
                }
            });
        }
        usedGpu = gpuOk;
        // unpack + upsample to the buffer
        std::vector<float> ch[6];
        for (int k = 0; k < 6; ++k) ch[k].resize((size_t)mw * mh);
        const int map[6] = { 0, 1, 2, 3, 4, 5 };
        for (size_t i = 0; i < (size_t)mw * mh; ++i) {
            for (int k = 0; k < 6; ++k) {
                float v = buf[i * 8 + map[k]];
                if (!(v == v)) v = (k == 3 || k == 4) ? 1.0f : 0.0f;   // NaN guard
                ch[k][i] = v;
            }
        }
        if (mw == w && mh == h) {
            cR.swap(ch[0]); cG.swap(ch[1]); cB.swap(ch[2]); cT.swap(ch[3]); cTf.swap(ch[4]); cD.swap(ch[5]);
        } else {
            const float s = (float)sub;
            parallelFor(h, [&](int y) {
                const float my = (y + 0.5f) / s - 0.5f;
                for (int x = 0; x < w; ++x) {
                    const float mx = (x + 0.5f) / s - 0.5f;
                    const size_t i = (size_t)y * w + x;
                    cR[i] = bilin(ch[0], mw, mh, mx, my); cG[i] = bilin(ch[1], mw, mh, mx, my);
                    cB[i] = bilin(ch[2], mw, mh, mx, my); cT[i] = bilin(ch[3], mw, mh, mx, my);
                    cTf[i] = bilin(ch[4], mw, mh, mx, my); cD[i] = bilin(ch[5], mw, mh, mx, my);
                }
            });
        }
        marchMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m0).count();
    }
    // denoise: the per-pixel march jitter leaves a fine dither on thin cloud edges
    {
        const float sg = 1.1f * sc + 0.2f;
        blurVec(cR, w, h, sg); blurVec(cG, w, h, sg); blurVec(cB, w, h, sg);
        blurVec(cT, w, h, sg); blurVec(cTf, w, h, sg);
    }
    // clouds amount: opacity up to 100 %, brightness beyond
    {
        const float op = saturate(P.cloudsAmt), br = 1.0f + std::max(0.0f, P.cloudsAmt - 1.0f) * 0.6f;
        if (op < 0.999f || br > 1.001f) {
            for (size_t i = 0; i < N; ++i) {
                cR[i] *= op * br; cG[i] *= op * br; cB[i] *= op * br;
                cT[i] = 1.0f - (1.0f - cT[i]) * op;
                cTf[i] = 1.0f - (1.0f - cTf[i]) * op;
            }
        }
    }

    // ------------------------------------------------- projected light --
    float lsx = 0, lsy = 0, ldep = 0;
    const bool lightVis = F.cam.project(lo.L.x, lo.L.y, lo.L.z, lsx, lsy, ldep);
    const float neutralScale = F.layoutDist / std::max(1.0f, F.layoutDist + std::max(0.0f, P.lightDist));
    const float ps = lightVis ? clampf(F.cam.scaleAt(ldep) / std::max(1e-4f, neutralScale), 0.05f, 20.0f) : 1.0f;
    const float li = P.lightAmt * dr.lightMul;
    const float LR = P.lightR, LG = P.lightG, LB = P.lightB;

    // light visibility: march the in-front transmittance toward the light, at quarter res
    const int vq = 4;
    const int vw = (w + vq - 1) / vq, vh = (h + vq - 1) / vq;
    std::vector<float> vis((size_t)vw * vh, 1.0f);
    if (lightVis) {
        std::vector<float> tq((size_t)vw * vh, 1.0f);
        for (int y = 0; y < vh; ++y) for (int x = 0; x < vw; ++x) {
            float s = 0; int n = 0;
            for (int yy = y * vq; yy < std::min(h, y * vq + vq); ++yy)
                for (int xx = x * vq; xx < std::min(w, x * vq + vq); ++xx) { s += cTf[(size_t)yy * w + xx]; ++n; }
            tq[(size_t)y * vw + x] = n ? s / n : 1.0f;
        }
        const float lqx = lsx / vq - 0.5f, lqy = lsy / vq - 0.5f;
        parallelFor(vh, [&](int y) {
            for (int x = 0; x < vw; ++x) {
                const float dx = lqx - x, dy = lqy - y;
                const int ns = 40;
                float acc = 0, wsum = 0;
                for (int k = 0; k <= ns; ++k) {
                    const float f = (float)k / ns;
                    const float sx = x + dx * f, sy = y + dy * f;
                    float tv = 1.0f;
                    if (sx >= 0 && sy >= 0 && sx <= vw - 1 && sy <= vh - 1) tv = bilin(tq, vw, vh, sx, sy);
                    const float wt = 0.6f + 0.4f * f;
                    acc += tv * wt; wsum += wt;
                }
                vis[(size_t)y * vw + x] = acc / wsum;
            }
        });
    }

    // ------------------------------------------------------- sparkles --
    Planes S; S.init(w, h);
    Planes Bk; Bk.init(w, h);
    if (P.sparkAmt > 0.001f && P.sparkCount > 0 && (P.view == VIEW_ALL || P.view == VIEW_SPARKLES)) {
        const float ts = F.time * P.speed;
        const float fade = dr.sparkFade * P.sparkAmt;
        for (int i = 0; i < P.sparkCount; ++i) {
            const uint32_t id = (uint32_t)i * 7919u + P.seed * 104729u;
            const float h1 = hh(id, 1), h2 = hh(id, 2), h3 = hh(id, 3), h4 = hh(id, 4), h5 = hh(id, 5);
            const float h6 = hh(id, 6), h7 = hh(id, 7), h8 = hh(id, 8), h9 = hh(id, 9), h10 = hh(id, 10);
            const float h11 = hh(id, 11), h12 = hh(id, 12);
            // a 3D volume around the light, nearer ones toward the camera
            const float ry = 2.6f;
            float yy = (h2 * 2.0f - 1.0f) * 1.3f - ts * 0.022f * (0.4f + h4);
            yy = fractf((yy + 1.3f) / ry) * ry - 1.3f;
            const float wx = lo.L.x + ((h1 * 2.0f - 1.0f) * 2.0f + 0.025f * std::sin(ts * 0.6f + h5 * 6.283f)) * U;
            const float wy = lo.L.y + yy * U;
            const float wz = lo.L.z + lerpf(-1.55f, 0.35f, h3) * U;
            float sx, sy, dep;
            if (!F.cam.project(wx, wy, wz, sx, sy, dep)) continue;
            const float persp = F.cam.scaleAt(dep) / std::max(1e-4f, neutralScale);
            // manga panels use fewer, bigger thin-armed stars and no lens bokeh
            const float size = P.sparkSize * 62.0f * sc * (manga ? 1.9f : 1.0f)
                             * lerpf(0.30f, 1.6f, manga ? h6 * h6 : h6 * h6 * h6) * clampf(persp, 0.2f, 6.0f);
            if (sx < -size || sy < -size || sx > w + size || sy > h + size) continue;
            const float tw = 1.0f - P.twinkle * std::pow(0.5f + 0.5f * std::sin(ts * (2.2f + 3.4f * h7) + h8 * 6.283f), 3.0f);
            float inten = tw * lerpf(0.45f, 1.0f, h9) * fade * 1.15f;
            // occluded when it sits behind the cloud at this pixel
            const int ix = clampf(sx, 0, (float)(w - 1)), iy = clampf(sy, 0, (float)(h - 1));
            const size_t pi = (size_t)iy * w + ix;
            const float depU = dep / U;
            if (cT[pi] < 0.98f && depU > cD[pi] + 0.05f) inten *= cT[pi];
            const bool bok = !manga && h10 < P.bokeh * 0.75f;

            if (bok) {
                const float rad = size * lerpf(0.35f, 0.75f, h11);
                bokehSplat(Bk, sx, sy, rad, LR * 0.5f + 0.5f, LG * 0.5f + 0.5f, LB * 0.5f + 0.5f, inten * 0.30f);
                continue;
            }
            int pts = 4;
            if (P.sparkPts == PTS_6) pts = 6;
            else if (P.sparkPts == PTS_8) pts = 8;
            else if (P.sparkPts == PTS_MIXED) pts = h12 < 0.55f ? 4 : (h12 < 0.82f ? 8 : 6);
            const float rot = (pts == 6) ? (h11 - 0.5f) * 0.4f : (h11 - 0.5f) * 0.12f;
            starSplat(S, sx, sy, size, pts, rot - kPI * 0.5f, lerpf(LR, 1.0f, 0.7f), lerpf(LG, 1.0f, 0.7f),
                      lerpf(LB, 1.0f, 0.7f), inten, sc);
        }
        // bloom the stars
        std::vector<float> br = S.r, bg = S.g, bb = S.b;
        blurVec(br, w, h, 5.0f * sc); blurVec(bg, w, h, 5.0f * sc); blurVec(bb, w, h, 5.0f * sc);
        for (size_t i = 0; i < N; ++i) {
            S.r[i] += br[i] * 0.9f + Bk.r[i]; S.g[i] += bg[i] * 0.9f + Bk.g[i]; S.b[i] += bb[i] * 0.9f + Bk.b[i];
            S.a[i] = saturate(std::max(S.a[i], Bk.a[i]) + (br[i] + bg[i] + bb[i]) * 0.3f);
        }
    }

    // ---------------------------------------------- per-pixel passes --
    const float glowR = U * ps * P.glowSize * dr.glowMul;
    const float rayLenU = P.rayLen * dr.burstLen * (manga ? 1.25f : 1.0f);
    const float sharp = clampf(P.raySharp + (manga ? 0.25f : 0.0f), 0.0f, 1.0f);
    const float rot0 = P.rayAngle + F.time * P.speed * 0.012f;
    const float ts = F.time * P.speed;
    const float wo = P.whiteOut * (manga ? 1.35f : 1.0f) + dr.flash * 0.9f;
    const float glowK = P.glowAmt * li;
    const float burstK = P.burstAmt * li;
    const float rays1 = (float)std::max(4, P.rayCount), rays2 = rays1 * 1.73f;

    // ink: cloud contour, from a lightly blurred opacity
    std::vector<float> ink;
    if (manga && P.inkLines > 0.001f) {
        std::vector<float> A(N), Lm(N, 0.0f);
        for (size_t i = 0; i < N; ++i) {
            A[i] = 1.0f - cT[i];
            const float a = std::max(1e-3f, A[i]);
            Lm[i] = A[i] > 0.05f ? (0.3f * cR[i] + 0.59f * cG[i] + 0.11f * cB[i]) / a : 1.0f;
        }
        blurVec(A, w, h, 1.0f * sc + 0.4f);
        blurVec(Lm, w, h, 3.0f * sc + 0.5f);
        ink.assign(N, 0.0f);
        const float lw = 1.25f * sc * P.inkLines + 0.35f;
        parallelFor(h, [&](int y) {
            if (y == 0 || y == h - 1) return;
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = (size_t)y * w + x;
                const float gx = (A[i + 1] - A[i - 1]) * 0.5f, gy = (A[i + w] - A[i - w]) * 0.5f;
                const float gm = std::sqrt(gx * gx + gy * gy);
                float v = 0.0f;
                if (gm > 0.004f) {
                    const float dist = std::fabs(A[i] - 0.42f) / gm;
                    v = 1.0f - smoothstepf(lw * 0.5f, lw * 0.5f + 0.9f, dist);
                }
                // inner billow line: where shade crosses into shadow, thinner
                const float lx = (Lm[i + 1] - Lm[i - 1]) * 0.5f, ly = (Lm[i + w] - Lm[i - w]) * 0.5f;
                const float lm = std::sqrt(lx * lx + ly * ly);
                if (A[i] > 0.55f && lm > 0.01f) {
                    const float dist = std::fabs(Lm[i] - 0.70f) / lm;

                    v = std::max(v, 0.55f * (1.0f - smoothstepf(lw * 0.3f, lw * 0.3f + 0.8f, dist)));
                }
                ink[i] = v;
            }
        });
    }

    const float cell = std::max(2.2f, 5.6f * sc * P.toneSize);
    const float3 camPos(F.cam.px, F.cam.py, F.cam.pz);
    const float3 toLight = sh::normalize(lo.L - camPos);
    const float skyEdgeR = P.skyR, skyEdgeG = P.skyG, skyEdgeB = P.skyB;
    const float skyMidR = lerpf(P.skyR, P.lightR, 0.7f) * 1.08f, skyMidG = lerpf(P.skyG, P.lightG, 0.7f) * 1.08f,
                skyMidB = lerpf(P.skyB, P.lightB, 0.7f) * 1.08f;

    parallelFor(h, [&](int y) {
        const PF_Pixel* sp = src.row(y);
        PF_Pixel* dp = dst.row(y);
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            const float T = cT[i], Tf = cTf[i], A = 1.0f - T;
            const float px = x + 0.5f, py = y + 0.5f;
            // light-relative polar coordinates
            const float dx = px - lsx, dy = py - lsy;
            const float rpx = std::sqrt(dx * dx + dy * dy);
            const float rn = rpx / std::max(1.0f, glowR);
            const float V = lightVis ? bilin(vis, vw, vh, px / vq - 0.5f, py / vq - 0.5f) : 0.0f;

            // core glow (scalar), split into the part behind clouds and the veil in front
            float gCore = 0, gWide = 0;
            if (lightVis && glowK > 0.0f) {
                gCore = 1.3f * std::exp(-(rn / 0.018f) * (rn / 0.018f)) + 0.55f * std::exp(-rn / 0.05f)
                      + 0.32f * std::exp(-rn / 0.16f);
                gWide = 0.10f * std::exp(-rn / 0.36f) + 0.03f * std::exp(-rn / 1.0f);
                gCore *= glowK; gWide *= glowK;
            }
            // burst rays
            float burst = 0.0f;
            if (lightVis && burstK > 0.0f) {
                const float ang = std::atan2(dy, dx) / (2.0f * kPI) + 0.5f + rot0 / (2.0f * kPI);
                const float rU = rpx / std::max(1.0f, U * ps);
                float rsum = 0.0f;
                for (int layer = 0; layer < 2; ++layer) {
                    const float nr = layer ? rays2 : rays1;
                    const float cellf = ang * nr;
                    const float ci = std::floor(cellf);
                    for (int o = -1; o <= 1; ++o) {
                        float cid = ci + o;
                        float cw = cid - nr * std::floor(cid / nr);       // wrap around the circle
                        const uint32_t rid = (uint32_t)cw + (uint32_t)layer * 977u + P.seed * 31u;
                        const float r1 = hh(rid, 21), r2 = hh(rid, 22), r3 = hh(rid, 23), r4 = hh(rid, 24), r5 = hh(rid, 25);
                        const float ctr = cid + 0.2f + 0.6f * r1;
                        const float wdt = lerpf(0.34f, 0.045f, sharp) * (0.45f + 1.1f * r2) * (layer ? 0.7f : 1.0f);
                        const float off = (cellf - ctr) / wdt;
                        if (std::fabs(off) > 3.2f) continue;
                        const float prof = std::exp(-off * off);
                        const float len = rayLenU * lerpf(0.30f, 1.30f, r3 * r3) * (layer ? 0.7f : 1.0f);
                        const float a = rU / std::max(0.02f, len);
                        if (a >= 1.0f) continue;
                        const float flick = 0.72f + 0.28f * std::sin(ts * (1.3f + 2.1f * r5) + r4 * 6.283f);
                        const float along = std::pow(1.0f - a, 1.6f) * smoothstepf(0.0f, 0.03f, rU);
                        rsum += prof * along * lerpf(0.35f, 1.0f, r4) * flick * (layer ? 0.55f : 1.0f);
                    }
                }
                const float haze = manga ? 0.0f : 0.17f * std::exp(-rU / 0.22f) + 0.04f * std::exp(-rU / 0.7f);
                burst = (rsum * (manga ? 2.4f : 0.42f) + haze) * V * burstK * (manga ? 1.0f : (0.45f + 0.55f * T));

            }
            const float spr = S.r[i] * P.sparkAmt, spg = S.g[i] * P.sparkAmt, spb = S.b[i] * P.sparkAmt;
            const float spa = saturate(S.a[i]);
            // white-out disc
            const float woK = lightVis ? saturate(wo * li * (0.75f * std::exp(-rn / 0.07f) + 0.35f * std::exp(-rn / 0.22f))
                                                  * (0.35f + 0.65f * V)) : 0.0f;

            float outR = 0, outG = 0, outB = 0, outA = 1;
            const float inA = sp[x].alpha / 255.0f;
            const float inR = sp[x].red / 255.0f, inG = sp[x].green / 255.0f, inB = sp[x].blue / 255.0f;

            if (P.view == VIEW_MATTE) {
                outR = outG = outB = A;
            } else if (!manga) {
                // ------------------------------------------------ Real --
                float bgR = 0, bgG = 0, bgB = 0;
                if (P.comp == COMP_REPLACE || P.comp == COMP_BEHIND) {
                    const float u = (px - F.cam.cx) / std::max(1.0f, F.cam.dist);
                    const float v = (py - F.cam.cy) / std::max(1.0f, F.cam.dist);
                    const float3 rd = sh::normalize(float3(F.cam.xx, F.cam.xy, F.cam.xz) * u +
                                                    float3(F.cam.yx, F.cam.yy, F.cam.yz) * v +
                                                    float3(F.cam.zx, F.cam.zy, F.cam.zz));
                    const float ca = sh::dot(rd, toLight);
                    const float m = std::pow(smoothstepf(0.92f, 0.9995f, ca), 1.8f);
                    const float vert = smoothstepf(-0.6f, 0.2f, -rd.y) * 0.06f;
                    bgR = lerpf(skyEdgeR, skyMidR, m) - vert;
                    bgG = lerpf(skyEdgeG, skyMidG, m) - vert * 0.7f;
                    bgB = lerpf(skyEdgeB, skyMidB, m);
                } else if (P.comp == COMP_OVER) {
                    bgR = inR; bgG = inG; bgB = inB;
                }
                const float gb = gCore * Tf;
                if (P.view == VIEW_ALL) {
                    outR = bgR * T + cR[i] + gb * LR + burst * LR + gWide * LR;
                    outG = bgG * T + cG[i] + gb * LG + burst * LG + gWide * LG;
                    outB = bgB * T + cB[i] + gb * LB + burst * LB + gWide * LB;
                    outR = 1.0f - (1.0f - softClip(outR)) * (1.0f - saturate(spr));
                    outG = 1.0f - (1.0f - softClip(outG)) * (1.0f - saturate(spg));
                    outB = 1.0f - (1.0f - softClip(outB)) * (1.0f - saturate(spb));
                    outR = lerpf(outR, 1.0f, woK); outG = lerpf(outG, 1.0f, woK); outB = lerpf(outB, 1.0f, woK);
                } else if (P.view == VIEW_CLOUDS) {
                    outR = softClip(cR[i]); outG = softClip(cG[i]); outB = softClip(cB[i]);
                } else if (P.view == VIEW_BURST) {
                    outR = softClip(burst * LR); outG = softClip(burst * LG); outB = softClip(burst * LB);
                } else if (P.view == VIEW_SPARKLES) {
                    outR = saturate(spr); outG = saturate(spg); outB = saturate(spb);
                } else if (P.view == VIEW_GLOW) {
                    outR = softClip((gb + gWide) * LR); outG = softClip((gb + gWide) * LG); outB = softClip((gb + gWide) * LB);
                    outR = lerpf(outR, 1.0f, woK); outG = lerpf(outG, 1.0f, woK); outB = lerpf(outB, 1.0f, woK);
                }
                if (P.view == VIEW_ALL) {
                    if (P.comp == COMP_BEHIND) {
                        outR = inR * inA + outR * (1.0f - inA);
                        outG = inG * inA + outG * (1.0f - inA);
                        outB = inB * inA + outB * (1.0f - inA);
                    } else if (P.comp == COMP_ONLY) {
                        const float lum = saturate(std::max(outR, std::max(outG, outB)));
                        outA = saturate(std::max(A, lum));
                        if (outA > 1e-4f) { outR = saturate(outR / outA); outG = saturate(outG / outA); outB = saturate(outB / outA); }
                    } else if (P.comp == COMP_OVER) {
                        outA = inA;
                    }
                }
            } else {
                // ----------------------------------------------- Manga --
                const float rU = rpx / std::max(1.0f, U * ps);
                const float cl = A > 0.02f ? (0.3f * cR[i] + 0.59f * cG[i] + 0.11f * cB[i]) / A : 1.0f;
                // cloud shade -> darkness: lit tops paper white, shadow sides a light tone
                const float dc = 0.30f * smoothstepf(0.82f, 0.58f, cl) + 0.12f * smoothstepf(0.58f, 0.36f, cl);
                const float dsky = 0.38f * smoothstepf(0.04f, 0.65f, rU) + 0.03f;

                // manga core: exponential falloff only, so the burst centre whites out into the dots
                // instead of reading as a hard moon disc
                const float mCore = glowK * (0.85f * std::exp(-rn / 0.045f) + 0.35f * std::exp(-rn / 0.15f));
                const float light = saturate(burst + (mCore * Tf + gWide) * 0.6f + woK);
                // crisp cloud silhouette, matching the ink iso, so edges are not soft dot gradients
                const float Ac = smoothstepf(0.32f, 0.50f, A);
                const float inkv = ink.empty() ? 0.0f : ink[i] * smoothstepf(0.0f, 0.15f, A + 0.1f);
                if (P.view == VIEW_ALL) {
                    float value;
                    if (P.comp == COMP_OVER) {
                        const float cdark = dc * (1.0f - light);
                        const float cv = 1.0f - std::max(halftone(cdark, px, py, cell), inkv);
                        const float inL = 0.299f * inR + 0.587f * inG + 0.114f * inB;
                        value = inL * T + cv * A;
                        value = 1.0f - (1.0f - value) * (1.0f - light);
                        value = std::max(value, saturate(spa * 1.2f));
                        outA = inA;
                    } else {
                        float dark = dsky * (1.0f - Ac) + dc * Ac;

                        dark *= 1.0f - light;
                        value = 1.0f - std::max(halftone(dark, px, py, cell), inkv * (1.0f - light * 0.7f));
                        value = std::max(value, saturate(spa * 1.2f));
                        if (P.comp == COMP_BEHIND) {
                            const float inL = 0.299f * inR + 0.587f * inG + 0.114f * inB;
                            value = inL * inA + value * (1.0f - inA);
                        } else if (P.comp == COMP_ONLY) {
                            outA = saturate(std::max(A, std::max(1.0f - value, light)));
                        }
                    }
                    outR = outG = outB = value;
                } else if (P.view == VIEW_CLOUDS) {
                    const float cv = 1.0f - std::max(halftone(dc, px, py, cell), inkv);
                    outR = outG = outB = cv * A;
                } else if (P.view == VIEW_BURST) {
                    outR = outG = outB = saturate(burst * 0.9f);
                } else if (P.view == VIEW_SPARKLES) {
                    outR = outG = outB = saturate(spa * 1.2f);
                } else if (P.view == VIEW_GLOW) {
                    outR = outG = outB = saturate((gCore * Tf + gWide) * 0.8f + woK);
                }
            }
            if (!(outR == outR)) outR = 0; if (!(outG == outG)) outG = 0; if (!(outB == outB)) outB = 0;
            if (!(outA == outA)) outA = 1;
            dp[x].alpha = to8(outA);
            dp[x].red = to8(outR); dp[x].green = to8(outG); dp[x].blue = to8(outB);
        }
    });

    if (st) {
        st->usedGpu = usedGpu; st->note = note; st->marchMs = marchMs;
        st->marchW = mw; st->marchH = mh;
        st->totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    return true;
}

} // namespace hl
} // namespace ztfx

#endif // ZTFX_HEAVENLIGHT_H
