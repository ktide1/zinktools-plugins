/*
 * ZTFX_CamAE.h — project through the REAL After Effects comp camera.
 *
 * This is not the same job as ZTFX_Cam3D.h. That header models a *stand-in*
 * camera driven by five sliders, so a family of environment plugins can be
 * rigged to one null; it only carries yaw and roll, and its content is
 * positioned relative to the camera. This header instead puts geometry at
 * fixed positions in the composition's own 3D space and looks at it with the
 * comp's actual camera — so pushing in, orbiting, or craning behaves the way
 * it does for a real 3D layer.
 *
 * Coordinates are After Effects composition space throughout:
 *
 *     x  right, in pixels
 *     y  DOWN, in pixels          (AE's convention, not the maths one)
 *     z  INTO the screen          (away from the viewer; -z is toward it)
 *
 * with the origin at the comp's top-left and z = 0 the plane an untransformed
 * layer sits on. A point at (u, v, 0) therefore lands on pixel (u, v) under a
 * default camera, which is what makes an effect built on this header an exact
 * no-op at rest.
 *
 * The camera basis comes from AEGP_GetLayerToWorldXform on the camera layer
 * (rows 0/1/2 are its right/down/forward axes, row 3 its position — the same
 * layout ZTFX_Cam3D already relies on), and the image-plane distance from
 * AEGP_GetEffectCameraMatrix. Everything is converted into the render buffer's
 * pixel scale once, so callers never think about downsampling.
 *
 * LIMITATION worth knowing: layer coordinates are treated as comp coordinates.
 * That holds when the effect is on a comp-sized layer with no transform, which
 * is the normal case for a full-frame effect. On a scaled, rotated or offset
 * layer the geometry will not line up with the camera.
 */

#pragma once
#include "ZTFX_Common.h"
#include "AE_GeneralPlug.h"

namespace ztfx {

struct CamAE {
    bool  hasCamera = false;

    float px = 0, py = 0, pz = 0;      // camera position, comp space
    float xx = 1, xy = 0, xz = 0;      // camera right axis
    float yx = 0, yy = 1, yz = 0;      // camera down axis
    float zx = 0, zy = 0, zz = 1;      // camera forward axis (AE looks down +z)

    float dist = 1778.0f;              // camera to image plane, buffer px
    float cx = 960.0f, cy = 540.0f;    // image plane centre, buffer px

    // World point -> screen. `depth` is distance along the camera axis, so
    // smaller is nearer and it can be used directly as a z-buffer value.
    bool project(float wx, float wy, float wz,
                 float& sx, float& sy, float& depth) const {
        const float ex = wx - px, ey = wy - py, ez = wz - pz;
        const float cxv = ex * xx + ey * xy + ez * xz;
        const float cyv = ex * yx + ey * yy + ez * yz;
        const float czv = ex * zx + ey * zy + ez * zz;
        if (czv < 1.0f) return false;              // behind the camera
        const float inv = dist / czv;
        sx = cx + cxv * inv;
        sy = cy + cyv * inv;
        depth = czv;
        return true;
    }

    // Screen-space size of something `worldSize` px across at `depth`.
    float scaleAt(float depth) const {
        return dist / std::max(1.0f, depth);
    }
};

// Assemble the camera from raw AE values.
//
// The camera is measured RELATIVE to the neutral view — the pose that renders
// the layer plane 1:1 — rather than absolutely in comp coordinates. This is
// the difference between an effect that works and one that snaps:
//
//   * Absolute placement needs the layer's own position, size and scale to be
//     reconciled with the comp's, or the geometry lands somewhere other than
//     the plate it replaces. Get that wrong and the picture jumps the instant
//     the effect starts drawing geometry instead of copying pixels.
//   * Relative placement is exact for a default camera by construction, on any
//     layer, at any size, whatever its transform — a camera sitting at its
//     neutral pose contributes a zero offset. Only camera MOVEMENT deviates
//     from the plate, which is precisely what should deviate.
//
// Split out from readCamAE so the mapping is testable without a live host.
inline CamAE buildCamAE(float bufW, float bufH, float compW, float compH,
                        float dsX, float dsY, bool hasCamera,
                        float posX, float posY, float posZ,
                        const float xAxis[3], const float yAxis[3],
                        const float zAxis[3],
                        float imageDistance, float fallbackFocal) {
    CamAE c;
    c.cx = bufW * 0.5f;
    c.cy = bufH * 0.5f;

    if (!hasCamera) {
        c.dist = std::max(50.0f, fallbackFocal * dsX);
        c.px = c.cx; c.py = c.cy; c.pz = -c.dist;   // so z = 0 renders 1:1
        return c;
    }

    const float f = std::max(1.0f, std::fabs(imageDistance));
    c.dist = std::max(1.0f, f * dsX);

    // offset from the neutral pose, in buffer pixels
    c.px = c.cx + (posX - compW * 0.5f) * dsX;
    c.py = c.cy + (posY - compH * 0.5f) * dsY;
    c.pz = -c.dist + (posZ + f) * dsX;

    float ax[3] = { xAxis[0], xAxis[1], xAxis[2] };
    float ay[3] = { yAxis[0], yAxis[1], yAxis[2] };
    float az[3] = { zAxis[0], zAxis[1], zAxis[2] };
    auto norm3 = [](float v[3]) {
        const float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
        if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
        else { v[0] = v[1] = v[2] = 0.0f; }
    };
    norm3(ax); norm3(ay); norm3(az);
    if (std::fabs(az[0]) + std::fabs(az[1]) + std::fabs(az[2]) < 0.5f) {
        return c;                                   // unusable basis, stay neutral
    }

    c.xx = ax[0]; c.xy = ax[1]; c.xz = ax[2];
    c.yx = ay[0]; c.yy = ay[1]; c.yz = ay[2];
    c.zx = az[0]; c.zy = az[1]; c.zz = az[2];
    c.hasCamera = true;
    return c;
}

// Build the camera for this render. `fallbackFocal` is the image-plane
// distance used when the comp has no camera (or the caller asked to ignore
// it); it is only a perspective-strength control, since a layer at z = 0
// renders 1:1 whatever its value.
inline CamAE readCamAE(PF_InData* in_data, float bufW, float bufH,
                       float fallbackFocal, bool useCompCamera) {
    const float dsX = dsx(in_data), dsY = dsy(in_data);
    const float ident[3] = { 0, 0, 0 };

    CamAE c = buildCamAE(bufW, bufH, bufW, bufH, dsX, dsY, false,
                         0, 0, 0, ident, ident, ident, 0.0f, fallbackFocal);

    if (!useCompCamera || !in_data || !in_data->pica_basicP ||
        in_data->appl_id == ZT_APPID_PREMIERE) {
        return c;
    }

    const AEGP_PFInterfaceSuite1* pfSuite = nullptr;
    const AEGP_LayerSuite5* layerSuite = nullptr;
    if (in_data->pica_basicP->AcquireSuite(
            kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1,
            reinterpret_cast<const void**>(&pfSuite)) != kSPNoError || !pfSuite) {
        return c;
    }
    if (in_data->pica_basicP->AcquireSuite(
            kAEGPLayerSuite, kAEGPLayerSuiteVersion5,
            reinterpret_cast<const void**>(&layerSuite)) != kSPNoError || !layerSuite) {
        in_data->pica_basicP->ReleaseSuite(kAEGPPFInterfaceSuite,
                                           kAEGPPFInterfaceSuiteVersion1);
        return c;
    }

    A_Time compTime = {0, 1};
    AEGP_LayerH cameraLayer = nullptr;
    A_Matrix4 toWorld;
    A_Matrix4 camMatrix;
    AEFX_CLR_STRUCT(toWorld);
    AEFX_CLR_STRUCT(camMatrix);
    A_FpLong imageDistance = 0.0;
    A_short planeW = 0, planeH = 0;

    A_Err err = pfSuite->AEGP_ConvertEffectToCompTime(
        in_data->effect_ref, in_data->current_time, in_data->time_scale, &compTime);
    if (!err) err = pfSuite->AEGP_GetEffectCamera(
        in_data->effect_ref, &compTime, &cameraLayer);
    if (!err && cameraLayer) err = layerSuite->AEGP_GetLayerToWorldXform(
        cameraLayer, &compTime, &toWorld);
    if (!err && cameraLayer) err = pfSuite->AEGP_GetEffectCameraMatrix(
        in_data->effect_ref, &compTime, &camMatrix,
        &imageDistance, &planeW, &planeH);

    if (!err && cameraLayer && std::fabs(imageDistance) >= 1.0) {
        // rows 0/1/2 of a layer-to-world matrix are the layer's axes in world
        // space, row 3 its position
        const float ax[3] = { (float)toWorld.mat[0][0], (float)toWorld.mat[0][1], (float)toWorld.mat[0][2] };
        const float ay[3] = { (float)toWorld.mat[1][0], (float)toWorld.mat[1][1], (float)toWorld.mat[1][2] };
        const float az[3] = { (float)toWorld.mat[2][0], (float)toWorld.mat[2][1], (float)toWorld.mat[2][2] };

        // The image plane is comp-sized; fall back to the buffer if AE did not
        // report it, which keeps the neutral offset at zero rather than
        // inventing a huge one.
        const float compW = planeW > 0 ? (float)planeW : bufW / std::max(0.001f, dsX);
        const float compH = planeH > 0 ? (float)planeH : bufH / std::max(0.001f, dsY);

        c = buildCamAE(bufW, bufH, compW, compH, dsX, dsY, true,
                       (float)toWorld.mat[3][0], (float)toWorld.mat[3][1],
                       (float)toWorld.mat[3][2],
                       ax, ay, az, (float)imageDistance, fallbackFocal);
    }

    in_data->pica_basicP->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5);
    in_data->pica_basicP->ReleaseSuite(kAEGPPFInterfaceSuite,
                                       kAEGPPFInterfaceSuiteVersion1);
    return c;
}

} // namespace ztfx
