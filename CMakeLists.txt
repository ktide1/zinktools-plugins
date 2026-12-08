# ZinkTools plug-ins - Windows build (Visual Studio 2022, x64).
#
#   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
#         -DAE_SDK_ROOT=C:/path/to/AfterEffectsSDK ^
#         -DONNXRUNTIME_DIR=C:/path/to/microsoft.ml.onnxruntime.directml
#   cmake --build build --config Release                      (all plug-ins)
#   cmake --build build --config Release --target ZT_Physics  (one plug-in)
#
# Output: build/out/Release/<Plugin>.aex
#
# AE_SDK_ROOT     the Adobe After Effects C++ SDK (free download from Adobe; it is
#                 not redistributable, so it is not in this repository).
# ONNXRUNTIME_DIR only for the AI plug-ins (see README). The extracted NuGet package
#                 Microsoft.ML.OnnxRuntime.DirectML; headers are read from
#                 build/native/include. Leave it empty to skip the AI plug-ins.
#
# macOS: see mac/ and the README. Same .cpp files, no Mac source fork.

cmake_minimum_required(VERSION 3.24)
project(ZinkToolsPlugins LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "This CMakeLists.txt is the Windows build. On macOS use: cmake -S mac -B build_mac -DAE_SDK_ROOT=...")
endif()

set(AE_SDK_ROOT "" CACHE PATH "Root of the Adobe After Effects C++ SDK")
set(ONNXRUNTIME_DIR "" CACHE PATH "Extracted Microsoft.ML.OnnxRuntime.DirectML NuGet package (AI plug-ins only)")
set(DIRECTML_DIR "" CACHE PATH "Extracted Microsoft.AI.DirectML NuGet package (optional, copied beside the AI plug-ins)")

find_path(AE_SDK_INCLUDE_DIR NAMES AE_Effect.h HINTS "${AE_SDK_ROOT}/Examples/Headers" "${AE_SDK_ROOT}/Headers")
find_path(AE_SDK_SP_INCLUDE_DIR NAMES SPBasic.h HINTS "${AE_SDK_ROOT}/Examples/Headers/SP" "${AE_SDK_ROOT}/Headers/SP")
find_path(AE_SDK_UTIL_INCLUDE_DIR NAMES AEGP_SuiteHandler.h HINTS "${AE_SDK_ROOT}/Examples/Util" "${AE_SDK_ROOT}/Util")
if(NOT AE_SDK_INCLUDE_DIR OR NOT AE_SDK_SP_INCLUDE_DIR OR NOT AE_SDK_UTIL_INCLUDE_DIR)
    message(FATAL_ERROR "After Effects SDK not found. Pass -DAE_SDK_ROOT=<folder that contains Examples/Headers and Examples/Util>")
endif()

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Plug-ins that need no extra runtime.
set(ZT_PLUGINS
    ZT_AutoMasker
    ZT_BeatNotes3D
    ZT_BlackSlashStorm
    ZT_BlockWipe3D
    ZT_BrickBuild
    ZT_ClashStorm
    ZT_Claymation
    ZT_CloneArmy
    ZT_CursedEnergy
    ZT_DoveFlight3D
    ZT_ElementSlash
    ZT_FXStudio2D
    ZT_FluidAura
    ZT_Genga
    ZT_GlassDrift
    ZT_Hang
    ZT_HeavenLight
    ZT_InfiniteFrame
    ZT_InkAura
    ZT_IntervalParticles
    ZT_ItanoCircus
    ZT_Kagenashi
    ZT_MagicCircle
    ZT_MangaEdit
    ZT_MangaPanelSwap
    ZT_NeonTrace
    ZT_Painterly
    ZT_PaperFlip
    ZT_ParticleBreakup
    ZT_PencilSketch
    ZT_Physics
    ZT_PixelArt
    ZT_PixelAura
    ZT_PoseToPose
    ZT_PotionBottle
    ZT_PracticalParticles
    ZT_RipClean
    ZT_Robloxify
    ZT_ScreenSwarm3D
    ZT_SilhouetteSwap
    ZT_Slosh
    ZT_StainedGlass
    ZT_Stick
    ZT_StickerCutout
    ZT_SubEraser
    ZT_TrackHUD
    ZT_Watercolor
    ZT_WeaponMorph
    ZT_WindowPass3D
)

# Plug-ins that run open AI models through ONNX Runtime (DirectML on the GPU,
# CPU as fallback). Windows only. Models are fetched by tools/get_models.
set(ZT_AI_PLUGINS
    ZT_AIColour
    ZT_AIDepth
    ZT_AILineArt
    ZT_AIMatte
    ZT_AIParallax
    ZT_AIUpscaler
    ZT_AutoEyeGlow
    ZT_Erase
    ZT_Extend
    ZT_EyeSparkle
    ZT_EyeSwap
    ZT_FaceFollow
    ZT_FaceTransfer
    ZT_HeadStick
    ZT_MotionRetime
    ZT_PanelCleaner
    ZT_TweenBlur
)

if(ONNXRUNTIME_DIR)
    list(APPEND ZT_PLUGINS ${ZT_AI_PLUGINS})
else()
    message(STATUS "ONNXRUNTIME_DIR not set: skipping the AI plug-ins (${ZT_AI_PLUGINS})")
endif()

foreach(plugin IN LISTS ZT_PLUGINS)
    add_library(${plugin} MODULE "${SRC}/${plugin}.cpp" "${SRC}/${plugin}.rc")
    target_compile_features(${plugin} PRIVATE cxx_std_17)
    target_compile_definitions(${plugin} PRIVATE WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS
        "ZTFX_FEATURE_ID=\"zt.oss.${plugin}\"")
    target_compile_options(${plugin} PRIVATE /EHsc /W3 /openmp /utf-8 /bigobj)
    target_include_directories(${plugin} PRIVATE "${SRC}"
        "${AE_SDK_INCLUDE_DIR}" "${AE_SDK_SP_INCLUDE_DIR}" "${AE_SDK_UTIL_INCLUDE_DIR}")
    set_target_properties(${plugin} PROPERTIES PREFIX "" SUFFIX ".aex")
    foreach(config Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${config}" cu)
        set_target_properties(${plugin} PROPERTIES
            "RUNTIME_OUTPUT_DIRECTORY_${cu}" "${CMAKE_BINARY_DIR}/out/${config}"
            "LIBRARY_OUTPUT_DIRECTORY_${cu}" "${CMAKE_BINARY_DIR}/out/${config}")
    endforeach()
endforeach()

# ZT RiSirius carries its own preset browser window.
target_sources(ZT_PracticalParticles PRIVATE "${SRC}/practical_particles/browser/gallery.cpp" "${SRC}/practical_particles/browser/gallery.rc")
target_include_directories(ZT_PracticalParticles PRIVATE "${SRC}/practical_particles/browser")
set_target_properties(ZT_PracticalParticles PROPERTIES OUTPUT_NAME "ZT_RiSirius")

if(ONNXRUNTIME_DIR)
    foreach(plugin IN LISTS ZT_AI_PLUGINS)
        target_include_directories(${plugin} PRIVATE "${ONNXRUNTIME_DIR}/build/native/include")
    endforeach()
    # The plug-ins load the runtime from "ZT AI/ZTAIAssets" beside them at first render.
    set(_assets "$<TARGET_FILE_DIR:ZT_AIMatte>/ZT AI/ZTAIAssets")
    add_custom_command(TARGET ZT_AIMatte POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_assets}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/models" "${_assets}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ONNXRUNTIME_DIR}/runtimes/win-x64/native/onnxruntime.dll" "${_assets}/zt_ai_runtime.dll")
    if(DIRECTML_DIR)
        add_custom_command(TARGET ZT_AIMatte POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DIRECTML_DIR}/bin/x64-win/DirectML.dll" "${_assets}/DirectML.dll")
    endif()
endif()

if(ONNXRUNTIME_DIR)
    # ZT Face Transfer keeps its own runtime copy and portrait models in FaceTransferAssets.
    add_custom_command(TARGET ZT_FaceTransfer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ZT_FaceTransfer>/FaceTransferAssets"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/models/face_transfer" "$<TARGET_FILE_DIR:ZT_FaceTransfer>/FaceTransferAssets"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ONNXRUNTIME_DIR}/runtimes/win-x64/native/onnxruntime.dll" "$<TARGET_FILE_DIR:ZT_FaceTransfer>/FaceTransferAssets/zt_face_runtime.dll")
endif()
