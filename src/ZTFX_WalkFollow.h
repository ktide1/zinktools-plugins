#pragma once
// How far ZT Walk Cycle moves the body (hips) at a given time: travel + weight sway across, travel + hip
// bounce down. ZT Physics uses it to feel a Walk Cycle that sits on an OUTER precomp layer, where the walk
// is a pixel warp and never shows up in any layer transform.
// Keep in step with ZT_WalkCycle.cpp: kGaits (duty, stride, bounce, shape, sway), hipDrop, and Render's
// "cycle position" / "body" blocks. Param indices are Walk Cycle's own (ID = index, append only).
#include <algorithm>
#include <cmath>

namespace ztwalk {
enum { P_GAIT = 15, P_BLEND = 16, P_SPEED = 17, P_PHASE = 18, P_FACING = 19, P_SHOOT_ON = 20, P_STRIDE = 23,
       P_STANCE = 25, P_BOUNCE = 31, P_BOUNCE_SHAPE = 32, P_SWAY = 33, P_TRAVEL = 48, P_TRAVEL_SCALE = 49,
       P_FACE_ON = 119, P_FACE_ANG = 120 };
static const int kRead[] = { P_GAIT, P_BLEND, P_SPEED, P_PHASE, P_FACING, P_SHOOT_ON, P_STRIDE, P_STANCE,
                             P_BOUNCE, P_BOUNCE_SHAPE, P_SWAY, P_TRAVEL, P_TRAVEL_SCALE, P_FACE_ON, P_FACE_ANG };
enum { kReadCount = sizeof(kRead) / sizeof(kRead[0]) };
// Values in kRead order; the defaults are Walk Cycle's.
struct Settings { double v[kReadCount] = { 1, 0, 2, 0, 1, 1, 120, 62, 18, 50, 10, 1, 100, 0, 0 }; };

inline void bodyOffset(const Settings& s, double seconds, double fps, float& ox, float& oy) {
    static const float gaits[18][5] = {   // duty, stride, bounce, shape, sway
        {0.62f, 1.00f, 0.60f, 1.00f, 1.00f}, {0.38f, 1.70f, 1.50f, 1.40f, 0.50f}, {0.30f, 2.20f, 1.95f, 1.65f, 0.35f},
        {0.72f, 0.55f, 0.35f, 0.75f, 1.35f}, {0.55f, 0.90f, 0.80f, 1.20f, 0.70f}, {0.72f, 0.70f, 0.45f, 0.85f, 1.55f},
        {0.22f, 2.60f, 1.10f, 1.85f, 0.20f}, {0.50f, 0.80f, 0.30f, 0.70f, 0.80f}, {0.70f, 0.72f, 0.95f, 1.15f, 1.50f},
        {0.62f, 1.05f, 0.85f, 1.00f, 2.00f}, {0.55f, 0.45f, 0.30f, 0.90f, 0.80f}, {0.60f, 0.95f, 1.30f, 1.50f, 0.90f},
        {0.45f, 1.30f, 1.60f, 1.30f, 0.70f}, {0.58f,-0.85f, 0.70f, 1.00f, 0.90f}, {0.66f, 0.70f, 0.80f, 0.85f, 2.60f},
        {0.72f, 0.60f, 0.35f, 0.80f, 1.20f}, {0.60f, 1.15f, 0.55f, 1.00f, 2.40f}, {0.66f, 0.65f, 0.50f, 0.95f, 1.10f} };
    const float pi = 3.14159265358979f;
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    const int a = std::max(0, std::min(17, (int)std::lround(s.v[0]) - 1)), b = (a + 1) % 18;
    const float blend = (float)s.v[1] / 100.0f;
    float G[5]; for (int i = 0; i < 5; ++i) G[i] = lerp(gaits[a][i], gaits[b][i], blend);

    const int onN = std::max(1, std::min(4, (int)std::lround(s.v[5])));
    if (onN > 1 && fps > 0) seconds = std::floor(seconds * fps / onN) * onN / std::max(1.0, fps);
    const float cyc = (float)(seconds * s.v[2] * 0.5 + s.v[3] / 100.0);

    float deg = 0;
    if (s.v[13] != 0) deg = (float)s.v[14];
    else { const int f = (int)std::lround(s.v[4]); deg = f == 2 ? 180.0f : f == 3 ? 90.0f : f == 4 ? 270.0f : 0.0f; }
    const float ang = deg * pi / 180.0f, lat = std::cos(ang), dep = std::sin(ang), dw = std::fabs(dep);
    const float sign = lat < -1e-4f ? -1.0f : 1.0f;

    const float duty = std::max(0.12f, std::min(0.92f, G[0] * ((float)s.v[7] / 100.0f / 0.62f)));
    const float stride = (float)s.v[6] * G[1], bounce = (float)s.v[8] * G[2];
    const float shape = lerp(0.45f, 2.0f, (float)s.v[9] / 100.0f) * G[3], sway = (float)s.v[10] * G[4];
    const bool advance = (int)std::lround(s.v[11]) == 2;
    const float travel = (float)s.v[12] / 100.0f;
    const float bodyX = advance ? 2.0f * stride * travel * lat * cyc : 0.0f;
    const float bodyY = advance ? 2.0f * stride * travel * cyc * 0.40f * dep : 0.0f;
    const float sp = cyc * 2.0f - std::floor(cyc * 2.0f);
    float c = std::cos(2.0f * pi * (sp - 0.15f));
    c = (c < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(c), shape);
    const float swayX = sway * lerp(1.0f, 1.9f, dw) * std::cos(2.0f * pi * (cyc - duty * 0.5f)) * sign;
    ox = bodyX + swayX;
    oy = bodyY + c * bounce;
}
}
