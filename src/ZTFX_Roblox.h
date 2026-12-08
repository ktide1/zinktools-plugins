/*
 * ZTFX_Roblox.h - the ZT Robloxify engine: blocky R6 / R15 avatars, classic
 * decal faces + a dynamic face, hair / hats, procedural or template clothing,
 * an original Roblox-feel animation library (locomotion, fights, emotes) on a
 * beat clock, and a ray-cast renderer with Roblox-style plastic lighting.
 *
 * Pure C++ (no AE headers) so the .aex, the offline preview and the CLI
 * renderer used by the remake pipeline all draw the exact same pixels.
 *
 * Units are studs. Y up, the character faces +Z (toward a camera at yaw 0),
 * the character's LEFT is +X. Feet stand on y = 0.
 *
 * Joint angles are degrees in "animator" terms, the same for both sides:
 *   fwd   swing toward the front (shoulder/hip/elbow/wrist/waist/neck),
 *         knee: + bends the shin back, ankle: + lifts the toes
 *   twist turn about the bone (waist/neck +: turn to the character's left)
 *   out   raise away from the body (limbs), tilt to the character's left
 *         (waist/neck)
 * Mirroring a pose swaps L/R and negates the centre twist/out.
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <thread>
#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <map>
#include <string>
#include <cstdio>
#include <sys/stat.h>

namespace rbx {

static constexpr float PI = 3.14159265358979f;
inline float rad(float d) { return d * PI / 180.0f; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float sat(float v) { return clampf(v, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float t) { t = sat(t); return t * t * (3.0f - 2.0f * t); }
inline float fractf(float x) { return x - std::floor(x); }
inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
inline float hashf(uint32_t x) { return (hash32(x) & 0xFFFFFF) / 16777215.0f; }

// ------------------------------------------------------------------ math --
struct V3 {
    float x = 0, y = 0, z = 0;
    V3() {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator*(float s) const { return { x * s, y * s, z * s }; }
    V3 operator-() const { return { -x, -y, -z }; }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
};
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float len(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 norm(const V3& a) { float l = len(a); return l > 1e-9f ? a * (1.0f / l) : V3(0, 1, 0); }
inline V3 mul(const V3& a, const V3& b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
inline V3 vlerp(const V3& a, const V3& b, float t) { return a + (b - a) * t; }

// Column-major 3x3 rotation: c[0..2] are the local X/Y/Z axes in world space.
struct M3 {
    V3 c[3] = { V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1) };
    V3 apply(const V3& v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; }
    V3 applyT(const V3& v) const { return { dot(c[0], v), dot(c[1], v), dot(c[2], v) }; }
    M3 operator*(const M3& o) const { M3 r; for (int i = 0; i < 3; ++i) r.c[i] = apply(o.c[i]); return r; }
};
inline M3 rotX(float a) { M3 m; float c = std::cos(a), s = std::sin(a); m.c[1] = { 0, c, s }; m.c[2] = { 0, -s, c }; return m; }
inline M3 rotY(float a) { M3 m; float c = std::cos(a), s = std::sin(a); m.c[0] = { c, 0, -s }; m.c[2] = { s, 0, c }; return m; }
inline M3 rotZ(float a) { M3 m; float c = std::cos(a), s = std::sin(a); m.c[0] = { c, s, 0 }; m.c[1] = { -s, c, 0 }; return m; }

// ------------------------------------------------------------------ rig ---
enum Joint {
    J_WAIST = 0, J_NECK,
    J_LSHOULDER, J_LELBOW, J_LWRIST,
    J_RSHOULDER, J_RELBOW, J_RWRIST,
    J_LHIP, J_LKNEE, J_LANKLE,
    J_RHIP, J_RKNEE, J_RANKLE,
    NJ
};
static const char* const kJointNames[NJ] = {
    "Waist", "Neck", "L Shoulder", "L Elbow", "L Wrist", "R Shoulder", "R Elbow", "R Wrist",
    "L Hip", "L Knee", "L Ankle", "R Hip", "R Knee", "R Ankle"
};
inline int jointSide(int j) {   // +1 left, -1 right, 0 centre
    if (j >= J_LSHOULDER && j <= J_LWRIST) return 1;
    if (j >= J_RSHOULDER && j <= J_RWRIST) return -1;
    if (j >= J_LHIP && j <= J_LANKLE) return 1;
    if (j >= J_RHIP && j <= J_RANKLE) return -1;
    return 0;
}
inline int mirrorJoint(int j) {
    if (j >= J_LSHOULDER && j <= J_LWRIST) return j + 3;
    if (j >= J_RSHOULDER && j <= J_RWRIST) return j - 3;
    if (j >= J_LHIP && j <= J_LANKLE) return j + 3;
    if (j >= J_RHIP && j <= J_RANKLE) return j - 3;
    return j;
}
// Local rotation of a joint from animator angles.
inline M3 jointRot(int j, float fwd, float twist, float out) {
    int side = jointSide(j);
    float fs;   // sign that makes +fwd swing toward the front for this bone
    switch (j) {
        case J_WAIST: case J_NECK: fs = 1.0f; break;
        case J_LKNEE: case J_RKNEE: fs = 1.0f; break;
        default: fs = -1.0f; break;
    }
    float ts = side == 0 ? 1.0f : (float)side;
    float os = side == 0 ? -1.0f : (float)side;
    return rotY(rad(twist * ts)) * rotX(rad(fwd * fs)) * rotZ(rad(out * os));
}

enum PartId {
    P_HEAD = 0, P_TORSO /*R6 torso, R15 UpperTorso*/, P_LOWERTORSO,
    P_LUPPERARM, P_LLOWERARM, P_LHAND, P_RUPPERARM, P_RLOWERARM, P_RHAND,
    P_LUPPERLEG, P_LLOWERLEG, P_LFOOT, P_RUPPERLEG, P_RLOWERLEG, P_RFOOT,
    NPARTS
};
enum ColorSlot { CS_HEAD = 0, CS_TORSO, CS_LARM, CS_RARM, CS_LLEG, CS_RLEG, NCS };
enum Region { RG_HEAD, RG_TORSO, RG_ARM, RG_LEG };

struct PartDef {
    int id = -1;
    int parent = -1;        // part index, -1 = root
    int joint = -1;         // joint driving this part (-1 = rigid to parent / root)
    V3 pivot;               // joint position in the parent's local space
    V3 center;              // part centre relative to the joint, in the part's local space
    V3 size;                // full size (studs)
    int colorSlot = CS_TORSO;
    int region = RG_TORSO;
    int side = 0;
    float v0 = 0, v1 = 1;   // vertical span of this part within its R6-equivalent limb (for clothes)
    bool head = false;
};

struct Rig {
    bool r15 = true;
    std::vector<PartDef> parts;
    V3 rootPos;             // root part centre at rest
    int rootPart = 0;
};

// R6: Roblox's published Motor6D layout (C0 = joint in the torso, C1 = joint in the limb).
// Torso 2x2x1, arms/legs 1x2x1, head part 2x1x1 drawn with the classic head mesh (x1.25).
inline Rig makeR6() {
    Rig r; r.r15 = false;
    auto add = [&](int id, int parent, int joint, V3 pv, V3 ctr, V3 sz, int cs, int rg, int side) {
        PartDef p; p.id = id; p.parent = parent; p.joint = joint; p.pivot = pv; p.center = ctr; p.size = sz;
        p.colorSlot = cs; p.region = rg; p.side = side; r.parts.push_back(p); return (int)r.parts.size() - 1;
    };
    int torso = add(P_TORSO, -1, -1, V3(), V3(), V3(2, 2, 1), CS_TORSO, RG_TORSO, 0);
    int head = add(P_HEAD, torso, J_NECK, V3(0, 1, 0), V3(0, 0.5f, 0), V3(1.25f, 1.25f, 1.25f), CS_HEAD, RG_HEAD, 0);
    r.parts[head].head = true;
    add(P_LUPPERARM, torso, J_LSHOULDER, V3(1, 0.5f, 0), V3(0.5f, -0.5f, 0), V3(1, 2, 1), CS_LARM, RG_ARM, 1);
    add(P_RUPPERARM, torso, J_RSHOULDER, V3(-1, 0.5f, 0), V3(-0.5f, -0.5f, 0), V3(1, 2, 1), CS_RARM, RG_ARM, -1);
    add(P_LUPPERLEG, torso, J_LHIP, V3(1, -1, 0), V3(-0.5f, -1, 0), V3(1, 2, 1), CS_LLEG, RG_LEG, 1);
    add(P_RUPPERLEG, torso, J_RHIP, V3(-1, -1, 0), V3(0.5f, -1, 0), V3(1, 2, 1), CS_RLEG, RG_LEG, -1);
    r.rootPart = torso; r.rootPos = V3(0, 3, 0);
    return r;
}

// R15 block rig (100 % scale): part sizes and RigAttachment positions.
// Joint position in parent = parent's attachment; centre = -(child's attachment).
inline Rig makeR15() {
    Rig r; r.r15 = true;
    auto add = [&](int id, int parent, int joint, V3 pv, V3 childAtt, V3 sz, int cs, int rg, int side, float v0, float v1) {
        PartDef p; p.id = id; p.parent = parent; p.joint = joint; p.pivot = pv; p.center = -childAtt; p.size = sz;
        p.colorSlot = cs; p.region = rg; p.side = side; p.v0 = v0; p.v1 = v1; r.parts.push_back(p); return (int)r.parts.size() - 1;
    };
    // LowerTorso is the root-attached part.
    int lt = add(P_LOWERTORSO, -1, -1, V3(), V3(), V3(2, 0.4f, 1), CS_TORSO, RG_TORSO, 0, 0.8f, 1.0f);
    int ut = add(P_TORSO, lt, J_WAIST, V3(0, 0.2f, 0), V3(0, -0.8f, 0), V3(2, 1.6f, 1), CS_TORSO, RG_TORSO, 0, 0.0f, 0.8f);
    int head = add(P_HEAD, ut, J_NECK, V3(0, 0.8f, 0), V3(0, -0.5f, 0), V3(1.25f, 1.25f, 1.25f), CS_HEAD, RG_HEAD, 0, 0, 1);
    r.parts[head].head = true;
    for (int s = 0; s < 2; ++s) {
        float sx = s == 0 ? 1.0f : -1.0f; int side = s == 0 ? 1 : -1;
        int cs = s == 0 ? CS_LARM : CS_RARM;
        int ua = add(s == 0 ? P_LUPPERARM : P_RUPPERARM, ut, s == 0 ? J_LSHOULDER : J_RSHOULDER,
                     V3(1.0f * sx, 0.563f, 0), V3(-0.5f * sx, 0.3943f, 0), V3(1, 1.169f, 1), cs, RG_ARM, side, 0.0f, 0.45f);
        int la = add(s == 0 ? P_LLOWERARM : P_RLOWERARM, ua, s == 0 ? J_LELBOW : J_RELBOW,
                     V3(0, -0.334f, 0), V3(0, 0.2587f, 0), V3(1, 1.052f, 1), cs, RG_ARM, side, 0.45f, 0.85f);
        add(s == 0 ? P_LHAND : P_RHAND, la, s == 0 ? J_LWRIST : J_RWRIST,
            V3(0, -0.5009f, 0), V3(0, 0.125f, 0), V3(1, 0.3f, 1), cs, RG_ARM, side, 0.85f, 1.0f);
        int csl = s == 0 ? CS_LLEG : CS_RLEG;
        int ul = add(s == 0 ? P_LUPPERLEG : P_RUPPERLEG, lt, s == 0 ? J_LHIP : J_RHIP,
                     V3(0.5f * sx, -0.2f, 0), V3(0, 0.4208f, 0), V3(1, 1.217f, 1), csl, RG_LEG, side, 0.0f, 0.45f);
        int ll = add(s == 0 ? P_LLOWERLEG : P_RLOWERLEG, ul, s == 0 ? J_LKNEE : J_RKNEE,
                     V3(0, -0.401f, 0), V3(0, 0.379f, 0), V3(1, 1.193f, 1), csl, RG_LEG, side, 0.45f, 0.88f);
        add(s == 0 ? P_LFOOT : P_RFOOT, ll, s == 0 ? J_LANKLE : J_RANKLE,
            V3(0, -0.5472f, 0), V3(0, 0.1019f, 0), V3(1, 0.3f, 1), csl, RG_LEG, side, 0.88f, 1.0f);
    }
    r.rootPart = lt; r.rootPos = V3(0, 2.2f, 0);
    return r;
}

// ------------------------------------------------------------ mesh pack ---
// Exact avatar meshes from a Roblox Studio glTF export (robloxify/ztrbx_gltf.py writes the .ztrbxm).
// Vertices are relative to the part centre in the rest pose, engine axes; 12 floats per vertex:
// pos xyz, normal xyz, uv, rgb, useTexture.
struct MeshPart {
    int id = -1, parent = -1;
    V3 pivotInParent, centerFromPivot, half;
    std::vector<float> v; std::vector<uint32_t> t;
};
// Extra meshes rebuilt from pictures (items Roblox will not export): attached to a body part.
struct MeshItem {
    int part = -1, flags = 0;   // flags: 1 = this is the head (hide the built-in head), 2 = replaces its part's box
    V3 offset;                  // item centre relative to the part centre, part space, rest pose
    std::vector<float> v; std::vector<uint32_t> t;   // same 12-float vertex layout, relative to the item centre
};
struct MeshPack {
    std::vector<MeshPart> parts;
    std::vector<MeshItem> items;
    int texW = 0, texH = 0; std::vector<uint8_t> tex;   // RGBA, v down
    const MeshPart* part(int id) const { for (auto& p : parts) if (p.id == id) return &p; return nullptr; }
    bool hasMesh(int id) const { const MeshPart* p = part(id); return p && !p->t.empty(); }
};
inline std::shared_ptr<const MeshPack> readMeshPack(const char* path) {
    FILE* f = std::fopen(path, "rb"); if (!f) return nullptr;
    auto pk = std::make_shared<MeshPack>();
    bool ok = true;
    auto rd = [&](void* p, size_t n) { if (ok && std::fread(p, 1, n, f) != n) ok = false; };
    char magic[4]; uint32_t ver = 0, np = 0; rd(magic, 4); rd(&ver, 4); rd(&np, 4);
    if (!ok || std::memcmp(magic, "ZTRM", 4) != 0 || ver < 1 || ver > 2 || np > 64) { std::fclose(f); return nullptr; }
    for (uint32_t i = 0; i < np && ok; ++i) {
        MeshPart m; int32_t ids[2]; float fl[9]; uint32_t nv = 0, ntri = 0;
        rd(ids, 8); rd(fl, 36); rd(&nv, 4); rd(&ntri, 4);
        if (!ok || nv > 2000000 || ntri > 2000000 || ids[0] < 0 || ids[0] >= NPARTS) { ok = false; break; }
        m.id = ids[0]; m.parent = ids[1];
        m.pivotInParent = V3(fl[0], fl[1], fl[2]); m.centerFromPivot = V3(fl[3], fl[4], fl[5]); m.half = V3(fl[6], fl[7], fl[8]);
        m.v.resize((size_t)nv * 12); m.t.resize((size_t)ntri * 3);
        if (nv) rd(m.v.data(), m.v.size() * 4);
        if (ntri) rd(m.t.data(), m.t.size() * 4);
        for (uint32_t k : m.t) if (k >= nv) { ok = false; break; }
        pk->parts.push_back(std::move(m));
    }
    uint32_t tw = 0, th = 0; rd(&tw, 4); rd(&th, 4);
    if (ok && tw > 0 && th > 0 && tw <= 8192 && th <= 8192) { pk->texW = (int)tw; pk->texH = (int)th; pk->tex.resize((size_t)tw * th * 4); rd(pk->tex.data(), pk->tex.size()); }
    if (ok && ver >= 2) {
        uint32_t ni = 0; rd(&ni, 4);
        for (uint32_t i = 0; i < ni && ok && i < 64; ++i) {
            MeshItem it; int32_t hd[2]; float off[3]; uint32_t nv = 0, ntri = 0;
            rd(hd, 8); rd(off, 12); rd(&nv, 4); rd(&ntri, 4);
            if (!ok || hd[0] < 0 || hd[0] >= NPARTS || nv > 2000000 || ntri > 2000000) { ok = false; break; }
            it.part = hd[0]; it.flags = hd[1]; it.offset = V3(off[0], off[1], off[2]);
            it.v.resize((size_t)nv * 12); it.t.resize((size_t)ntri * 3);
            if (nv) rd(it.v.data(), it.v.size() * 4);
            if (ntri) rd(it.t.data(), it.t.size() * 4);
            for (uint32_t k : it.t) if (k >= nv) { ok = false; break; }
            pk->items.push_back(std::move(it));
        }
    }
    std::fclose(f);
    if (!ok) return nullptr;
    return pk;
}
// Cached by path + size + modified time, so re-exporting into the same slot is picked up.
inline std::shared_ptr<const MeshPack> loadMeshPack(const std::string& path) {
    static std::mutex mu; static std::map<std::string, std::pair<long long, std::shared_ptr<const MeshPack>>> cache;
    struct stat st; if (stat(path.c_str(), &st) != 0) return nullptr;
    long long key = (long long)st.st_size * 1000003LL + (long long)st.st_mtime;
    std::lock_guard<std::mutex> g(mu);
    auto it = cache.find(path);
    if (it != cache.end() && it->second.first == key) return it->second.second;
    auto pk = readMeshPack(path.c_str());
    if (cache.size() > 16) cache.clear();
    cache[path] = { key, pk };
    return pk;
}
// The R15 rig re-measured from the export: joints where the player's real body has them.
inline Rig makeRigFromPack(const MeshPack& pk) {
    Rig r = makeR15();
    for (PartDef& d : r.parts) {
        const MeshPart* m = pk.part(d.id); if (!m) continue;
        if (d.parent < 0) { r.rootPos = m->pivotInParent; if (!m->t.empty()) d.size = m->half * 2.0f; continue; }
        d.pivot = m->pivotInParent;
        if (d.head && m->t.empty()) d.center = V3(0, 0.5f, 0);   // head mesh not exportable: built-in head on the real neck
        else { d.center = m->centerFromPivot; d.size = m->half * 2.0f; }
    }
    return r;
}

// ----------------------------------------------------------------- pose ---
struct Pose {
    float j[NJ][3] = {};      // fwd, twist, out (degrees)
    V3 rootPos;               // offset from rest (studs)
    float lean = 0, yaw = 0, roll = 0;   // root rotation (degrees)
    void clear() { std::memset(j, 0, sizeof(j)); rootPos = V3(); lean = yaw = roll = 0; }
    void add(const Pose& o, float w) {
        for (int a = 0; a < NJ; ++a) for (int b = 0; b < 3; ++b) j[a][b] += o.j[a][b] * w;
        rootPos += o.rootPos * w; lean += o.lean * w; yaw += o.yaw * w; roll += o.roll * w;
    }
    void scale(float w) {
        for (int a = 0; a < NJ; ++a) for (int b = 0; b < 3; ++b) j[a][b] *= w;
        rootPos = rootPos * w; lean *= w; yaw *= w; roll *= w;
    }
    void set(int jt, float f, float t, float o) { j[jt][0] = f; j[jt][1] = t; j[jt][2] = o; }
    void addj(int jt, float f, float t, float o) { j[jt][0] += f; j[jt][1] += t; j[jt][2] += o; }
};
inline Pose mirrorPose(const Pose& p) {
    Pose m;
    for (int a = 0; a < NJ; ++a) {
        int b = mirrorJoint(a);
        m.j[b][0] = p.j[a][0]; m.j[b][1] = p.j[a][1]; m.j[b][2] = p.j[a][2];
        if (jointSide(a) == 0) { m.j[b][1] = -p.j[a][1]; m.j[b][2] = -p.j[a][2]; }
    }
    m.rootPos = V3(-p.rootPos.x, p.rootPos.y, p.rootPos.z);
    m.lean = p.lean; m.yaw = -p.yaw; m.roll = -p.roll;
    return m;
}
inline Pose lerpPose(const Pose& a, const Pose& b, float t) { Pose r = a; r.scale(1 - t); r.add(b, t); return r; }

// --------------------------------------------------------------- easing ---
enum Ease { E_LIN = 0, E_INOUT, E_OUT, E_IN, E_BACK, E_ELASTIC, E_HOLD, E_BOUNCE };
inline float ease(int e, float t) {
    t = sat(t);
    switch (e) {
        case E_INOUT: return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.0f) / 2;
        case E_OUT: return 1 - std::pow(1 - t, 3.0f);
        case E_IN: return t * t * t;
        case E_BACK: { const float c1 = 1.9f, c3 = c1 + 1; return 1 + c3 * std::pow(t - 1, 3.0f) + c1 * std::pow(t - 1, 2.0f); }
        case E_ELASTIC: { if (t <= 0 || t >= 1) return t; return std::pow(2.0f, -10 * t) * std::sin((t * 10 - 0.75f) * (2 * PI / 3)) + 1; }
        case E_HOLD: return t >= 1 ? 1.0f : 0.0f;
        case E_BOUNCE: { float n = 7.5625f, d = 2.75f;
            if (t < 1 / d) return n * t * t; if (t < 2 / d) { t -= 1.5f / d; return n * t * t + 0.75f; }
            if (t < 2.5f / d) { t -= 2.25f / d; return n * t * t + 0.9375f; } t -= 2.625f / d; return n * t * t + 0.984375f; }
        default: return t;
    }
}

// Key-framed clip data: a key holds a full pose (unlisted joints = 0).
struct JV { int j; float f, t, o; };
struct PKey {
    float at; int ease;
    std::vector<JV> js;
    float rx = 0, ry = 0, rz = 0, lean = 0, yaw = 0, roll = 0;
};
inline Pose keyPose(const PKey& k) {
    Pose p; for (auto& v : k.js) p.set(v.j, v.f, v.t, v.o);
    p.rootPos = V3(k.rx, k.ry, k.rz); p.lean = k.lean; p.yaw = k.yaw; p.roll = k.roll; return p;
}
// Evaluate keys at x (beats). Loops over `length` when loop is set.
inline Pose evalKeys(const std::vector<PKey>& K, float x, float length, bool loop) {
    if (K.empty()) return Pose();
    if (loop && length > 0) x = x - std::floor(x / length) * length;
    if (x <= K.front().at && !loop) return keyPose(K.front());
    for (size_t i = 0; i + 1 < K.size(); ++i) {
        if (x >= K[i].at && x < K[i + 1].at) {
            float s = (x - K[i].at) / std::max(1e-4f, K[i + 1].at - K[i].at);
            return lerpPose(keyPose(K[i]), keyPose(K[i + 1]), ease(K[i + 1].ease, s));
        }
    }
    if (loop) {   // wrap from the last key back to the first
        const PKey& a = K.back(); const PKey& b = K.front();
        float span = length - a.at + b.at;
        float s = span > 1e-4f ? (x >= a.at ? x - a.at : x + length - a.at) / span : 1.0f;
        return lerpPose(keyPose(a), keyPose(b), ease(b.ease, s));
    }
    return keyPose(K.back());
}

// ------------------------------------------------------------ animation ---
enum Expr { X_AUTO = 0, X_NEUTRAL, X_HAPPY, X_ANGRY, X_SAD, X_SURPRISED, X_SMUG, X_HURT, X_FOCUSED, NX };
enum ClipCat { CAT_MOVE, CAT_FIGHT, CAT_DANCE };

struct AnimCtx {
    float beats = 0;       // beat clock (beats since the clip's start; fractional)
    float secs = 0;        // seconds (for free-running life: breathing, blinks)
    float beatLen = 0.5f;  // seconds per beat at this point
    float intensity = 1;
};
struct ClipInfo { const char* name; int cat; int expr; float lengthBeats; bool travel; };

// Gentle life layered on everything (breathing + idle drift).
inline void addLife(Pose& p, float secs, float amt) {
    float b = std::sin(secs * 2 * PI / 3.2f);
    p.addj(J_WAIST, 1.2f * b * amt, 0, 0);
    p.addj(J_NECK, -0.8f * b * amt, 1.5f * std::sin(secs * 0.7f) * amt, 0);
    p.addj(J_LSHOULDER, 0, 0, 1.5f * b * amt);
    p.addj(J_RSHOULDER, 0, 0, 1.5f * b * amt);
}

// A bounce on each beat (down on the beat, up between): y offset studs.
inline float beatBounce(float b, float depth) { float f = fractf(b); return -depth * std::pow(std::cos(f * PI), 2.0f) * 0.5f - depth * 0.5f + depth * 0.5f * std::sin(f * PI); }
inline float sinb(float b, float period, float phase = 0) { return std::sin(2 * PI * (b / period + phase)); }

// Each clip is written as a function of the beat clock. Contact frames of
// strikes sit on whole beats so "beats drive moves" lands every hit on a hit.
using ClipFn = void(*)(const AnimCtx&, Pose&);

namespace clips {
using namespace rbx;

// ---- locomotion ----------------------------------------------------------
inline void idle(const AnimCtx& c, Pose& p) {     // R15 standing idle: arms eased out, slow breathe
    float s = c.secs;
    float br = std::sin(s * 2 * PI / 3.6f);
    p.set(J_LSHOULDER, 2 + br * 1.5f, 0, 6 + br * 1.5f); p.set(J_RSHOULDER, 2 + br * 1.5f, 0, 6 + br * 1.5f);
    p.set(J_LELBOW, 8, 0, 0); p.set(J_RELBOW, 8, 0, 0);
    p.set(J_WAIST, 1 + br, 0, 0); p.set(J_NECK, -1 - br * 1.5f, std::sin(s * 0.45f) * 4, 0);
    p.rootPos.y = -0.02f * (br + 1);
}
inline void idleClassic(const AnimCtx& c, Pose& p) {   // R6 idle: 0.1 rad sway at 1 rad/s, arms+legs
    float a = 0.1f * std::sin(c.secs * 1.0f) * 57.3f;
    p.set(J_RSHOULDER, a, 0, 0); p.set(J_LSHOULDER, -a, 0, 0);
    p.set(J_RHIP, -a * 0.0f, 0, 0); p.set(J_LHIP, a * 0.0f, 0, 0);
}
inline void walk(const AnimCtx& c, Pose& p) {     // one step per beat
    float ph = c.beats * 0.5f;                     // stride = 2 beats
    float s = std::sin(2 * PI * ph), cc = std::cos(2 * PI * ph);
    p.set(J_LHIP, 32 * s, 0, 1); p.set(J_RHIP, -32 * s, 0, 1);
    p.set(J_LKNEE, 8 + 26 * std::max(0.0f, -cc * 0.0f + std::sin(2 * PI * ph - 1.2f)), 0, 0);
    p.set(J_RKNEE, 8 + 26 * std::max(0.0f, std::sin(2 * PI * ph + PI - 1.2f)), 0, 0);
    p.set(J_LANKLE, -6 * s, 0, 0); p.set(J_RANKLE, 6 * s, 0, 0);
    p.set(J_LSHOULDER, -30 * s, 0, 5); p.set(J_RSHOULDER, 30 * s, 0, 5);
    p.set(J_LELBOW, 14 + 8 * std::max(0.f, -s), 0, 0); p.set(J_RELBOW, 14 + 8 * std::max(0.f, s), 0, 0);
    p.set(J_WAIST, 3, -6 * s, 0); p.set(J_NECK, -2, 4 * s, 0);
    p.rootPos.y = 0.08f * std::fabs(cc) - 0.08f;
}
inline void run(const AnimCtx& c, Pose& p) {
    float ph = c.beats * 0.5f;
    float s = std::sin(2 * PI * ph), cc = std::cos(2 * PI * ph);
    p.set(J_LHIP, 55 * s, 0, 2); p.set(J_RHIP, -55 * s, 0, 2);
    p.set(J_LKNEE, 25 + 60 * std::max(0.0f, std::sin(2 * PI * ph - 1.4f)), 0, 0);
    p.set(J_RKNEE, 25 + 60 * std::max(0.0f, std::sin(2 * PI * ph + PI - 1.4f)), 0, 0);
    p.set(J_LANKLE, -15 * s, 0, 0); p.set(J_RANKLE, 15 * s, 0, 0);
    p.set(J_LSHOULDER, -55 * s, 0, 8); p.set(J_RSHOULDER, 55 * s, 0, 8);
    p.set(J_LELBOW, 70, 0, 0); p.set(J_RELBOW, 70, 0, 0);
    p.set(J_WAIST, 12, -10 * s, 0); p.set(J_NECK, -8, 6 * s, 0);
    p.rootPos.y = 0.25f * std::fabs(cc) - 0.15f;
}
inline void walkClassic(const AnimCtx& c, Pose& p) {   // the stiff R6 walk: 1 rad limb swing
    float a = 57.3f * std::sin(c.beats * PI);           // one leg forward per beat
    p.set(J_RSHOULDER, a, 0, 0); p.set(J_LSHOULDER, -a, 0, 0);
    p.set(J_RHIP, -a, 0, 0); p.set(J_LHIP, a, 0, 0);
}
inline void jump(const AnimCtx& c, Pose& p) {     // 2-beat loop: crouch, launch arms up, land
    static const std::vector<PKey> K = {
        { 0.0f, E_LIN, { {J_LHIP, 25, 0, 4}, {J_RHIP, 25, 0, 4}, {J_LKNEE, 50, 0, 0}, {J_RKNEE, 50, 0, 0}, {J_LANKLE, -25, 0, 0}, {J_RANKLE, -25, 0, 0}, {J_WAIST, 14, 0, 0}, {J_LSHOULDER, -25, 0, 10}, {J_RSHOULDER, -25, 0, 10} }, 0, -0.45f, 0 },
        { 0.35f, E_OUT, { {J_LSHOULDER, 170, 0, 10}, {J_RSHOULDER, 170, 0, 10}, {J_LHIP, -5, 0, 3}, {J_RHIP, 10, 0, 3}, {J_LKNEE, 10, 0, 0}, {J_RKNEE, 30, 0, 0}, {J_LANKLE, -20, 0, 0} }, 0, 2.2f, 0 },
        { 1.0f, E_INOUT, { {J_LSHOULDER, 175, 0, 14}, {J_RSHOULDER, 175, 0, 14}, {J_LHIP, 20, 0, 3}, {J_RHIP, 5, 0, 3}, {J_LKNEE, 35, 0, 0}, {J_RKNEE, 20, 0, 0} }, 0, 2.6f, 0 },
        { 1.6f, E_IN, { {J_LSHOULDER, 120, 0, 30}, {J_RSHOULDER, 120, 0, 30}, {J_LHIP, 10, 0, 3}, {J_RHIP, 10, 0, 3}, {J_LKNEE, 10, 0, 0}, {J_RKNEE, 10, 0, 0} }, 0, 0.3f, 0 },
        { 1.8f, E_OUT, { {J_LHIP, 30, 0, 4}, {J_RHIP, 30, 0, 4}, {J_LKNEE, 60, 0, 0}, {J_RKNEE, 60, 0, 0}, {J_LANKLE, -30, 0, 0}, {J_RANKLE, -30, 0, 0}, {J_WAIST, 16, 0, 0}, {J_LSHOULDER, 20, 0, 25}, {J_RSHOULDER, 20, 0, 25} }, 0, -0.55f, 0 },
    };
    p = evalKeys(K, c.beats, 2.0f, true);
}
inline void fall(const AnimCtx& c, Pose& p) {     // free fall: arms up, legs flail slow
    float w = std::sin(c.secs * 5.0f);
    p.set(J_LSHOULDER, 160 + 8 * w, 0, 25); p.set(J_RSHOULDER, 160 - 8 * w, 0, 25);
    p.set(J_LHIP, 15 + 10 * w, 0, 5); p.set(J_RHIP, 5 - 10 * w, 0, 5);
    p.set(J_LKNEE, 25, 0, 0); p.set(J_RKNEE, 15, 0, 0);
}
inline void sit(const AnimCtx& c, Pose& p) {
    p.set(J_LHIP, 90, 0, 3); p.set(J_RHIP, 90, 0, 3); p.set(J_LKNEE, 90, 0, 0); p.set(J_RKNEE, 90, 0, 0);
    p.set(J_LSHOULDER, 20, 0, 4); p.set(J_RSHOULDER, 20, 0, 4); p.set(J_LELBOW, 30, 0, 0); p.set(J_RELBOW, 30, 0, 0);
    addLife(p, c.secs, 1); p.rootPos.y = -0.95f;
}
inline void toolHold(const AnimCtx& c, Pose& p) {   // classic "holding a tool": right arm straight out
    idle(c, p); p.set(J_RSHOULDER, 90, 0, 0); p.set(J_RELBOW, 0, 0, 0);
}
inline void climb(const AnimCtx& c, Pose& p) {
    float s = std::sin(c.beats * PI);
    p.set(J_LSHOULDER, 150 + 25 * s, 0, 10); p.set(J_RSHOULDER, 150 - 25 * s, 0, 10);
    p.set(J_LHIP, 40 - 35 * s, 0, 5); p.set(J_RHIP, 40 + 35 * s, 0, 5);
    p.set(J_LKNEE, 50 - 30 * s, 0, 0); p.set(J_RKNEE, 50 + 30 * s, 0, 0);
    p.rootPos.y = 0.25f * s;
}

// ---- fighting --------------------------------------------------------------
// Guard base used by all fight clips.
inline Pose guard(float bob) {
    Pose p;
    p.set(J_WAIST, 8, -20, 0); p.set(J_NECK, -6, 18, 0);
    p.set(J_LSHOULDER, 70, 20, 18); p.set(J_LELBOW, 110, 0, 0); p.set(J_LWRIST, 0, 0, 0);
    p.set(J_RSHOULDER, 55, 10, 25); p.set(J_RELBOW, 120, 0, 0);
    p.set(J_LHIP, 22, 0, 10); p.set(J_LKNEE, 30, 0, 0); p.set(J_LANKLE, -8, 0, 0);
    p.set(J_RHIP, -12, 0, 10); p.set(J_RKNEE, 25, 0, 0); p.set(J_RANKLE, 4, 0, 0);
    p.rootPos.y = -0.18f + bob; p.yaw = 20;
    return p;
}
inline void stance(const AnimCtx& c, Pose& p) {  // bouncing fight stance, bounce on beats
    float f = fractf(c.beats);
    p = guard(-0.08f * std::pow(std::sin(f * PI), 2.0f));
}
// Build a strike from the guard: key list relative to the guard pose.
inline Pose strikePose(std::initializer_list<JV> js, float rz = 0, float yaw = 0, float lean = 0, float ry = 0) {
    Pose p = guard(0);
    for (auto& v : js) p.set(v.j, v.f, v.t, v.o);
    p.rootPos.z += rz; p.rootPos.y += ry; p.yaw = yaw; p.lean = lean; return p;
}
// Keys as (beat, ease, pose). Pose list evaluated with looping.
struct SKey { float at; int ease; Pose p; };
inline Pose evalS(const std::vector<SKey>& K, float x, float length) {
    x = x - std::floor(x / length) * length;
    for (size_t i = 0; i + 1 < K.size(); ++i)
        if (x >= K[i].at && x < K[i + 1].at)
            return lerpPose(K[i].p, K[i + 1].p, ease(K[i + 1].ease, (x - K[i].at) / std::max(1e-4f, K[i + 1].at - K[i].at)));
    const SKey& a = K.back(); const SKey& b = K.front();
    float span = length - a.at + b.at;
    float s = (x >= a.at ? x - a.at : x + length - a.at) / std::max(1e-4f, span);
    return lerpPose(a.p, b.p, ease(b.ease, s));
}
// Jab (lead/left hand) - contact on the beat.
inline const Pose& jabPose() { static Pose p = strikePose({ {J_LSHOULDER, 88, 0, 6}, {J_LELBOW, 0, 0, 0}, {J_WAIST, 6, 10, 0}, {J_NECK, -4, 5, 0} }, 0.35f, 0); return p; }
inline const Pose& crossPose() { static Pose p = strikePose({ {J_RSHOULDER, 90, 0, -4}, {J_RELBOW, 0, 0, 0}, {J_WAIST, 10, 40, 0}, {J_NECK, -4, -25, 0}, {J_RHIP, -20, 0, 8}, {J_RKNEE, 20, 0, 0}, {J_RANKLE, 20, 0, 0} }, 0.5f, -10); return p; }
inline const Pose& hookPose() { static Pose p = strikePose({ {J_LSHOULDER, 80, -10, 70}, {J_LELBOW, 85, 0, 0}, {J_WAIST, 6, -35, 0}, {J_NECK, -4, -15, 0} }, 0.3f, 30); return p; }
inline const Pose& upperPose() { static Pose p = strikePose({ {J_RSHOULDER, 165, 0, 0}, {J_RELBOW, 40, 0, 0}, {J_WAIST, -12, 35, 0}, {J_NECK, 10, -15, 0}, {J_LHIP, 5, 0, 6}, {J_RHIP, -10, 0, 6}, {J_LKNEE, 5, 0, 0}, {J_RKNEE, 10, 0, 0}, {J_RANKLE, 25, 0, 0} }, 0.4f, -15, 0, 0.35f); return p; }
inline const Pose& kickPose() { static Pose p = strikePose({ {J_RHIP, 95, 0, 40}, {J_RKNEE, 0, 0, 0}, {J_RANKLE, -20, 0, 0}, {J_LHIP, 0, 0, 5}, {J_LKNEE, 10, 0, 0}, {J_WAIST, -18, 0, 25}, {J_LSHOULDER, 40, 0, 50}, {J_RSHOULDER, 30, 0, 45}, {J_NECK, 8, 0, -15} }, 0.1f, 75); return p; }
inline const Pose& kickChamber() { static Pose p = strikePose({ {J_RHIP, 85, 0, 20}, {J_RKNEE, 110, 0, 0}, {J_LKNEE, 25, 0, 0}, {J_WAIST, -5, 0, 10} }, 0, 55); return p; }
inline const Pose& windup(int side) {   // pull back before a punch with that hand (1 = left)
    static Pose L = strikePose({ {J_LSHOULDER, 35, 0, 30}, {J_LELBOW, 125, 0, 0}, {J_WAIST, 6, -32, 0} }, -0.12f, 35);
    static Pose R = strikePose({ {J_RSHOULDER, 20, 0, 35}, {J_RELBOW, 130, 0, 0}, {J_WAIST, 6, -40, 0}, {J_NECK, -4, 30, 0} }, -0.15f, 45);
    return side == 1 ? L : R;
}

inline void jab(const AnimCtx& c, Pose& p) {      // 1 beat: windup -> contact on the beat -> recoil
    static const std::vector<SKey> K = { {0.0f, E_OUT, jabPose()}, {0.35f, E_INOUT, guard(0)}, {0.75f, E_INOUT, windup(1)} };
    p = evalS(K, c.beats, 1.0f);
}
inline void cross(const AnimCtx& c, Pose& p) {
    static const std::vector<SKey> K = { {0.0f, E_OUT, crossPose()}, {0.4f, E_INOUT, guard(0)}, {0.75f, E_INOUT, windup(-1)} };
    p = evalS(K, c.beats, 1.0f);
}
// The battlegrounds M1 string: L, R, L-hook, heavy kick (knock back) on 4 beats + 4 beats reset.
inline void m1combo(const AnimCtx& c, Pose& p) {
    static const std::vector<SKey> K = {
        {0.0f, E_OUT, jabPose()}, {0.55f, E_INOUT, windup(-1)},
        {1.0f, E_OUT, crossPose()}, {1.55f, E_INOUT, windup(1)},
        {2.0f, E_OUT, hookPose()}, {2.45f, E_INOUT, kickChamber()},
        {3.0f, E_OUT, kickPose()}, {3.5f, E_INOUT, kickPose()},
        {4.2f, E_INOUT, guard(0)}, {5.0f, E_INOUT, guard(-0.08f)}, {6.0f, E_INOUT, guard(0)}, {7.0f, E_INOUT, guard(-0.08f)},
        {7.6f, E_INOUT, windup(1)},
    };
    p = evalS(K, c.beats, 8.0f);
}
inline void uppercut(const AnimCtx& c, Pose& p) {   // 2 beats: dip, rise into the uppercut on beat 0
    static Pose dip = strikePose({ {J_RSHOULDER, 10, 0, 20}, {J_RELBOW, 100, 0, 0}, {J_WAIST, 25, -20, 0}, {J_LKNEE, 70, 0, 0}, {J_RKNEE, 70, 0, 0}, {J_LHIP, 50, 0, 10}, {J_RHIP, 20, 0, 10} }, 0, 35, 0, -0.6f);
    static const std::vector<SKey> K = { {0.0f, E_BACK, upperPose()}, {0.6f, E_INOUT, upperPose()}, {1.2f, E_INOUT, guard(0)}, {1.7f, E_INOUT, dip} };
    p = evalS(K, c.beats, 2.0f);
}
inline void roundhouse(const AnimCtx& c, Pose& p) {
    static const std::vector<SKey> K = { {0.0f, E_OUT, kickPose()}, {0.45f, E_INOUT, kickPose()}, {1.0f, E_INOUT, guard(0)}, {1.6f, E_INOUT, kickChamber()} };
    p = evalS(K, c.beats, 2.0f);
}
inline void frontKick(const AnimCtx& c, Pose& p) {
    static Pose ext = strikePose({ {J_RHIP, 100, 0, 5}, {J_RKNEE, 0, 0, 0}, {J_RANKLE, 10, 0, 0}, {J_WAIST, -15, 0, 0}, {J_LKNEE, 15, 0, 0}, {J_LSHOULDER, 45, 0, 30}, {J_RSHOULDER, -20, 0, 30} }, 0.2f, 5, -6);
    static Pose ch = strikePose({ {J_RHIP, 95, 0, 5}, {J_RKNEE, 115, 0, 0}, {J_LKNEE, 20, 0, 0} }, 0, 10);
    static const std::vector<SKey> K = { {0.0f, E_OUT, ext}, {0.3f, E_IN, ch}, {0.6f, E_INOUT, guard(0)}, {0.85f, E_INOUT, ch} };
    p = evalS(K, c.beats, 1.0f);
}
inline void downslam(const AnimCtx& c, Pose& p) {   // leap up (beat 3) and hammer down on beat 0
    static Pose up = strikePose({ {J_LSHOULDER, 175, 0, 10}, {J_RSHOULDER, 175, 0, 10}, {J_LELBOW, 30, 0, 0}, {J_RELBOW, 30, 0, 0}, {J_WAIST, -15, 0, 0}, {J_LHIP, 40, 0, 6}, {J_RHIP, 10, 0, 6}, {J_LKNEE, 70, 0, 0}, {J_RKNEE, 40, 0, 0} }, 0.3f, 0, -10, 2.4f);
    static Pose slam = strikePose({ {J_LSHOULDER, 60, 0, 5}, {J_RSHOULDER, 60, 0, 5}, {J_LELBOW, 10, 0, 0}, {J_RELBOW, 10, 0, 0}, {J_WAIST, 45, 0, 0}, {J_NECK, -20, 0, 0}, {J_LHIP, 80, 0, 12}, {J_RHIP, -20, 0, 12}, {J_LKNEE, 100, 0, 0}, {J_RKNEE, 80, 0, 0}, {J_LANKLE, -20, 0, 0} }, 0.6f, 0, 10, -0.8f);
    static const std::vector<SKey> K = { {0.0f, E_IN, slam}, {0.8f, E_INOUT, slam}, {1.6f, E_INOUT, guard(0)}, {2.5f, E_INOUT, guard(-0.1f)}, {3.2f, E_OUT, up} };
    p = evalS(K, c.beats, 4.0f);
}
inline void dash(const AnimCtx& c, Pose& p) {   // side dash with afterimage-friendly lean; 2 beats
    static Pose lean = strikePose({ {J_WAIST, 30, 0, 0}, {J_LSHOULDER, -40, 0, 20}, {J_RSHOULDER, -45, 0, 20}, {J_LELBOW, 20, 0, 0}, {J_RELBOW, 20, 0, 0}, {J_LHIP, 30, 0, 5}, {J_RHIP, -30, 0, 5}, {J_LKNEE, 40, 0, 0}, {J_RKNEE, 20, 0, 0} }, 0, 0, 15, -0.2f);
    static const std::vector<SKey> K = { {0.0f, E_OUT, lean}, {0.6f, E_INOUT, lean}, {1.2f, E_INOUT, guard(0)} };
    Pose q = evalS(K, c.beats, 2.0f);
    float f = c.beats - std::floor(c.beats / 2.0f) * 2.0f;
    q.rootPos.z += 4.0f * ease(E_OUT, f / 0.6f) - 4.0f * ease(E_INOUT, (f - 0.6f) / 1.4f);
    p = q;
}
inline void block(const AnimCtx& c, Pose& p) {
    p = guard(-0.05f * std::pow(std::sin(fractf(c.beats) * PI), 2.0f));
    p.set(J_LSHOULDER, 95, 30, 25); p.set(J_LELBOW, 130, 0, 0); p.set(J_RSHOULDER, 95, 30, 25); p.set(J_RELBOW, 130, 0, 0);
    p.set(J_WAIST, 15, -5, 0); p.set(J_NECK, -15, 5, 0); p.yaw = 5;
}
inline void hitReact(const AnimCtx& c, Pose& p) {   // hit lands on the beat: snap back, recover over the beat
    float f = fractf(c.beats);
    Pose h;
    h.set(J_WAIST, -28, 10, 6); h.set(J_NECK, -25, -12, 10);
    h.set(J_LSHOULDER, 40, 0, 45); h.set(J_RSHOULDER, 30, 0, 50); h.set(J_LELBOW, 30, 0, 0); h.set(J_RELBOW, 35, 0, 0);
    h.set(J_LHIP, -10, 0, 6); h.set(J_RHIP, 15, 0, 6); h.set(J_LKNEE, 15, 0, 0); h.set(J_RKNEE, 25, 0, 0);
    h.rootPos = V3(0, -0.1f, -0.6f);
    float k = std::exp(-5.0f * f) * std::cos(f * 9.0f) * (1.0f - ease(E_INOUT, (f - 0.6f) / 0.4f));
    Pose g = guard(0);
    p = lerpPose(g, h, clampf(k, -0.25f, 1.0f));
}
inline void ragdoll(const AnimCtx& c, Pose& p) {   // knocked flying (4 beats) then lying, then 4-beat get-up
    float f = c.beats - std::floor(c.beats / 8.0f) * 8.0f;
    Pose fly; fly.set(J_WAIST, -30, 15, 10); fly.set(J_NECK, -20, 0, 15);
    fly.set(J_LSHOULDER, 150, 0, 60); fly.set(J_RSHOULDER, 120, 0, 70); fly.set(J_LELBOW, 20, 0, 0); fly.set(J_RELBOW, 45, 0, 0);
    fly.set(J_LHIP, 40, 0, 20); fly.set(J_RHIP, 10, 0, 30); fly.set(J_LKNEE, 60, 0, 0); fly.set(J_RKNEE, 20, 0, 0);
    Pose lie = fly; lie.set(J_LSHOULDER, 160, 0, 70); lie.set(J_RSHOULDER, 170, 0, 80); lie.set(J_LHIP, 10, 0, 15); lie.set(J_RHIP, 5, 0, 20); lie.set(J_LKNEE, 15, 0, 0); lie.set(J_RKNEE, 10, 0, 0);
    Pose kneel; kneel.set(J_LHIP, 90, 0, 8); kneel.set(J_LKNEE, 90, 0, 0); kneel.set(J_RHIP, 0, 0, 8); kneel.set(J_RKNEE, 90, 0, 0); kneel.set(J_RANKLE, 40, 0, 0);
    kneel.set(J_WAIST, 25, 0, 0); kneel.set(J_LSHOULDER, 20, 0, 10); kneel.set(J_RSHOULDER, 10, 0, 15);
    if (f < 1.5f) {           // launched: arc up and back while rotating
        float u = f / 1.5f;
        p = lerpPose(guard(0), fly, ease(E_OUT, u * 3));
        p.rootPos = V3(0, 2.2f * std::sin(u * PI) - 0.4f * u, -5.0f * ease(E_OUT, u));
        p.lean = -95.0f * ease(E_INOUT, u);
    } else if (f < 4.5f) {    // bounce and lie
        float u = (f - 1.5f) / 3.0f;
        p = lerpPose(fly, lie, ease(E_OUT, u * 2));
        p.rootPos = V3(0, -2.2f + 0.35f * std::fabs(std::sin(u * PI * 3)) * std::exp(-4 * u), -5.0f - 0.8f * ease(E_OUT, u));
        p.lean = -90.0f;
    } else if (f < 6.5f) {    // get up to a knee
        float u = (f - 4.5f) / 2.0f;
        p = lerpPose(lie, kneel, ease(E_INOUT, u));
        p.rootPos = V3(0, lerp(-2.2f, -0.95f, ease(E_INOUT, u)), -5.8f);
        p.lean = lerp(-90.0f, 0.0f, ease(E_OUT, u));
    } else {                  // stand back into guard
        float u = (f - 6.5f) / 1.5f;
        p = lerpPose(kneel, guard(0), ease(E_INOUT, u));
        p.rootPos = V3(0, lerp(-0.95f, -0.18f, ease(E_INOUT, u)), lerp(-5.8f, 0.0f, ease(E_INOUT, u)));
    }
}
inline void charge(const AnimCtx& c, Pose& p) {   // power-up: fists down, flex, shaking
    float sh = std::sin(c.secs * 55.0f) * 1.2f;
    p.set(J_WAIST, 10, 0, 0); p.set(J_NECK, -12, 0, 0);
    p.set(J_LSHOULDER, 15, 0, 35); p.set(J_LELBOW, 70, 0, 0); p.set(J_RSHOULDER, 15, 0, 35); p.set(J_RELBOW, 70, 0, 0);
    p.set(J_LHIP, 25, 0, 18); p.set(J_RHIP, 25, 0, 18); p.set(J_LKNEE, 45, 0, 0); p.set(J_RKNEE, 45, 0, 0);
    p.rootPos = V3(sh * 0.02f, -0.35f + 0.03f * std::sin(c.beats * 2 * PI), 0);
    p.addj(J_NECK, sh, sh, 0);
}
inline void barrage(const AnimCtx& c, Pose& p) {   // rapid alternating punches, 4 per beat
    float x = c.beats * 4.0f;
    int i = (int)std::floor(x); float f = x - i;
    Pose a = (i & 1) ? crossPose() : jabPose();
    Pose b = (i & 1) ? windup(1) : windup(-1);
    p = lerpPose(a, b, ease(E_INOUT, f));
    p.yaw = 10; p.rootPos.z = 0.3f;
}

// ---- dances / emotes ------------------------------------------------------
inline void danceDefault(const AnimCtx& c, Pose& p) {   // swing both arms side to side, bob; 2 beats
    float s = sinb(c.beats, 2.0f), bob = std::fabs(std::sin(c.beats * PI));
    p.set(J_LSHOULDER, 70 + 20 * s, 0, 25 + 20 * s); p.set(J_RSHOULDER, 70 - 20 * s, 0, 25 - 20 * s);
    p.set(J_LELBOW, 60, 0, 0); p.set(J_RELBOW, 60, 0, 0);
    p.set(J_WAIST, 4, 18 * s, 6 * s); p.set(J_NECK, -4, -10 * s, -6 * s);
    p.set(J_LHIP, 8, 0, 4); p.set(J_RHIP, 8, 0, 4); p.set(J_LKNEE, 16 + 14 * (1 - bob), 0, 0); p.set(J_RKNEE, 16 + 14 * (1 - bob), 0, 0);
    p.rootPos = V3(0.25f * s, -0.12f * (1 - bob), 0);
}
inline void dance2(const AnimCtx& c, Pose& p) {   // hip sway + rolling arms
    float s = sinb(c.beats, 2.0f), r = c.beats * PI;
    p.set(J_LSHOULDER, 60 + 25 * std::sin(r), 0, 30 + 15 * std::cos(r)); p.set(J_RSHOULDER, 60 + 25 * std::sin(r + PI), 0, 30 + 15 * std::cos(r + PI));
    p.set(J_LELBOW, 90, 0, 0); p.set(J_RELBOW, 90, 0, 0);
    p.set(J_WAIST, 0, 10 * s, -12 * s); p.set(J_NECK, 0, 0, 10 * s);
    p.set(J_LHIP, 4, 0, 4 + 6 * s); p.set(J_RHIP, 4, 0, 4 - 6 * s); p.set(J_LKNEE, 10 + 15 * std::max(0.f, s), 0, 0); p.set(J_RKNEE, 10 + 15 * std::max(0.f, -s), 0, 0);
    p.rootPos = V3(0.35f * s, -0.08f, 0); p.roll = 4 * s;
}
inline void danceRobot(const AnimCtx& c, Pose& p) {   // stepped poses on each beat (robot)
    static const std::vector<PKey> K = {
        { 0, E_OUT, { {J_LSHOULDER, 90, 0, 0}, {J_LELBOW, 90, 0, 0}, {J_RSHOULDER, 0, 0, 10}, {J_RELBOW, 90, 0, 0}, {J_NECK, 0, 30, 0}, {J_WAIST, 0, 15, 0} } },
        { 1, E_OUT, { {J_RSHOULDER, 90, 0, 0}, {J_RELBOW, 90, 0, 0}, {J_LSHOULDER, 0, 0, 10}, {J_LELBOW, 90, 0, 0}, {J_NECK, 0, -30, 0}, {J_WAIST, 0, -15, 0} } },
        { 2, E_OUT, { {J_LSHOULDER, 0, 0, 90}, {J_LELBOW, 0, 90, 90}, {J_RSHOULDER, 0, 0, 90}, {J_RELBOW, 0, -90, 90}, {J_NECK, 10, 0, 0}, {J_LKNEE, 20, 0, 0}, {J_RKNEE, 20, 0, 0} }, 0, -0.1f, 0 },
        { 3, E_OUT, { {J_LSHOULDER, 170, 0, 0}, {J_RSHOULDER, 0, 0, 0}, {J_RELBOW, 0, 0, 0}, {J_NECK, -10, 0, 0}, {J_WAIST, 0, 0, 10} } },
    };
    float x = c.beats - std::floor(c.beats / 4.0f) * 4.0f;
    // snap: arrive in the first 25 % of each beat, then hold (robot)
    int i = (int)std::floor(x); float f = x - i;
    Pose a = keyPose(K[(i + 3) % 4]), b = keyPose(K[i % 4]);
    p = lerpPose(a, b, ease(E_OUT, f / 0.22f));
}
inline void floss(const AnimCtx& c, Pose& p) {   // arms swing across behind/in front; hips counter
    float s = std::sin(c.beats * PI);                // full cycle = 2 beats
    float side = s;                                  // arms to one side
    float frontBack = std::cos(c.beats * PI * 2.0f); // in front / behind twice per cycle
    float fb = frontBack > 0 ? 25.0f : -35.0f;
    p.set(J_LSHOULDER, fb, 0, 25 + 25 * side); p.set(J_RSHOULDER, fb, 0, 25 - 25 * side);
    p.set(J_LELBOW, 0, 0, 0); p.set(J_RELBOW, 0, 0, 0);
    p.set(J_WAIST, 0, 0, -10 * side); p.set(J_LHIP, 0, 0, 6 - 10 * side); p.set(J_RHIP, 0, 0, 6 + 10 * side);
    p.rootPos = V3(-0.4f * side, 0, 0); p.roll = -5 * side;
}
inline void hype(const AnimCtx& c, Pose& p) {   // hop on every beat, arms pump overhead alternately
    float f = fractf(c.beats); int i = (int)std::floor(c.beats);
    float hop = std::sin(f * PI);
    int L = (i & 1) == 0;
    p.set(J_LSHOULDER, L ? 160 : 40, 0, 15); p.set(J_LELBOW, L ? 10 : 90, 0, 0);
    p.set(J_RSHOULDER, L ? 40 : 160, 0, 15); p.set(J_RELBOW, L ? 90 : 10, 0, 0);
    p.set(J_LHIP, 20 * hop, 0, 8); p.set(J_RHIP, 20 * hop, 0, 8); p.set(J_LKNEE, 35 * (1 - hop) + 25 * hop, 0, 0); p.set(J_RKNEE, 35 * (1 - hop) + 25 * hop, 0, 0);
    p.set(J_NECK, L ? -15 : 10, 0, L ? 8 : -8); p.set(J_WAIST, -5, L ? 8 : -8, 0);
    p.rootPos.y = 0.9f * hop - 0.25f * (1 - hop);
}
inline void armSwingHop(const AnimCtx& c, Pose& p) {   // swing arms across the body, opposite knee up
    float s = std::sin(c.beats * PI);   // 2-beat cycle
    float k = std::fabs(s);
    p.set(J_LSHOULDER, 40 - 30 * s, 25 * s, 10 + 30 * std::max(0.f, -s)); p.set(J_RSHOULDER, 40 + 30 * s, -25 * s, 10 + 30 * std::max(0.f, s));
    p.set(J_LELBOW, 20, 0, 0); p.set(J_RELBOW, 20, 0, 0);
    p.set(J_LHIP, 45 * std::max(0.f, s), 0, 8); p.set(J_LKNEE, 70 * std::max(0.f, s), 0, 0);
    p.set(J_RHIP, 45 * std::max(0.f, -s), 0, 8); p.set(J_RKNEE, 70 * std::max(0.f, -s), 0, 0);
    p.set(J_WAIST, 5, 20 * s, 0); p.rootPos.y = 0.25f * k;
}
inline void griddy(const AnimCtx& c, Pose& p) {   // heel taps with arms pumping back/forward, travel back-forth
    float s = std::sin(c.beats * PI * 2.0f);   // 1-beat cycle per leg
    int i = (int)std::floor(c.beats); bool L = (i & 1) == 0;
    float f = fractf(c.beats), up = std::sin(f * PI);
    p.set(J_WAIST, 25, 0, 0); p.set(J_NECK, -15, 0, 0);
    p.set(J_LSHOULDER, -30 + 60 * (L ? up : 0), 0, 25); p.set(J_RSHOULDER, -30 + 60 * (L ? 0 : up), 0, 25);
    p.set(J_LELBOW, 80, 0, 0); p.set(J_RELBOW, 80, 0, 0);
    p.set(J_LHIP, L ? 40 * up : 10, 0, 6); p.set(J_LKNEE, L ? 30 * up + 20 : 35, 0, 0); p.set(J_LANKLE, L ? 35 * up : 0, 0, 0);
    p.set(J_RHIP, L ? 10 : 40 * up, 0, 6); p.set(J_RKNEE, L ? 35 : 30 * up + 20, 0, 0); p.set(J_RANKLE, L ? 0 : 35 * up, 0, 0);
    p.rootPos = V3(0, -0.3f + 0.15f * up, 0.5f * std::sin(c.beats * PI / 4.0f)); (void)s;
}
inline void shuffle(const AnimCtx& c, Pose& p) {   // running man / T-step shuffle
    float f = fractf(c.beats * 2.0f); int i = (int)std::floor(c.beats * 2.0f); bool L = (i & 1) == 0;
    float up = std::sin(f * PI);
    p.set(J_LHIP, L ? 60 * up : -10, 0, 6); p.set(J_LKNEE, L ? 80 * up : 5, 0, 0);
    p.set(J_RHIP, L ? -10 : 60 * up, 0, 6); p.set(J_RKNEE, L ? 5 : 80 * up, 0, 0);
    p.set(J_LSHOULDER, 50, 0, 20); p.set(J_LELBOW, 100, 0, 0); p.set(J_RSHOULDER, 50, 0, 20); p.set(J_RELBOW, 100, 0, 0);
    p.set(J_WAIST, 10, 10 * (L ? 1 : -1) * up, 0);
    p.rootPos = V3(0.2f * (L ? up : -up), 0.15f * up - 0.1f, 0);
}
inline void headBop(const AnimCtx& c, Pose& p) {
    float f = fractf(c.beats); float d = std::exp(-6 * f);
    idle(c, p);
    p.addj(J_NECK, 18 * d, 0, 0); p.addj(J_WAIST, 5 * d, 0, 0); p.addj(J_LKNEE, 18 * d, 0, 0); p.addj(J_RKNEE, 18 * d, 0, 0);
    p.addj(J_LHIP, 8 * d, 0, 0); p.addj(J_RHIP, 8 * d, 0, 0);
    p.rootPos.y += -0.12f * d;
    p.set(J_RSHOULDER, 40, 0, 15); p.set(J_RELBOW, 90 + 20 * d, 0, 0);
}
inline void wave(const AnimCtx& c, Pose& p) {
    idle(c, p);
    float s = std::sin(c.beats * PI * 2.0f);
    p.set(J_RSHOULDER, 150, 0, 25); p.set(J_RELBOW, 40 + 25 * s, 0, 0); p.set(J_RWRIST, 0, 0, 20 * s);
    p.set(J_NECK, -4, -8, -6);
}
inline void cheer(const AnimCtx& c, Pose& p) {
    float f = fractf(c.beats); float up = std::sin(f * PI);
    p.set(J_LSHOULDER, 160 + 10 * up, 0, 20); p.set(J_RSHOULDER, 160 + 10 * up, 0, 20); p.set(J_LELBOW, 15, 0, 0); p.set(J_RELBOW, 15, 0, 0);
    p.set(J_NECK, -12, 0, 0); p.set(J_LKNEE, 20 * (1 - up), 0, 0); p.set(J_RKNEE, 20 * (1 - up), 0, 0);
    p.rootPos.y = 0.5f * up - 0.1f;
}
inline void point(const AnimCtx& c, Pose& p) {
    idle(c, p);
    float f = fractf(c.beats); float k = std::exp(-7 * f);
    p.set(J_RSHOULDER, 92 + 6 * k, 0, 0); p.set(J_RELBOW, 0, 0, 0); p.set(J_NECK, -3 + 4 * k, -10, 0); p.set(J_WAIST, 4, -20, 0);
    p.set(J_LSHOULDER, 10, 0, 10); p.set(J_LELBOW, 60, 0, 0);
}
inline void salute(const AnimCtx& c, Pose& p) {
    idle(c, p);
    p.set(J_RSHOULDER, 110, 30, 75); p.set(J_RELBOW, 140, 0, 0); p.set(J_RWRIST, 0, 0, -15);
    p.set(J_LSHOULDER, 0, 0, 3); p.set(J_LELBOW, 0, 0, 0); p.set(J_NECK, -6, 0, 0); p.set(J_WAIST, -3, 0, 0);
}
inline void laugh(const AnimCtx& c, Pose& p) {
    float f = std::sin(c.beats * PI * 4.0f);
    p.set(J_WAIST, 22 + 6 * f, 0, 0); p.set(J_NECK, -20, 0, 0);
    p.set(J_LSHOULDER, 35, 0, 25); p.set(J_LELBOW, 100, 0, 0); p.set(J_RSHOULDER, 35, 0, 25); p.set(J_RELBOW, 100, 0, 0);
    p.set(J_LKNEE, 15, 0, 0); p.set(J_RKNEE, 15, 0, 0); p.rootPos.y = -0.08f + 0.04f * f;
}
inline void tilt(const AnimCtx& c, Pose& p) {   // lean way over to one side, hand on hip
    float s = sinb(c.beats, 4.0f);
    p.set(J_WAIST, 0, 0, -25 * s); p.set(J_NECK, 0, 0, -12 * s);
    p.set(J_LSHOULDER, -10, 0, 30); p.set(J_LELBOW, 100, 30, 0); p.set(J_RSHOULDER, 0, 0, 10 + 30 * std::max(0.f, s));
    p.set(J_LHIP, 0, 0, 8); p.set(J_RHIP, 0, 0, 8); p.roll = 6 * s;
}
inline void shy(const AnimCtx& c, Pose& p) {
    float s = sinb(c.beats, 2.0f);
    p.set(J_WAIST, 10, 10 * s, 0); p.set(J_NECK, 15, -20, 10);
    p.set(J_LSHOULDER, 25, -40, 10); p.set(J_LELBOW, 50, 0, 0); p.set(J_RSHOULDER, 25, 40, 10); p.set(J_RELBOW, 50, 0, 0);
    p.set(J_LHIP, 0, -10, -4); p.set(J_LKNEE, 15, 0, 0); p.set(J_RHIP, 5, 0, 2); p.set(J_RKNEE, 25 + 10 * std::max(0.f, s), 0, 0); p.set(J_RANKLE, 30, 0, 0);
}
inline void stadium(const AnimCtx& c, Pose& p) {   // arms up and wave over the head, side to side
    float s = sinb(c.beats, 2.0f);
    p.set(J_LSHOULDER, 165, 0, 10 + 20 * s); p.set(J_RSHOULDER, 165, 0, 10 - 20 * s); p.set(J_LELBOW, 10, 0, 0); p.set(J_RELBOW, 10, 0, 0);
    p.set(J_WAIST, -5, 0, 12 * s); p.set(J_NECK, -10, 0, 0);
    p.rootPos.x = 0.2f * s;
}
inline void godlike(const AnimCtx& c, Pose& p) {   // float up into a glowing T-pose, slow spin
    float b = c.beats - std::floor(c.beats / 8.0f) * 8.0f;
    float up = ease(E_INOUT, b / 2.0f);
    p.set(J_LSHOULDER, 0, 0, 88 * up); p.set(J_RSHOULDER, 0, 0, 88 * up);
    p.set(J_NECK, -15 * up, 0, 0); p.set(J_WAIST, -8 * up, 0, 0);
    p.set(J_LHIP, -5 * up, 0, 2); p.set(J_RHIP, -5 * up, 0, 2); p.set(J_LANKLE, -30 * up, 0, 0); p.set(J_RANKLE, -30 * up, 0, 0);
    p.rootPos.y = 1.4f * up + 0.15f * std::sin(c.secs * 2) * up;
    p.yaw = 45.0f * b;
}
inline void tpose(const AnimCtx& c, Pose& p) { p.set(J_LSHOULDER, 0, 0, 90); p.set(J_RSHOULDER, 0, 0, 90); (void)c; }

}  // namespace clips

// The library. Index = popup order minus the leading "Pose Sliders Only" item.
struct ClipEntry { ClipInfo info; ClipFn fn; };
inline const std::vector<ClipEntry>& library() {
    using namespace clips;
    static const std::vector<ClipEntry> L = {
        { { "Idle", CAT_MOVE, X_NEUTRAL, 4, false }, idle },
        { { "Idle (Classic R6)", CAT_MOVE, X_NEUTRAL, 4, false }, idleClassic },
        { { "Walk", CAT_MOVE, X_NEUTRAL, 2, true }, walk },
        { { "Run", CAT_MOVE, X_FOCUSED, 2, true }, run },
        { { "Walk (Classic R6 stiff)", CAT_MOVE, X_NEUTRAL, 2, true }, walkClassic },
        { { "Jump", CAT_MOVE, X_HAPPY, 2, false }, jump },
        { { "Fall", CAT_MOVE, X_SURPRISED, 2, false }, fall },
        { { "Sit", CAT_MOVE, X_NEUTRAL, 4, false }, sit },
        { { "Tool Hold", CAT_MOVE, X_NEUTRAL, 4, false }, toolHold },
        { { "Climb", CAT_MOVE, X_FOCUSED, 2, false }, climb },
        { { "Fight Stance", CAT_FIGHT, X_ANGRY, 1, false }, stance },
        { { "Jab", CAT_FIGHT, X_ANGRY, 1, false }, jab },
        { { "Cross", CAT_FIGHT, X_ANGRY, 1, false }, cross },
        { { "M1 Combo (4 hits)", CAT_FIGHT, X_ANGRY, 8, false }, m1combo },
        { { "Uppercut", CAT_FIGHT, X_ANGRY, 2, false }, uppercut },
        { { "Roundhouse Kick", CAT_FIGHT, X_ANGRY, 2, false }, roundhouse },
        { { "Front Kick", CAT_FIGHT, X_ANGRY, 1, false }, frontKick },
        { { "Downslam", CAT_FIGHT, X_ANGRY, 4, false }, downslam },
        { { "Dash", CAT_FIGHT, X_FOCUSED, 2, true }, dash },
        { { "Block", CAT_FIGHT, X_FOCUSED, 1, false }, block },
        { { "Hit Reaction", CAT_FIGHT, X_HURT, 1, false }, hitReact },
        { { "Knockback + Get Up", CAT_FIGHT, X_HURT, 8, false }, ragdoll },
        { { "Charge Up", CAT_FIGHT, X_ANGRY, 2, false }, charge },
        { { "Barrage", CAT_FIGHT, X_ANGRY, 1, false }, barrage },
        { { "Dance (Default)", CAT_DANCE, X_HAPPY, 2, false }, danceDefault },
        { { "Dance 2 (Sway)", CAT_DANCE, X_HAPPY, 2, false }, dance2 },
        { { "Dance 3 (Robot)", CAT_DANCE, X_SMUG, 4, false }, danceRobot },
        { { "Floss", CAT_DANCE, X_HAPPY, 2, false }, floss },
        { { "Hype", CAT_DANCE, X_HAPPY, 2, false }, hype },
        { { "Arm Swing Hop", CAT_DANCE, X_HAPPY, 2, false }, armSwingHop },
        { { "Heel Tap Griddy", CAT_DANCE, X_SMUG, 8, false }, griddy },
        { { "Shuffle", CAT_DANCE, X_HAPPY, 1, false }, shuffle },
        { { "Head Bop", CAT_DANCE, X_SMUG, 1, false }, headBop },
        { { "Wave", CAT_DANCE, X_HAPPY, 1, false }, wave },
        { { "Cheer", CAT_DANCE, X_HAPPY, 1, false }, cheer },
        { { "Point", CAT_DANCE, X_SMUG, 1, false }, point },
        { { "Salute", CAT_DANCE, X_NEUTRAL, 1, false }, salute },
        { { "Laugh", CAT_DANCE, X_HAPPY, 1, false }, laugh },
        { { "Tilt", CAT_DANCE, X_SMUG, 4, false }, tilt },
        { { "Shy", CAT_DANCE, X_SAD, 2, false }, shy },
        { { "Stadium", CAT_DANCE, X_HAPPY, 2, false }, stadium },
        { { "Godlike", CAT_DANCE, X_SMUG, 8, false }, godlike },
        { { "T-Pose", CAT_DANCE, X_NEUTRAL, 1, false }, tpose },
    };
    return L;
}
// Popup: "Pose Sliders Only|<library>|Fight Combo Loop|Dance Mix"
inline int libraryCount() { return (int)library().size(); }
enum { ANIM_SLIDERS = 0 };
inline int animFightLoop() { return libraryCount() + 1; }
inline int animDanceMix() { return libraryCount() + 2; }

// Sequenced "auto" choreography: which clip plays for a given beat block.
inline int findClip(const char* name) { const auto& L = library(); for (int i = 0; i < (int)L.size(); ++i) if (!std::strcmp(L[i].info.name, name)) return i; return 0; }
inline void autoSequence(int mode, float beats, int& clip, float& localBeats, uint32_t seed) {
    if (mode == 0) {   // fight loop: stance 2, M1 combo 8, uppercut 2, roundhouse 2, barrage 2, downslam 4, hit 2, stance 2 = 24
        static const char* seq[] = { "Fight Stance", "M1 Combo (4 hits)", "Uppercut", "Roundhouse Kick", "Barrage", "Downslam", "Hit Reaction", "Dash" };
        static const float lenB[] = { 2, 8, 2, 2, 2, 4, 2, 2 };
        float total = 0; for (float l : lenB) total += l;
        float x = beats - std::floor(beats / total) * total;
        for (int i = 0; i < 8; ++i) { if (x < lenB[i]) { clip = findClip(seq[i]); localBeats = x; return; } x -= lenB[i]; }
        clip = findClip(seq[0]); localBeats = 0; return;
    }
    // dance mix: switch every 8 beats through the popular emotes (seeded order)
    static const char* seq[] = { "Dance (Default)", "Hype", "Floss", "Arm Swing Hop", "Dance 3 (Robot)", "Shuffle", "Heel Tap Griddy", "Dance 2 (Sway)", "Stadium", "Head Bop" };
    long long blk = (long long)std::floor(beats / 8.0f);
    int k = (int)(hash32((uint32_t)blk * 2654435761u + seed) % 10u);
    clip = findClip(seq[k]); localBeats = beats - (float)blk * 8.0f;
}

// ---------------------------------------------------------------- avatar ---
enum Hair {
    H_NONE = 1, H_CLASSIC, H_MESSY, H_SPIKY, H_LONG, H_PONYTAIL, H_TWINTAILS, H_BOB, H_CURLY, H_BUN, H_MOHAWK, H_SWOOP, H_COUNT
};
#define RBX_HAIR_MENU "None (Bald)|Classic Short|Messy Swept|Spiky Anime|Long Straight|Ponytail|Twin Tails|Bob Cut|Curly / Afro|Top Bun|Mohawk|Swoop Bangs"
enum Hat { HT_NONE = 1, HT_CAP, HT_FEDORA, HT_TOPHAT, HT_BEANIE, HT_CROWN, HT_WINGHELM, HT_HEADPHONES, HT_HORNS, HT_HALO, HT_BANDANA, HT_COUNT };
#define RBX_HAT_MENU "None|Baseball Cap|Fedora|Top Hat|Beanie|Crown|Winged Helm|Headphones|Horns|Halo|Headband"
enum FaceAcc { FA_NONE = 1, FA_SHADES, FA_GLASSES, FA_MASK, FA_COUNT };
#define RBX_FACEACC_MENU "None|Shades|Glasses|Face Mask"
enum BackAcc { BA_NONE = 1, BA_SWORD, BA_CAPE, BA_WINGS, BA_COUNT };
#define RBX_BACK_MENU "None|Sword|Cape|Wings"
enum Shirt { SH_NONE = 1, SH_TEE, SH_LONG, SH_HOODIE, SH_JACKET, SH_TANK, SH_SUIT, SH_GI, SH_STRIPE, SH_JERSEY, SH_CHECK, SH_COUNT };
#define RBX_SHIRT_MENU "None (Body Colors)|T-Shirt|Long Sleeve|Hoodie|Open Jacket|Tank Top|Suit + Tie|Martial Arts Gi|Striped Tee|Jersey|Checkered Jacket"
enum Pants { PA_NONE = 1, PA_PANTS, PA_SHORTS, PA_CARGO, PA_SKIRT, PA_TRACK, PA_COUNT };
#define RBX_PANTS_MENU "None (Body Colors)|Pants|Shorts|Cargo Pants|Skirt|Track Pants"
enum Face {
    F_SMILE = 1, F_CHILL, F_SUPERHAPPY, F_MAN, F_WOMAN, F_CHECKIT, F_BEAST, F_EPICGRIN, F_SILLY, F_FRECKLES,
    F_SHINYTEETH, F_ERR, F_WINNING, F_VAMPIRE, F_SKEPTIC, F_SMILEGIRL, F_STITCH, F_ANIME, F_DYNAMIC, F_CUSTOM, F_BLANK, F_COUNT
};
#define RBX_FACE_MENU "Smile|Chill|Super Happy|Man Face|Woman Face|Check It|Beast Mode|Epic Grin|Silly Fun|Freckles|Shiny Teeth|Err...|Winning Smile|Playful Vampire|Skeptic|Smiling Girl|Stitch Face|Anime Eyes|Dynamic (Animated)|Custom Face Layer|Blank"
#define RBX_EXPR_MENU "Auto (from the move)|Neutral|Happy|Angry|Sad|Surprised|Smug|Hurt|Focused"

enum HeadMode { HM_BUILTIN = 0, HM_PICTURE, HM_HIDDEN };
#define RBX_HEADMODE_MENU "Built-in Head|Picture of the Real Head|Hidden (Headless)"
struct RGB { float r = 1, g = 1, b = 1; };
inline RGB rgb8(int r, int g, int b) { return { r / 255.0f, g / 255.0f, b / 255.0f }; }

// Template / texture sampler supplied by the host (AE layer or a decoded PNG).
// u, v in 0..1 of the image (v down). Returns straight rgba.
struct Sampler {
    std::function<void(float, float, float*)> fn;
    bool ok() const { return (bool)fn; }
    void get(float u, float v, float* c) const { fn(u, v, c); }
};

struct Avatar {
    bool r15 = true;
    RGB body[NCS];
    int shirt = SH_TEE, pants = PA_PANTS; RGB shirtCol = rgb8(13, 105, 172), shirtCol2 = rgb8(242, 243, 243), pantsCol = rgb8(39, 70, 45);
    bool shoes = true; RGB shoeCol = rgb8(27, 42, 53);
    float clothShade = 0.6f;
    int hair = H_CLASSIC; RGB hairCol = rgb8(106, 57, 9);
    int hat = HT_NONE; RGB hatCol = rgb8(196, 40, 28), hatCol2 = rgb8(27, 42, 53);
    int faceAcc = FA_NONE, backAcc = BA_NONE; RGB accCol = rgb8(27, 42, 53);
    int face = F_SMILE; RGB eyeCol = rgb8(13, 105, 172);
    int expr = X_AUTO; bool blink = true; float blinkRate = 1.0f;
    float width = 1, height = 1, headScale = 1;
    Sampler shirtTpl, pantsTpl, faceTex;
    int headMode = 0;          // HM_BUILTIN, HM_PICTURE (a render of the real head on a camera-facing card), HM_HIDDEN
    Sampler headTex;           // the real head's picture (Roblox's public item render), straight RGBA
    float headPicSize = 1.6f;  // studs across
    Avatar() {
        body[CS_HEAD] = rgb8(245, 205, 48); body[CS_TORSO] = rgb8(13, 105, 172);
        body[CS_LARM] = body[CS_RARM] = rgb8(245, 205, 48); body[CS_LLEG] = body[CS_RLEG] = rgb8(164, 189, 71);
    }
};

// ------------------------------------------------------------ primitives ---
enum PrimType { PR_BOX = 0, PR_HEAD, PR_ELLIPSOID, PR_RBOX, PR_CONE, PR_TORUS, PR_CYL, PR_BLOB };
enum Mat { MT_PART = 0, MT_HAIR, MT_HAT, MT_HAT2, MT_ACC, MT_SHADE, MT_BLADE, MT_GLOW };
struct Prim {
    int type = PR_BOX;
    M3 R; V3 c; V3 h;              // rotation (local->world), centre, half extents (bounding box)
    float k0 = 0, k1 = 0, k2 = 0;  // shape params (rounding, cone ratio, torus minor radius...)
    int mat = MT_PART; int part = -1; RGB col;
    float rough = 0.6f;
    bool cut = false; V3 cutN; float cutD = 0;   // keep where dot(p, cutN) >= cutD (local space)
    bool hidden = false;   // proxy only (shadows / bounds): the part is drawn by its mesh
    // screen bbox (filled by the renderer)
    int sx0 = 0, sy0 = 0, sx1 = -1, sy1 = -1;
};

struct PartXf { M3 R; V3 c; V3 pivot; bool valid = false; };

// Forward kinematics. Fills world transforms for every rig part.
inline void solve(const Rig& rig, const Pose& pose, const Avatar& av, std::vector<PartXf>& out, V3 rootOffset) {
    out.assign(NPARTS, PartXf());
    const V3 S(av.width, av.height, av.width);
    M3 rootR = rotY(rad(pose.yaw)) * rotX(rad(pose.lean)) * rotZ(rad(-pose.roll));
    V3 rootP = mul(rig.rootPos, S) + pose.rootPos + rootOffset;
    std::vector<PartXf> byIdx(rig.parts.size());
    for (size_t i = 0; i < rig.parts.size(); ++i) {
        const PartDef& d = rig.parts[i];
        PartXf x;
        if (d.parent < 0) {
            x.R = rootR;
            if (!rig.r15) x.R = x.R * jointRot(J_WAIST, pose.j[J_WAIST][0], pose.j[J_WAIST][1], pose.j[J_WAIST][2]);
            x.c = rootP; x.pivot = rootP;
        } else {
            const PartXf& p = byIdx[d.parent];
            V3 pv = mul(d.pivot, S);
            if (d.head) pv.y += (av.headScale - 1.0f) * 0.0f;
            x.pivot = p.c + p.R.apply(pv);
            M3 jr = d.joint >= 0 ? jointRot(d.joint, pose.j[d.joint][0], pose.j[d.joint][1], pose.j[d.joint][2]) : M3();
            x.R = p.R * jr;
            V3 ctr = mul(d.center, S);
            if (d.head) ctr = ctr * av.headScale;
            x.c = x.pivot + x.R.apply(ctr);
        }
        x.valid = true; byIdx[i] = x; out[d.id] = x;
    }
}

// ----------------------------------------------------------------- faces ---
// 2D drawing in face space: x right (viewer's), y up, |x|,|y| <= 1 over the head front.
struct Ink { float r = 0, g = 0, b = 0, a = 0; };
inline void over(Ink& d, float r, float g, float b, float a) {
    a = sat(a); d.r = d.r * (1 - a) + r * a; d.g = d.g * (1 - a) + g * a; d.b = d.b * (1 - a) + b * a; d.a = d.a + a * (1 - d.a);
}
inline float cov(float sd, float px) { return sat(0.5f - sd / std::max(1e-4f, px)); }
inline float sdEll(float x, float y, float cx, float cy, float rx, float ry) {
    float dx = (x - cx) / rx, dy = (y - cy) / ry; float k = std::sqrt(dx * dx + dy * dy);
    return (k - 1.0f) * std::min(rx, ry);
}
inline float sdSeg(float x, float y, float ax, float ay, float bx, float by) {
    float px = x - ax, py = y - ay, vx = bx - ax, vy = by - ay;
    float h = sat((px * vx + py * vy) / std::max(1e-8f, vx * vx + vy * vy));
    float dx = px - vx * h, dy = py - vy * h; return std::sqrt(dx * dx + dy * dy);
}
// Quadratic curve a -> b with control c, as polyline distance.
inline float sdQuad(float x, float y, float ax, float ay, float cx, float cy, float bx, float by) {
    float best = 1e9f, px = ax, py = ay;
    for (int i = 1; i <= 12; ++i) {
        float t = i / 12.0f, u = 1 - t;
        float qx = u * u * ax + 2 * u * t * cx + t * t * bx, qy = u * u * ay + 2 * u * t * cy + t * t * by;
        best = std::min(best, sdSeg(x, y, px, py, qx, qy)); px = qx; py = qy;
    }
    return best;
}
// Region under a quadratic "smile" curve: inside if y between top line and curve.
inline float sdMouthOpen(float x, float y, float cx, float cy, float w, float topBend, float depth) {
    // top edge: y = cy + topBend*(1 - (dx/w)^2) ... closed shape between top edge and lower bowl
    // (outside the width: combine the side gap with the vertical distance, else a ~50% ink line runs
    //  down the whole head at x = +-w -- the "seam" the extreme test caught on every open-mouth face)
    float dxr = (x - cx) / w, side = (std::fabs(dxr) - 1.0f) * w;
    float dx = std::max(-1.0f, std::min(1.0f, dxr));
    float top = cy + topBend * (dx * dx);
    float bot = cy - depth * (1 - dx * dx) + topBend * dx * dx;
    float d1 = y - top, d2 = bot - y;
    float dv = std::max(d1, d2);
    if (side > 0) return dv > 0 ? std::sqrt(side * side + dv * dv) : side;
    return dv;
}

struct FaceState { float open = 1.0f; int expr = X_NEUTRAL; float talk = 0; float look = 0;
    bool forced = false; };   // forced: the user picked the expression (classic static decals then follow it too)

// Eyes: classic oval eyes with blink and expression brows.
inline void drawOvalEyes(Ink& k, float x, float y, float px, const FaceState& s, float sep, float ey, float rx, float ry) {
    for (int e = -1; e <= 1; e += 2) {
        float cx = e * sep, open = std::max(0.08f, s.open);
        if (s.expr == X_HURT) {   // > <
            float d = std::min(sdSeg(x, y, cx - e * rx * 1.4f, ey + ry * 0.7f, cx + e * rx * 0.9f, ey), sdSeg(x, y, cx + e * rx * 0.9f, ey, cx - e * rx * 1.4f, ey - ry * 0.7f));
            over(k, 0, 0, 0, cov(d - rx * 0.32f, px)); continue;
        }
        if (s.expr == X_HAPPY && s.open > 0.5f) {   // ^ ^
            float d = sdQuad(x, y, cx - rx * 1.4f, ey - ry * 0.3f, cx, ey + ry * 1.3f, cx + rx * 1.4f, ey - ry * 0.3f);
            over(k, 0, 0, 0, cov(d - rx * 0.33f, px)); continue;
        }
        float r2 = ry * open * (s.expr == X_SURPRISED ? 1.25f : 1.0f);
        float d = sdEll(x, y, cx + s.look * rx * 0.5f, ey, rx * (s.expr == X_SURPRISED ? 1.2f : 1.0f), std::max(r2, rx * 0.25f));
        if (open < 0.2f) d = sdSeg(x, y, cx - rx * 1.2f, ey, cx + rx * 1.2f, ey) - rx * 0.25f;
        over(k, 0, 0, 0, cov(d, px));
    }
}
inline void drawBrows(Ink& k, float x, float y, float px, int expr, float sep, float by, float w, float th) {
    float tilt = 0, lift = 0;
    switch (expr) { case X_ANGRY: tilt = -0.11f; lift = -0.03f; break; case X_SAD: tilt = 0.09f; lift = 0.02f; break;
        case X_SURPRISED: lift = 0.09f; break; case X_FOCUSED: tilt = -0.06f; break; case X_SMUG: tilt = 0.0f; break; default: return; }
    for (int e = -1; e <= 1; e += 2) {
        float cx = e * sep;
        float inY = by + lift + tilt, outY = by + lift - tilt * 0.2f;
        float d = sdSeg(x, y, cx - e * w * -0.0f - e * w, outY, cx + e * 0.0f - e * -w * 0.0f, inY) ;
        d = sdSeg(x, y, cx + e * w, outY, cx - e * w * 0.6f, inY);
        over(k, 0, 0, 0, cov(d - th, px));
    }
}
inline void drawMouth(Ink& k, float x, float y, float px, int expr, float cy, float w, float th, float talk) {
    if (talk > 0.05f || expr == X_SURPRISED) {
        float r = 0.06f + 0.1f * std::max(talk, expr == X_SURPRISED ? 0.7f : 0.0f);
        over(k, 0, 0, 0, cov(sdEll(x, y, 0, cy - 0.02f, w * 0.45f, r), px));
        over(k, 0.85f, 0.25f, 0.3f, cov(sdEll(x, y, 0, cy - 0.02f - r * 0.5f, w * 0.3f, r * 0.4f), px) * (r > 0.1f ? 1.0f : 0.0f));
        return;
    }
    float bend = 0.1f;
    switch (expr) { case X_HAPPY: bend = 0.16f; break; case X_ANGRY: bend = -0.05f; break; case X_SAD: bend = -0.1f; break; case X_SMUG: bend = 0.06f; break; case X_HURT: bend = -0.08f; break; case X_FOCUSED: bend = 0.0f; break; default: break; }
    if (expr == X_SMUG) { float d = sdQuad(x, y, -w * 0.6f, cy + 0.02f, w * 0.1f, cy - 0.06f, w, cy + 0.08f); over(k, 0, 0, 0, cov(d - th, px)); return; }
    if (expr == X_HAPPY) {   // open grin
        float d = sdMouthOpen(x, y, 0, cy + 0.05f, w, 0.06f, 0.2f);
        over(k, 0, 0, 0, cov(d, px));
        over(k, 0.85f, 0.25f, 0.3f, cov(sdEll(x, y, 0, cy - 0.12f, w * 0.4f, 0.06f), px) * cov(d, px));
        return;
    }
    float d = sdQuad(x, y, -w, cy + bend, 0, cy - bend, w, cy + bend);
    over(k, 0, 0, 0, cov(d - th, px));
}

// The decal faces. Original line drawings in the spirit of the classic catalog.
inline bool forcedMood(const FaceState& s) { return s.forced && s.expr != X_NEUTRAL && s.expr != X_HAPPY && s.expr != X_SMUG && s.expr != X_AUTO; }
inline Ink drawFace(int face, float x, float y, float px, const FaceState& s, const Avatar& av) {
    Ink k;
    const int ex = s.expr;
    switch (face) {
    case F_SMILE: default:
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.16f, 0.055f, 0.11f);
        drawBrows(k, x, y, px, ex, 0.2f, 0.36f, 0.09f, 0.02f);
        drawMouth(k, x, y, px, ex == X_NEUTRAL ? X_NEUTRAL : ex, -0.2f, 0.27f, 0.025f, s.talk);
        if (ex == X_NEUTRAL && s.talk < 0.05f) { /* the classic smile */ }
        break;
    case F_CHILL: {
        FaceState t = s; t.open = std::min(s.open, 0.55f);
        drawOvalEyes(k, x, y, px, t, 0.2f, 0.12f, 0.06f, 0.1f);
        for (int e = -1; e <= 1; e += 2) over(k, 0, 0, 0, cov(sdSeg(x, y, e * 0.2f - 0.09f, 0.19f, e * 0.2f + 0.09f, 0.19f) - 0.02f, px));
        float d = sdQuad(x, y, -0.18f, -0.2f, 0.05f, -0.26f, 0.24f, -0.15f); over(k, 0, 0, 0, cov(d - 0.024f, px));
    } break;
    case F_SUPERHAPPY: {
        FaceState t = s; if (t.expr == X_NEUTRAL || t.expr == X_AUTO) t.expr = X_HAPPY;
        drawOvalEyes(k, x, y, px, t, 0.22f, 0.18f, 0.06f, 0.1f);
        float d = sdMouthOpen(x, y, 0, -0.08f, 0.36f, 0.05f, 0.3f);
        over(k, 0, 0, 0, cov(d, px));
        over(k, 1, 1, 1, cov(std::max(d, -(y - (-0.12f))), px) * cov(-d, px));   // teeth band
        over(k, 0.9f, 0.3f, 0.35f, cov(sdEll(x, y, 0, -0.3f, 0.15f, 0.06f), px) * cov(d, px));
    } break;
    case F_MAN: {
        for (int e = -1; e <= 1; e += 2) {
            over(k, 0, 0, 0, cov(sdSeg(x, y, e * 0.1f, 0.3f + (ex == X_ANGRY ? -0.04f : 0), e * 0.32f, 0.33f) - 0.035f, px));
            float o = std::max(0.15f, s.open);
            over(k, 1, 1, 1, cov(sdEll(x, y, e * 0.21f, 0.15f, 0.07f, 0.05f * o), px));
            over(k, 0, 0, 0, cov(sdEll(x, y, e * 0.21f + s.look * 0.02f, 0.15f, 0.035f, 0.045f * o), px));
        }
        over(k, 0, 0, 0, cov(sdQuad(x, y, -0.03f, 0.05f, 0.02f, -0.05f, 0.05f, -0.02f) - 0.012f, px) * 0.6f);
        drawMouth(k, x, y, px, ex == X_NEUTRAL ? X_SMUG : ex, -0.22f, 0.18f, 0.022f, s.talk);
    } break;
    case F_WOMAN: case F_SMILEGIRL: {
        bool girl = face == F_SMILEGIRL;
        for (int e = -1; e <= 1; e += 2) {
            float o = std::max(0.1f, s.open), cx = e * 0.2f, ey = 0.14f;
            float ry = (girl ? 0.11f : 0.085f) * o;
            over(k, 0, 0, 0, cov(sdEll(x, y, cx, ey, girl ? 0.075f : 0.06f, ry), px));
            if (girl && o > 0.4f) over(k, 1, 1, 1, cov(sdEll(x, y, cx + 0.025f, ey + 0.04f, 0.022f, 0.025f), px));
            for (int l = 0; l < 3; ++l) {   // lashes
                float ax = cx + e * (0.04f + l * 0.025f), ay = ey + ry * 0.8f;
                over(k, 0, 0, 0, cov(sdSeg(x, y, ax, ay, ax + e * 0.04f, ay + 0.04f) - 0.01f, px));
            }
        }
        if (girl) for (int e = -1; e <= 1; e += 2) over(k, 1.0f, 0.45f, 0.55f, 0.35f * cov(sdEll(x, y, e * 0.32f, -0.05f, 0.09f, 0.05f), px));
        if (!girl && s.forced && ex != X_NEUTRAL) { drawBrows(k, x, y, px, ex, 0.2f, 0.31f, 0.08f, 0.018f); drawMouth(k, x, y, px, ex, -0.21f, 0.13f, 0.02f, s.talk); break; }
        if (girl) drawMouth(k, x, y, px, ex == X_NEUTRAL ? X_NEUTRAL : ex, -0.2f, 0.12f, 0.02f, s.talk);
        else { over(k, 0.8f, 0.1f, 0.15f, cov(sdEll(x, y, 0, -0.22f, 0.11f, 0.045f), px)); over(k, 0.5f, 0.05f, 0.1f, cov(sdSeg(x, y, -0.1f, -0.22f, 0.1f, -0.22f) - 0.006f, px)); }
    } break;
    case F_CHECKIT: {
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.15f, 0.05f, 0.1f);
        over(k, 0, 0, 0, cov(sdQuad(x, y, -0.3f, 0.32f, -0.2f, 0.42f, -0.1f, 0.33f) - 0.022f, px));
        over(k, 0, 0, 0, cov(sdSeg(x, y, 0.1f, 0.3f, 0.3f, 0.3f) - 0.022f, px));
        float d = sdQuad(x, y, -0.15f, -0.2f, 0.08f, -0.3f, 0.26f, -0.12f); over(k, 0, 0, 0, cov(d - 0.025f, px));
        over(k, 0, 0, 0, cov(sdSeg(x, y, 0.27f, -0.09f, 0.3f, -0.16f) - 0.015f, px));
    } break;
    case F_BEAST: {
        for (int e = -1; e <= 1; e += 2) {
            over(k, 0, 0, 0, cov(sdSeg(x, y, e * 0.08f, 0.22f, e * 0.34f, 0.36f) - 0.04f, px));
            float o = std::max(0.12f, s.open);
            float d = std::max(sdEll(x, y, e * 0.21f, 0.13f, 0.09f, 0.06f * o), (y - 0.13f) - (e * (x - e * 0.21f)) * -0.4f - 0.0f);
            over(k, 0.85f, 0.05f, 0.05f, cov(d, px));
        }
        float d = sdMouthOpen(x, y, 0, -0.15f, 0.3f, -0.04f, 0.15f);
        over(k, 0, 0, 0, cov(d, px));
        for (int t = -3; t <= 3; ++t) over(k, 1, 1, 1, cov(std::max(sdSeg(x, y, t * 0.08f, -0.14f, t * 0.08f, -0.3f) - 0.03f, d), px));
    } break;
    case F_EPICGRIN: {
        over(k, 0, 0, 0, cov(sdQuad(x, y, -0.33f, 0.28f, -0.2f, 0.36f, -0.06f, 0.3f) - 0.022f, px));
        over(k, 0, 0, 0, cov(sdQuad(x, y, 0.06f, 0.32f, 0.2f, 0.38f, 0.33f, 0.31f) - 0.022f, px));
        float o = std::max(0.12f, s.open);
        over(k, 1, 1, 1, cov(sdEll(x, y, -0.2f, 0.15f, 0.1f, 0.07f * o), px)); over(k, 0, 0, 0, cov(std::fabs(sdEll(x, y, -0.2f, 0.15f, 0.1f, 0.07f * o)) - 0.012f, px));
        over(k, 0, 0, 0, cov(sdEll(x, y, -0.17f, 0.15f, 0.03f, 0.035f * o), px));
        over(k, 1, 1, 1, cov(sdEll(x, y, 0.2f, 0.17f, 0.11f, 0.09f * o), px)); over(k, 0, 0, 0, cov(std::fabs(sdEll(x, y, 0.2f, 0.17f, 0.11f, 0.09f * o)) - 0.012f, px));
        over(k, 0, 0, 0, cov(sdEll(x, y, 0.22f, 0.15f, 0.035f, 0.04f * o), px));
        if (forcedMood(s)) { drawMouth(k, x, y, px, ex, -0.2f, 0.3f, 0.026f, s.talk); break; }
        float d = sdMouthOpen(x, y, 0, -0.1f, 0.42f, 0.1f, 0.22f);
        over(k, 0, 0, 0, cov(d, px));
        over(k, 1, 1, 1, cov(std::max(d + 0.02f, -(y + 0.09f - 0.1f * ((x / 0.42f) * (x / 0.42f))) + 0.0f), px) * cov(-d - 0.015f, px));
        for (int t = -4; t <= 4; ++t) over(k, 0, 0, 0, cov(std::max(sdSeg(x, y, t * 0.08f, -0.05f, t * 0.08f, -0.35f) - 0.006f, d + 0.015f), px));
    } break;
    case F_SILLY: {
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.15f, 0.055f, 0.1f);
        float d = sdQuad(x, y, -0.25f, -0.13f, 0, -0.3f, 0.25f, -0.13f); over(k, 0, 0, 0, cov(d - 0.025f, px));
        over(k, 0.92f, 0.35f, 0.42f, cov(sdEll(x, y, 0.06f, -0.3f, 0.09f, 0.11f), px) * cov(-(y + 0.21f) + 0.0f, px) );
        over(k, 0.6f, 0.15f, 0.2f, cov(sdSeg(x, y, 0.06f, -0.24f, 0.06f, -0.34f) - 0.008f, px) * cov(-(y + 0.21f), px));
    } break;
    case F_FRECKLES: {
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.16f, 0.05f, 0.1f);
        drawBrows(k, x, y, px, ex, 0.2f, 0.34f, 0.09f, 0.02f);
        drawMouth(k, x, y, px, ex, -0.2f, 0.24f, 0.024f, s.talk);
        for (int e = -1; e <= 1; e += 2) for (int i = 0; i < 5; ++i) {
            float fx = e * (0.27f + 0.05f * (i % 3)), fy = -0.02f - 0.04f * (i / 2) + 0.02f * (i & 1);
            over(k, 0.55f, 0.3f, 0.15f, 0.8f * cov(sdEll(x, y, fx, fy, 0.014f, 0.014f), px));
        }
    } break;
    case F_SHINYTEETH: {
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.17f, 0.05f, 0.1f);
        float d = sdMouthOpen(x, y, 0, -0.1f, 0.33f, 0.07f, 0.17f);
        over(k, 0, 0, 0, cov(d, px)); over(k, 1, 1, 1, cov(d + 0.025f, px));
        over(k, 0.5f, 0.5f, 0.5f, cov(std::max(sdSeg(x, y, -0.33f, -0.13f, 0.33f, -0.13f) - 0.006f, d), px));
        float sx = 0.27f, sy = 0.0f; float sd = std::min(sdSeg(x, y, sx - 0.06f, sy, sx + 0.06f, sy), sdSeg(x, y, sx, sy - 0.06f, sx, sy + 0.06f)) - 0.01f;
        over(k, 1, 1, 0.8f, cov(sd, px));
    } break;
    case F_ERR: {
        FaceState t = s; drawOvalEyes(k, x, y, px, t, 0.2f, 0.15f, 0.06f, 0.08f);
        drawBrows(k, x, y, px, X_SAD, 0.2f, 0.32f, 0.09f, 0.02f);
        float d = 1e9f; for (int i = 0; i < 6; ++i) d = std::min(d, sdSeg(x, y, -0.18f + i * 0.06f, -0.2f + ((i & 1) ? 0.03f : -0.03f), -0.12f + i * 0.06f, -0.2f + ((i & 1) ? -0.03f : 0.03f)));
        over(k, 0, 0, 0, cov(d - 0.02f, px));
        over(k, 0.5f, 0.8f, 1.0f, cov(std::min(sdEll(x, y, 0.36f, 0.25f, 0.04f, 0.055f), sdSeg(x, y, 0.36f, 0.33f, 0.36f, 0.28f) - 0.012f), px));
    } break;
    case F_WINNING: {
        for (int e = -1; e <= 1; e += 2) over(k, 0, 0, 0, cov(sdQuad(x, y, e * 0.12f, 0.15f, e * 0.21f, 0.23f * std::max(0.2f, s.open) + 0.05f, e * 0.3f, 0.15f) - 0.028f, px));
        if (forcedMood(s)) { drawBrows(k, x, y, px, ex, 0.21f, 0.36f, 0.09f, 0.022f); drawMouth(k, x, y, px, ex, -0.2f, 0.27f, 0.026f, s.talk); break; }
        float d = sdMouthOpen(x, y, 0, -0.1f, 0.35f, 0.08f, 0.15f);
        over(k, 0, 0, 0, cov(d, px)); over(k, 1, 1, 1, cov(std::max(d + 0.02f, -(y + 0.13f)), px));
    } break;
    case F_VAMPIRE: {
        FaceState t = s; drawOvalEyes(k, x, y, px, t, 0.2f, 0.16f, 0.05f, 0.1f);
        float d = sdQuad(x, y, -0.25f, -0.13f, 0, -0.27f, 0.25f, -0.13f); over(k, 0, 0, 0, cov(d - 0.025f, px));
        for (int e = -1; e <= 1; e += 2) {
            float fx = e * 0.1f; float td = std::max(std::fabs(x - fx) - 0.035f * sat((y + 0.18f) / -0.08f + 1.0f), std::max(y + 0.19f, -(y + 0.3f)));
            over(k, 1, 1, 1, cov(td, px));
        }
    } break;
    case F_SKEPTIC: {
        drawOvalEyes(k, x, y, px, s, 0.2f, 0.15f, 0.05f, 0.09f);
        over(k, 0, 0, 0, cov(sdSeg(x, y, -0.3f, 0.3f, -0.1f, 0.28f) - 0.02f, px));
        over(k, 0, 0, 0, cov(sdQuad(x, y, 0.1f, 0.3f, 0.2f, 0.42f, 0.3f, 0.36f) - 0.02f, px));
        over(k, 0, 0, 0, cov(sdSeg(x, y, -0.18f, -0.18f, 0.2f, -0.23f) - 0.022f, px));
    } break;
    case F_STITCH: {
        for (int e = -1; e <= 1; e += 2) {
            if (e < 0) { float d = std::min(sdSeg(x, y, -0.28f, 0.08f, -0.14f, 0.22f), sdSeg(x, y, -0.28f, 0.22f, -0.14f, 0.08f)); over(k, 0, 0, 0, cov(d - 0.022f, px)); }
            else drawOvalEyes(k, x - 0.4f, y, px, s, 0.2f, 0.15f, 0.06f, 0.1f * 0.9f);
        }
        over(k, 0, 0, 0, cov(sdSeg(x, y, -0.25f, -0.2f, 0.25f, -0.2f) - 0.018f, px));
        for (int i = -3; i <= 3; ++i) over(k, 0, 0, 0, cov(sdSeg(x, y, i * 0.07f, -0.15f, i * 0.07f, -0.25f) - 0.012f, px));
    } break;
    case F_ANIME: {
        for (int e = -1; e <= 1; e += 2) {
            float o = std::max(0.08f, s.open), cx = e * 0.21f, ey = 0.1f;
            float rx = 0.095f, ry = 0.15f * o;
            if (s.expr == X_HAPPY && s.open > 0.5f) { over(k, 0, 0, 0, cov(sdQuad(x, y, cx - 0.1f, ey - 0.02f, cx, ey + 0.12f, cx + 0.1f, ey - 0.02f) - 0.025f, px)); continue; }
            if (o < 0.2f) { over(k, 0, 0, 0, cov(sdQuad(x, y, cx - 0.1f, ey, cx, ey - 0.04f, cx + 0.1f, ey) - 0.022f, px)); continue; }
            float de = sdEll(x, y, cx, ey, rx, ry);
            over(k, 1, 1, 1, cov(de, px));
            float di = sdEll(x, y, cx + s.look * 0.02f, ey - 0.015f, rx * 0.78f, ry * 0.85f);
            float g = sat((y - (ey - ry)) / (2 * ry));
            over(k, av.eyeCol.r * (0.5f + 0.6f * (1 - g)), av.eyeCol.g * (0.5f + 0.6f * (1 - g)), av.eyeCol.b * (0.5f + 0.6f * (1 - g)), cov(di, px) * cov(de, px));
            over(k, 0.02f, 0.02f, 0.05f, cov(sdEll(x, y, cx + s.look * 0.02f, ey - 0.02f, rx * 0.38f, ry * 0.45f), px) * cov(de, px));
            over(k, 1, 1, 1, cov(sdEll(x, y, cx + 0.03f, ey + ry * 0.4f, 0.025f, 0.035f * o), px));
            // upper lid / lash line hugging the top of the eye (was capped at 50% ink and floated above it: read as a 2nd brow)
            over(k, 0, 0, 0, cov(sdQuad(x, y, cx - e * 0.11f, ey + ry * 0.55f, cx, ey + ry * 1.12f, cx + e * 0.115f, ey + ry * 0.75f) - 0.016f, px));
            drawBrows(k, x, y, px, ex, 0.21f, 0.36f, 0.1f, 0.016f);
        }
        drawMouth(k, x, y, px, ex, -0.24f, 0.1f, 0.016f, s.talk);
    } break;
    case F_DYNAMIC: {
        for (int e = -1; e <= 1; e += 2) {
            float o = std::max(0.06f, s.open) * (ex == X_SURPRISED ? 1.2f : (ex == X_ANGRY || ex == X_FOCUSED ? 0.7f : 1.0f));
            float cx = e * 0.2f, ey = 0.13f;
            float de = sdEll(x, y, cx, ey, 0.085f, 0.1f * o);
            if (ex == X_ANGRY || ex == X_FOCUSED) de = std::max(de, (y - ey) - (-e * (x - cx)) * 0.5f - 0.03f);
            if (ex == X_SAD) de = std::max(de, (y - ey) - (e * (x - cx)) * 0.5f - 0.04f);
            if (ex == X_HAPPY && s.open > 0.5f) { over(k, 0, 0, 0, cov(sdQuad(x, y, cx - 0.09f, ey - 0.03f, cx, ey + 0.1f, cx + 0.09f, ey - 0.03f) - 0.025f, px)); continue; }
            if (ex == X_HURT) { float d = std::min(sdSeg(x, y, cx - e * 0.1f, ey + 0.06f, cx + e * 0.06f, ey), sdSeg(x, y, cx + e * 0.06f, ey, cx - e * 0.1f, ey - 0.06f)); over(k, 0, 0, 0, cov(d - 0.022f, px)); continue; }
            over(k, 1, 1, 1, cov(de, px));
            over(k, 0, 0, 0, cov(std::fabs(de) - 0.008f, px));
            over(k, 0.05f, 0.05f, 0.05f, cov(sdEll(x, y, cx + s.look * 0.04f, ey - 0.005f, 0.04f, 0.05f), px) * cov(de, px));
            over(k, 1, 1, 1, cov(sdEll(x, y, cx + s.look * 0.04f + 0.015f, ey + 0.02f, 0.012f, 0.015f), px) * cov(de, px));
        }
        drawBrows(k, x, y, px, ex == X_NEUTRAL || ex == X_HAPPY ? X_SMUG : ex, 0.2f, 0.33f, 0.09f, 0.022f);
        drawMouth(k, x, y, px, ex, -0.22f, 0.2f, 0.022f, s.talk);
    } break;
    case F_CUSTOM: {
        if (av.faceTex.ok()) {
            float c[4]; av.faceTex.get(sat((x + 1) * 0.5f), sat((1 - y) * 0.5f), c);
            over(k, c[0], c[1], c[2], c[3]);
        }
    } break;
    case F_BLANK: break;
    }
    return k;
}

// ------------------------------------------------------ accessories (hair) ---
// Primitives are created in head space (head centre = origin, head radius ~0.625
// at scale 1), then transformed with the head.
struct AccBuilder {
    std::vector<Prim>& out; M3 R; V3 c; float s;   // head transform and scale
    void addCut(int type, V3 pos, V3 half, M3 rot, int mat, RGB col, V3 n, float d, float k0 = 0) {
        add(type, pos, half, rot, mat, col, k0); Prim& p = out.back(); p.cut = true; p.cutN = norm(n); p.cutD = d * s;
    }
    void add(int type, V3 pos, V3 half, M3 rot, int mat, RGB col, float k0 = 0, float k1 = 0, float k2 = 0) {
        Prim p; p.type = type; p.R = R * rot; p.c = c + R.apply(pos * s); p.h = half * s; p.k0 = k0 * s; p.k1 = k1; p.k2 = k2 * s;
        p.mat = mat; p.col = col; p.rough = mat == MT_HAIR ? 0.75f : 0.5f; out.push_back(p);
    }
};
// Secondary motion for dangling accessories: lag angles (deg) about X (back/forth) and Z (side).
struct Dangle { float swingX = 0, swingZ = 0; };

inline void buildHair(AccBuilder& B, const Avatar& av, const Dangle& dg) {
    const RGB hc = av.hairCol; M3 I;
    auto capTop = [&](float puff) {   // a hair cap hugging the top/back of the head
        // a shell slightly larger than the head, cut by a hairline that sits on the forehead and drops at the back
        // shells only ~0.03 proud of the head: a wider shell showed its dark hollow beside the face as a gap
        B.addCut(PR_RBOX, V3(0, 0.07f + puff * 0.5f, -0.03f), V3(0.655f + puff, 0.62f + puff * 0.5f, 0.66f + puff), I, MT_HAIR, hc, V3(0, 1, -0.55f), 0.16f, 0.3f);
        B.addCut(PR_RBOX, V3(0, -0.05f, -0.06f), V3(0.65f + puff, 0.5f, 0.64f + puff), I, MT_HAIR, hc, V3(0, 0.25f, -1.0f), 0.32f, 0.25f);
    };
    M3 swing = rotX(rad(dg.swingX)) * rotZ(rad(dg.swingZ));
    switch (av.hair) {
    case H_CLASSIC:
        capTop(0.02f);
        // a swept fringe sitting ON the forehead (not buried in it) and short sideburns flush with the head sides
        B.add(PR_RBOX, V3(0.06f, 0.47f, 0.5f), V3(0.6f, 0.12f, 0.15f), rotZ(rad(-6)) * rotX(rad(-32)), MT_HAIR, hc, 0.1f);
        B.add(PR_RBOX, V3(0.615f, 0.16f, 0.1f), V3(0.055f, 0.2f, 0.19f), I, MT_HAIR, hc, 0.035f);   // seated into the head side: no gap
        B.add(PR_RBOX, V3(-0.615f, 0.16f, 0.1f), V3(0.055f, 0.2f, 0.19f), I, MT_HAIR, hc, 0.035f);
        break;
    case H_MESSY:
        capTop(0.04f);
        for (int i = 0; i < 5; ++i) {
            float a = -0.6f + i * 0.3f;
            B.add(PR_ELLIPSOID, V3(std::sin(a) * 0.4f, 0.5f - 0.03f * i, 0.32f + 0.06f * std::cos(a)), V3(0.22f, 0.13f, 0.26f), rotY(a) * rotX(rad(-35)), MT_HAIR, hc);
        }
        B.add(PR_ELLIPSOID, V3(0.3f, 0.47f, 0.47f), V3(0.3f, 0.1f, 0.17f), rotZ(rad(-15)), MT_HAIR, hc);   // swept curl on the hairline, above the brow
        break;
    case H_SPIKY: {
        capTop(0.05f);
        const float sp[][4] = { {0, 0.75f, 0.05f, 0}, {0.35f, 0.62f, 0.05f, -35}, {-0.35f, 0.62f, 0.05f, 35}, {0.2f, 0.55f, -0.4f, -15}, {-0.2f, 0.55f, -0.4f, 15},
                                {0.55f, 0.35f, -0.1f, -70}, {-0.55f, 0.35f, -0.1f, 70}, {0.0f, 0.6f, 0.42f, 0}, {0.3f, 0.57f, 0.4f, -25}, {-0.3f, 0.57f, 0.4f, 25} };   // front spikes sweep up off the fringe, never over the eyes
        for (auto& q : sp) {
            float tiltX = q[2] < -0.2f ? -40.0f : (q[2] > 0.35f ? 38.0f : -10.0f);
            B.add(PR_CONE, V3(q[0], q[1], q[2]), V3(0.2f, 0.4f, 0.2f), rotZ(rad(q[3])) * rotX(rad(tiltX)), MT_HAIR, hc, 0.2f);
        }
        B.add(PR_RBOX, V3(0.0f, 0.47f, 0.5f), V3(0.58f, 0.12f, 0.15f), rotX(rad(-32)), MT_HAIR, hc, 0.1f);   // fringe band
    } break;
    case H_LONG:
        capTop(0.04f);
        B.add(PR_RBOX, V3(0, -0.7f, -0.3f), V3(0.66f, 0.95f, 0.2f), swing, MT_HAIR, hc, 0.15f);
        // side curtains stay behind the cheeks; the fringe sits ON the forehead (a bar buried in the head
        // only shows its corners, which read as floating lumps)
        B.add(PR_RBOX, V3(0.6f, -0.45f, -0.08f), V3(0.08f, 0.7f, 0.22f), I, MT_HAIR, hc, 0.06f);
        B.add(PR_RBOX, V3(-0.6f, -0.45f, -0.08f), V3(0.08f, 0.7f, 0.22f), I, MT_HAIR, hc, 0.06f);
        B.add(PR_RBOX, V3(0.0f, 0.47f, 0.5f), V3(0.58f, 0.12f, 0.15f), rotX(rad(-32)), MT_HAIR, hc, 0.1f);
        break;
    case H_PONYTAIL:
        capTop(0.02f);
        B.add(PR_ELLIPSOID, V3(0, 0.25f, -0.62f), V3(0.13f, 0.13f, 0.13f), I, MT_HAIR, hc);
        B.add(PR_ELLIPSOID, V3(0, -0.4f, -0.78f), V3(0.18f, 0.6f, 0.17f), swing * rotX(rad(-12)), MT_HAIR, hc);
        break;
    case H_TWINTAILS:
        capTop(0.02f);
        for (int e = -1; e <= 1; e += 2) {
            B.add(PR_ELLIPSOID, V3(e * 0.6f, 0.35f, -0.25f), V3(0.13f, 0.13f, 0.13f), I, MT_HAIR, hc);
            B.add(PR_ELLIPSOID, V3(e * 0.85f, -0.45f, -0.3f), V3(0.18f, 0.75f, 0.18f), swing * rotZ(rad(-e * 15.0f)), MT_HAIR, hc);
        }
        break;
    case H_BOB:
        capTop(0.06f);
        B.add(PR_RBOX, V3(0, -0.12f, -0.33f), V3(0.72f, 0.4f, 0.38f), I, MT_HAIR, hc, 0.22f);   // ends behind the cheeks
        B.add(PR_RBOX, V3(0.0f, 0.47f, 0.5f), V3(0.58f, 0.12f, 0.15f), rotX(rad(-32)), MT_HAIR, hc, 0.1f);
        break;
    case H_CURLY:
        B.add(PR_BLOB, V3(0, 0.25f, -0.08f), V3(0.92f, 0.8f, 0.9f), I, MT_HAIR, hc, 0, 0.07f);
        {   // hairline: the face stays open (keep where y - 0.8 z >= -0.32 in head space)
            Prim& p = B.out.back(); p.cut = true; p.cutN = norm(V3(0, 1, -0.8f)); p.cutD = -0.32f / 1.2806f * B.s;
            // the cut plane is in the prim's local space: shift by the prim centre (0, .25, -.08)
            p.cutD -= dot(V3(0, 0.25f, -0.08f) * B.s, p.cutN);
        }
        break;
    case H_BUN:
        capTop(0.01f);
        B.add(PR_ELLIPSOID, V3(0, 0.72f, -0.2f), V3(0.28f, 0.24f, 0.28f), I, MT_HAIR, hc);
        break;
    case H_MOHAWK:
        B.add(PR_RBOX, V3(0, 0.6f, -0.1f), V3(0.09f, 0.35f, 0.6f), I, MT_HAIR, hc, 0.06f);
        break;
    case H_SWOOP:
        capTop(0.04f);
        // a diagonal swept band on the forehead, lowest end still above the eyes
        B.add(PR_RBOX, V3(0.08f, 0.46f, 0.5f), V3(0.6f, 0.13f, 0.15f), rotZ(rad(-11)) * rotX(rad(-32)), MT_HAIR, hc, 0.11f);
        B.add(PR_RBOX, V3(0, -0.15f, -0.35f), V3(0.66f, 0.45f, 0.2f), I, MT_HAIR, hc, 0.15f);
        break;
    default: break;
    }
}
inline void buildHat(AccBuilder& B, const Avatar& av) {
    M3 I; RGB a = av.hatCol, b = av.hatCol2;
    switch (av.hat) {
    case HT_CAP:
        B.add(PR_ELLIPSOID, V3(0, 0.26f, -0.02f), V3(0.68f, 0.5f, 0.7f), I, MT_HAT, a);
        B.add(PR_CYL, V3(0, 0.33f, 0.62f), V3(0.5f, 0.03f, 0.4f), rotX(rad(8)), MT_HAT2, b);
        break;
    case HT_FEDORA:
        B.add(PR_CYL, V3(0, 0.6f, 0), V3(0.56f, 0.3f, 0.56f), I, MT_HAT, a, 0.12f);
        B.add(PR_CYL, V3(0, 0.36f, 0), V3(1.0f, 0.03f, 1.0f), I, MT_HAT, a);
        B.add(PR_CYL, V3(0, 0.44f, 0), V3(0.575f, 0.06f, 0.575f), I, MT_HAT2, b);
        break;
    case HT_TOPHAT:
        B.add(PR_CYL, V3(0, 0.95f, 0), V3(0.52f, 0.55f, 0.52f), I, MT_HAT, a);
        B.add(PR_CYL, V3(0, 0.42f, 0), V3(0.85f, 0.03f, 0.85f), I, MT_HAT, a);
        B.add(PR_CYL, V3(0, 0.52f, 0), V3(0.53f, 0.07f, 0.53f), I, MT_HAT2, b);
        break;
    case HT_BEANIE:
        B.add(PR_ELLIPSOID, V3(0, 0.25f, -0.02f), V3(0.7f, 0.58f, 0.7f), I, MT_HAT, a);
        B.add(PR_CYL, V3(0, 0.12f, 0), V3(0.7f, 0.11f, 0.7f), I, MT_HAT2, b, 0.05f);
        B.add(PR_ELLIPSOID, V3(0, 0.85f, -0.05f), V3(0.14f, 0.14f, 0.14f), I, MT_HAT2, b);
        break;
    case HT_CROWN: {
        B.add(PR_CYL, V3(0, 0.66f, 0), V3(0.52f, 0.1f, 0.52f), I, MT_HAT, a);
        for (int i = 0; i < 6; ++i) { float t = i * PI / 3; B.add(PR_CONE, V3(std::sin(t) * 0.45f, 0.88f, std::cos(t) * 0.45f), V3(0.13f, 0.22f, 0.13f), I, MT_HAT, a, 0.12f); }
        for (int i = 0; i < 6; ++i) { float t = i * PI / 3 + 0.5f; B.add(PR_ELLIPSOID, V3(std::sin(t) * 0.52f, 0.66f, std::cos(t) * 0.52f), V3(0.06f, 0.06f, 0.06f), I, MT_GLOW, b); }
    } break;
    case HT_WINGHELM:
        B.add(PR_ELLIPSOID, V3(0, 0.25f, -0.02f), V3(0.72f, 0.58f, 0.72f), I, MT_HAT, a);
        B.add(PR_RBOX, V3(0, 0.15f, 0.62f), V3(0.08f, 0.32f, 0.06f), I, MT_HAT, a, 0.03f);
        for (int e = -1; e <= 1; e += 2) {
            B.add(PR_ELLIPSOID, V3(e * 0.78f, 0.55f, -0.15f), V3(0.08f, 0.45f, 0.28f), rotZ(rad(-e * 30.0f)) * rotX(rad(-20)), MT_HAT2, b);
            B.add(PR_ELLIPSOID, V3(e * 0.85f, 0.95f, -0.3f), V3(0.07f, 0.35f, 0.2f), rotZ(rad(-e * 45.0f)) * rotX(rad(-30)), MT_HAT2, b);
        }
        break;
    case HT_HEADPHONES:
        B.add(PR_TORUS, V3(0, 0.05f, 0), V3(0.8f, 0.8f, 0.1f), rotY(rad(90)) * rotX(0), MT_HAT, a, 0.73f, 0, 0.06f);
        for (int e = -1; e <= 1; e += 2) B.add(PR_CYL, V3(e * 0.68f, -0.05f, 0), V3(0.3f, 0.1f, 0.3f), rotZ(rad(90)), MT_HAT2, b, 0.05f);
        break;
    case HT_HORNS:
        for (int e = -1; e <= 1; e += 2) B.add(PR_CONE, V3(e * 0.38f, 0.75f, 0.05f), V3(0.13f, 0.32f, 0.13f), rotZ(rad(-e * 25.0f)), MT_HAT, a, 0.13f);
        break;
    case HT_HALO:
        B.add(PR_TORUS, V3(0, 1.0f, 0), V3(0.5f, 0.08f, 0.5f), I, MT_GLOW, a, 0.42f, 0, 0.06f);
        break;
    case HT_BANDANA:
        B.add(PR_CYL, V3(0, 0.3f, 0), V3(0.66f, 0.09f, 0.66f), I, MT_HAT, a);
        B.add(PR_RBOX, V3(0.1f, 0.15f, -0.72f), V3(0.05f, 0.2f, 0.05f), rotZ(rad(25)), MT_HAT, a, 0.03f);
        break;
    default: break;
    }
}
inline void buildFaceAcc(AccBuilder& B, const Avatar& av) {
    M3 I;
    switch (av.faceAcc) {
    case FA_SHADES:
        for (int e = -1; e <= 1; e += 2) B.add(PR_RBOX, V3(e * 0.21f, 0.1f, 0.64f), V3(0.18f, 0.09f, 0.03f), I, MT_SHADE, av.accCol, 0.03f);
        B.add(PR_BOX, V3(0, 0.15f, 0.65f), V3(0.08f, 0.02f, 0.02f), I, MT_ACC, av.accCol);
        break;
    case FA_GLASSES:
        for (int e = -1; e <= 1; e += 2) B.add(PR_TORUS, V3(e * 0.21f, 0.12f, 0.64f), V3(0.16f, 0.16f, 0.04f), rotX(rad(90)), MT_ACC, av.accCol, 0.13f, 0, 0.025f);
        B.add(PR_BOX, V3(0, 0.14f, 0.65f), V3(0.07f, 0.015f, 0.015f), I, MT_ACC, av.accCol);
        break;
    case FA_MASK:
        B.add(PR_ELLIPSOID, V3(0, -0.22f, 0.36f), V3(0.6f, 0.28f, 0.34f), I, MT_ACC, av.accCol);
        break;
    default: break;
    }
}

// ----------------------------------------------------------------- scene ---
struct Scene {
    std::vector<Prim> prims;
    std::vector<PartXf> xf;
    const Rig* rig = nullptr;
    const Avatar* av = nullptr;
    FaceState face;
    int headPrim = -1;
    std::shared_ptr<const struct MeshPack> mesh;   // exact avatar meshes (Studio export), optional
    int partPrim[NPARTS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
};

inline void buildScene(Scene& sc, const Rig& rig, const Avatar& av, const Pose& pose, const Dangle& dg, V3 offset) {
    sc.rig = &rig; sc.av = &av; sc.prims.clear();
    solve(rig, pose, av, sc.xf, offset);
    for (const PartDef& d : rig.parts) {
        const PartXf& x = sc.xf[d.id];
        Prim p; p.R = x.R; p.c = x.c; p.part = d.id; p.mat = MT_PART;
        V3 sz = mul(d.size, V3(av.width, av.height, av.width));
        if (d.head) {
            float hs = av.headScale;
            p.type = PR_HEAD; p.h = V3(0.625f, 0.625f, 0.625f) * hs * std::min(av.width, av.height);
            p.k0 = 0.22f * hs;   // edge rounding
            sc.headPrim = (int)sc.prims.size();
        } else {
            p.type = PR_BOX; p.h = sz * 0.5f;
        }
        p.col = av.body[d.colorSlot];
        if (sc.mesh && sc.mesh->hasMesh(d.id)) p.hidden = true;   // the exact mesh draws it; the box stays for shadows
        if (d.head && av.headMode != HM_BUILTIN) p.hidden = true;   // picture head / headless
        if (d.head && sc.mesh) for (const MeshItem& it : sc.mesh->items) if (it.flags & 1) p.hidden = true;   // rebuilt 3D head
        if (sc.mesh) for (const MeshItem& it : sc.mesh->items) if ((it.flags & 2) && it.part == d.id) p.hidden = true;   // stand-in for a refused part
        sc.partPrim[d.id] = (int)sc.prims.size();
        sc.prims.push_back(p);
    }
    // accessories ride the head
    const PartXf& hx = sc.xf[P_HEAD];
    float s = av.headScale * std::min(av.width, av.height);
    AccBuilder B{ sc.prims, hx.R, hx.c, s };
    if (av.headMode != HM_HIDDEN) {   // headless: no hair / hats / face items
        buildHair(B, av, dg);
        buildHat(B, av);
        buildFaceAcc(B, av);
    }
    // back accessories ride the torso
    const PartXf& tx = sc.xf[P_TORSO];
    float tz = 0.5f * av.width;
    AccBuilder T{ sc.prims, tx.R, tx.c, 1.0f };
    M3 I;
    float topY = rig.r15 ? 0.8f : 1.0f;
    switch (av.backAcc) {
    case BA_SWORD:
        T.add(PR_BOX, V3(0.2f, 0.3f, -tz - 0.12f), V3(0.08f, 1.5f, 0.03f), rotZ(rad(35)), MT_BLADE, rgb8(200, 210, 220));
        T.add(PR_BOX, V3(-0.75f, 1.45f, -tz - 0.12f), V3(0.35f, 0.07f, 0.07f), rotZ(rad(35)), MT_ACC, av.accCol);
        T.add(PR_CYL, V3(-0.95f, 1.75f, -tz - 0.12f), V3(0.07f, 0.28f, 0.07f), rotZ(rad(35)), MT_ACC, rgb8(91, 60, 40));
        break;
    case BA_CAPE: {
        M3 sw = rotX(rad(std::max(0.0f, 8.0f + dg.swingX * 1.6f))) * rotZ(rad(dg.swingZ));
        // hang from the shoulders: rotate about the top edge
        V3 top(0, topY, -tz - 0.06f);
        V3 ctr = top + sw.apply(V3(0, -1.35f, 0));
        T.add(PR_BOX, ctr, V3(0.95f, 1.35f, 0.04f), sw, MT_ACC, av.accCol);
    } break;
    case BA_WINGS:
        for (int e = -1; e <= 1; e += 2) {
            T.add(PR_ELLIPSOID, V3(e * 0.9f, 0.6f, -tz - 0.35f), V3(0.9f, 0.5f, 0.06f), rotZ(rad(-e * (25.0f + dg.swingZ))) * rotY(rad(e * 25.0f)), MT_HAT2, rgb8(248, 248, 248));
            T.add(PR_ELLIPSOID, V3(e * 1.2f, 0.15f, -tz - 0.45f), V3(0.6f, 0.35f, 0.05f), rotZ(rad(-e * 50.0f)) * rotY(rad(e * 25.0f)), MT_HAT2, rgb8(235, 235, 240));
        }
        break;
    default: break;
    }
}

// -------------------------------------------------------- ray intersection ---
inline bool rayBox(const V3& o, const V3& d, const V3& h, float& t0, float& t1, int& axis, float& sgn) {
    t0 = -1e30f; t1 = 1e30f; axis = 0; sgn = 1;
    const float* po = &o.x; const float* pd = &d.x; const float* ph = &h.x;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(pd[i]) < 1e-9f) { if (po[i] < -ph[i] || po[i] > ph[i]) return false; continue; }
        float inv = 1.0f / pd[i];
        float a = (-ph[i] - po[i]) * inv, b = (ph[i] - po[i]) * inv;
        float s = -1; if (a > b) { std::swap(a, b); s = 1; }
        if (a > t0) { t0 = a; axis = i; sgn = s; }
        if (b < t1) t1 = b;
        if (t0 > t1) return false;
    }
    return t1 > 0;
}
// Local SDFs (p in prim space, h half extents).
inline float sdRoundBox(const V3& p, const V3& h, float r) {
    V3 q(std::fabs(p.x) - h.x + r, std::fabs(p.y) - h.y + r, std::fabs(p.z) - h.z + r);
    V3 m(std::max(q.x, 0.0f), std::max(q.y, 0.0f), std::max(q.z, 0.0f));
    return len(m) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f) - r;
}
inline float sdEllipsoid(const V3& p, const V3& r) {
    float k0 = len(V3(p.x / r.x, p.y / r.y, p.z / r.z));
    float k1 = len(V3(p.x / (r.x * r.x), p.y / (r.y * r.y), p.z / (r.z * r.z)));
    return k1 > 1e-9f ? k0 * (k0 - 1.0f) / k1 : -std::min(r.x, std::min(r.y, r.z));
}
inline float sdRoundCyl(const V3& p, float ra, float hh, float rb) {   // y axis
    float dx = std::sqrt(p.x * p.x + p.z * p.z) - ra + rb, dy = std::fabs(p.y) - hh + rb;
    return std::min(std::max(dx, dy), 0.0f) + len(V3(std::max(dx, 0.0f), std::max(dy, 0.0f), 0)) - rb;
}
inline float sdCone(const V3& p, float r, float hh) {   // base at -hh radius r, tip at +hh
    float q = std::sqrt(p.x * p.x + p.z * p.z);
    float y = p.y + hh;                     // 0..2hh
    float k = r / (2 * hh);
    float rad_ = std::max(0.0f, r - y * k);
    float side = (q - rad_) / std::sqrt(1 + k * k);
    return std::max(side, std::max(-y, y - 2 * hh));
}
inline float sdTorus(const V3& p, float R, float r) {   // in XZ plane
    float q = std::sqrt(p.x * p.x + p.z * p.z) - R; return std::sqrt(q * q + p.y * p.y) - r;
}
inline float primSDF0(const Prim& pr, const V3& p) {
    switch (pr.type) {
        case PR_HEAD: return sdRoundCyl(p, pr.h.x, pr.h.y, pr.k0);
        case PR_ELLIPSOID: return sdEllipsoid(p, pr.h);
        case PR_RBOX: return sdRoundBox(p, pr.h, pr.k0);
        case PR_CONE: return sdCone(p, pr.h.x, pr.h.y);
        case PR_TORUS: return sdTorus(p, pr.k0, pr.k2);
        case PR_CYL: return sdRoundCyl(p, pr.h.x, pr.h.y, std::min(pr.k0, std::min(pr.h.x, pr.h.y)));
        case PR_BLOB: {
            float d = sdEllipsoid(p, pr.h * 0.92f);
            V3 n = norm(p);
            float bump = std::sin(n.x * 11.0f) * std::sin(n.y * 10.0f + 1.3f) * std::sin(n.z * 12.0f + 0.7f);
            return d - pr.k1 * (0.6f + bump);
        }
        default: return sdRoundBox(p, pr.h, 0.0f);
    }
}

inline float primSDF(const Prim& pr, const V3& p) {
    float d = primSDF0(pr, p);
    if (pr.cut) d = std::max(d, pr.cutD - dot(p, pr.cutN));
    return d;
}

struct Hit { float t = 1e30f; int prim = -1; V3 pl; V3 nl; int face = -1; };

inline bool intersect(const Prim& pr, const V3& ow, const V3& dw, Hit& hit, float tmax, int steps = 64) {
    V3 o = pr.R.applyT(ow - pr.c), d = pr.R.applyT(dw);
    float t0, t1; int ax; float sg;
    V3 hb = pr.h;
    if (pr.type == PR_TORUS) hb = V3(pr.k0 + pr.k2, pr.k2, pr.k0 + pr.k2);
    if (pr.type == PR_BLOB) hb = pr.h * 1.12f;
    if (!rayBox(o, d, hb * 1.001f, t0, t1, ax, sg)) return false;
    if (pr.type == PR_BOX) {
        float t = t0 > 0 ? t0 : t1;
        if (t0 <= 0) return false;
        if (t >= tmax || t >= hit.t) return false;
        hit.t = t; hit.pl = o + d * t; V3 n; (&n.x)[ax] = sg; hit.nl = n; hit.face = ax * 2 + (sg > 0 ? 0 : 1);
        return true;
    }
    float t = std::max(t0, 0.0f);
    // near plane: a ray that STARTS inside a part (a 3D camera pushed into the avatar) sees through it, like a
    // game camera with back faces culled, instead of the part filling the whole frame
    if (t0 <= 0 && primSDF(pr, o) < 0) return false;
    float tEnd = std::min(t1, std::min(tmax, hit.t));
    for (int i = 0; i < steps && t < tEnd; ++i) {
        V3 p = o + d * t;
        float sd = primSDF(pr, p);
        if (sd < 0.0015f) {
            hit.t = t; hit.pl = p;
            const float e = 0.002f;
            V3 n(primSDF(pr, p + V3(e, 0, 0)) - primSDF(pr, p - V3(e, 0, 0)),
                 primSDF(pr, p + V3(0, e, 0)) - primSDF(pr, p - V3(0, e, 0)),
                 primSDF(pr, p + V3(0, 0, e)) - primSDF(pr, p - V3(0, 0, e)));
            hit.nl = norm(n); hit.face = -1;
            return true;
        }
        t += std::max(sd * 0.9f, 0.002f);
    }
    return false;
}

// ---------------------------------------------------------------- clothing ---
// Roblox classic template layout (585 x 559). Rects are x, y, w, h in px.
struct TRect { float x, y, w, h; };
struct TplFaces { TRect front, back, left, right, up, down; };
inline const TplFaces& tplTorso() { static TplFaces t = { {231, 74, 128, 128}, {427, 74, 128, 128}, {361, 74, 64, 128}, {165, 74, 64, 128}, {231, 8, 128, 64}, {231, 204, 128, 64} }; return t; }
// Shirt: right arm block at x 217..., left arm block at x 308 (mirrored layout). Pants use the same rects for the legs.
inline const TplFaces& tplArmR() { static TplFaces t = { {217, 355, 64, 128}, {85, 355, 64, 128}, {151, 355, 64, 128}, {19, 355, 64, 128}, {217, 289, 64, 64}, {217, 485, 64, 64} }; return t; }
inline const TplFaces& tplArmL() { static TplFaces t = { {308, 355, 64, 128}, {440, 355, 64, 128}, {506, 355, 64, 128}, {374, 355, 64, 128}, {308, 289, 64, 64}, {308, 485, 64, 64} }; return t; }

// face index: 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z (front), 5 -Z (back). uv in 0..1, v down.
inline void faceUV(const V3& pl, const V3& h, int face, float& u, float& v) {
    float x = (pl.x / h.x) * 0.5f + 0.5f, y = 0.5f - (pl.y / h.y) * 0.5f, z = (pl.z / h.z) * 0.5f + 0.5f;
    switch (face) {
        case 4: u = x; v = y; break;          // front: the character's right (-X) is on the viewer's left = template u 0
        case 5: u = 1 - x; v = y; break;      // back: seen from behind the character's left (+X) is on the viewer's left
        case 0: u = 1 - z; v = y; break;       // +X = character's left side
        case 1: u = z; v = y; break;
        case 2: u = 1 - x; v = 1 - z; break;
        default: u = 1 - x; v = z; break;
    }
    (void)u; (void)v;
}
inline bool sampleTpl(const Sampler& S, const TplFaces& T, int face, float u, float v, float v0, float v1, float* c) {
    const TRect* r = nullptr; bool vert = true;
    switch (face) { case 4: r = &T.front; break; case 5: r = &T.back; break; case 0: r = &T.left; break; case 1: r = &T.right; break;
        case 2: r = &T.up; vert = false; break; default: r = &T.down; vert = false; break; }
    if (face == 2 && v0 > 0.01f) return false;     // inner caps of R15 sub-parts: no template
    if (face == 3 && v1 < 0.99f) return false;
    float vv = vert ? v0 + v * (v1 - v0) : v;
    S.get((r->x + u * r->w) / 585.0f, (r->y + vv * r->h) / 559.0f, c);
    return true;
}

// Procedural clothes: returns the cloth colour over the body colour.
inline void clothColor(const Avatar& av, const PartDef& d, int face, float u, float v, RGB& col, bool& clothed) {
    clothed = false;
    float vv = d.v0 + v * (d.v1 - d.v0);   // position along the R6-equivalent limb (0 top .. 1 bottom)
    const RGB sc = av.shirtCol, s2 = av.shirtCol2, pc = av.pantsCol;
    bool side = face == 0 || face == 1;
    auto shade = [&](RGB c, float k) { return RGB{ c.r * k, c.g * k, c.b * k }; };
    float edge = std::min(std::min(u, 1 - u), 0.5f) * 2;   // 0 at the face edge, 1 at the middle
    float cs = 1.0f - av.clothShade * 0.18f * (1 - smooth(edge * 2.5f));
    if (d.region == RG_TORSO) {
        bool lower = vv > 0.78f;
        if (lower && av.pants != PA_NONE) {   // belt line belongs to the pants
            col = shade(pc, vv < 0.84f ? 0.78f : 1.0f); clothed = true;
            if (av.pants == PA_SKIRT) col = shade(pc, 1.0f);
        }
        if (!clothed && av.shirt != SH_NONE) {
            clothed = true; col = sc;
            switch (av.shirt) {
            case SH_TANK: if (face == 4 && vv < 0.18f && std::fabs(u - 0.5f) < 0.22f) { clothed = false; } break;
            case SH_JACKET: if (face == 4 && std::fabs(u - 0.5f) < 0.17f) col = s2; if (face == 4 && std::fabs(std::fabs(u - 0.5f) - 0.17f) < 0.02f) col = shade(sc, 0.7f); break;
            case SH_SUIT:
                if (face == 4) {
                    float w = 0.2f * (1 - vv * 1.2f) + 0.02f;
                    if (std::fabs(u - 0.5f) < std::max(0.02f, w)) col = s2;
                    if (std::fabs(u - 0.5f) < 0.035f + 0.02f * std::max(0.0f, vv - 0.1f) && vv > 0.05f && vv < 0.7f) col = rgb8(160, 20, 30);
                }
                break;
            case SH_GI: if (face == 4 && std::fabs((u - 0.5f) - (0.35f - vv * 0.6f)) < 0.03f && vv < 0.6f) col = shade(sc, 0.75f);
                        if (vv > 0.66f && vv < 0.76f) col = s2; break;
            case SH_STRIPE: if (std::fmod(vv * 8.0f, 2.0f) < 1.0f) col = s2; break;
            case SH_CHECK: if (((int)std::floor(u * 4.0f) + (int)std::floor(vv * 8.0f)) & 1) col = s2; break;
            case SH_JERSEY: {
                if (face == 4 || face == 5) {   // a big number
                    float x = (u - 0.5f) * 2, y = (0.4f - vv) * 2.5f;
                    float dd = std::min(sdSeg(x, y, -0.18f, 0.5f, 0.15f, 0.5f), std::min(sdSeg(x, y, 0.15f, 0.5f, 0.15f, -0.5f), sdSeg(x, y, -0.2f, 0.0f, 0.15f, 0.0f)));
                    if (dd < 0.09f) col = s2;
                }
                if (vv < 0.06f) col = s2;
            } break;
            case SH_HOODIE:
                if (face == 4 && vv > 0.45f && vv < 0.72f && std::fabs(u - 0.5f) < 0.3f) col = shade(sc, std::fabs(u - 0.5f) > 0.27f || vv < 0.47f ? 0.72f : 0.92f);
                if (face == 4 && vv < 0.35f && (std::fabs(u - 0.42f) < 0.012f || std::fabs(u - 0.58f) < 0.012f)) col = s2;
                if (face == 5 && vv < 0.3f) col = shade(sc, 0.85f);
                break;
            default: break;
            }
            if (av.shirt == SH_TEE || av.shirt == SH_LONG || av.shirt == SH_STRIPE || av.shirt == SH_JERSEY) {
                if (face == 4 && vv < 0.06f && std::fabs(u - 0.5f) < 0.16f) col = shade(col, 0.6f);   // collar
            }
            if (clothed) col = shade(col, cs * (face == 4 ? (0.96f + 0.06f * std::sin(vv * 9.0f + u * 2.0f) * av.clothShade * 0.5f) : 1.0f));
        }
    } else if (d.region == RG_ARM) {
        float sleeve = 0;
        switch (av.shirt) { case SH_TEE: case SH_STRIPE: case SH_JERSEY: sleeve = 0.34f; break; case SH_LONG: case SH_HOODIE: case SH_JACKET: case SH_SUIT: case SH_CHECK: sleeve = 0.86f; break; case SH_GI: sleeve = 0.6f; break; default: sleeve = 0; }
        if (vv < sleeve) {
            clothed = true; col = sc;
            if (av.shirt == SH_STRIPE && std::fmod(vv * 8.0f, 2.0f) < 1.0f) col = s2;
            if (av.shirt == SH_CHECK && (((int)std::floor(u * 2.0f) + (int)std::floor(vv * 8.0f)) & 1)) col = s2;
            if (vv > sleeve - 0.05f) col = shade(col, av.shirt == SH_HOODIE ? 0.75f : 0.85f);
            col = shade(col, cs);
        }
        (void)side;
    } else if (d.region == RG_LEG) {
        float leg = 0;
        switch (av.pants) { case PA_PANTS: case PA_CARGO: case PA_TRACK: leg = 0.9f; break; case PA_SHORTS: leg = 0.45f; break; case PA_SKIRT: leg = 0.38f; break; default: leg = 0; }
        if (vv < leg) {
            clothed = true; col = pc;
            if (av.pants == PA_TRACK && side && std::fabs(u - 0.5f) < 0.08f) col = s2;
            if (av.pants == PA_CARGO && side && vv > 0.35f && vv < 0.55f && std::fabs(u - 0.5f) < 0.3f) col = shade(pc, std::fabs(u - 0.5f) > 0.26f || vv < 0.37f ? 0.72f : 0.9f);
            if (av.pants == PA_PANTS && face == 4 && vv < 0.4f) col = shade(col, 1.0f - 0.08f * smooth((vv - 0.1f) * 3) * (u > 0.5f ? 1.0f : 0.6f));
            col = shade(col, cs);
        }
        if (av.shoes && vv >= 0.88f) { clothed = true; col = shade(av.shoeCol, vv > 0.97f ? 0.8f : 1.0f); }
    }
}

// ------------------------------------------------------------------ render ---
struct Look {
    int style = 0;                // 0 Roblox plastic (Future), 1 Classic flat (2008), 2 Toon outline
    V3 lightDir = norm(V3(-0.45f, 0.75f, 0.5f));   // toward the sun
    float ambient = 0.62f, sun = 0.72f, spec = 0.3f;
    bool shadows = true;
    float outlinePx = 0; RGB outlineCol;
    float exposure = 1.0f;
    // ---- cinematic light rig (rig > 0): key + fill + coloured rim, hemisphere ambient, AO, contact shadow.
    // Directions are azimuth/elevation in degrees: az 0 = from the camera (or from the avatar's front),
    // +az = from the right, 180 = from behind; resolveLights() turns them into world directions.
    int rig = 0; bool camRelative = true; bool rimToon = false;
    float rimSpread = 1.0f;   // Rim Width %: width of the screen-space rim band (clamped in pixels)
    float rim2Az = 0, rim2El = 0, rim2Int = 0; V3 rim2Col = V3(1, 1, 1), rim2Dir;   // optional second rim (Neon: magenta + cyan)
    float keyFalloff = 0;     // 0..1: key dims toward the feet (cinematic pool of light on the upper body)
    float keyDist = 11.0f;    // key as a near point light for the highlight: a small hot spot that moves with the light
    float keyAz = -40, keyEl = 40, fillAz = 60, fillEl = 8, rimAz = 165, rimEl = 28;
    V3 keyCol = V3(1, 0.96f, 0.9f), fillCol = V3(0.6f, 0.7f, 0.9f), rimCol = V3(1, 1, 1);
    V3 ambSky = V3(0.62f, 0.68f, 0.8f), ambGround = V3(0.35f, 0.32f, 0.3f);
    float keyInt = 1.0f, fillInt = 0.25f, rimInt = 0.5f, rimWidth = 3.0f, ambInt = 0.45f;
    float specInt = 0.4f, gloss = 60.0f, ao = 0.6f, contact = 0.6f;
    V3 keyDir, fillDir, rimDir;   // resolved (toward the light)
    std::function<float(const V3&, const V3&)> aoFn;   // occlusion 0..1 at a surface point (set by render)
};
enum LightPreset { LP_CLASSIC = 1, LP_STUDIO, LP_CINEMATIC, LP_ANIME_RIM, LP_NEON, LP_SUNSET, LP_HORROR, LP_PRODUCT, LP_CUSTOM, LP_COUNT };
#define RBX_LIGHT_MENU "Classic (Look group)|Roblox Studio|Cinematic|Anime Rim|Neon Night|Sunset|Horror Under-light|Product Studio|Custom (sliders only)"
// Preset base values; the user's colour params multiply these and the % sliders scale them.
inline void applyLightPreset(Look& L, int preset) {
    L.rig = preset == LP_CLASSIC ? 0 : 1; L.rimToon = false;
    L.rim2Int = 0; L.keyFalloff = 0; L.keyDist = 11.0f;
    switch (preset) {
    case LP_STUDIO: default:   // Roblox Studio's default look: soft sun, sky fill, faint white rim
        L.keyAz = -35; L.keyEl = 50; L.keyCol = V3(1, 0.97f, 0.92f); L.keyInt = 1.0f;
        L.fillAz = 55; L.fillEl = 15; L.fillCol = V3(0.62f, 0.72f, 0.9f); L.fillInt = 0.4f;
        L.rimAz = 160; L.rimEl = 30; L.rimCol = V3(1, 1, 1); L.rimInt = 0.35f; L.rimWidth = 3.5f;
        L.ambSky = V3(0.62f, 0.68f, 0.8f); L.ambGround = V3(0.36f, 0.33f, 0.3f); L.ambInt = 0.5f;
        L.specInt = 0.35f; L.gloss = 90; L.ao = 0.55f; L.contact = 0.55f; break;
    case LP_CINEMATIC:   // ~4:1 key/fill, warm key, cool fill, warm coloured rim, light pooling on the upper body
        L.keyAz = -62; L.keyEl = 28; L.keyCol = V3(1, 0.84f, 0.66f); L.keyInt = 1.55f;
        L.fillAz = 70; L.fillEl = 5; L.fillCol = V3(0.4f, 0.55f, 1.0f); L.fillInt = 0.16f;
        L.rimAz = 135; L.rimEl = 22; L.rimCol = V3(1.0f, 0.62f, 0.3f); L.rimInt = 1.3f; L.rimWidth = 3.0f;
        L.ambSky = V3(0.3f, 0.38f, 0.55f); L.ambGround = V3(0.16f, 0.13f, 0.12f); L.ambInt = 0.16f;
        L.specInt = 0.75f; L.gloss = 150; L.ao = 0.9f; L.contact = 0.9f; L.keyFalloff = 0.45f; L.keyDist = 9.0f; break;
    case LP_ANIME_RIM:   // bright clean key, crisp cel rim in cyan
        L.keyAz = -30; L.keyEl = 45; L.keyCol = V3(1, 0.98f, 0.95f); L.keyInt = 1.05f;
        L.fillAz = 50; L.fillEl = 10; L.fillCol = V3(0.75f, 0.8f, 1.0f); L.fillInt = 0.38f;
        L.rimAz = 125; L.rimEl = 15; L.rimCol = V3(0.35f, 0.9f, 1.0f); L.rimInt = 1.5f; L.rimWidth = 2.2f;
        L.ambSky = V3(0.7f, 0.74f, 0.85f); L.ambGround = V3(0.4f, 0.38f, 0.42f); L.ambInt = 0.4f;
        L.specInt = 0.3f; L.gloss = 60; L.ao = 0.4f; L.contact = 0.5f; L.rimToon = true; break;
    case LP_NEON:   // dim neutral front so colours stay readable, two saturated rims: magenta left, cyan right
        L.keyAz = -10; L.keyEl = 25; L.keyCol = V3(0.92f, 0.9f, 1.0f); L.keyInt = 0.5f;
        L.fillAz = 60; L.fillEl = 0; L.fillCol = V3(0.5f, 0.45f, 1.0f); L.fillInt = 0.12f;
        L.rimAz = -128; L.rimEl = 12; L.rimCol = V3(1.0f, 0.12f, 0.75f); L.rimInt = 1.6f; L.rimWidth = 2.5f;
        L.rim2Az = 128; L.rim2El = 12; L.rim2Col = V3(0.15f, 0.95f, 1.0f); L.rim2Int = 1.6f;
        L.ambSky = V3(0.36f, 0.34f, 0.5f); L.ambGround = V3(0.12f, 0.1f, 0.16f); L.ambInt = 0.32f;
        L.specInt = 0.6f; L.gloss = 160; L.ao = 0.7f; L.contact = 0.7f; break;
    case LP_SUNSET:   // low orange key from the side, violet fill, golden rim
        L.keyAz = -78; L.keyEl = 10; L.keyCol = V3(1.0f, 0.55f, 0.25f); L.keyInt = 1.45f;
        L.fillAz = 70; L.fillEl = 20; L.fillCol = V3(0.5f, 0.4f, 0.9f); L.fillInt = 0.24f;
        L.rimAz = 150; L.rimEl = 10; L.rimCol = V3(1.0f, 0.7f, 0.32f); L.rimInt = 1.2f; L.rimWidth = 2.8f;
        L.ambSky = V3(0.55f, 0.42f, 0.55f); L.ambGround = V3(0.3f, 0.2f, 0.16f); L.ambInt = 0.26f;
        L.specInt = 0.55f; L.gloss = 110; L.ao = 0.75f; L.contact = 0.8f; L.keyFalloff = 0.2f; break;
    case LP_HORROR:   // green under-light, near-black fill, red rim
        L.keyAz = 10; L.keyEl = -40; L.keyCol = V3(0.7f, 1.0f, 0.75f); L.keyInt = 1.15f;
        L.fillAz = 90; L.fillEl = 0; L.fillCol = V3(0.3f, 0.35f, 0.5f); L.fillInt = 0.05f;
        L.rimAz = 150; L.rimEl = 20; L.rimCol = V3(1.0f, 0.15f, 0.12f); L.rimInt = 1.3f; L.rimWidth = 2.6f;
        L.ambSky = V3(0.1f, 0.1f, 0.14f); L.ambGround = V3(0.05f, 0.06f, 0.05f); L.ambInt = 0.12f;
        L.specInt = 0.6f; L.gloss = 120; L.ao = 0.85f; L.contact = 0.9f; break;
    case LP_PRODUCT:   // bright, nearly shadowless, white top rim, crisp glossy hot spot
        L.keyAz = -25; L.keyEl = 40; L.keyCol = V3(1, 1, 1); L.keyInt = 0.8f;
        L.fillAz = 55; L.fillEl = 20; L.fillCol = V3(1, 1, 1); L.fillInt = 0.85f;
        L.rimAz = 180; L.rimEl = 60; L.rimCol = V3(1, 1, 1); L.rimInt = 1.0f; L.rimWidth = 3.0f;
        L.ambSky = V3(0.95f, 0.95f, 0.97f); L.ambGround = V3(0.75f, 0.75f, 0.75f); L.ambInt = 0.7f;
        L.specInt = 1.0f; L.gloss = 220; L.ao = 0.35f; L.contact = 0.5f; L.keyDist = 8.0f; break;
    case LP_CUSTOM:   // neutral grey starting point for the sliders
        L.keyAz = -40; L.keyEl = 40; L.keyCol = V3(1, 1, 1); L.keyInt = 1.0f; L.fillAz = 60; L.fillEl = 10; L.fillCol = V3(1, 1, 1); L.fillInt = 0.25f;
        L.rimAz = 150; L.rimEl = 25; L.rimCol = V3(1, 1, 1); L.rimInt = 0.9f; L.rimWidth = 3.0f;
        L.ambSky = V3(0.5f, 0.5f, 0.5f); L.ambGround = V3(0.25f, 0.25f, 0.25f); L.ambInt = 0.3f; L.specInt = 0.5f; L.gloss = 100; L.ao = 0.7f; L.contact = 0.7f; break;
    }
}
struct Camera {
    V3 pos, fwd, right, up; float focal = 1000; float cx = 0, cy = 0;   // principal point (px)
    // project a world point to pixels
    bool project(const V3& w, float& x, float& y, float& z) const {
        V3 d = w - pos; z = dot(d, fwd); if (z < 0.05f) return false;
        x = cx + focal * dot(d, right) / z; y = cy - focal * dot(d, up) / z; return true;
    }
    V3 ray(float x, float y) const { return norm(fwd + right * ((x - cx) / focal) + up * (-(y - cy) / focal)); }
};
inline V3 lightDirAt(float az, float el, const V3& right, const V3& up, const V3& toViewer) {
    const float a = rad(az), e = rad(el);
    return norm(right * (std::sin(a) * std::cos(e)) + up * std::sin(e) + toViewer * (std::cos(a) * std::cos(e)));
}
// Directions from azimuth/elevation: relative to the camera (lights travel with an orbiting camera) or to the
// avatar's world frame (lights fixed in the scene).
inline void resolveLights(Look& L, const Camera& cam) {
    if (L.rig <= 0) return;
    V3 right = L.camRelative ? cam.right : V3(1, 0, 0), up = L.camRelative ? cam.up : V3(0, 1, 0), toViewer = L.camRelative ? -cam.fwd : V3(0, 0, 1);
    if (L.camRelative) {   // the camera's horizontal frame with world up: lights orbit with the camera
        toViewer = norm(V3(-cam.fwd.x, 0, -cam.fwd.z)); up = V3(0, 1, 0); right = norm(V3(cam.right.x, 0, cam.right.z));
    }
    L.keyDir = lightDirAt(L.keyAz, L.keyEl, right, up, toViewer);
    L.fillDir = lightDirAt(L.fillAz, L.fillEl, right, up, toViewer);
    L.rimDir = lightDirAt(L.rimAz, L.rimEl, right, up, toViewer);
    L.rim2Dir = lightDirAt(L.rim2Az, L.rim2El, right, up, toViewer);
    L.lightDir = L.keyDir;                       // the ground / self shadows follow the key
    L.sun = L.keyInt * std::max(L.keyCol.x, std::max(L.keyCol.y, L.keyCol.z)); L.ambient = L.ambInt;
}
// One surface under the rig. a = linear albedo, n = normal (facing the viewer), rd = view ray.
inline V3 lightRig(const V3& a, const V3& n, const V3& p, const V3& rd, const Look& L,
                   const std::function<bool(const V3&, const V3&)>& occluded, float glossMul, float inkA) {
    const float ndk = dot(n, L.keyDir);
    float sh = 1.0f;
    if (ndk > 0 && L.shadows && occluded(p + n * 0.02f, L.keyDir)) sh = 0.0f;
    const float occl = L.aoFn ? L.aoFn(p, n) : 0.0f;
    const float aoK = 1.0f - L.ao * occl;
    const float fall = 1.0f - L.keyFalloff * (1.0f - sat(p.y / 4.8f));
    V3 diff = L.keyCol * (L.keyInt * fall * std::max(0.0f, ndk) * sh)
            + L.fillCol * (L.fillInt * std::max(0.0f, dot(n, L.fillDir)) * (1.0f - 0.5f * L.ao * occl));
    const float hemi = 0.5f + 0.5f * n.y;
    V3 amb = vlerp(L.ambGround, L.ambSky, hemi) * (L.ambInt * aoK);
    V3 col = mul(a, diff + amb);
    // rim: drawn ONLY as a thin screen-space band on the silhouette / depth edges that face the rim light (render
    // post-pass). A per-pixel 3D rim on blocky parts lights whole flat faces (one normal per face), which floods limbs.
    (void)rd;
    // plastic highlight: the key treated as a near point light so the Blinn half-vector changes across a flat face,
    // giving a small sharp hot spot that slides with the light instead of a uniformly glowing face
    const float gl = std::max(4.0f, L.gloss * glossMul);
    const V3 kp = V3(0, 3.6f, 0) + L.keyDir * L.keyDist;   // aimed at the upper body: highlights sit high, on the key side
    const V3 lk = norm(kp - p), hk = norm(lk - rd);
    const float nh = std::max(0.0f, dot(n, hk));
    // weak broad sheen (capped: on a flat face it is nearly uniform) + a tight hot spot only a few degrees wide
    const float sheen = std::min(0.04f, std::pow(nh, gl * 0.5f) * 0.04f);
    // soft, broad and dim: a tight lobe on the curved head / limb sides turned into a thin bright streak
    const float hot = std::pow(nh, gl * 2.5f) * 0.45f;
    const float sk = (sheen + hot) * L.specInt * sh * (inkA > 0.5f ? 0.3f : 1.0f);
    col += L.keyCol * (sk * std::min(L.keyInt, 1.5f));
    return col * L.exposure;
}

// Orbit camera so the avatar's feet (world origin) land on (fx, fy) and it is `heightPx` tall.
inline Camera makeCamera(int W, int H, float fx, float fy, float heightPx, float yawDeg, float pitchDeg, float fovDeg, float avatarH = 5.2f) {
    Camera c;
    float fov = rad(clampf(fovDeg, 5.0f, 120.0f));
    c.focal = (H * 0.5f) / std::tan(fov * 0.5f);
    float dist = c.focal * avatarH / std::max(4.0f, heightPx);
    float yaw = rad(yawDeg), pitch = rad(pitchDeg);
    V3 target(0, avatarH * 0.5f, 0);
    V3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));   // from target to camera
    c.pos = target + dir * dist;
    c.fwd = norm(target - c.pos);
    c.right = norm(cross(c.fwd, V3(0, 1, 0)));
    c.up = cross(c.right, c.fwd);
    c.cx = W * 0.5f; c.cy = H * 0.5f;
    float px, py, pz;
    if (c.project(V3(0, 0, 0), px, py, pz)) { c.cx += fx - px; c.cy += fy - py; }
    return c;
}

inline float srgbToLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
inline float linToSrgb(float c) { c = std::max(0.0f, c); return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f; }

struct Target {
    // premultiplied straight-alpha float RGBA output, row-major W*H*4
    int W = 0, H = 0; std::vector<float> rgba; std::vector<float> depth; std::vector<int> id;
    void init(int w, int h) { W = w; H = h; rgba.assign((size_t)w * h * 4, 0.0f); depth.assign((size_t)w * h, 1e30f); id.assign((size_t)w * h, -1); }
};

struct RenderOpts {
    int ss = 2;                 // supersampling per axis
    bool baseplate = false;     // draw the grey studded baseplate + sky
    bool groundShadow = true;   // shadow on y = 0 (over the input or the baseplate)
    float shadowOpacity = 0.45f;
    int threads = 0;
    float glow = 0;             // bloom-ish glow for MT_GLOW parts
};

// Shade one hit; returns linear rgb.
inline V3 shadeHit(const Scene& sc, const Hit& h, const V3& rd, const Look& L, const RenderOpts& ro, const std::function<bool(const V3&, const V3&)>& occluded, float pxFace) {
    const Prim& pr = sc.prims[h.prim];
    const Avatar& av = *sc.av;
    RGB albedo = pr.col; float inkA = 0; Ink ink;
    if (pr.mat == MT_PART && pr.part >= 0) {
        const PartDef* d = nullptr; for (auto& q : sc.rig->parts) if (q.id == pr.part) { d = &q; break; }
        if (pr.type == PR_HEAD) {
            // face decal on the front of the head
            float ang = std::atan2(h.pl.x, h.pl.z);
            float fx = -ang / (PI * 0.5f) * 1.0f, fy = h.pl.y / pr.h.y * 0.85f;
            if (std::fabs(fx) < 1.2f && h.pl.z > 0) {
                ink = drawFace(av.face, -fx, fy, pxFace, sc.face, av);
                inkA = ink.a;
            }
        } else if (d) {
            float u, v; faceUV(h.pl, pr.h, h.face, u, v);
            bool clothed = false; RGB cc;
            float tc[4] = { 0, 0, 0, 0 }; bool tpl = false;
            if (d->region == RG_TORSO) {
                // R6 torso and R15 upper/lower torso: pants template draws the torso too (belt area), shirt over it
                if (av.pantsTpl.ok() && sampleTpl(av.pantsTpl, tplTorso(), h.face, u, v, d->v0, d->v1, tc) && tc[3] > 0.01f) { albedo = { lerp(albedo.r, tc[0], tc[3]), lerp(albedo.g, tc[1], tc[3]), lerp(albedo.b, tc[2], tc[3]) }; tpl = true; }
                if (av.shirtTpl.ok() && sampleTpl(av.shirtTpl, tplTorso(), h.face, u, v, d->v0, d->v1, tc) && tc[3] > 0.01f) { albedo = { lerp(albedo.r, tc[0], tc[3]), lerp(albedo.g, tc[1], tc[3]), lerp(albedo.b, tc[2], tc[3]) }; tpl = true; }
            } else if (d->region == RG_ARM && av.shirtTpl.ok()) {
                if (sampleTpl(av.shirtTpl, d->side > 0 ? tplArmL() : tplArmR(), h.face, u, v, d->v0, d->v1, tc) && tc[3] > 0.01f) { albedo = { lerp(albedo.r, tc[0], tc[3]), lerp(albedo.g, tc[1], tc[3]), lerp(albedo.b, tc[2], tc[3]) }; tpl = true; }
            } else if (d->region == RG_LEG && av.pantsTpl.ok()) {
                if (sampleTpl(av.pantsTpl, d->side > 0 ? tplArmL() : tplArmR(), h.face, u, v, d->v0, d->v1, tc) && tc[3] > 0.01f) { albedo = { lerp(albedo.r, tc[0], tc[3]), lerp(albedo.g, tc[1], tc[3]), lerp(albedo.b, tc[2], tc[3]) }; tpl = true; }
            }
            if (!tpl) { clothColor(av, *d, h.face, u, v, cc, clothed); if (clothed) albedo = cc; }
        }
    }
    V3 a(srgbToLin(albedo.r), srgbToLin(albedo.g), srgbToLin(albedo.b));
    if (inkA > 0) a = vlerp(a, V3(srgbToLin(ink.r), srgbToLin(ink.g), srgbToLin(ink.b)), inkA);
    V3 n = norm(pr.R.apply(h.nl));
    if (pr.mat == MT_GLOW) return a * (1.6f + ro.glow);
    V3 p = sc.prims[h.prim].c + pr.R.apply(h.pl);
    if (dot(n, rd) > 0) n = -n;
    if (L.rig > 0 && L.style == 0)
        return lightRig(a, n, p, rd, L, occluded, pr.mat == MT_HAIR ? 0.45f : (pr.mat == MT_BLADE ? 3.0f : (pr.mat == MT_SHADE ? 2.0f : 1.0f)), inkA);
    float ndl = dot(n, L.lightDir);
    if (L.style == 1) {   // classic 2008: flat key + strong ambient, no shadows
        float k = 0.55f + 0.45f * std::max(0.0f, ndl);
        return a * k;
    }
    if (L.style == 2) {   // toon: 2 bands
        float lit = ndl > 0.1f ? 1.0f : 0.72f;
        if (lit > 0.9f && L.shadows && occluded(p + n * 0.01f, L.lightDir)) lit = 0.72f;
        return a * lit;
    }
    float sh = 1.0f;
    if (ndl > 0 && L.shadows && occluded(p + n * 0.01f, L.lightDir)) sh = 0.0f;
    float sky = 0.5f + 0.5f * n.y;
    V3 amb = V3(0.62f, 0.66f, 0.74f) * (L.ambient * (0.65f + 0.35f * sky));
    V3 lit = a * 1.0f;
    V3 col = mul(lit, amb + V3(1.0f, 0.97f, 0.9f) * (L.sun * std::max(0.0f, ndl) * sh));
    // smooth plastic spec
    V3 hv = norm(L.lightDir - rd);
    float rough = pr.mat == MT_HAIR ? 0.6f : (pr.mat == MT_BLADE ? 0.15f : 0.35f);
    float sp = std::pow(std::max(0.0f, dot(n, hv)), 2.0f / (rough * rough * rough + 0.01f)) * L.spec * sh * (inkA > 0.5f ? 0.3f : 1.0f);
    col += V3(sp, sp, sp) * (pr.mat == MT_BLADE ? 3.0f : 1.0f);
    // fresnel rim
    float fr = std::pow(1.0f - std::max(0.0f, dot(n, -rd)), 4.0f) * 0.12f;
    col += V3(fr, fr, fr * 1.1f);
    return col * L.exposure;
}

inline float baseplateLin(const V3& p, float& alpha, V3& out) {   // studded grey floor
    float gx = p.x - std::floor(p.x), gz = p.z - std::floor(p.z);
    float dx = gx - 0.5f, dz = gz - 0.5f, r = std::sqrt(dx * dx + dz * dz);
    float g = 163 / 255.0f;
    float k = r < 0.3f ? (0.98f + 0.08f * (dz < 0 ? 1.0f : -0.6f) * smooth((r - 0.2f) * 10)) : 1.0f;
    float lin = srgbToLin(g) * k;
    out = V3(lin, lin * 1.0f, lin * 1.02f); alpha = 1; return lin;
}

// Render the scene. `bg(x, y, rgba)` gives the background (straight, linear-or-not doesn't matter: we blend in sRGB).
inline void render(const Scene& sc, const Camera& cam, const Look& L0, const RenderOpts& ro, Target& T) {
    const int W = T.W, H = T.H;
    Look L = L0; resolveLights(L, cam);
    std::vector<Prim> prims = sc.prims;
    Scene S2 = sc; // copy with bboxes
    // screen bbox per prim via its 8 corners (and a margin)
    for (Prim& pr : S2.prims) {
        V3 hb = pr.h; if (pr.type == PR_TORUS) hb = V3(pr.k0 + pr.k2, pr.k2 + 0.01f, pr.k0 + pr.k2); if (pr.type == PR_BLOB) hb = pr.h * 1.12f;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; bool any = false;
        for (int i = 0; i < 8; ++i) {
            V3 lc((i & 1) ? hb.x : -hb.x, (i & 2) ? hb.y : -hb.y, (i & 4) ? hb.z : -hb.z);
            float x, y, z; if (!cam.project(pr.c + pr.R.apply(lc), x, y, z)) { any = false; x0 = -1e9f; break; }
            any = true; x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y);
        }
        if (x0 <= -1e8f) { pr.sx0 = 0; pr.sy0 = 0; pr.sx1 = W - 1; pr.sy1 = H - 1; continue; }
        (void)any;
        pr.sx0 = std::max(0, (int)std::floor(x0) - 2); pr.sy0 = std::max(0, (int)std::floor(y0) - 2);
        pr.sx1 = std::min(W - 1, (int)std::ceil(x1) + 2); pr.sy1 = std::min(H - 1, (int)std::ceil(y1) + 2);
    }
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
    for (const Prim& pr : S2.prims) { bx0 = std::min(bx0, pr.sx0); by0 = std::min(by0, pr.sy0); bx1 = std::max(bx1, pr.sx1); by1 = std::max(by1, pr.sy1); }
    if (sc.mesh) for (const MeshItem& it : sc.mesh->items) {   // picture-rebuilt items can stick out of the part boxes
        if (it.part < 0 || it.part >= NPARTS || it.v.empty()) continue;
        V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
        for (size_t k = 0; k + 11 < it.v.size(); k += 12) {
            lo = V3(std::min(lo.x, it.v[k]), std::min(lo.y, it.v[k + 1]), std::min(lo.z, it.v[k + 2]));
            hi = V3(std::max(hi.x, it.v[k]), std::max(hi.y, it.v[k + 1]), std::max(hi.z, it.v[k + 2]));
        }
        const PartXf& x = sc.xf[it.part];
        for (int i = 0; i < 8; ++i) {
            V3 q = x.c + x.R.apply(it.offset + V3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z));
            float px, py, pz; if (!cam.project(q, px, py, pz)) continue;
            bx0 = std::max(0, std::min(bx0, (int)px - 2)); by0 = std::max(0, std::min(by0, (int)py - 2));
            bx1 = std::min(W - 1, std::max(bx1, (int)px + 2)); by1 = std::min(H - 1, std::max(by1, (int)py + 2));
        }
    }
    if (sc.av && sc.av->headMode == HM_PICTURE && sc.av->headTex.ok()) {   // the picture head's card
        const float hs = sc.av->headPicSize * sc.av->headScale * 0.5f;
        for (int i = 0; i < 4; ++i) {
            V3 q = sc.xf[P_HEAD].c + cam.right * ((i & 1) ? hs : -hs) + cam.up * ((i & 2) ? hs : -hs);
            float x, y, z; if (!cam.project(q, x, y, z)) continue;
            bx0 = std::max(0, std::min(bx0, (int)x - 2)); by0 = std::max(0, std::min(by0, (int)y - 2));
            bx1 = std::min(W - 1, std::max(bx1, (int)x + 2)); by1 = std::min(H - 1, std::max(by1, (int)y + 2));
        }
    }
    // shadow footprint on the ground (around the feet)
    int gx0 = W, gy0 = H, gx1 = -1, gy1 = -1;
    if (ro.groundShadow || ro.baseplate) {
        V3 feet = (sc.xf[P_TORSO].c); feet.y = 0;
        V3 ld = L.lightDir; float sx = -ld.x / std::max(0.2f, ld.y), sz = -ld.z / std::max(0.2f, ld.y);
        for (int i = 0; i < 4; ++i) {
            for (int k = 0; k < 2; ++k) {
                float hgt = k ? 7.5f : 0.0f;
                V3 q = feet + V3(((i & 1) ? 3.5f : -3.5f) + sx * hgt, 0, ((i & 2) ? 3.5f : -3.5f) + sz * hgt);
                float x, y, z; if (!cam.project(q, x, y, z)) continue;
                gx0 = std::min(gx0, (int)x); gy0 = std::min(gy0, (int)y); gx1 = std::max(gx1, (int)x); gy1 = std::max(gy1, (int)y);
            }
        }
        gx0 = std::max(0, gx0 - 4); gy0 = std::max(0, gy0 - 4); gx1 = std::min(W - 1, gx1 + 4); gy1 = std::min(H - 1, gy1 + 4);
    }
    auto occluded = [&](const V3& o, const V3& d) -> bool {
        Hit h;
        for (size_t i = 0; i < S2.prims.size(); ++i) {
            const Prim& pr = S2.prims[i];
            if (pr.mat == MT_GLOW) continue;
            Hit t2; if (intersect(pr, o, d, t2, 60.0f, 28)) return true;
        }
        return false;
    };
    std::function<bool(const V3&, const V3&)> occ = occluded;
    // ambient occlusion: 5 short rays in the normal's hemisphere against the part boxes (creases at joints,
    // under the arms, between the legs). Proxies stand in for exact meshes, which is close for blocky bodies.
    if (L.rig > 0 && L.ao > 0.01f) {
        L.aoFn = [&](const V3& p, const V3& n) -> float {
            V3 t1 = norm(cross(n, std::fabs(n.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0))), t2 = cross(n, t1);
            const V3 dirs[5] = { n, norm(n + t1 * 0.9f), norm(n - t1 * 0.9f), norm(n + t2 * 0.9f), norm(n - t2 * 0.9f) };
            float occd = 0;
            for (int k = 0; k < 5; ++k) {
                for (size_t i = 0; i < S2.prims.size(); ++i) {
                    const Prim& pr = S2.prims[i]; if (pr.mat == MT_GLOW) continue;
                    Hit t2h; if (intersect(pr, p + n * 0.03f, dirs[k], t2h, 0.9f, 12)) { occd += 1.0f - t2h.t / 0.9f; break; }
                }
            }
            return std::min(1.0f, occd / 3.0f);
        };
    }
    // contact shadow on the ground: soft darkening under parts that are close to the floor
    struct CP { float x, z, r, h; };
    std::vector<CP> contactParts;
    if (L.rig > 0 && L.contact > 0.01f)
        for (const Prim& pr : S2.prims) {
            if (pr.mat == MT_GLOW) continue;
            float r = std::max(pr.h.x, pr.h.z) * 1.15f + 0.15f, bottom = pr.c.y - std::max(pr.h.y, std::max(pr.h.x, pr.h.z));
            if (bottom < 1.2f) contactParts.push_back(CP{ pr.c.x, pr.c.z, r, std::max(0.0f, bottom) });
        }
    auto contactAt = [&](const V3& gp) -> float {
        float c = 0;
        for (const CP& q : contactParts) {
            float dx = gp.x - q.x, dz = gp.z - q.z, d2 = (dx * dx + dz * dz) / (q.r * q.r);
            c += std::exp(-d2 * 1.6f) * std::exp(-q.h / 0.45f);
        }
        return std::min(1.0f, c * 0.55f) * L.contact;
    };
    const int ss = std::max(1, std::min(4, ro.ss));
    float pxFace = 0.0f;
    {   // face-space size of one pixel: head radius in px
        float x0, y0, z0, x1, y1, z1;
        const PartXf& hx = sc.xf[P_HEAD];
        if (cam.project(hx.c, x0, y0, z0) && cam.project(hx.c + hx.R.apply(V3(0.625f, 0, 0)), x1, y1, z1)) {
            float r = std::max(2.0f, std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
            pxFace = 1.3f / r / ss;
        } else pxFace = 0.01f;
    }
    // ---- exact meshes (Studio export): rasterize into a per-sample buffer over the avatar's screen box,
    // perspective-correct, z-tested on ray distance so the ray-traced head / accessories merge per sample.
    struct MTri { const MeshPart* part; uint32_t a, b, c; int prim; };
    struct MSamp { float t; int tri; float b1, b2; };
    std::vector<MTri> mtris; std::vector<V3> mwp, mwn; std::vector<MSamp> msb;
    int mW = 0, mH = 0;
    const MeshPack* MP = sc.mesh.get();
    if (MP && bx1 >= bx0 && by1 >= by0) {
        mW = (bx1 - bx0 + 1) * ss; mH = (by1 - by0 + 1) * ss;
        msb.assign((size_t)mW * mH, MSamp{ 1e30f, -1, 0, 0 });
        std::vector<float> px, py, pz; std::vector<char> okv;
        for (const MeshPart& mp : MP->parts) {
            if (mp.t.empty() || sc.partPrim[mp.id] < 0) continue;
            const PartXf& x = sc.xf[mp.id];
            const uint32_t base = (uint32_t)mwp.size(), nv = (uint32_t)(mp.v.size() / 12);
            for (uint32_t k = 0; k < nv; ++k) {
                const float* q = &mp.v[(size_t)k * 12];
                V3 wp = x.c + x.R.apply(V3(q[0], q[1], q[2])), wn = x.R.apply(V3(q[3], q[4], q[5]));
                mwp.push_back(wp); mwn.push_back(wn);
                float sx, sy, sz; bool ok = cam.project(wp, sx, sy, sz);
                px.push_back((sx - bx0) * ss - 0.5f); py.push_back((sy - by0) * ss - 0.5f); pz.push_back(sz); okv.push_back(ok ? 1 : 0);
            }
            for (size_t k = 0; k + 2 < mp.t.size(); k += 3)
                mtris.push_back(MTri{ &mp, base + mp.t[k], base + mp.t[k + 1], base + mp.t[k + 2], sc.partPrim[mp.id] });
        }
        for (const MeshItem& it : MP->items) {   // picture-rebuilt items ride their part
            if (it.t.empty() || it.part < 0 || it.part >= NPARTS || sc.partPrim[it.part] < 0) continue;
            const PartXf& x = sc.xf[it.part];
            const uint32_t base = (uint32_t)mwp.size(), nv = (uint32_t)(it.v.size() / 12);
            for (uint32_t k = 0; k < nv; ++k) {
                const float* q = &it.v[(size_t)k * 12];
                V3 wp = x.c + x.R.apply(it.offset + V3(q[0], q[1], q[2])), wn = x.R.apply(V3(q[3], q[4], q[5]));
                mwp.push_back(wp); mwn.push_back(wn);
                float sx, sy, sz; bool ok = cam.project(wp, sx, sy, sz);
                px.push_back((sx - bx0) * ss - 0.5f); py.push_back((sy - by0) * ss - 0.5f); pz.push_back(sz); okv.push_back(ok ? 1 : 0);
            }
            for (size_t k = 0; k + 2 < it.t.size(); k += 3)
                mtris.push_back(MTri{ nullptr, base + it.t[k], base + it.t[k + 1], base + it.t[k + 2], sc.partPrim[it.part] });
        }
        for (int ti = 0; ti < (int)mtris.size(); ++ti) {
            const MTri& tr = mtris[ti];
            if (!okv[tr.a] || !okv[tr.b] || !okv[tr.c]) continue;
            const float x0 = px[tr.a], y0 = py[tr.a], x1 = px[tr.b], y1 = py[tr.b], x2 = px[tr.c], y2 = py[tr.c];
            const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
            if (std::fabs(area) < 1e-9f) continue;
            int ix0 = std::max(0, (int)std::ceil(std::min(x0, std::min(x1, x2)))), ix1 = std::min(mW - 1, (int)std::floor(std::max(x0, std::max(x1, x2))));
            int iy0 = std::max(0, (int)std::ceil(std::min(y0, std::min(y1, y2)))), iy1 = std::min(mH - 1, (int)std::floor(std::max(y0, std::max(y1, y2))));
            const float iz0 = 1.0f / pz[tr.a], iz1 = 1.0f / pz[tr.b], iz2 = 1.0f / pz[tr.c];
            for (int j = iy0; j <= iy1; ++j) for (int i = ix0; i <= ix1; ++i) {
                const float l1 = ((i - x0) * (y2 - y0) - (x2 - x0) * (j - y0)) / area;
                const float l2 = ((x1 - x0) * (j - y0) - (i - x0) * (y1 - y0)) / area;
                const float l0 = 1.0f - l1 - l2;
                if (l0 < -1e-5f || l1 < -1e-5f || l2 < -1e-5f) continue;
                const float w0 = l0 * iz0, w1 = l1 * iz1, w2 = l2 * iz2, ws = w0 + w1 + w2;
                const float b1 = w1 / ws, b2 = w2 / ws, b0 = 1.0f - b1 - b2;
                V3 wp = mwp[tr.a] * b0 + mwp[tr.b] * b1 + mwp[tr.c] * b2;
                const float t = len(wp - cam.pos);
                MSamp& s = msb[(size_t)j * mW + i];
                if (t < s.t) { s.t = t; s.tri = ti; s.b1 = b1; s.b2 = b2; }
            }
        }
    }
    // per-vertex attributes in the same global order as mwp: uv, colour (linear), textured flag
    std::vector<float> muv, mcol; std::vector<char> mtex;
    auto pushAttr = [&](const std::vector<float>& vv) {
        for (size_t k = 0; k + 11 < vv.size(); k += 12) {
            muv.push_back(vv[k + 6]); muv.push_back(vv[k + 7]);
            mcol.push_back(vv[k + 8]); mcol.push_back(vv[k + 9]); mcol.push_back(vv[k + 10]);
            mtex.push_back(vv[k + 11] > 0.5f ? 1 : 0);
        }
    };
    if (MP) {
        for (const MeshPart& mp : MP->parts) { if (mp.t.empty() || sc.partPrim[mp.id] < 0) continue; pushAttr(mp.v); }
        for (const MeshItem& it : MP->items) { if (it.t.empty() || it.part < 0 || it.part >= NPARTS || sc.partPrim[it.part] < 0) continue; pushAttr(it.v); }
    }
    auto texLin = [&](float u, float v) -> V3 {
        if (!MP || MP->texW <= 0) return V3(0.8f, 0.8f, 0.8f);
        float x = u * MP->texW - 0.5f, y = v * MP->texH - 0.5f;
        int x0 = (int)std::floor(x), y0 = (int)std::floor(y); float fx = x - x0, fy = y - y0;
        V3 acc;
        for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
            int xx = std::min(MP->texW - 1, std::max(0, x0 + i)), yy = std::min(MP->texH - 1, std::max(0, y0 + j));
            const uint8_t* q = &MP->tex[((size_t)yy * MP->texW + xx) * 4];
            float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            acc += V3(srgbToLin(q[0] / 255.0f), srgbToLin(q[1] / 255.0f), srgbToLin(q[2] / 255.0f)) * w;
        }
        return acc;
    };
    auto shadeMesh = [&](const MSamp& s, const V3& rd) -> V3 {
        const MTri& tr = mtris[s.tri];
        const float b0 = 1.0f - s.b1 - s.b2;
        V3 p = mwp[tr.a] * b0 + mwp[tr.b] * s.b1 + mwp[tr.c] * s.b2;
        V3 n = norm(mwn[tr.a] * b0 + mwn[tr.b] * s.b1 + mwn[tr.c] * s.b2);
        if (dot(n, rd) > 0) n = -n;   // double sided
        V3 a;
        if (mtex[tr.a]) {
            float u = muv[tr.a * 2] * b0 + muv[tr.b * 2] * s.b1 + muv[tr.c * 2] * s.b2;
            float v = muv[tr.a * 2 + 1] * b0 + muv[tr.b * 2 + 1] * s.b1 + muv[tr.c * 2 + 1] * s.b2;
            a = texLin(u, v);
        } else {
            a = V3(mcol[tr.a * 3], mcol[tr.a * 3 + 1], mcol[tr.a * 3 + 2]);   // glTF base colour is linear
        }
        if (L.rig > 0 && L.style == 0) return lightRig(a, n, p, rd, L, occluded, 1.0f, 0.0f);
        float ndl = dot(n, L.lightDir);
        if (L.style == 1) return a * (0.55f + 0.45f * std::max(0.0f, ndl));
        if (L.style == 2) {
            float lit = ndl > 0.1f ? 1.0f : 0.72f;
            if (lit > 0.9f && L.shadows && occluded(p + n * 0.02f, L.lightDir)) lit = 0.72f;
            return a * lit;
        }
        float sh = 1.0f;
        if (ndl > 0 && L.shadows && occluded(p + n * 0.02f, L.lightDir)) sh = 0.0f;
        float sky = 0.5f + 0.5f * n.y;
        V3 amb = V3(0.62f, 0.66f, 0.74f) * (L.ambient * (0.65f + 0.35f * sky));
        V3 col = mul(a, amb + V3(1.0f, 0.97f, 0.9f) * (L.sun * std::max(0.0f, ndl) * sh));
        V3 hv = norm(L.lightDir - rd);
        float sp = std::pow(std::max(0.0f, dot(n, hv)), 2.0f / (0.35f * 0.35f * 0.35f + 0.01f)) * L.spec * 0.6f * sh;
        col += V3(sp, sp, sp);
        float fr = std::pow(1.0f - std::max(0.0f, dot(n, -rd)), 4.0f) * 0.12f;
        col += V3(fr, fr, fr * 1.1f);
        return col * L.exposure;
    };
    const bool headPic = sc.av && sc.av->headMode == HM_PICTURE && sc.av->headTex.ok();
    const V3 hpC = sc.xf[P_HEAD].c; const float hpS = sc.av ? sc.av->headPicSize * sc.av->headScale : 1.6f;
    auto rowJob = [&](int yStart, int yStep) {
        std::vector<int> cand; cand.reserve(64);
        for (int y = yStart; y < H; y += yStep) {
            bool inAv = y >= by0 && y <= by1, inG = y >= gy0 && y <= gy1;
            for (int x = 0; x < W; ++x) {
                bool av = inAv && x >= bx0 && x <= bx1;
                bool gr = ro.baseplate || (inG && x >= gx0 && x <= gx1 && ro.groundShadow);
                if (!av && !gr) continue;
                cand.clear();
                if (av) for (int i = 0; i < (int)S2.prims.size(); ++i) { const Prim& pr = S2.prims[i]; if (!pr.hidden && x >= pr.sx0 && x <= pr.sx1 && y >= pr.sy0 && y <= pr.sy1) cand.push_back(i); }
                float acc[4] = { 0, 0, 0, 0 }; float shadowAcc = 0, groundA = 0; V3 groundCol;
                float bestDepth = 1e30f; int bestId = -1; int gShadow = -1;
                for (int sy = 0; sy < ss; ++sy) for (int sx = 0; sx < ss; ++sx) {
                    float fx = x + (sx + 0.5f) / ss, fy = y + (sy + 0.5f) / ss;
                    V3 rd = cam.ray(fx, fy);
                    Hit best;
                    for (int i : cand) { Hit h2 = best; if (intersect(S2.prims[i], cam.pos, rd, h2, best.t)) { best = h2; best.prim = i; } }
                    const MSamp* ms = nullptr;
                    if (mW > 0 && av) {
                        int si = (x - bx0) * ss + sx, sj = (y - by0) * ss + sy;
                        if (si >= 0 && sj >= 0 && si < mW && sj < mH) { const MSamp& q = msb[(size_t)sj * mW + si]; if (q.tri >= 0 && q.t < best.t) ms = &q; }
                    }
                    // picture head: a camera-facing card at the head, alpha-tested
                    float picT = 1e30f; float picC[4] = { 0, 0, 0, 0 };
                    if (headPic && av) {
                        const float dn = dot(rd, cam.fwd);
                        if (dn > 1e-4f) {
                            const float tt = dot(hpC - cam.pos, cam.fwd) / dn;
                            V3 q = cam.pos + rd * tt - hpC;
                            float lx = dot(q, cam.right) / hpS, ly = dot(q, cam.up) / hpS;
                            if (std::fabs(lx) < 0.5f && std::fabs(ly) < 0.5f) {
                                sc.av->headTex.get(0.5f + lx, 0.5f - ly, picC);
                                if (picC[3] > 0.5f && tt < best.t && (mW == 0 || true)) picT = tt;
                            }
                        }
                    }
                    if (picT < 1e29f && (!ms || picT < ms->t)) {
                        V3 col(srgbToLin(picC[0]), srgbToLin(picC[1]), srgbToLin(picC[2]));
                        col = col * L.exposure;
                        acc[0] += col.x; acc[1] += col.y; acc[2] += col.z; acc[3] += 1;
                        if (picT < bestDepth) { bestDepth = picT; bestId = sc.headPrim; }
                    } else if (ms) {
                        V3 col = shadeMesh(*ms, rd);
                        acc[0] += col.x; acc[1] += col.y; acc[2] += col.z; acc[3] += 1;
                        if (ms->t < bestDepth) { bestDepth = ms->t; bestId = mtris[ms->tri].prim; }
                    } else if (best.prim >= 0) {
                        V3 col = shadeHit(S2, best, rd, L, ro, occ, pxFace);
                        acc[0] += col.x; acc[1] += col.y; acc[2] += col.z; acc[3] += 1;
                        if (best.t < bestDepth) { bestDepth = best.t; bestId = best.prim; }
                    } else if (rd.y < -1e-4f && (ro.baseplate || ro.groundShadow)) {
                        float tg = -cam.pos.y / rd.y; V3 gp = cam.pos + rd * tg;
                        if (gShadow < 0) gShadow = occluded(gp + V3(0, 0.01f, 0), L.lightDir) ? 1 : 0;   // once per pixel
                        bool sh = gShadow > 0;
                        const float cs = contactParts.empty() ? 0.0f : contactAt(gp);
                        shadowAcc += std::max(sh ? 1.0f : 0.0f, cs);
                        if (ro.baseplate) {
                            float a; V3 gc; baseplateLin(gp, a, gc);
                            float lit = L.ambient * 0.9f + L.sun * std::max(0.0f, L.lightDir.y) * (sh ? 0.35f : 1.0f);
                            float fog = sat((tg - 60.0f) / 400.0f);
                            V3 c = vlerp(gc * lit, V3(0.55f, 0.7f, 0.9f), fog);
                            groundCol += c; groundA += 1;
                        }
                    } else if (ro.baseplate) {
                        float k = sat(rd.y * 1.6f);
                        V3 c = vlerp(V3(0.55f, 0.7f, 0.9f), V3(0.14f, 0.36f, 0.78f), k);
                        groundCol += c; groundA += 1;
                    }
                }
                const float inv = 1.0f / (ss * ss);
                size_t o = ((size_t)y * W + x) * 4;
                float a = acc[3] * inv;
                // write: avatar colour premultiplied (in sRGB), then the ground/sky underneath (baseplate)
                float r = acc[0] * inv, g = acc[1] * inv, b = acc[2] * inv;
                float outR = 0, outG = 0, outB = 0, outA = 0;
                if (a > 0) {
                    float ra = r / a, ga = g / a, ba = b / a;
                    // gentle filmic shoulder
                    auto tm = [](float v) { return v / (1.0f + 0.12f * v); };
                    outR = linToSrgb(tm(ra)) * a; outG = linToSrgb(tm(ga)) * a; outB = linToSrgb(tm(ba)) * a; outA = a;
                }
                if (ro.baseplate && groundA > 0) {
                    float k = groundA * inv;   // coverage of the background part of the pixel
                    V3 gc = groundCol * (1.0f / groundA);
                    outR += linToSrgb(gc.x) * k; outG += linToSrgb(gc.y) * k; outB += linToSrgb(gc.z) * k; outA += k;
                }
                T.rgba[o + 0] = outR; T.rgba[o + 1] = outG; T.rgba[o + 2] = outB; T.rgba[o + 3] = std::min(1.0f, outA);
                // shadow on the input, stored in depth as negative darkening when no baseplate
                if (!ro.baseplate && ro.groundShadow && shadowAcc > 0) T.depth[(size_t)y * W + x] = -(shadowAcc * inv) * ro.shadowOpacity;
                else T.depth[(size_t)y * W + x] = bestDepth;
                T.id[(size_t)y * W + x] = bestId;
            }
        }
    };
    int nt = ro.threads > 0 ? ro.threads : (int)std::max(1u, std::thread::hardware_concurrency());
    nt = std::min(nt, 32);
    std::vector<std::thread> th;
    for (int i = 1; i < nt; ++i) th.emplace_back(rowJob, i, nt);
    rowJob(0, nt);
    for (auto& t : th) t.join();

    // silhouette rim: blocky faces have one normal each, so the 3D rim lights whole side faces; the edge line an
    // editor expects comes from the outline facing the rim light (screen space), a thin glow in the rim colour.
    if (L.rig > 0 && bx1 > bx0) {
        auto rimPass = [&](const V3& dir, const V3& rc, float inten) {
            if (inten < 0.02f) return;
            float sx = dot(dir, cam.right), sy = -dot(dir, cam.up);
            float sl = std::sqrt(sx * sx + sy * sy);
            if (sl < 0.15f) { sx = 0; sy = -1; sl = 1; }   // rim straight from behind: light the top edges
            sx /= sl; sy /= sl;
            // width clamped in pixels: strength never widens the band, only Rim Width does (and only so far)
            const int wMax = std::max(2, H / 70);
            const int w = std::max(1, std::min(wMax, (int)std::lround(H / 115.0f * (L.rimToon ? 1.4f : 1.0f) * std::max(0.3f, std::min(3.0f, L.rimSpread)))));
            const float k = std::min(1.0f, 0.7f * inten) * sat(dot(dir, cam.fwd) * 1.6f + 0.45f);   // only while behind the subject
            if (k < 0.01f) return;
            std::vector<float> add((size_t)W * H, 0.0f);
            for (int y = std::max(0, by0); y <= std::min(H - 1, by1); ++y)
                for (int x = std::max(0, bx0); x <= std::min(W - 1, bx1); ++x) {
                    size_t i = (size_t)y * W + x;
                    if (T.id[i] < 0 || T.rgba[i * 4 + 3] < 0.5f) continue;
                    const float d0 = T.depth[i];
                    for (int st = 1; st <= w; ++st) {
                        int xx = x + (int)std::lround(sx * st), yy = y + (int)std::lround(sy * st);
                        bool edge = xx < 0 || yy < 0 || xx >= W || yy >= H;
                        if (!edge) {
                            size_t j = (size_t)yy * W + xx;
                            edge = T.rgba[j * 4 + 3] < 0.1f || T.id[j] < 0 || T.depth[j] > d0 + 0.6f;   // silhouette or a farther part behind
                        }
                        if (edge) {
                            float f = 1.0f - (st - 1) / (float)w;
                            add[i] = k * (L.rimToon ? (f > 0.3f ? 1.0f : 0.0f) : f * f);
                            break;
                        }
                    }
                }
            for (size_t i = 0; i < add.size(); ++i) if (add[i] > 0) {
                float* q = &T.rgba[i * 4]; float a = std::max(1e-4f, q[3]);
                for (int c = 0; c < 3; ++c) {
                    float v = q[c] / a, lc = std::min(1.0f, linToSrgb((&rc.x)[c] * 1.15f));
                    q[c] = std::min(1.0f, v + (1.0f - v) * add[i] * lc) * a;   // screen-blend toward the rim colour
                }
            }
        };
        rimPass(L.rimDir, L.rimCol, L.rimInt);
        rimPass(L.rim2Dir, L.rim2Col, L.rim2Int);
    }
    // outlines (toon): where the prim id changes with a depth jump, or at the silhouette
    if (L.outlinePx > 0.25f) {
        int r = std::max(1, (int)std::ceil(L.outlinePx));
        std::vector<float> ol((size_t)W * H, 0.0f);
        for (int y = std::max(0, by0 - r); y <= std::min(H - 1, by1 + r); ++y)
            for (int x = std::max(0, bx0 - r); x <= std::min(W - 1, bx1 + r); ++x) {
                int id0 = T.id[(size_t)y * W + x]; float d0 = id0 >= 0 ? T.depth[(size_t)y * W + x] : 1e30f;
                float best = 0;
                for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
                    float dd = std::sqrt((float)(dx * dx + dy * dy)); if (dd > L.outlinePx + 0.5f) continue;
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    int id1 = T.id[(size_t)yy * W + xx]; float d1 = id1 >= 0 ? T.depth[(size_t)yy * W + xx] : 1e30f;
                    if (id1 == id0) continue;
                    if (id0 >= 0 && id1 >= 0 && std::fabs(d1 - d0) < 0.35f) continue;   // touching parts: no line
                    if (d1 < d0 - 1e-3f || id0 < 0) continue;   // draw on the nearer side only
                    best = std::max(best, sat(L.outlinePx + 0.5f - dd));
                }
                ol[(size_t)y * W + x] = best;
            }
        // outer silhouette: pixels outside the avatar next to it
        for (int y = std::max(0, by0 - r); y <= std::min(H - 1, by1 + r); ++y)
            for (int x = std::max(0, bx0 - r); x <= std::min(W - 1, bx1 + r); ++x) {
                size_t i = (size_t)y * W + x;
                if (T.id[i] >= 0) continue;
                float best = 0;
                for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    if (T.id[(size_t)yy * W + xx] < 0) continue;
                    float dd = std::sqrt((float)(dx * dx + dy * dy)); best = std::max(best, sat(L.outlinePx + 0.5f - dd));
                }
                ol[i] = std::max(ol[i], best);
            }
        for (size_t i = 0; i < ol.size(); ++i) if (ol[i] > 0) {
            float k = ol[i]; float* p = &T.rgba[i * 4];
            p[0] = p[0] * (1 - k) + L.outlineCol.r * k; p[1] = p[1] * (1 - k) + L.outlineCol.g * k; p[2] = p[2] * (1 - k) + L.outlineCol.b * k;
            p[3] = p[3] * (1 - k) + k;
        }
    }
}

// ---------------------------------------------------------- whole frame ---
// Everything a host needs to turn (time, settings) into a pose.
struct AnimSettings {
    int anim = 1;                // popup value (1 = Pose Sliders Only)
    int animB = 0;               // 0 = none
    float switchBeats = 0;       // alternate A/B every N beats
    float speed = 1;             // beats-per-move multiplier
    float intensity = 1;
    bool mirror = false;
    float offsetBeats = 0;
    int sliderMode = 0;          // 0 off, 1 add, 2 replace
    Pose sliders;
    uint32_t seed = 0;
    bool classicR6Walk = false;
};
inline int resolveClip(int popup, float beats, float& localBeats, uint32_t seed) {
    // popup: 1 = sliders only, 2..N+1 = library, N+2 = fight loop, N+3 = dance mix
    int n = libraryCount();
    if (popup >= 2 && popup <= n + 1) { localBeats = beats; return popup - 2; }
    int clip = 0;
    if (popup == n + 2) { autoSequence(0, beats, clip, localBeats, seed); return clip; }
    if (popup == n + 3) { autoSequence(1, beats, clip, localBeats, seed); return clip; }
    localBeats = beats; return -1;
}
// Evaluate a pose at beat clock b (absolute beats) and seconds t.
inline Pose animate(const AnimSettings& S, float b, float t, float beatLen, int& exprOut) {
    Pose p; exprOut = X_NEUTRAL;
    float B = b * S.speed + S.offsetBeats;
    int popup = S.anim;
    if (S.animB > 0 && S.switchBeats > 0) {
        long long blk = (long long)std::floor(B / S.switchBeats);
        if (blk & 1) popup = S.animB;
    }
    if (S.sliderMode != 2) {
        float lb; int ci = resolveClip(popup, B, lb, S.seed);
        if (ci >= 0) {
            AnimCtx c; c.beats = lb; c.secs = t; c.beatLen = beatLen; c.intensity = S.intensity;
            library()[ci].fn(c, p);
            exprOut = library()[ci].info.expr;
            if (std::fabs(S.intensity - 1.0f) > 1e-3f) { Pose base; base.add(p, S.intensity); p = base; }
        }
    }
    if (S.sliderMode >= 1) p.add(S.sliders, 1.0f);
    if (S.mirror) p = mirrorPose(p);
    return p;
}
// Blink: closed-form, ~every 3-5 s, 2 frames closing, 3 opening.
inline float blinkOpen(float t, uint32_t seed, float rate) {
    if (rate <= 0) return 1.0f;
    float period = 3.6f / rate;
    float k = std::floor(t / period);
    float jitter = (hashf((uint32_t)k * 7919u + seed) - 0.5f) * period * 0.6f;
    float at = k * period + period * 0.5f + jitter;
    float d = t - at;
    if (d < -0.07f || d > 0.12f) {
        // double blink sometimes
        if (hashf((uint32_t)k * 131u + seed) > 0.75f) { float d2 = d - 0.22f; if (d2 > -0.07f && d2 < 0.12f) d = d2; else return 1.0f; }
        else return 1.0f;
    }
    return d < 0 ? sat(-d / 0.07f) : sat(d / 0.12f);
}

// Beat clock from sorted beat times (seconds): index + fraction, extrapolated
// at the edges with the local period. Falls back to a BPM grid when empty.
inline float beatClock(const std::vector<float>& beats, float t, float bpm, float firstBeat, float& beatLen) {
    beatLen = 60.0f / std::max(1.0f, bpm);
    if (beats.size() < 2) return (t - firstBeat) / beatLen;
    size_t n = beats.size();
    if (t < beats[0]) { beatLen = beats[1] - beats[0]; return (t - beats[0]) / std::max(1e-3f, beatLen); }
    if (t >= beats[n - 1]) { beatLen = beats[n - 1] - beats[n - 2]; return (float)(n - 1) + (t - beats[n - 1]) / std::max(1e-3f, beatLen); }
    size_t i = (size_t)(std::upper_bound(beats.begin(), beats.end(), t) - beats.begin()) - 1;
    beatLen = std::max(1e-3f, beats[i + 1] - beats[i]);
    return (float)i + (t - beats[i]) / beatLen;
}

}  // namespace rbx

