/*
 * ZT Robloxify - a blocky R6 / R15 avatar, built to Roblox's published rig
 * proportions, rendered straight into the comp and animated to the song.
 *
 * Body colours, clothes (procedural or a real 585x559 Shirt / Pants template
 * layer), classic decal faces or the animated face with blinks and
 * expressions, hair / hats / face and back accessories with lagging secondary
 * motion. The Move menu is an original Roblox-feel library (idle / walk / run,
 * battlegrounds M1 combos, uppercuts, kicks, slams, hit + knockback, the
 * popular emotes) on a beat clock read from the song layer, so every strike
 * contact and dance count lands on a beat. The Pose Sliders group takes
 * keyframes (hand animation, or mocap baked in by the ZT Robloxify panel from
 * a video) and can add to a move or replace it.
 *
 * Engine: ZTFX_Roblox.h (shared with tests/robloxify_render.cpp, the offline
 * renderer used by the remake pipeline, so both draw identical pixels).
 */

#include "ZTFX_Roblox.h"
#include "ZTFX_AutoEditAE.h"
#include "ZTFX_CamAE.h"
#include "ZTFX_EffectRegistration.h"
static ztfx::EffectRegistration hostRegistration;
#include "AE_GeneralPlug.h"
#include <string>
#include <mutex>
#include <cstdlib>
#include "ZTFX_License.h"

using namespace ztae;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    RB_INPUT = 0,
    RB_T_AV, RB_RIG, RB_HEADC, RB_TORSOC, RB_LARMC, RB_RARMC, RB_LLEGC, RB_RLEGC, RB_WIDTH, RB_HEIGHT, RB_HEADSCALE, RB_T_AV_END,
    RB_T_CL, RB_SHIRT, RB_SHIRTC, RB_SHIRTC2, RB_PANTS, RB_PANTSC, RB_SHOES, RB_SHOEC, RB_CLSHADE, RB_SHIRT_TPL, RB_PANTS_TPL, RB_T_CL_END,
    RB_T_FACE, RB_FACE, RB_EXPR, RB_BLINK, RB_BLINKRATE, RB_EYEC, RB_FACE_LAYER, RB_TALK, RB_T_FACE_END,
    RB_T_ACC, RB_HAIR, RB_HAIRC, RB_HAT, RB_HATC, RB_HATC2, RB_FACEACC, RB_BACKACC, RB_ACCC, RB_SWING, RB_T_ACC_END,
    RB_T_ANIM, RB_ANIM, RB_ANIMB, RB_SWITCH, RB_SPEED, RB_OFFSET, RB_INTENS, RB_MIRROR, RB_FACING, RB_SYNC, RB_SEED, RB_T_ANIM_END,
    RB_T_CAM, RB_POS, RB_SIZE, RB_CAMYAW, RB_CAMPITCH, RB_FOV, RB_PUNCH, RB_T_CAM_END,
    RB_T_LOOK, RB_STYLE, RB_LANGLE, RB_LHEIGHT, RB_SELFSH, RB_GROUNDSH, RB_SHOP, RB_OUTLINE, RB_OUTLINEC, RB_BG, RB_QUALITY, RB_T_LOOK_END,
    RB_T_POSE, RB_SLMODE, RB_ROOTX, RB_ROOTY, RB_ROOTZ, RB_LEAN, RB_YAW, RB_ROLL,
    RB_J0, RB_T_POSE_END = RB_J0 + rbx::NJ * 3,
    RB_MUSIC,
    // appended 2026-11-24: true 3D through the comp camera
    RB_T_3D = RB_MUSIC + MB_COUNT, RB_CAM3D, RB_Z3D, RB_ROTY3D, RB_ROTX3D, RB_ROTZ3D, RB_PXSTUD, RB_T_3D_END,
    RB_BTN_ROBLOX, RB_BTN_IMAGE,          // buttons: run a script on this layer
    // appended 2026-11-24: exact avatars (Roblox Studio glTF export) + the real head's picture
    RB_T_EXACT, RB_HEADMODE, RB_HEADLAYER, RB_MESHSLOT, RB_BTN_STUDIO, RB_T_EXACT_END,
    // appended 2026-11-24: cinematic light rig (key / fill / coloured rim, AO, contact shadow)
    RB_T_LIGHT, RB_LPRESET, RB_LCAM, RB_KEYINT, RB_KEYCOL, RB_KEYAZ, RB_KEYEL, RB_FILLINT, RB_FILLCOL,
    RB_RIMINT, RB_RIMCOL, RB_RIMWIDTH, RB_AMBINT, RB_SPEC, RB_GLOSS, RB_AO, RB_CONTACT, RB_T_LIGHT_END,
    RB_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg, "ZT Robloxify v%d.%d\rBlocky R6/R15 avatars that dance and fight to the song.\rzinktools.com", MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    hostRegistration.setup(in_data, "ZT Robloxify");
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_DEEP_COLOR_AWARE;   // 33554436
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;   // 2: AE hands over the comp camera
    return PF_Err_NONE;
}

static std::string animMenu() {
    std::string s = "Pose Sliders Only";
    for (const auto& e : rbx::library()) { s += "|"; s += e.info.name; }
    s += "|Fight Combo Loop|Dance Mix";
    return s;
}

#define COLOR(N, R, G, B, ID) AEFX_CLR_STRUCT(def); PF_ADD_COLOR(N, R, G, B, ID);
#define SLIDER(N, A, B_, C, D, DEF, PREC, ID) AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX(N, A, B_, C, D, DEF, PREC, 0, 0, ID);
#define POPUP(N, CNT, DEF, MENU, ID) AEFX_CLR_STRUCT(def); PF_ADD_POPUP(N, CNT, DEF, MENU, ID);
#define CHECK(N, DEF, ID) AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX(N, DEF, 0, ID);
#define TOPIC(N, ID) AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(N, ID);
#define ENDT(ID) AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID);

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    TOPIC("Avatar", RB_T_AV);
    POPUP("Rig", 2, 1, "R15 (15 parts)|R6 (6 parts, classic)", RB_RIG);
    COLOR("Head Color", 245, 205, 48, RB_HEADC);
    COLOR("Torso Color", 13, 105, 172, RB_TORSOC);
    COLOR("Left Arm Color", 245, 205, 48, RB_LARMC);
    COLOR("Right Arm Color", 245, 205, 48, RB_RARMC);
    COLOR("Left Leg Color", 164, 189, 71, RB_LLEGC);
    COLOR("Right Leg Color", 164, 189, 71, RB_RLEGC);
    SLIDER("Body Width %", 50, 200, 70, 140, 100, PF_Precision_INTEGER, RB_WIDTH);
    SLIDER("Body Height %", 50, 200, 70, 140, 100, PF_Precision_INTEGER, RB_HEIGHT);
    SLIDER("Head Size %", 50, 250, 70, 160, 100, PF_Precision_INTEGER, RB_HEADSCALE);
    ENDT(RB_T_AV_END);

    TOPIC("Clothing", RB_T_CL);
    POPUP("Shirt", rbx::SH_COUNT - 1, rbx::SH_TEE, RBX_SHIRT_MENU, RB_SHIRT);
    COLOR("Shirt Color", 13, 105, 172, RB_SHIRTC);
    COLOR("Shirt Detail Color", 242, 243, 243, RB_SHIRTC2);
    POPUP("Pants", rbx::PA_COUNT - 1, rbx::PA_PANTS, RBX_PANTS_MENU, RB_PANTS);
    COLOR("Pants Color", 39, 70, 45, RB_PANTSC);
    CHECK("Shoes", 1, RB_SHOES);
    COLOR("Shoe Color", 27, 42, 53, RB_SHOEC);
    SLIDER("Clothing Shading", 0, 100, 0, 100, 60, PF_Precision_INTEGER, RB_CLSHADE);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Shirt Template Layer (585x559)", PF_LayerDefault_NONE, RB_SHIRT_TPL);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Pants Template Layer (585x559)", PF_LayerDefault_NONE, RB_PANTS_TPL);
    ENDT(RB_T_CL_END);

    TOPIC("Face", RB_T_FACE);
    POPUP("Face", rbx::F_COUNT - 1, rbx::F_SMILE, RBX_FACE_MENU, RB_FACE);
    POPUP("Expression", rbx::NX, 1, RBX_EXPR_MENU, RB_EXPR);
    CHECK("Blink", 1, RB_BLINK);
    SLIDER("Blink Rate", 0, 4, 0, 3, 1, PF_Precision_TENTHS, RB_BLINKRATE);
    COLOR("Eye Color (Anime Eyes)", 13, 105, 172, RB_EYEC);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Custom Face Layer", PF_LayerDefault_NONE, RB_FACE_LAYER);
    SLIDER("Mouth Opens On Hits %", 0, 100, 0, 100, 0, PF_Precision_INTEGER, RB_TALK);
    ENDT(RB_T_FACE_END);

    TOPIC("Hair & Accessories", RB_T_ACC);
    POPUP("Hair", rbx::H_COUNT - 1, rbx::H_CLASSIC, RBX_HAIR_MENU, RB_HAIR);
    COLOR("Hair Color", 106, 57, 9, RB_HAIRC);
    POPUP("Hat", rbx::HT_COUNT - 1, rbx::HT_NONE, RBX_HAT_MENU, RB_HAT);
    COLOR("Hat Color", 196, 40, 28, RB_HATC);
    COLOR("Hat Trim Color", 27, 42, 53, RB_HATC2);
    POPUP("Face Accessory", rbx::FA_COUNT - 1, rbx::FA_NONE, RBX_FACEACC_MENU, RB_FACEACC);
    POPUP("Back Accessory", rbx::BA_COUNT - 1, rbx::BA_NONE, RBX_BACK_MENU, RB_BACKACC);
    COLOR("Accessory Color", 27, 42, 53, RB_ACCC);
    SLIDER("Hair / Cape Swing %", 0, 300, 0, 200, 100, PF_Precision_INTEGER, RB_SWING);
    ENDT(RB_T_ACC_END);

    TOPIC("Animation", RB_T_ANIM);
    {
        static std::string menu = animMenu();
        const int n = rbx::libraryCount() + 3;
        POPUP("Move", n, 2 + rbx::findClip("Dance (Default)"), menu.c_str(), RB_ANIM);
        static std::string menuB = std::string("None|") + menu;
        POPUP("Second Move", n + 1, 1, menuB.c_str(), RB_ANIMB);
    }
    SLIDER("Switch Every (beats)", 0, 64, 0, 32, 8, PF_Precision_INTEGER, RB_SWITCH);
    SLIDER("Move Speed (x beats)", 0.125, 8, 0.25, 4, 1, PF_Precision_HUNDREDTHS, RB_SPEED);
    SLIDER("Start Offset (beats)", -64, 64, -8, 8, 0, PF_Precision_HUNDREDTHS, RB_OFFSET);
    SLIDER("Move Intensity %", 0, 200, 0, 150, 100, PF_Precision_INTEGER, RB_INTENS);
    CHECK("Mirror Move", 0, RB_MIRROR);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Facing", 0, RB_FACING);
    POPUP("Timing", 2, 1, "On the Beat (song / BPM)|Free (BPM only, ignore song)", RB_SYNC);
    SLIDER("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, RB_SEED);
    ENDT(RB_T_ANIM_END);

    TOPIC("Placement & Camera", RB_T_CAM);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Feet Position", 50, 88, 0, RB_POS);
    SLIDER("Avatar Height % of Frame", 2, 300, 10, 120, 62, PF_Precision_INTEGER, RB_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Camera Orbit", -20, RB_CAMYAW);
    SLIDER("Camera Pitch", -60, 80, -30, 60, 8, PF_Precision_TENTHS, RB_CAMPITCH);
    SLIDER("Field of View", 5, 110, 10, 90, 35, PF_Precision_TENTHS, RB_FOV);
    SLIDER("Zoom Punch On Hits %", 0, 100, 0, 40, 0, PF_Precision_INTEGER, RB_PUNCH);
    ENDT(RB_T_CAM_END);

    TOPIC("Look", RB_T_LOOK);
    POPUP("Lighting Style", 3, 1, "Roblox Plastic (Future)|Classic Flat (2008)|Toon", RB_STYLE);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Sun Direction", -35, RB_LANGLE);
    SLIDER("Sun Height", 5, 90, 5, 90, 50, PF_Precision_INTEGER, RB_LHEIGHT);
    CHECK("Self Shadows", 1, RB_SELFSH);
    CHECK("Ground Shadow", 1, RB_GROUNDSH);
    SLIDER("Ground Shadow Opacity %", 0, 100, 0, 100, 45, PF_Precision_INTEGER, RB_SHOP);
    SLIDER("Outline Width (px)", 0, 20, 0, 8, 0, PF_Precision_TENTHS, RB_OUTLINE);
    COLOR("Outline Color", 0, 0, 0, RB_OUTLINEC);
    POPUP("Background", 3, 1, "Over This Layer|Baseplate + Sky|Avatar Only (transparent)", RB_BG);
    POPUP("Quality", 3, 2, "Draft (1x)|Good (2x AA)|Best (3x AA)", RB_QUALITY);
    ENDT(RB_T_LOOK_END);

    TOPIC("Pose Sliders (keyframe / mocap)", RB_T_POSE);
    POPUP("Pose Sliders", 3, 1, "Off|Add to the Move|Replace the Move (mocap)", RB_SLMODE);
    SLIDER("Root X (studs)", -200, 200, -10, 10, 0, PF_Precision_HUNDREDTHS, RB_ROOTX);
    SLIDER("Root Y (studs)", -200, 200, -5, 10, 0, PF_Precision_HUNDREDTHS, RB_ROOTY);
    SLIDER("Root Z (studs)", -200, 200, -10, 10, 0, PF_Precision_HUNDREDTHS, RB_ROOTZ);
    SLIDER("Body Lean", -1080, 1080, -90, 90, 0, PF_Precision_TENTHS, RB_LEAN);
    SLIDER("Body Turn", -3600, 3600, -180, 180, 0, PF_Precision_TENTHS, RB_YAW);
    SLIDER("Body Roll", -1080, 1080, -90, 90, 0, PF_Precision_TENTHS, RB_ROLL);
    {
        char names[rbx::NJ * 3][48];
        static const char* ax[3] = { "Swing", "Twist", "Out" };
        for (int j = 0; j < rbx::NJ; ++j) for (int c = 0; c < 3; ++c) {
            char* n = names[j * 3 + c];
            PF_SPRINTF(n, "%s %s", rbx::kJointNames[j], ax[c]);
            AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX(n, -1080, 1080, -180, 180, 0, PF_Precision_TENTHS, 0, 0, RB_J0 + j * 3 + c);
        }
    }
    ENDT(RB_T_POSE_END);

    ZTAE_ADD_MUSIC(RB_MUSIC, 6)

    TOPIC("3D Camera", RB_T_3D);
    CHECK("3D Camera (follow the comp camera)", 0, RB_CAM3D);
    SLIDER("Avatar Z (px, comp space)", -100000, 100000, -3000, 3000, 0, PF_Precision_TENTHS, RB_Z3D);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Avatar Y Rotation", 0, RB_ROTY3D);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Avatar X Rotation", 0, RB_ROTX3D);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Avatar Z Rotation", 0, RB_ROTZ3D);
    SLIDER("Avatar Scale (px per stud)", 1, 2000, 10, 400, 100, PF_Precision_TENTHS, RB_PXSTUD);
    ENDT(RB_T_3D_END);
    AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Roblox Avatar", "Load from Roblox...", 0, PF_ParamFlag_SUPERVISE, RB_BTN_ROBLOX);
    AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Picture", "Avatar from Image...", 0, PF_ParamFlag_SUPERVISE, RB_BTN_IMAGE);
    TOPIC("Exact Avatar (Roblox Studio export)", RB_T_EXACT);
    POPUP("Head", 3, 1, RBX_HEADMODE_MENU, RB_HEADMODE);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Real Head Picture Layer", PF_LayerDefault_NONE, RB_HEADLAYER);
    SLIDER("Exact Body Slot (0 = blocky)", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, RB_MESHSLOT);
    AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Studio Export", "Load Studio Export...", 0, PF_ParamFlag_SUPERVISE, RB_BTN_STUDIO);
    ENDT(RB_T_EXACT_END);
    TOPIC("Cinematic Lighting", RB_T_LIGHT);
    POPUP("Light Preset", rbx::LP_COUNT - 1, rbx::LP_STUDIO, RBX_LIGHT_MENU, RB_LPRESET);
    CHECK("Lights Follow Camera", 1, RB_LCAM);
    SLIDER("Key Light %", 0, 400, 0, 200, 100, PF_Precision_INTEGER, RB_KEYINT);
    COLOR("Key Tint", 255, 255, 255, RB_KEYCOL);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Key Angle (offset)", 0, RB_KEYAZ);
    SLIDER("Key Height (offset)", -90, 90, -60, 60, 0, PF_Precision_INTEGER, RB_KEYEL);
    SLIDER("Fill Light %", 0, 400, 0, 200, 100, PF_Precision_INTEGER, RB_FILLINT);
    COLOR("Fill Tint", 255, 255, 255, RB_FILLCOL);
    SLIDER("Rim Light %", 0, 400, 0, 250, 100, PF_Precision_INTEGER, RB_RIMINT);
    COLOR("Rim Tint", 255, 255, 255, RB_RIMCOL);
    SLIDER("Rim Width %", 20, 400, 30, 250, 100, PF_Precision_INTEGER, RB_RIMWIDTH);
    SLIDER("Ambient %", 0, 400, 0, 200, 100, PF_Precision_INTEGER, RB_AMBINT);
    SLIDER("Highlights %", 0, 400, 0, 200, 100, PF_Precision_INTEGER, RB_SPEC);
    SLIDER("Glossiness %", 10, 400, 25, 250, 100, PF_Precision_INTEGER, RB_GLOSS);
    SLIDER("Ambient Occlusion %", 0, 200, 0, 150, 100, PF_Precision_INTEGER, RB_AO);
    SLIDER("Contact Shadow %", 0, 200, 0, 150, 100, PF_Precision_INTEGER, RB_CONTACT);
    ENDT(RB_T_LIGHT_END);

    out_data->num_params = RB_NUM_PARAMS;
    return PF_Err_NONE;
}

// A layer param as a texture sampler (u, v in 0..1, v down; straight rgba out).
struct LayerTex {
    PF_ParamDef hold; bool out = false; View v;
    void acquire(PF_InData* in_data, int idx) {
        AEFX_CLR_STRUCT(hold);
        const A_long step = in_data->time_step ? in_data->time_step : 1;
        if (PF_CHECKOUT_PARAM(in_data, idx, in_data->current_time, step, in_data->time_scale, &hold) == PF_Err_NONE) {
            out = true;
            if (hold.u.ld.data) v.init(&hold.u.ld);
        }
    }
    void release(PF_InData* in_data) { if (out) PF_CHECKIN_PARAM(in_data, &hold); out = false; }
    rbx::Sampler sampler() const {
        rbx::Sampler s; if (!v.valid()) return s;
        const View vv = v;
        s.fn = [vv](float u, float t, float* c) {
            float x = u * vv.w - 0.5f, y = t * vv.h - 0.5f;
            int x0 = (int)std::floor(x), y0 = (int)std::floor(y); float fx = x - x0, fy = y - y0;
            float acc[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                int xx = std::min(vv.w - 1, std::max(0, x0 + i)), yy = std::min(vv.h - 1, std::max(0, y0 + j));
                float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy), p[4]; vv.get(xx, yy, p);
                acc[0] += p[0] * p[3] * w; acc[1] += p[1] * p[3] * w; acc[2] += p[2] * p[3] * w; acc[3] += p[3] * w;
            }
            if (acc[3] > 1e-5f) { c[0] = acc[0] / acc[3]; c[1] = acc[1] / acc[3]; c[2] = acc[2] / acc[3]; } else c[0] = c[1] = c[2] = 0;
            c[3] = acc[3];
        };
        return s;
    }
};

static rbx::RGB colorOf(PF_ParamDef* p) { const PF_Pixel& c = p->u.cd.value; return rbx::rgb8(c.red, c.green, c.blue); }

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    View src, dst; src.init(&params[RB_INPUT]->u.ld); dst.init(output);
    if (!dst.valid()) return PF_Err_NONE;
    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    auto pop = [&](int i) { return (int)params[i]->u.pd.value; };
    auto chk = [&](int i) { return params[i]->u.bd.value != 0; };
    auto ang = [&](int i) { return (float)FIX_2_FLOAT(params[i]->u.ad.value); };

    const double t = in_data->time_scale ? (double)in_data->current_time / in_data->time_scale : 0.0;
    const float fps = in_data->time_step ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;

    // ---- avatar
    rbx::Rig rig = pop(RB_RIG) == 2 ? rbx::makeR6() : rbx::makeR15();
    // exact body: a cached mesh pack in %APPDATA%\ZT Robloxify\mesh (written by the Load Studio Export button)
    std::shared_ptr<const rbx::MeshPack> mpk;
    {
        const int slot = (int)(f(RB_MESHSLOT) + 0.5f);
        const char* ad = std::getenv("APPDATA");
        if (slot > 0 && ad) {
            char path[1024]; std::snprintf(path, sizeof(path), "%s\\ZT Robloxify\\mesh\\slot_%d.ztrbxm", ad, slot);
            mpk = rbx::loadMeshPack(path);
            if (mpk) rig = rbx::makeRigFromPack(*mpk);
        }
    }
    rbx::Avatar av; av.r15 = rig.r15;
    av.body[rbx::CS_HEAD] = colorOf(params[RB_HEADC]); av.body[rbx::CS_TORSO] = colorOf(params[RB_TORSOC]);
    av.body[rbx::CS_LARM] = colorOf(params[RB_LARMC]); av.body[rbx::CS_RARM] = colorOf(params[RB_RARMC]);
    av.body[rbx::CS_LLEG] = colorOf(params[RB_LLEGC]); av.body[rbx::CS_RLEG] = colorOf(params[RB_RLEGC]);
    av.width = f(RB_WIDTH) / 100.0f; av.height = f(RB_HEIGHT) / 100.0f; av.headScale = f(RB_HEADSCALE) / 100.0f;
    av.shirt = pop(RB_SHIRT); av.shirtCol = colorOf(params[RB_SHIRTC]); av.shirtCol2 = colorOf(params[RB_SHIRTC2]);
    av.pants = pop(RB_PANTS); av.pantsCol = colorOf(params[RB_PANTSC]); av.shoes = chk(RB_SHOES); av.shoeCol = colorOf(params[RB_SHOEC]);
    av.clothShade = f(RB_CLSHADE) / 100.0f;
    av.face = pop(RB_FACE); av.expr = pop(RB_EXPR) - 1; av.blink = chk(RB_BLINK); av.blinkRate = f(RB_BLINKRATE); av.eyeCol = colorOf(params[RB_EYEC]);
    av.hair = pop(RB_HAIR); av.hairCol = colorOf(params[RB_HAIRC]); av.hat = pop(RB_HAT); av.hatCol = colorOf(params[RB_HATC]); av.hatCol2 = colorOf(params[RB_HATC2]);
    av.faceAcc = pop(RB_FACEACC); av.backAcc = pop(RB_BACKACC); av.accCol = colorOf(params[RB_ACCC]);

    LayerTex shirtT, pantsT, faceT, headT;
    shirtT.acquire(in_data, RB_SHIRT_TPL); pantsT.acquire(in_data, RB_PANTS_TPL);
    if (av.face == rbx::F_CUSTOM) faceT.acquire(in_data, RB_FACE_LAYER);
    av.headMode = pop(RB_HEADMODE) - 1;
    if (av.headMode == rbx::HM_PICTURE) { headT.acquire(in_data, RB_HEADLAYER); av.headTex = headT.sampler(); }
    av.shirtTpl = shirtT.sampler(); av.pantsTpl = pantsT.sampler(); av.faceTex = faceT.sampler();

    // ---- beat clock
    Music M; readMusic(params, RB_MUSIC, M);
    const bool freeRun = pop(RB_SYNC) == 2;
    std::vector<float> beatT; std::vector<Hit> nearHits;
    if (!freeRun && M.source == SRC_SONG && in_data->inter.checkout_layer_audio) {
        std::shared_ptr<const std::vector<Hit>> all = songHits(in_data, RB_MUSIC + MB_LAYER, M, fps);
        if (all) {
            const double sync = M.syncFrames / std::max(1.0f, fps);
            for (const Hit& h : *all) if (passes(h, M.react, M.minS)) beatT.push_back((float)(std::floor((h.t + sync) * fps + 0.5) / fps));
            M.songOk = true;
        }
    }
    fetchHits(in_data, RB_MUSIC + MB_LAYER, M, t, 2.0, 0.5, fps, nearHits);
    const float bpm = M.bpm, first = M.firstBeat + M.syncFrames / std::max(1.0f, fps);

    rbx::AnimSettings AS;
    AS.anim = pop(RB_ANIM); AS.animB = pop(RB_ANIMB) - 1; AS.switchBeats = f(RB_SWITCH); AS.speed = f(RB_SPEED);
    AS.offsetBeats = f(RB_OFFSET); AS.intensity = f(RB_INTENS) / 100.0f; AS.mirror = chk(RB_MIRROR); AS.seed = (uint32_t)f(RB_SEED);
    AS.sliderMode = pop(RB_SLMODE) - 1;
    AS.sliders.rootPos = rbx::V3(f(RB_ROOTX), f(RB_ROOTY), f(RB_ROOTZ));
    AS.sliders.lean = f(RB_LEAN); AS.sliders.yaw = f(RB_YAW); AS.sliders.roll = f(RB_ROLL);
    for (int j = 0; j < rbx::NJ; ++j) AS.sliders.set(j, f(RB_J0 + j * 3), f(RB_J0 + j * 3 + 1), f(RB_J0 + j * 3 + 2));
    const float facing = ang(RB_FACING);

    auto poseAt = [&](double tt, int& ex) {
        float bl; float B = rbx::beatClock(beatT, (float)tt, bpm, first, bl);
        rbx::Pose p = rbx::animate(AS, B, (float)tt, bl, ex);
        p.yaw += facing; return p;
    };
    int ex = rbx::X_NEUTRAL;
    rbx::Pose pose = poseAt(t, ex);
    // the slider keyframes are only known at this time: the lagged pose reuses them (fine for secondary motion)
    rbx::Dangle dg;
    {
        int e2; rbx::Pose pa = poseAt(t - 1.0 / fps, e2);
        std::vector<rbx::PartXf> x0, x1;
        rbx::solve(rig, pose, av, x0, rbx::V3()); rbx::solve(rig, pa, av, x1, rbx::V3());
        rbx::V3 v = (x0[rbx::P_HEAD].c - x1[rbx::P_HEAD].c) * fps;
        rbx::V3 lv = x0[rbx::P_TORSO].R.applyT(v);
        float k = f(RB_SWING) / 100.0f;
        dg.swingX = rbx::clampf(lv.z * 6.0f * k, -60, 60); dg.swingZ = rbx::clampf(-lv.x * 6.0f * k, -45, 45);
    }
    rbx::Scene sc; sc.mesh = mpk; rbx::buildScene(sc, rig, av, pose, dg, rbx::V3());
    sc.face.expr = av.expr == rbx::X_AUTO ? ex : av.expr;
    sc.face.forced = av.expr != rbx::X_AUTO;
    sc.face.open = av.blink ? rbx::blinkOpen((float)t, (uint32_t)f(RB_SEED) * 31u + 17u, av.blinkRate) : 1.0f;
    // last hit for the mouth and zoom punch (1-beat reactions)
    float sinceHit = 99.0f, hitS = 0;
    for (const Hit& h : nearHits) if (passes(h, M.react, M.minS) && h.t <= t + 1e-4 && t - h.t < sinceHit) { sinceHit = (float)(t - h.t); hitS = h.s; }
    sc.face.talk = f(RB_TALK) / 100.0f * std::exp(-sinceHit * 9.0f) * std::max(0.5f, hitS);

    // ---- camera
    const int W = dst.w, H = dst.h;
    float fx = (float)FIX_2_FLOAT(params[RB_POS]->u.td.x_value), fy = (float)FIX_2_FLOAT(params[RB_POS]->u.td.y_value);
    float hpx = f(RB_SIZE) / 100.0f * H * (1.0f + f(RB_PUNCH) / 100.0f * std::exp(-sinceHit * 10.0f));
    rbx::Camera cam = rbx::makeCamera(W, H, fx, fy, hpx, ang(RB_CAMYAW), f(RB_CAMPITCH), f(RB_FOV));
    if (chk(RB_CAM3D)) {
        // The avatar stands in comp 3D space: feet at (Feet Position x, y, Avatar Z), Y up, 1 stud = Scale px.
        // The comp camera (or AE's default camera when there is none) is expressed in the avatar's own space,
        // so the same ray-caster draws it - shading, faces and accessories stay right from any angle.
        const float ds = ztfx::dsx(in_data);
        const float compH = H / std::max(0.001f, ds);
        const float fallback = (compH * 0.5f) / std::tan(rbx::rad(std::max(5.0f, f(RB_FOV))) * 0.5f);
        ztfx::CamAE ca = ztfx::readCamAE(in_data, (float)W, (float)H, fallback, true);
        const rbx::V3 P(fx, fy, f(RB_Z3D) * ds);
        const float s = std::max(0.01f, f(RB_PXSTUD) * ds);
        const rbx::M3 Rav = rbx::rotY(rbx::rad(ang(RB_ROTY3D))) * rbx::rotX(rbx::rad(ang(RB_ROTX3D))) * rbx::rotZ(rbx::rad(-ang(RB_ROTZ3D)));
        // comp space (x right, y down, z into the screen) -> avatar space: D = diag(1,-1,-1), then undo the avatar rotation
        auto toAv = [&](rbx::V3 v) { return Rav.applyT(rbx::V3(v.x, -v.y, -v.z)); };
        rbx::Camera c3;
        c3.pos = toAv(rbx::V3(ca.px, ca.py, ca.pz) - P) * (1.0f / s);
        c3.right = rbx::norm(toAv(rbx::V3(ca.xx, ca.xy, ca.xz)));
        c3.up = rbx::norm(toAv(rbx::V3(-ca.yx, -ca.yy, -ca.yz)));
        c3.fwd = rbx::norm(toAv(rbx::V3(ca.zx, ca.zy, ca.zz)));
        c3.focal = ca.dist; c3.cx = ca.cx; c3.cy = ca.cy;
        cam = c3;
    }

    rbx::Look L; L.style = pop(RB_STYLE) - 1; L.shadows = chk(RB_SELFSH);
    { float a = rbx::rad(ang(RB_LANGLE)), e = rbx::rad(f(RB_LHEIGHT)); L.lightDir = rbx::norm(rbx::V3(std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e))); }
    L.outlinePx = f(RB_OUTLINE) * ztfx::dsx(in_data);
    L.outlineCol = colorOf(params[RB_OUTLINEC]);
    {   // the light rig: preset, then multipliers and colour tints
        rbx::applyLightPreset(L, pop(RB_LPRESET));
        L.camRelative = chk(RB_LCAM);
        auto tint = [&](int idx, rbx::V3& v) { rbx::RGB c = colorOf(params[idx]); v = rbx::V3(v.x * c.r, v.y * c.g, v.z * c.b); };
        tint(RB_KEYCOL, L.keyCol); tint(RB_FILLCOL, L.fillCol); tint(RB_RIMCOL, L.rimCol);
        L.keyInt *= f(RB_KEYINT) / 100.0f; L.fillInt *= f(RB_FILLINT) / 100.0f; L.rimInt *= f(RB_RIMINT) / 100.0f; L.rim2Int *= f(RB_RIMINT) / 100.0f;
        L.rimSpread = std::max(0.2f, f(RB_RIMWIDTH) / 100.0f);   // wider band in from the silhouette
        L.ambInt *= f(RB_AMBINT) / 100.0f; L.specInt *= f(RB_SPEC) / 100.0f; L.gloss *= f(RB_GLOSS) / 100.0f;
        L.ao *= f(RB_AO) / 100.0f; L.contact *= f(RB_CONTACT) / 100.0f;
        L.keyAz += ang(RB_KEYAZ); L.keyEl += f(RB_KEYEL);
    }
    const int bg = pop(RB_BG);
    rbx::RenderOpts RO; RO.ss = pop(RB_QUALITY); RO.baseplate = bg == 2; RO.groundShadow = chk(RB_GROUNDSH); RO.shadowOpacity = f(RB_SHOP) / 100.0f;

    rbx::Target T; T.init(W, H);
    rbx::render(sc, cam, L, RO, T);
    shirtT.release(in_data); pantsT.release(in_data); faceT.release(in_data); headT.release(in_data);

    // ---- composite
    const bool haveSrc = src.valid();
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        size_t i = (size_t)y * W + x;
        const float* a = &T.rgba[i * 4];
        float c[4] = { 0, 0, 0, 0 };
        if (bg == 1 && haveSrc && x < src.w && y < src.h) src.get(x, y, c);
        float sh = (!RO.baseplate && T.depth[i] < 0) ? -T.depth[i] : 0.0f;
        float o[4];
        if (bg == 3) {   // avatar only: shadow as black with alpha
            float sa = sh * (1 - a[3]);
            o[3] = a[3] + sa;
            for (int k = 0; k < 3; ++k) o[k] = o[3] > 1e-5f ? a[k] / o[3] : 0;
        } else {
            // premultiplied over: background (with ground shadow darkening)
            float ba = c[3];
            float pr[3] = { c[0] * ba * (1 - sh), c[1] * ba * (1 - sh), c[2] * ba * (1 - sh) };
            if (RO.baseplate) { ba = 0; pr[0] = pr[1] = pr[2] = 0; }
            float oa = a[3] + ba * (1 - a[3]);
            for (int k = 0; k < 3; ++k) { float v = a[k] + pr[k] * (1 - a[3]); o[k] = oa > 1e-5f ? v / oa : 0; }
            o[3] = oa;
        }
        dst.put(x, y, o);
    }
    if (M.meter) drawMeter(dst, nearHits, t, M.react, M.minS, M.songOk, ztfx::dsx(in_data));
    return PF_Err_NONE;
}

// ---- buttons: ExtendScript on this effect's layer (the panel's host.jsx does the work, python runs the loader)

static void runButton(PF_InData* in_data, int mode) {   // 0 picture, 1 Roblox username, 2 Studio export
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return;
    SPBasicSuite* bas = in_data->pica_basicP;
    const AEGP_PFInterfaceSuite1* pfS = nullptr; const AEGP_LayerSuite5* lyS = nullptr; const AEGP_CompSuite10* cpS = nullptr;
    const AEGP_ItemSuite9* itS = nullptr; const AEGP_UtilitySuite6* utS = nullptr; const AEGP_MemorySuite1* meS = nullptr;
    auto get = [&](const char* n, int v, const void** o) { if (bas->AcquireSuite(n, v, o) != kSPNoError || !*o) *o = nullptr; };
    get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, (const void**)&pfS); get(kAEGPLayerSuite, kAEGPLayerSuiteVersion5, (const void**)&lyS);
    get(kAEGPCompSuite, kAEGPCompSuiteVersion10, (const void**)&cpS); get(kAEGPItemSuite, kAEGPItemSuiteVersion9, (const void**)&itS);
    get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, (const void**)&utS); get(kAEGPMemorySuite, kAEGPMemorySuiteVersion1, (const void**)&meS);
    if (pfS && lyS && cpS && itS && utS && meS && utS->AEGP_ExecuteScript) {
        const AEGP_PluginID pid = hostRegistration.id;
        AEGP_LayerH lh = nullptr; AEGP_CompH ch = nullptr; AEGP_ItemH ih = nullptr; A_long li = -1, iid = 0;
        if (pid && !pfS->AEGP_GetEffectLayer(in_data->effect_ref, &lh) && lh && !lyS->AEGP_GetLayerIndex(lh, &li) &&
            !lyS->AEGP_GetLayerParentComp(lh, &ch) && ch && !cpS->AEGP_GetItemFromComp(ch, &ih) && ih && !itS->AEGP_GetItemID(ih, &iid)) {
            char hdr[128];
            std::snprintf(hdr, sizeof(hdr), "var C=%ld,LI=%ld,MODE=%d,ROBLOX=%d;", (long)iid, (long)(li + 1), mode, mode == 1 ? 1 : 0);
            // The real work is QUEUED with app.scheduleTask: editing the project (imports, new layers, this
            // effect's own params) from inside the USER_CHANGED_PARAM callback crashes AE. Queued, it runs a
            // moment later on AE's idle loop, outside the callback.
            std::string script = std::string("$.global.__ztrbxBtn=function(){") + hdr + R"JS(
try{var comp=null,i;for(i=1;i<=app.project.numItems;i++){var it=app.project.item(i);if(it instanceof CompItem&&it.id==C){comp=it;break;}}
if(!comp||LI<1||LI>comp.numLayers)return "nolayer";var L=comp.layer(LI);
var ext=$.getenv("APPDATA")+"\\Adobe\\CEP\\extensions\\com.zinktools.robloxify",host=new File(ext+"\\host.jsx");
if(!host.exists){alert("ZT Robloxify: the panel files are missing ("+ext+"). Reinstall ZT Robloxify.");return "nohost";}
$.evalFile(host);
var wd=new Folder(Folder.myDocuments.fsName+"\\ZT Robloxify");if(!wd.exists)wd.create();
var arg,out,cmdName;
if(ROBLOX){var who=prompt("ZT Robloxify - load a Roblox avatar\nRoblox username or user ID:","");if(!who)return "cancel";
 who=String(who).replace(/^\s+|\s+$/g,"").replace(/^@/,"");
 if(!/^[A-Za-z0-9_]{1,40}$/.test(who)){alert("ZT Robloxify: \""+who+"\" is not a Roblox username or ID.");return "bad";}
 arg=who;cmdName="roblox";out=wd.fsName+"\\roblox_"+who+"_"+(new Date().getTime())+".json";}
else if(MODE==2){var g0=File.openDialog("ZT Robloxify - pick the avatar exported from Roblox Studio (Save / Export > Export as glTF)","glTF:*.gltf;*.glb");if(!g0)return "cancel";
 arg=g0.fsName;cmdName="studio";out=wd.fsName+"\\studio_"+(new Date().getTime())+".json";}
else{var f0=File.openDialog("ZT Robloxify - pick a picture of the person / character","Images:*.png;*.jpg;*.jpeg;*.webp;*.bmp");if(!f0)return "cancel";
 arg=f0.fsName;cmdName="avatar";out=wd.fsName+"\\avatar_"+(new Date().getTime())+".json";}
var res=rbxRunNow(ext+"\\bin\\robloxify.py",[cmdName,arg,out],out);
if(res!=="ok"){alert("ZT Robloxify: "+res);return "fail";}
var fr=new File(out);fr.encoding="UTF-8";fr.open("r");var a=eval("("+fr.read()+")");fr.close();
if(a.error){alert("ZT Robloxify: "+a.error);return "err";}
app.beginUndoGroup(MODE==1?"ZT Robloxify: load from Roblox":(MODE==2?"ZT Robloxify: exact avatar":"ZT Robloxify: avatar from image"));
var r=MODE>=1?rbxApplyRobloxToLayer(comp,L,a,MODE==1):rbxApplyLookToLayer(L,a);
app.endUndoGroup();
if(MODE==1&&r==="ok"&&a.roblox&&rbxStudioInstalled()){try{rbxStartExact(comp.id,L.id,L.index,String(a.roblox.id));}catch(ex){}}return r;}catch(err){try{app.endUndoGroup();}catch(z){}alert("ZT Robloxify: "+err.toString()+(err.line?" (line "+err.line+")":""));return "err";}};
app.scheduleTask("$.global.__ztrbxBtn()",60,false);
)JS";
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
    const PF_UserChangedParamExtra* ex = reinterpret_cast<const PF_UserChangedParamExtra*>(extra);
    if (!ex) return PF_Err_NONE;
    if (ex->param_index == RB_BTN_ROBLOX) runButton(in_data, 1);
    else if (ex->param_index == RB_BTN_IMAGE) runButton(in_data, 0);
    else if (ex->param_index == RB_BTN_STUDIO) runButton(in_data, 2);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
                                           PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE;
    ZTFX_LICENSE_GATE();
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:        err = About(in_data, out_data, params, output); break;
            case PF_Cmd_GLOBAL_SETUP: err = GlobalSetup(in_data, out_data, params, output); break;
            case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            case PF_Cmd_USER_CHANGED_PARAM: err = UserChangedParam(in_data, out_data, params, extra); break;
            default: break;
        }
    } catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
    return err;
}
