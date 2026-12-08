/*
 * ZT Pixel Art — footage redrawn as pixel art, the way a sprite artist would.
 *
 * Not a mosaic. ZT Cel Mosaic averages blocks, ZT Dither 8-Bit dithers at full
 * resolution, ZT Auto Mosaic censors. This one makes the decisions a pixel
 * artist makes at the LOW resolution: which colour owns each cell (so edges
 * and line art stay crisp), what limited palette the picture is allowed (fixed
 * classic-hardware style palettes, or one cut from the footage and pooled over
 * earlier frames so it does not jump), where dithering belongs (in gradients,
 * between two neighbouring ramp colours, never in flat fills), then clean-up:
 * orphan pixels absorbed, a one-cell selective outline, hue-shifted ramps with
 * cool shadows and warm lights, and the picture held on 2s or 3s.
 *
 * It is presented as hard nearest-neighbour cells, optionally as a sprite
 * sheet of the last few updates, optionally scanned in, and the grid is a
 * plane in comp 3D: a camera sees big chunky pixels in perspective with a
 * chunkier backdrop plane behind and floating pixels in front. At a neutral
 * camera the plane is exactly the 2D result.
 *
 * All the picture-making is in ZTFX_PixelArt.h so tests/pixelart_preview.cpp
 * runs the same code. This file reads parameters and checks frames out.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_PixelArt.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    PXA_INPUT = 0,
    PXA_PRESET,
    PXA_PRESET_AMT,

    PXA_T_GRID,
    PXA_GRIDMODE,
    PXA_ACROSS,
    PXA_PIXSIZE,
    PXA_SNAP,
    PXA_WIDE,
    PXA_SAMPLER,
    PXA_DETAIL,
    PXA_KEEPLINES,
    PXA_T_GRID_END,

    PXA_T_SIMP,
    PXA_SIMPLIFY,
    PXA_SIMP_AMT,
    PXA_BRIGHT,
    PXA_CONTRAST,
    PXA_SAT,
    PXA_T_SIMP_END,

    PXA_T_PAL,
    PXA_PALETTE,
    PXA_PAL_SIZE,
    PXA_ADAPT,
    PXA_MEMORY,
    PXA_AUTOLEV,
    PXA_BITS,
    PXA_BIT_DARK,
    PXA_BIT_LIGHT,
    PXA_T_PAL_END,

    PXA_T_CUSTOM,
    PXA_CUST_N,
    PXA_CUST1,
    PXA_CUST2,
    PXA_CUST3,
    PXA_CUST4,
    PXA_CUST5,
    PXA_CUST6,
    PXA_T_CUSTOM_END,

    PXA_T_RAMP,
    PXA_HUESHIFT,
    PXA_SH_TINT,
    PXA_HI_TINT,
    PXA_T_RAMP_END,

    PXA_T_DITHER,
    PXA_DITHER,
    PXA_D_STRENGTH,
    PXA_D_GRAD,
    PXA_D_SCALE,
    PXA_D_REACH,
    PXA_T_DITHER_END,

    PXA_T_CLEAN,
    PXA_ORPHAN,
    PXA_PROTECT,
    PXA_OUTLINE,
    PXA_OUT_SRC,
    PXA_OUT_THRESH,
    PXA_OUT_COLMODE,
    PXA_OUT_COL,
    PXA_OUT_DARKEN,
    PXA_OUT_STRENGTH,
    PXA_T_CLEAN_END,

    PXA_T_ANIM,
    PXA_HOLD,
    PXA_REVEAL,
    PXA_PROGRESS,
    PXA_DURATION,
    PXA_REV_STYLE,
    PXA_REV_FROM,
    PXA_SCAN_GLOW,
    PXA_SCAN_COL,
    PXA_SCAN_LEN,
    PXA_T_ANIM_END,

    PXA_T_SHEET,
    PXA_LAYOUT,
    PXA_COLS,
    PXA_ROWS,
    PXA_SHEET_STEP,
    PXA_SHEET_PAD,
    PXA_SHEET_BG,
    PXA_SHEET_CHECK,
    PXA_SHEET_NUM,
    PXA_T_SHEET_END,

    PXA_T_PIX,
    PXA_GRIDLINES,
    PXA_LINE_W,
    PXA_LINE_COL,
    PXA_BEVEL,
    PXA_ALPHA_T,
    PXA_T_PIX_END,

    PXA_T_DEPTH,
    PXA_PLANE_Z,
    PXA_BACKDROP,
    PXA_BACK_Z,
    PXA_BACK_CHUNK,
    PXA_BACK_DIM,
    PXA_HAZE,
    PXA_HAZE_COL,
    PXA_SKY_TOP,
    PXA_SKY_BOT,
    PXA_MOTES,
    PXA_MOTE_Z,
    PXA_MOTE_SIZE,
    PXA_MOTE_SPEED,
    PXA_MOTE_COL,
    PXA_T_DEPTH_END,

    PXA_T_SPACE,
    PXA_USECAM,
    PXA_FOCAL,
    PXA_T_SPACE_END,

    PXA_COMPOSITE,
    PXA_MIX_ORIG,
    PXA_SEED,
    PXA_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Pixel Art v%d.%d\rFootage redrawn as pixel art: a low-resolution "
               "grid sampled so edges stay crisp, a limited palette (built-in or "
               "cut from the picture), dithering only where there is a gradient, "
               "orphan clean-up, selective outlines and hue-shifted ramps, held on "
               "2s or 3s. A preset offsets the sliders; a popup you have changed "
               "wins over the preset.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT
                         | PF_OutFlag_NON_PARAM_VARY;       // Glo=6
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

#define PXA_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define PXA_POPUP(NAME, COUNT, DFLT, ITEMS, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP(NAME, COUNT, DFLT, ITEMS, ID)
#define PXA_COLOR(NAME, R, G, B, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR(NAME, R, G, B, ID)
#define PXA_CHECK(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX(NAME, DFLT, 0, ID)
#define PXA_TOPIC(NAME, ID) AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(NAME, ID)
#define PXA_END(ID) AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    PXA_POPUP("Preset", 12, 1,
              "Adaptive Sprite|Handheld Green|Home Computer 16|Console 56|16-Bit Adventure|"
              "Arcade Neon|Pastel Storybook|Sepia Print|1-Bit Ink|Four-Colour PC|"
              "Chunky Tiles|Sprite Sheet", PXA_PRESET);
    PXA_SLIDER("Preset Amount (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, PXA_PRESET_AMT);

    PXA_TOPIC("Pixel Grid", PXA_T_GRID);
    PXA_POPUP("Grid From", 2, 1, "Pixels Across|Pixel Size", PXA_GRIDMODE);
    PXA_SLIDER("Pixels Across", 16, 1024, 32, 480, 240, PF_Precision_INTEGER, PXA_ACROSS);
    PXA_SLIDER("Pixel Size", 1, 128, 2, 32, 8, PF_Precision_INTEGER, PXA_PIXSIZE);
    PXA_CHECK("Snap To Whole Pixels", 1, PXA_SNAP);
    PXA_SLIDER("Wide Pixels (ratio)", 1, 3, 1, 3, 1, PF_Precision_TENTHS, PXA_WIDE);
    PXA_POPUP("Cell Colour", 4, 2, "Area Average|Dominant Colour|Edge-Aware|Nearest Point", PXA_SAMPLER);
    PXA_SLIDER("Detail Bias (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, PXA_DETAIL);
    PXA_SLIDER("Keep Line Art (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, PXA_KEEPLINES);
    PXA_END(PXA_T_GRID_END);

    PXA_TOPIC("Simplify & Grade", PXA_T_SIMP);
    PXA_POPUP("Pre-Simplify", 3, 2, "Off|Bilateral (Flatten)|Median (De-speckle)", PXA_SIMPLIFY);
    PXA_SLIDER("Simplify Amount (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, PXA_SIMP_AMT);
    PXA_SLIDER("Brightness", -100, 100, -100, 100, 0, PF_Precision_INTEGER, PXA_BRIGHT);
    PXA_SLIDER("Contrast", -100, 100, -100, 100, 10, PF_Precision_INTEGER, PXA_CONTRAST);
    PXA_SLIDER("Saturation", -100, 100, -100, 100, 15, PF_Precision_INTEGER, PXA_SAT);
    PXA_END(PXA_T_SIMP_END);

    PXA_TOPIC("Palette", PXA_T_PAL);
    PXA_POPUP("Palette", 14, 1,
              "Adaptive (From Footage)|4-Shade Green Handheld|4-Shade Grey Pocket|"
              "16-Colour Home Computer|16-Colour Office PC|4-Colour Cyan Magenta PC|"
              "56-Colour Console|64-Colour Console|16-Colour Arcade|Pastel 12|Neon 10|"
              "Sepia 8|1-Bit (Two Inks)|Custom Colours", PXA_PALETTE);
    PXA_SLIDER("Adaptive Colours", 2, 64, 2, 64, 24, PF_Precision_INTEGER, PXA_PAL_SIZE);
    PXA_POPUP("Adaptive Method", 2, 2, "Median Cut|K-Means (Refined)", PXA_ADAPT);
    PXA_SLIDER("Palette Memory (updates)", 0, 8, 0, 8, 4, PF_Precision_INTEGER, PXA_MEMORY);
    PXA_SLIDER("Auto Levels (%)", 0, 100, 0, 100, 30, PF_Precision_INTEGER, PXA_AUTOLEV);
    PXA_SLIDER("Colour Depth (bits)", 2, 8, 2, 8, 5, PF_Precision_INTEGER, PXA_BITS);
    PXA_COLOR("1-Bit Dark Ink", 18, 15, 31, PXA_BIT_DARK);
    PXA_COLOR("1-Bit Light Ink", 237, 232, 204, PXA_BIT_LIGHT);
    PXA_END(PXA_T_PAL_END);

    PXA_TOPIC("Custom Colours", PXA_T_CUSTOM);
    PXA_SLIDER("Colours Used", 2, 6, 2, 6, 6, PF_Precision_INTEGER, PXA_CUST_N);
    PXA_COLOR("Colour 1", 27, 21, 48, PXA_CUST1);
    PXA_COLOR("Colour 2", 90, 58, 110, PXA_CUST2);
    PXA_COLOR("Colour 3", 192, 80, 106, PXA_CUST3);
    PXA_COLOR("Colour 4", 242, 166, 90, PXA_CUST4);
    PXA_COLOR("Colour 5", 111, 194, 176, PXA_CUST5);
    PXA_COLOR("Colour 6", 247, 241, 213, PXA_CUST6);
    PXA_END(PXA_T_CUSTOM_END);

    PXA_TOPIC("Hue-Shifted Ramps", PXA_T_RAMP);
    PXA_SLIDER("Hue Shift (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, PXA_HUESHIFT);
    PXA_COLOR("Shadows Lean Toward", 51, 71, 199, PXA_SH_TINT);
    PXA_COLOR("Highlights Lean Toward", 255, 204, 92, PXA_HI_TINT);
    PXA_END(PXA_T_RAMP_END);

    PXA_TOPIC("Dither", PXA_T_DITHER);
    PXA_POPUP("Dither", 6, 3,
              "None|Ordered 2x2|Ordered 4x4|Ordered 8x8|Blue Noise|Error Diffusion", PXA_DITHER);
    PXA_SLIDER("Dither Strength (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, PXA_D_STRENGTH);
    PXA_SLIDER("Only In Gradients (%)", 0, 100, 0, 100, 75, PF_Precision_INTEGER, PXA_D_GRAD);
    PXA_SLIDER("Pattern Scale", 1, 4, 1, 4, 1, PF_Precision_INTEGER, PXA_D_SCALE);
    PXA_SLIDER("Mix Reach (%)", 0, 100, 0, 100, 30, PF_Precision_INTEGER, PXA_D_REACH);
    PXA_END(PXA_T_DITHER_END);

    PXA_TOPIC("Clean-Up & Outline", PXA_T_CLEAN);
    PXA_SLIDER("Remove Orphan Pixels", 0, 3, 0, 3, 1, PF_Precision_INTEGER, PXA_ORPHAN);
    PXA_CHECK("Leave Dither Alone", 1, PXA_PROTECT);
    PXA_POPUP("Outline", 3, 2, "Off|Inside (Darker Side)|Outside Silhouette", PXA_OUTLINE);
    PXA_POPUP("Outline From", 3, 1, "Luminance + Alpha Edges|Alpha Edges|Luminance Edges", PXA_OUT_SRC);
    PXA_SLIDER("Edge Sensitivity (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, PXA_OUT_THRESH);
    PXA_POPUP("Outline Colour", 3, 1,
              "Selective (Darker Shade)|Chosen Colour|Darkest In Palette", PXA_OUT_COLMODE);
    PXA_COLOR("Chosen Outline Colour", 18, 13, 31, PXA_OUT_COL);
    PXA_SLIDER("Selective Darken (%)", 0, 100, 0, 100, 45, PF_Precision_INTEGER, PXA_OUT_DARKEN);
    PXA_SLIDER("Outline Strength (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, PXA_OUT_STRENGTH);
    PXA_END(PXA_T_CLEAN_END);

    PXA_TOPIC("Animation & Scan-In", PXA_T_ANIM);
    PXA_SLIDER("Update Every (frames)", 1, 12, 1, 6, 2, PF_Precision_INTEGER, PXA_HOLD);
    PXA_POPUP("Scan-In", 4, 1, "Off (Whole Picture)|Auto (Once)|Progress %|Loop", PXA_REVEAL);
    PXA_SLIDER("Progress (%)", 0, 100, 0, 100, 50, PF_Precision_TENTHS, PXA_PROGRESS);
    PXA_SLIDER("Scan Duration (s)", 0.1, 30, 0.2, 6, 1.5, PF_Precision_HUNDREDTHS, PXA_DURATION);
    PXA_POPUP("Scan Style", 6, 1,
              "Raster (Cell By Cell)|Rows|Columns|Resolution Refine|Random Cells|Centre Out",
              PXA_REV_STYLE);
    PXA_POPUP("Scan Reveals From", 3, 1, "Source Footage|Black|Transparent", PXA_REV_FROM);
    PXA_SLIDER("Scan Head Glow (%)", 0, 100, 0, 100, 80, PF_Precision_INTEGER, PXA_SCAN_GLOW);
    PXA_COLOR("Scan Head Colour", 191, 255, 217, PXA_SCAN_COL);
    PXA_SLIDER("Scan Tail (%)", 0.2, 50, 0.5, 30, 6, PF_Precision_TENTHS, PXA_SCAN_LEN);
    PXA_END(PXA_T_ANIM_END);

    PXA_TOPIC("Sprite Sheet", PXA_T_SHEET);
    PXA_POPUP("Layout", 2, 1, "Single Picture|Sprite Sheet", PXA_LAYOUT);
    PXA_SLIDER("Sheet Columns", 1, 4, 1, 4, 3, PF_Precision_INTEGER, PXA_COLS);
    PXA_SLIDER("Sheet Rows", 1, 4, 1, 4, 3, PF_Precision_INTEGER, PXA_ROWS);
    PXA_SLIDER("Updates Between Tiles", 1, 8, 1, 8, 1, PF_Precision_INTEGER, PXA_SHEET_STEP);
    PXA_SLIDER("Sheet Padding (cells)", 0, 16, 0, 16, 2, PF_Precision_INTEGER, PXA_SHEET_PAD);
    PXA_COLOR("Sheet Background", 41, 77, 92, PXA_SHEET_BG);
    PXA_SLIDER("Background Checker (%)", 0, 100, 0, 100, 25, PF_Precision_INTEGER, PXA_SHEET_CHECK);
    PXA_CHECK("Frame Numbers", 1, PXA_SHEET_NUM);
    PXA_END(PXA_T_SHEET_END);

    PXA_TOPIC("Pixels", PXA_T_PIX);
    PXA_SLIDER("Grid Lines (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, PXA_GRIDLINES);
    PXA_SLIDER("Grid Line Width", 0.5, 8, 0.5, 4, 1, PF_Precision_TENTHS, PXA_LINE_W);
    PXA_COLOR("Grid Line Colour", 10, 10, 18, PXA_LINE_COL);
    PXA_SLIDER("Tile Bevel (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, PXA_BEVEL);
    PXA_SLIDER("Alpha Cut-Off (%)", 2, 98, 2, 98, 50, PF_Precision_INTEGER, PXA_ALPHA_T);
    PXA_END(PXA_T_PIX_END);

    PXA_TOPIC("Depth Layers", PXA_T_DEPTH);
    PXA_SLIDER("Pixel Plane Depth", -1500, 8000, -600, 2500, 0, PF_Precision_INTEGER, PXA_PLANE_Z);
    PXA_POPUP("Backdrop", 4, 2, "Off|Chunky Copy|Pixel Sky|Flat Colour", PXA_BACKDROP);
    PXA_SLIDER("Backdrop Distance", 1, 12000, 50, 3000, 600, PF_Precision_INTEGER, PXA_BACK_Z);
    PXA_SLIDER("Backdrop Chunkiness", 1, 16, 1, 8, 3, PF_Precision_INTEGER, PXA_BACK_CHUNK);
    PXA_SLIDER("Backdrop Dim (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, PXA_BACK_DIM);
    PXA_SLIDER("Depth Haze (%)", 0, 100, 0, 100, 25, PF_Precision_INTEGER, PXA_HAZE);
    PXA_COLOR("Haze Colour", 92, 107, 158, PXA_HAZE_COL);
    PXA_COLOR("Sky Top", 26, 31, 82, PXA_SKY_TOP);
    PXA_COLOR("Sky Horizon", 242, 158, 128, PXA_SKY_BOT);
    PXA_SLIDER("Floating Pixels", 0, 400, 0, 200, 0, PF_Precision_INTEGER, PXA_MOTES);
    PXA_SLIDER("Floating Depth Range", 0, 4000, 0, 1500, 350, PF_Precision_INTEGER, PXA_MOTE_Z);
    PXA_SLIDER("Floating Size (cells)", 1, 12, 1, 8, 2, PF_Precision_INTEGER, PXA_MOTE_SIZE);
    PXA_SLIDER("Floating Speed", -4, 4, -2, 2, 0.3, PF_Precision_HUNDREDTHS, PXA_MOTE_SPEED);
    PXA_COLOR("Floating Colour", 255, 245, 204, PXA_MOTE_COL);
    PXA_END(PXA_T_DEPTH_END);

    PXA_TOPIC("3D Space", PXA_T_SPACE);
    PXA_CHECK("Use Comp Camera", 1, PXA_USECAM);
    PXA_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, PXA_FOCAL);
    PXA_END(PXA_T_SPACE_END);

    PXA_POPUP("Composite", 2, 1, "Pixel Art Only|Over Input", PXA_COMPOSITE);
    PXA_SLIDER("Blend With Original (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, PXA_MIX_ORIG);
    PXA_SLIDER("Seed", 0, 1000, 0, 100, 7, PF_Precision_INTEGER, PXA_SEED);

    out_data->num_params = PXA_NUM_PARAMS;
    return PF_Err_NONE;
}

static zpx::C3 colourOf(const PF_ParamDef* p) {
    const PF_Pixel c = p->u.cd.value;
    return zpx::C3(c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f);
}
static float sliderOf(const PF_ParamDef* p) { return (float)p->u.fs_d.value; }

/* The input layer at another time. Checked back in when it leaves scope, on
 * every path out of Render. */
struct FrameLease {
    PF_InData* in_data = nullptr;
    PF_ParamDef def;
    bool held = false;
    Img img;
    bool ok = false;

    void get(PF_InData* in, A_long t, int wantW, int wantH) {
        in_data = in;
        AEFX_CLR_STRUCT(def);
        const A_long step = in->time_step ? in->time_step : 1;
        if (PF_CHECKOUT_PARAM(in, PXA_INPUT, t, step, in->time_scale, &def) != PF_Err_NONE) return;
        held = true;
        if (!def.u.ld.data || def.u.ld.width != wantW || def.u.ld.height != wantH) return;
        img.init(&def.u.ld);
        ok = true;
    }
    ~FrameLease() { if (held) PF_CHECKIN_PARAM(in_data, &def); }
    FrameLease() {}
    FrameLease(const FrameLease&);
    FrameLease& operator=(const FrameLease&);
};

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PXA_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);

    zpx::PixelArtParams P;
    P.preset = params[PXA_PRESET]->u.pd.value;
    P.presetAmount = sliderOf(params[PXA_PRESET_AMT]) / 100.0f;

    P.gridMode = params[PXA_GRIDMODE]->u.pd.value;
    P.across = sliderOf(params[PXA_ACROSS]);
    P.pixelSize = sliderOf(params[PXA_PIXSIZE]);
    P.snap = params[PXA_SNAP]->u.bd.value != 0;
    P.wide = sliderOf(params[PXA_WIDE]);
    P.sampler = params[PXA_SAMPLER]->u.pd.value;
    P.detail = sliderOf(params[PXA_DETAIL]) / 100.0f;
    P.keepLines = sliderOf(params[PXA_KEEPLINES]) / 100.0f;

    P.simplify = params[PXA_SIMPLIFY]->u.pd.value;
    P.simpAmount = sliderOf(params[PXA_SIMP_AMT]) / 100.0f;
    P.bright = sliderOf(params[PXA_BRIGHT]) / 100.0f;
    P.contrast = sliderOf(params[PXA_CONTRAST]) / 100.0f;
    P.sat = sliderOf(params[PXA_SAT]) / 100.0f;

    P.palette = params[PXA_PALETTE]->u.pd.value;
    P.palSize = sliderOf(params[PXA_PAL_SIZE]);
    P.adaptMethod = params[PXA_ADAPT]->u.pd.value;
    P.memory = sliderOf(params[PXA_MEMORY]);
    P.autoLevels = sliderOf(params[PXA_AUTOLEV]) / 100.0f;
    P.colourBits = sliderOf(params[PXA_BITS]);
    P.bitDark = colourOf(params[PXA_BIT_DARK]);
    P.bitLight = colourOf(params[PXA_BIT_LIGHT]);
    P.customCount = sliderOf(params[PXA_CUST_N]);
    for (int i = 0; i < zpx::kMaxCustom; ++i) P.custom[i] = colourOf(params[PXA_CUST1 + i]);

    P.hueShift = sliderOf(params[PXA_HUESHIFT]) / 100.0f;
    P.shadowTint = colourOf(params[PXA_SH_TINT]);
    P.highTint = colourOf(params[PXA_HI_TINT]);

    P.dither = params[PXA_DITHER]->u.pd.value;
    P.dithStrength = sliderOf(params[PXA_D_STRENGTH]) / 100.0f;
    P.gradOnly = sliderOf(params[PXA_D_GRAD]) / 100.0f;
    P.dithScale = sliderOf(params[PXA_D_SCALE]);
    P.pairReach = sliderOf(params[PXA_D_REACH]) / 100.0f;

    P.orphan = sliderOf(params[PXA_ORPHAN]);
    P.protectDither = params[PXA_PROTECT]->u.bd.value != 0;
    P.outline = params[PXA_OUTLINE]->u.pd.value;
    P.outSrc = params[PXA_OUT_SRC]->u.pd.value;
    P.outThresh = sliderOf(params[PXA_OUT_THRESH]) / 100.0f;
    P.outColMode = params[PXA_OUT_COLMODE]->u.pd.value;
    P.outCol = colourOf(params[PXA_OUT_COL]);
    P.outDarken = sliderOf(params[PXA_OUT_DARKEN]) / 100.0f;
    P.outStrength = sliderOf(params[PXA_OUT_STRENGTH]) / 100.0f;

    P.hold = sliderOf(params[PXA_HOLD]);
    P.reveal = params[PXA_REVEAL]->u.pd.value;
    P.progress = sliderOf(params[PXA_PROGRESS]) / 100.0f;
    P.duration = sliderOf(params[PXA_DURATION]);
    P.revStyle = params[PXA_REV_STYLE]->u.pd.value;
    P.revFrom = params[PXA_REV_FROM]->u.pd.value;
    P.scanGlow = sliderOf(params[PXA_SCAN_GLOW]) / 100.0f;
    P.scanCol = colourOf(params[PXA_SCAN_COL]);
    P.scanLen = sliderOf(params[PXA_SCAN_LEN]) / 100.0f;

    P.layout = params[PXA_LAYOUT]->u.pd.value;
    P.cols = sliderOf(params[PXA_COLS]);
    P.rows = sliderOf(params[PXA_ROWS]);
    P.sheetStep = sliderOf(params[PXA_SHEET_STEP]);
    P.sheetPad = sliderOf(params[PXA_SHEET_PAD]);
    P.sheetBg = colourOf(params[PXA_SHEET_BG]);
    P.sheetChecker = sliderOf(params[PXA_SHEET_CHECK]) / 100.0f;
    P.sheetNumbers = params[PXA_SHEET_NUM]->u.bd.value != 0;

    P.gridLines = sliderOf(params[PXA_GRIDLINES]) / 100.0f;
    P.gridLineW = sliderOf(params[PXA_LINE_W]) * ds;
    P.gridCol = colourOf(params[PXA_LINE_COL]);
    P.bevel = sliderOf(params[PXA_BEVEL]) / 100.0f;
    P.alphaThresh = sliderOf(params[PXA_ALPHA_T]) / 100.0f;

    P.planeZ = sliderOf(params[PXA_PLANE_Z]) * ds;
    P.backdrop = params[PXA_BACKDROP]->u.pd.value;
    P.backZ = sliderOf(params[PXA_BACK_Z]) * ds;
    P.backChunk = sliderOf(params[PXA_BACK_CHUNK]);
    P.backDim = sliderOf(params[PXA_BACK_DIM]) / 100.0f;
    P.haze = sliderOf(params[PXA_HAZE]) / 100.0f;
    P.hazeCol = colourOf(params[PXA_HAZE_COL]);
    P.skyTop = colourOf(params[PXA_SKY_TOP]);
    P.skyBot = colourOf(params[PXA_SKY_BOT]);
    P.motes = sliderOf(params[PXA_MOTES]);
    P.moteZ = sliderOf(params[PXA_MOTE_Z]) * ds;
    P.moteSize = sliderOf(params[PXA_MOTE_SIZE]);
    P.moteSpeed = sliderOf(params[PXA_MOTE_SPEED]);
    P.moteCol = colourOf(params[PXA_MOTE_COL]);

    P.composite = params[PXA_COMPOSITE]->u.pd.value;
    P.mixOrig = sliderOf(params[PXA_MIX_ORIG]) / 100.0f;
    P.seed = (uint32_t)(int)sliderOf(params[PXA_SEED]) + 1u;
    P.time = in_data->time_scale
        ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    P.ds = ds;
    P.cam = readCamAE(in_data, (float)w, (float)h, sliderOf(params[PXA_FOCAL]),
                      params[PXA_USECAM]->u.bd.value != 0);

    zpx::resolvePreset(P);

    /* Which frames this render needs. The picture is made from the HELD frame,
     * and every earlier frame is counted back from it, so a held picture is
     * identical on each frame of its hold, dither and palette included. */
    const A_long step = in_data->time_step > 0 ? in_data->time_step
                      : (in_data->time_step < 0 ? -in_data->time_step : 0);
    const int hold = zpx::pxHoldFrames(P);
    int frame = 0, held = 0;
    if (step > 0) {
        const double f = (double)in_data->current_time / (double)step;
        frame = (int)std::floor(f + 1e-4);
        held = zpx::pxHeldFrame(frame, hold);
    }

    zpx::PixelArtFrames F;
    F.cur = src.base ? &src : nullptr;
    F.main = F.cur;

    FrameLease mainLease;
    FrameLease poolLease[zpx::kMaxPool];
    FrameLease sheetLease[zpx::kMaxSheet];
    if (step > 0 && src.base) {
        if (held != frame) {
            mainLease.get(in_data, (A_long)held * step, src.w, src.h);
            if (mainLease.ok) F.main = &mainLease.img;
        }
        const int nPool = zpx::pxPoolCount(P);
        for (int k = 0; k < nPool; ++k) {
            const int f = std::max(0, held - (k + 1) * hold);
            if (f == held) break;                 // nothing earlier exists
            poolLease[k].get(in_data, (A_long)f * step, src.w, src.h);
            F.pool[F.nPool++] = poolLease[k].ok ? &poolLease[k].img : nullptr;
        }
        const int tiles = zpx::pxSheetTiles(P);
        const int tStep = zpx::pxSheetStepFrames(P);
        for (int a = 1; a < tiles; ++a) {
            const int f = std::max(0, held - a * tStep);
            if (f == held) break;
            sheetLease[a].get(in_data, (A_long)f * step, src.w, src.h);
            F.sheet[a] = sheetLease[a].ok ? &sheetLease[a].img : nullptr;
        }
    }

    zpx::renderPixelArt(P, F, dst);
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
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
