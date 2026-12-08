/*
 * ZT Manga Edit -- a whole manga-edit shot from one panel, in one effect.
 *
 * Drop it on a manga panel (ink on paper, or a cutout PNG), pick a Shot Look,
 * and it builds the shot the way an editor stacks it by hand: the subject is
 * keyed off the paper, toned, set against a backdrop on a slower plane, given
 * a defocused occluder on a faster one, lit (backlight, wrap, rays, anamorphic
 * streak, rainbow ghost, shafts), dressed with an energy effect (fire,
 * lightning, fire bolts, neon outline, explosion, glow orb), overlaid (pseudo
 * print, ink mass, halftone, paper), dusted with particles, finished (bloom,
 * diffusion, grade, vignette, fringe, grain, bars) and cut in and out with a
 * transition -- all timed off Start Time and Shot Length, so the camera move
 * and the transitions need no keyframes.
 *
 * The 23 looks are the treatments measured off a 28-shot reference edit; see
 * MANGA_EDIT_GUIDE.md. All visual logic is in ZTFX_MangaEdit.h so
 * tests/mangaedit_preview.cpp renders the identical code offline.
 *
 * Control convention (same as ZT Finish Stack): amounts marked "+" ADD to
 * what the look set, sizes marked "%" SCALE it, popups offer "From Look", and
 * the colour swatches apply only when "Look Sets Colors" is off.
 */

#include "ZTFX_Common.h"
#include "ZTFX_MangaEdit.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztfx::medit;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Param indices. INPUT is 0. NEVER reorder or remove -- saved projects address
// params by index. New params go at the end, in a new topic.
enum {
    ME_INPUT = 0,

    ME_LOOK, ME_LOOK_STR, ME_LOOK_COLORS, ME_OUTPUT, ME_MIX,

    ME_T_TIME, ME_START, ME_LENGTH, ME_T_TIME_END,

    ME_T_SUBJECT, ME_KEY_MODE, ME_MATTE_LAYER, ME_PAPER_WHITE, ME_KEY_SOFT, ME_CHOKE, ME_T_SUBJECT_END,

    ME_T_TONE, ME_TONE_MODE, ME_TONE_AMT, ME_SH_COLOR, ME_MID_COLOR, ME_HI_COLOR, ME_INK_BLACK,
    ME_KEEP_COLOR, ME_T_TONE_END,

    ME_T_BD, ME_BD_MODE, ME_BD_LAYER, ME_BD_TOP, ME_BD_BOT, ME_BD_HORIZON, ME_BD_DETAIL, ME_BD_BLUR,
    ME_BD_EXPOSURE, ME_T_BD_END,

    ME_T_CAM, ME_CAM_MOVE, ME_CAM_AMT, ME_CAM_PAR, ME_SHAKE, ME_SHAKE_SPEED, ME_ROLL, ME_T_CAM_END,

    ME_T_FOCUS, ME_DEFOCUS, ME_FOCUS_Y, ME_FOCUS_RANGE, ME_T_FOCUS_END,

    ME_T_FG, ME_FG_MODE, ME_FG_LAYER, ME_FG_AMT, ME_FG_COLOR, ME_FG_SCALE, ME_FG_BLUR, ME_T_FG_END,

    ME_T_LIGHT, ME_LIGHT_POS, ME_LIGHT_COLOR, ME_BACKLIGHT, ME_WRAP, ME_RAYS, ME_RAY_LEN, ME_STREAK,
    ME_STREAK_LEN, ME_STREAK_COLOR, ME_GHOST, ME_SHAFTS, ME_SHAFT_ANGLE, ME_SHAFT_COLOR, ME_T_LIGHT_END,

    ME_T_FX, ME_FX_MODE, ME_FX_AMT, ME_FX_A, ME_FX_B, ME_FX_SCALE, ME_FX_SPEED, ME_T_FX_END,

    ME_T_IMP, ME_IMP_MODE, ME_IMP_TIME, ME_IMP_FRAMES, ME_IMP_THRESH, ME_T_IMP_END,

    ME_T_OVL, ME_TEXT_MODE, ME_TEXT_LAYER, ME_TEXT_AMT, ME_TEXT_SCALE, ME_TEXT_SIDE, ME_INK_MASS,
    ME_HALFTONE, ME_PAPER_GRAIN, ME_T_OVL_END,

    ME_T_PT, ME_PT_MODE, ME_PT_AMT, ME_PT_COUNT, ME_PT_SIZE, ME_PT_COLOR, ME_T_PT_END,

    ME_T_TR, ME_TR_IN, ME_TR_IN_DUR, ME_TR_OUT, ME_TR_OUT_DUR, ME_T_TR_END,

    ME_T_FIN, ME_BLOOM, ME_BLOOM_RADIUS, ME_DIFFUSION, ME_EXPOSURE, ME_CONTRAST, ME_SATURATION,
    ME_VIGNETTE, ME_VIG_COLOR, ME_FRINGE, ME_GRAIN, ME_LETTERBOX, ME_SEED, ME_T_FIN_END,

    ME_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Manga Edit v%d.%d\r"
               "A whole manga-edit shot from one panel: paper key, duotone or "
               "tritone, backdrop, 2.5D camera, defocused foreground, backlight "
               "and rays, anamorphic streak, fire / lightning / neon / "
               "explosion, impact frames, print and ink overlays, particles, "
               "bloom, grade and a transition in and out.\r\r"
               "23 Shot Looks. The camera move and the transitions run off "
               "Start Time and Shot Length, so a shot needs no keyframes. "
               "Output shows each stage on its own.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the camera, transitions, fire, bolts, particles and
    // grain all move with the clock when nothing is keyframed.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define ME_SLIDER(NAME, LO, HI, SLO, SHI, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX(NAME, LO, HI, SLO, SHI, DFLT, PREC, 0, 0, ID)
#define ME_PLUS(NAME, ID) ME_SLIDER(NAME, -100, 100, -100, 100, 0, PF_Precision_TENTHS, ID)
#define ME_PCT(NAME, ID)  ME_SLIDER(NAME, 10, 400, 25, 200, 100, PF_Precision_TENTHS, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shot Look", 24, 2,
        "Custom (Neutral)|Backlit Silhouette|Blue Meadow|Inferno|Paper Memory|"
        "Flower Rush|Summer Sky|Cold Close-Up|Impact Cut|Crimson Neon|"
        "Flame Bolts|Blood Flare|Detonation|Red Storm|Brick Shafts|Sepia Ink|"
        "Newsprint Ghost|Ink Mass|Red Orb|Dark Throne|White Doorway|"
        "High-Key Memory|Flower Grave|Lavender Flare", ME_LOOK);
    ME_SLIDER("Look Strength", 0, 200, 0, 150, 100, PF_Precision_TENTHS, ME_LOOK_STR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Look Sets Colors", 1, 0, ME_LOOK_COLORS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 8, 1,
        "Finished|Subject Matte|Toned Panel|Backdrop|Depth Planes|Light Pass|"
        "Energy Pass|Before Finish", ME_OUTPUT);
    ME_SLIDER("Effect Mix", 0, 100, 0, 100, 100, PF_Precision_TENTHS, ME_MIX);

    // ----------------------------------------------------------- timing ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Shot Timing", 0, ME_T_TIME);
    ME_SLIDER("Start Time (s)", -600, 3600, 0, 30, 0, PF_Precision_HUNDREDTHS, ME_START);
    ME_SLIDER("Shot Length (s)", 0.05f, 60, 0.2f, 6, 1.5f, PF_Precision_HUNDREDTHS, ME_LENGTH);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_TIME_END);

    // ---------------------------------------------------------- subject ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Subject Key", 0, ME_T_SUBJECT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Subject From", 5, 1,
                 "Auto|Paper Key|Layer Alpha|Matte Layer|Whole Panel", ME_KEY_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Subject Matte", PF_LayerDefault_NONE, ME_MATTE_LAYER);
    ME_SLIDER("Paper White", 40, 100, 50, 100, 82, PF_Precision_TENTHS, ME_PAPER_WHITE);
    ME_SLIDER("Key Softness (px)", 0, 20, 0, 8, 1.2f, PF_Precision_TENTHS, ME_KEY_SOFT);
    ME_SLIDER("Matte Choke (px)", -20, 20, -8, 8, 0, PF_Precision_TENTHS, ME_CHOKE);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_SUBJECT_END);

    // ------------------------------------------------------------- tone ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Tone", 0, ME_T_TONE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Tone", 4, 1, "From Look|Off|Duotone|Tritone", ME_TONE_MODE);
    ME_PLUS("Tone Amount +", ME_TONE_AMT);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Shadow Color", 8, 13, 23, ME_SH_COLOR);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Midtone Color", 115, 133, 153, ME_MID_COLOR);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Highlight Color", 255, 255, 255, ME_HI_COLOR);
    ME_PLUS("Ink Black +", ME_INK_BLACK);
    ME_PLUS("Keep Panel Color +", ME_KEEP_COLOR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_TONE_END);

    // --------------------------------------------------------- backdrop ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Backdrop", 0, ME_T_BD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Backdrop", 9, 1,
                 "From Look|None (Keep Paper)|Gradient Sky|Cloud Sky|White Glow|"
                 "Dark Void|Flower Field|Dusk Clouds|Layer", ME_BD_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Backdrop Layer", PF_LayerDefault_NONE, ME_BD_LAYER);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Backdrop Top", 89, 158, 217, ME_BD_TOP);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Backdrop Bottom", 235, 247, 255, ME_BD_BOT);
    ME_SLIDER("Horizon", 5, 95, 5, 95, 62, PF_Precision_TENTHS, ME_BD_HORIZON);
    ME_SLIDER("Backdrop Detail", 0, 100, 0, 100, 60, PF_Precision_TENTHS, ME_BD_DETAIL);
    ME_PCT("Backdrop Blur %", ME_BD_BLUR);
    ME_SLIDER("Backdrop Exposure +", -4, 4, -2, 2, 0, PF_Precision_HUNDREDTHS, ME_BD_EXPOSURE);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_BD_END);

    // ----------------------------------------------------------- camera ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Camera", 0, ME_T_CAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Camera Move", 9, 1,
                 "From Look|None|Push In|Pull Out|Drift Left|Drift Right|Rise|"
                 "Sink|Tilt Sway", ME_CAM_MOVE);
    ME_PCT("Move Amount %", ME_CAM_AMT);
    ME_SLIDER("Parallax %", 0, 200, 0, 200, 100, PF_Precision_TENTHS, ME_CAM_PAR);
    ME_PLUS("Shake +", ME_SHAKE);
    ME_PCT("Shake Speed %", ME_SHAKE_SPEED);
    ME_SLIDER("Roll (deg)", -45, 45, -15, 15, 0, PF_Precision_TENTHS, ME_ROLL);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_CAM_END);

    // ------------------------------------------------------------ focus ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Focus", 0, ME_T_FOCUS);
    ME_PLUS("Defocus +", ME_DEFOCUS);
    ME_SLIDER("Focus Height", 0, 100, 0, 100, 50, PF_Precision_TENTHS, ME_FOCUS_Y);
    ME_SLIDER("Focus Range", 0, 100, 0, 100, 35, PF_Precision_TENTHS, ME_FOCUS_RANGE);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_FOCUS_END);

    // ------------------------------------------------------- foreground ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Foreground", 0, ME_T_FG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Foreground", 7, 1,
                 "From Look|None|Leaf Canopy|Bush and Tree|Tree Trunk|"
                 "Flower Bank|Layer", ME_FG_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Foreground Layer", PF_LayerDefault_NONE, ME_FG_LAYER);
    ME_PLUS("Foreground Amount +", ME_FG_AMT);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Foreground Color", 5, 10, 18, ME_FG_COLOR);
    ME_PCT("Foreground Scale %", ME_FG_SCALE);
    ME_PCT("Foreground Blur %", ME_FG_BLUR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_FG_END);

    // ------------------------------------------------------------ light ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Light", 0, ME_T_LIGHT);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Light Position", 62, 30, 0, ME_LIGHT_POS);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Light Color", 255, 255, 255, ME_LIGHT_COLOR);
    ME_PLUS("Backlight +", ME_BACKLIGHT);
    ME_PLUS("Light Wrap +", ME_WRAP);
    ME_PLUS("Rays +", ME_RAYS);
    ME_PCT("Ray Length %", ME_RAY_LEN);
    ME_PLUS("Anamorphic Streak +", ME_STREAK);
    ME_PCT("Streak Length %", ME_STREAK_LEN);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Streak Color", 115, 158, 255, ME_STREAK_COLOR);
    ME_PLUS("Rainbow Ghost +", ME_GHOST);
    ME_PLUS("Light Shafts +", ME_SHAFTS);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Shaft Direction", 115, ME_SHAFT_ANGLE);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Shaft Color", 255, 89, 89, ME_SHAFT_COLOR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_LIGHT_END);

    // ----------------------------------------------------------- energy ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Energy FX", 0, ME_T_FX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Energy", 8, 1,
                 "From Look|None|Fire|Lightning|Fire Bolts|Neon Outline|"
                 "Explosion|Glow Orb", ME_FX_MODE);
    ME_PLUS("Energy Amount +", ME_FX_AMT);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Energy Color A", 255, 140, 26, ME_FX_A);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Energy Color B", 191, 26, 8, ME_FX_B);
    ME_PCT("Energy Scale %", ME_FX_SCALE);
    ME_PCT("Energy Speed %", ME_FX_SPEED);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_FX_END);

    // ----------------------------------------------------------- impact ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Impact Frames", 0, ME_T_IMP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Impact", 5, 1,
                 "From Look|None|Black and White|Red Ink|Inverting", ME_IMP_MODE);
    ME_SLIDER("Impact At (s into shot)", 0, 60, 0, 6, 0, PF_Precision_HUNDREDTHS, ME_IMP_TIME);
    ME_SLIDER("Impact Frames", 1, 9999, 1, 12, 2, PF_Precision_INTEGER, ME_IMP_FRAMES);
    ME_SLIDER("Impact Threshold", 0, 100, 0, 100, 50, PF_Precision_TENTHS, ME_IMP_THRESH);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_IMP_END);

    // --------------------------------------------------------- overlays ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Overlays", 0, ME_T_OVL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Print", 6, 1,
                 "From Look|None|Paragraph|Newsprint|Vertical Script|Layer", ME_TEXT_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Print Layer", PF_LayerDefault_NONE, ME_TEXT_LAYER);
    ME_PLUS("Print Amount +", ME_TEXT_AMT);
    ME_PCT("Print Scale %", ME_TEXT_SCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Overlay Side", 4, 1, "From Look|Full Frame|Left|Right", ME_TEXT_SIDE);
    ME_PLUS("Ink Mass +", ME_INK_MASS);
    ME_PLUS("Halftone +", ME_HALFTONE);
    ME_PLUS("Paper Texture +", ME_PAPER_GRAIN);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_OVL_END);

    // -------------------------------------------------------- particles ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Particles", 0, ME_T_PT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Particles", 6, 1,
                 "From Look|None|Dust Sparkle|Embers|Petals|Debris", ME_PT_MODE);
    ME_PLUS("Particle Amount +", ME_PT_AMT);
    ME_PCT("Particle Count %", ME_PT_COUNT);
    ME_PCT("Particle Size %", ME_PT_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Particle Color", 255, 255, 255, ME_PT_COLOR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_PT_END);

    // ------------------------------------------------------- transition ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Transition", 0, ME_T_TR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Transition In", 7, 1,
                 "From Look|None|White Flash|Black Fade|Blur Whip|Zoom Blur|"
                 "Ink Splat", ME_TR_IN);
    ME_SLIDER("In Duration (s)", 0, 5, 0, 1.5f, 0.25f, PF_Precision_HUNDREDTHS, ME_TR_IN_DUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Transition Out", 7, 1,
                 "From Look|None|White Flash|Black Fade|Blur Whip|Zoom Blur|"
                 "Ink Splat", ME_TR_OUT);
    ME_SLIDER("Out Duration (s)", 0, 5, 0, 1.5f, 0.2f, PF_Precision_HUNDREDTHS, ME_TR_OUT_DUR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_TR_END);

    // ----------------------------------------------------------- finish ----
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Finish", 0, ME_T_FIN);
    ME_PLUS("Bloom +", ME_BLOOM);
    ME_PCT("Bloom Radius %", ME_BLOOM_RADIUS);
    ME_PLUS("Diffusion +", ME_DIFFUSION);
    ME_SLIDER("Exposure +", -4, 4, -2, 2, 0, PF_Precision_HUNDREDTHS, ME_EXPOSURE);
    ME_PLUS("Contrast +", ME_CONTRAST);
    ME_PLUS("Saturation +", ME_SATURATION);
    ME_PLUS("Vignette +", ME_VIGNETTE);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Vignette Color", 0, 0, 0, ME_VIG_COLOR);
    ME_PLUS("Lens Fringe +", ME_FRINGE);
    ME_SLIDER("Grain +", -20, 20, -10, 10, 0, PF_Precision_HUNDREDTHS, ME_GRAIN);
    ME_PLUS("Letterbox +", ME_LETTERBOX);
    ME_SLIDER("Seed", 0, 9999, 0, 999, 7, PF_Precision_INTEGER, ME_SEED);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ME_T_FIN_END);

    out_data->num_params = ME_NUM_PARAMS;
    return PF_Err_NONE;
}

// ---------------------------------------------------------------- read -----

static inline float slider(PF_ParamDef* params[], int id) {
    return (float)params[id]->u.fs_d.value;
}
static inline medit::Rgb readColor(PF_ParamDef* params[], int id) {
    const PF_Pixel c = params[id]->u.cd.value;
    return medit::rgb(c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f);
}
// "From Look" is entry 1; anything else replaces the look's choice. `first`
// is the enum value the popup's entry 2 stands for.
static inline int pick(PF_ParamDef* params[], int id, int fromLook, int first) {
    const int v = params[id]->u.pd.value;
    return (v <= 1) ? fromLook : (first + (v - 2));
}
static inline float plus(PF_ParamDef* params[], int id, float base) {
    return base + slider(params, id) / 100.0f;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    ZT_ENSURE_LAYER(in_data, params, ME_MATTE_LAYER);
    ZT_ENSURE_LAYER(in_data, params, ME_BD_LAYER);
    ZT_ENSURE_LAYER(in_data, params, ME_FG_LAYER);
    ZT_ENSURE_LAYER(in_data, params, ME_TEXT_LAYER);

    Img src, dst;
    src.init(&params[ME_INPUT]->u.ld);
    dst.init(output);
    const int w = std::min(src.w, dst.w);
    const int h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float t = in_data->time_scale
        ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;

    // 1. the look supplies the base
    const int   lookIdx = params[ME_LOOK]->u.pd.value;
    const float lookStr = slider(params, ME_LOOK_STR) / 100.0f;
    const bool  lookCol = params[ME_LOOK_COLORS]->u.bd.value != 0;
    Params P = blendedLook(lookIdx, lookStr);

    // 2. the user's controls sit on top
    P.output = params[ME_OUTPUT]->u.pd.value;
    P.mix    = slider(params, ME_MIX) / 100.0f;
    P.time   = std::max(0.0f, t - slider(params, ME_START));
    P.length = slider(params, ME_LENGTH);
    P.seed   = (uint32_t)std::max(0.0f, slider(params, ME_SEED));
    P.fps    = (in_data->time_step > 0 && in_data->time_scale > 0)
        ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;

    P.keyMode    = params[ME_KEY_MODE]->u.pd.value;
    P.paperWhite = slider(params, ME_PAPER_WHITE) / 100.0f;
    P.keySoft    = slider(params, ME_KEY_SOFT);
    P.choke      = slider(params, ME_CHOKE);

    P.toneMode  = pick(params, ME_TONE_MODE, P.toneMode, TONE_OFF);
    P.toneAmt   = saturate(plus(params, ME_TONE_AMT, P.toneAmt));
    // Tone was switched on by hand over a look that had none: without this
    // the popup would do nothing until Tone Amount was also raised.
    if (params[ME_TONE_MODE]->u.pd.value > 2 && P.toneAmt <= 0.0f) P.toneAmt = 1.0f;
    P.inkBlack  = clampf(plus(params, ME_INK_BLACK, P.inkBlack), -0.5f, 0.9f);
    P.keepColor = saturate(plus(params, ME_KEEP_COLOR, P.keepColor));

    P.bdMode     = pick(params, ME_BD_MODE, P.bdMode, BD_NONE);
    P.bdHorizon  = slider(params, ME_BD_HORIZON) / 100.0f;
    P.bdDetail   = (lookIdx > LOOK_CUSTOM && params[ME_BD_DETAIL]->u.fs_d.value == 60.0)
        ? P.bdDetail : slider(params, ME_BD_DETAIL) / 100.0f;
    P.bdBlur     = P.bdBlur * slider(params, ME_BD_BLUR) / 100.0f;
    P.bdExposure = P.bdExposure + slider(params, ME_BD_EXPOSURE);

    P.camMove    = pick(params, ME_CAM_MOVE, P.camMove, CAM_NONE);
    P.camAmt     = P.camAmt * slider(params, ME_CAM_AMT) / 100.0f;
    P.camPar     = slider(params, ME_CAM_PAR) / 100.0f;
    P.shake      = std::max(0.0f, plus(params, ME_SHAKE, P.shake));
    P.shakeSpeed = slider(params, ME_SHAKE_SPEED) / 100.0f;
    P.roll       = slider(params, ME_ROLL);

    P.defocus    = std::max(0.0f, plus(params, ME_DEFOCUS, P.defocus));
    P.focusY     = (lookIdx > LOOK_CUSTOM && params[ME_FOCUS_Y]->u.fs_d.value == 50.0)
        ? P.focusY : slider(params, ME_FOCUS_Y) / 100.0f;
    P.focusRange = slider(params, ME_FOCUS_RANGE) / 100.0f;

    P.fgMode  = pick(params, ME_FG_MODE, P.fgMode, FG_NONE);
    P.fgAmt   = saturate(plus(params, ME_FG_AMT, P.fgAmt));
    if (params[ME_FG_MODE]->u.pd.value > 2 && P.fgAmt <= 0.0f) P.fgAmt = 1.0f;
    P.fgScale = slider(params, ME_FG_SCALE) / 100.0f;
    P.fgBlur  = slider(params, ME_FG_BLUR) / 100.0f;

    // point params arrive in the (possibly downsampled) layer space
    P.lx = (float)FIX_2_FLOAT(params[ME_LIGHT_POS]->u.td.x_value) / (float)std::max(1, w);
    P.ly = (float)FIX_2_FLOAT(params[ME_LIGHT_POS]->u.td.y_value) / (float)std::max(1, h);
    P.backlight = saturate(plus(params, ME_BACKLIGHT, P.backlight));
    P.wrap      = saturate(plus(params, ME_WRAP, P.wrap));
    P.rays      = std::max(0.0f, plus(params, ME_RAYS, P.rays));
    P.rayLen    = slider(params, ME_RAY_LEN) / 100.0f;
    P.streak    = std::max(0.0f, plus(params, ME_STREAK, P.streak));
    P.streakLen = slider(params, ME_STREAK_LEN) / 100.0f;
    P.ghost     = std::max(0.0f, plus(params, ME_GHOST, P.ghost));
    P.shafts    = std::max(0.0f, plus(params, ME_SHAFTS, P.shafts));
    // AE's angle control: 0 points up, clockwise positive. The shaft maths
    // wants a screen-space direction with x right and y down. The default of
    // 115 degrees is left alone so a look's own shaft direction survives.
    if (lookIdx <= LOOK_CUSTOM || FIX_2_FLOAT(params[ME_SHAFT_ANGLE]->u.ad.value) != 115.0)
        P.shaftAngle = ((float)FIX_2_FLOAT(params[ME_SHAFT_ANGLE]->u.ad.value) - 90.0f) * kPI / 180.0f;

    P.fxMode  = pick(params, ME_FX_MODE, P.fxMode, FX_NONE);
    P.fxAmt   = saturate(plus(params, ME_FX_AMT, P.fxAmt));
    if (params[ME_FX_MODE]->u.pd.value > 2 && P.fxAmt <= 0.0f) P.fxAmt = 1.0f;
    P.fxScale = slider(params, ME_FX_SCALE) / 100.0f;
    P.fxSpeed = slider(params, ME_FX_SPEED) / 100.0f;

    P.impMode = pick(params, ME_IMP_MODE, P.impMode, IMP_NONE);
    if (params[ME_IMP_MODE]->u.pd.value > 1) {       // set by hand: use the hand's timing
        P.impTime   = slider(params, ME_IMP_TIME);
        P.impFrames = slider(params, ME_IMP_FRAMES);
    }
    P.impThresh = slider(params, ME_IMP_THRESH) / 100.0f;

    P.textMode  = pick(params, ME_TEXT_MODE, P.textMode, TXT_NONE);
    P.textAmt   = saturate(plus(params, ME_TEXT_AMT, P.textAmt));
    if (params[ME_TEXT_MODE]->u.pd.value > 2 && P.textAmt <= 0.0f) P.textAmt = 0.7f;
    P.textScale = P.textScale * slider(params, ME_TEXT_SCALE) / 100.0f;
    { const int v = params[ME_TEXT_SIDE]->u.pd.value; if (v > 1) P.textSide = v - 2; }
    P.inkMass    = saturate(plus(params, ME_INK_MASS, P.inkMass));
    P.halftone   = saturate(plus(params, ME_HALFTONE, P.halftone));
    P.paperGrain = saturate(plus(params, ME_PAPER_GRAIN, P.paperGrain));

    P.ptMode  = pick(params, ME_PT_MODE, P.ptMode, PT_NONE);
    P.ptAmt   = saturate(plus(params, ME_PT_AMT, P.ptAmt));
    if (params[ME_PT_MODE]->u.pd.value > 2 && P.ptAmt <= 0.0f) P.ptAmt = 0.6f;
    P.ptCount = slider(params, ME_PT_COUNT) / 100.0f;
    P.ptSize  = slider(params, ME_PT_SIZE) / 100.0f;

    P.trIn     = pick(params, ME_TR_IN, P.trIn, TR_NONE);
    P.trOut    = pick(params, ME_TR_OUT, P.trOut, TR_NONE);
    // a look that asks for a longer transition keeps it until the slider moves
    if (lookIdx <= LOOK_CUSTOM || params[ME_TR_IN_DUR]->u.fs_d.value != 0.25) P.trInDur = slider(params, ME_TR_IN_DUR);
    P.trOutDur = slider(params, ME_TR_OUT_DUR);

    P.bloom       = std::max(0.0f, plus(params, ME_BLOOM, P.bloom));
    P.bloomRadius = slider(params, ME_BLOOM_RADIUS) / 100.0f;
    P.diffusion   = saturate(plus(params, ME_DIFFUSION, P.diffusion));
    P.exposure    = P.exposure + slider(params, ME_EXPOSURE);
    P.contrast    = clampf(plus(params, ME_CONTRAST, P.contrast), -0.9f, 2.0f);
    P.saturation  = clampf(plus(params, ME_SATURATION, P.saturation), -1.0f, 2.0f);
    P.vignette    = saturate(plus(params, ME_VIGNETTE, P.vignette));
    P.fringe      = std::max(0.0f, P.fringe + slider(params, ME_FRINGE) / 50.0f);
    P.grain       = std::max(0.0f, P.grain + slider(params, ME_GRAIN) / 100.0f);
    P.letterbox   = saturate(plus(params, ME_LETTERBOX, P.letterbox));

    // Colours: the look owns them unless "Look Sets Colors" is off, and the
    // Custom look has none of its own, so there the swatches always apply.
    if (!lookCol || lookIdx <= LOOK_CUSTOM) {
        P.shColor     = readColor(params, ME_SH_COLOR);
        P.midColor    = readColor(params, ME_MID_COLOR);
        P.hiColor     = readColor(params, ME_HI_COLOR);
        P.bdTop       = readColor(params, ME_BD_TOP);
        P.bdBot       = readColor(params, ME_BD_BOT);
        P.fgColor     = readColor(params, ME_FG_COLOR);
        P.lightColor  = readColor(params, ME_LIGHT_COLOR);
        P.streakColor = readColor(params, ME_STREAK_COLOR);
        P.shaftColor  = readColor(params, ME_SHAFT_COLOR);
        P.fxA         = readColor(params, ME_FX_A);
        P.fxB         = readColor(params, ME_FX_B);
        P.ptColor     = readColor(params, ME_PT_COLOR);
        P.vigColor    = readColor(params, ME_VIG_COLOR);
    }

    // 3. optional layers
    Img bdImg, matteImg, fgImg, textImg;
    const Img* bdP = 0; const Img* matteP = 0; const Img* fgP = 0; const Img* textP = 0;
    if (params[ME_BD_LAYER]->u.ld.data)    { bdImg.init(&params[ME_BD_LAYER]->u.ld); bdP = &bdImg; }
    if (params[ME_MATTE_LAYER]->u.ld.data) { matteImg.init(&params[ME_MATTE_LAYER]->u.ld); matteP = &matteImg; }
    if (params[ME_FG_LAYER]->u.ld.data)    { fgImg.init(&params[ME_FG_LAYER]->u.ld); fgP = &fgImg; }
    if (params[ME_TEXT_LAYER]->u.ld.data)  { textImg.init(&params[ME_TEXT_LAYER]->u.ld); textP = &textImg; }
    // A connected layer with the popup left on "From Look" should not be
    // silently ignored: connecting it is the request.
    if (bdP && params[ME_BD_MODE]->u.pd.value == 1) P.bdMode = BD_LAYER;
    if (fgP && params[ME_FG_MODE]->u.pd.value == 1) { P.fgMode = FG_LAYER; if (P.fgAmt <= 0.0f) P.fgAmt = 1.0f; }
    if (textP && params[ME_TEXT_MODE]->u.pd.value == 1) { P.textMode = TXT_LAYER; if (P.textAmt <= 0.0f) P.textAmt = 0.7f; }
    if (matteP && P.keyMode == KEY_AUTO) P.keyMode = KEY_LAYER;

    medit::render(src, dst, P, w, h, bdP, matteP, fgP, textP);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(
    PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    ZTFX_LICENSE_GATE();
    PF_Err err = PF_Err_NONE;
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:        err = About(in_data, out_data, params, output); break;
            case PF_Cmd_GLOBAL_SETUP: err = GlobalSetup(in_data, out_data, params, output); break;
            case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
