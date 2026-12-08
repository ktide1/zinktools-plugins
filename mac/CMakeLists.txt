# ZT UfoFX -- macOS plugin build.
#
# Builds .plugin bundles (Mach-O + Rez'd PiPL) from the same .cpp files the
# Windows tree builds into .aex. Nothing about a plugin differs between the
# platforms except how the PiPL is expressed, so there is no Mac source fork.
#
#   cmake -S mac -B build_mac -DAE_SDK_ROOT=/path/to/AfterEffectsSDK
#   cmake --build build_mac --config Release
#
#   -DZT_PLUGIN=ZT_Duotone     build one plugin (default: all with a .r and .cpp)
#
# Every non-obvious line below is a fix for something measured on an Intel iMac,
# macOS 15.0, Apple clang 16, CMake 4.4.2, CLT Rez, 2026-08-12.

cmake_minimum_required(VERSION 3.24)

# MUST precede project(). Setting it afterwards is silently ignored, and on
# CMake 4 an already-empty cache entry wins over a plain CACHE set, which is how
# the first build came out thin x86_64 while claiming to be universal.
# Default to universal, but let an explicit -DCMAKE_OSX_ARCHITECTURES win.
#
# The FORCE is what makes the default stick: under CMake 4 an already-empty
# cache entry beats a plain CACHE set, which is how the first macOS build came
# out thin x86_64 while claiming to be universal. Guarding on the value rather
# than on a separate opt-out flag means one arch at a time is still selectable,
# which is how an 8 GB machine builds both slices without running out of memory:
#
#   -DCMAKE_OSX_ARCHITECTURES=x86_64     then
#   -DCMAKE_OSX_ARCHITECTURES=arm64      then lipo -create the pair
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target architectures" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")

project(ZTUfoFXMac LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ZT_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src" CACHE PATH "plug-in source folder")
set(AE_SDK_ROOT "" CACHE PATH "Root of the Adobe After Effects SDK")
if(NOT AE_SDK_ROOT)
    message(FATAL_ERROR "Pass -DAE_SDK_ROOT=/path/to/AfterEffectsSDK")
endif()

find_path(AE_SDK_INCLUDE_DIR NAMES AE_Effect.h
    HINTS "${AE_SDK_ROOT}/Examples/Headers" "${AE_SDK_ROOT}/Headers")
find_path(AE_SDK_SP_INCLUDE_DIR NAMES SPBasic.h
    HINTS "${AE_SDK_ROOT}/Examples/Headers/SP" "${AE_SDK_ROOT}/Headers/SP")
find_path(AE_SDK_UTIL_INCLUDE_DIR NAMES AEGP_SuiteHandler.h
    HINTS "${AE_SDK_ROOT}/Examples/Util" "${AE_SDK_ROOT}/Util")

# AE_General.r lives in Examples/Resources, NOT with the headers. Every .r does
# `#include "AE_General.r"`, so leaving this off the Rez include list fails every
# single plugin at the include line -- which is exactly what happened first time.
find_path(AE_SDK_RESOURCE_DIR NAMES AE_General.r
    HINTS "${AE_SDK_ROOT}/Examples/Resources" "${AE_SDK_ROOT}/Resources")

if(NOT AE_SDK_INCLUDE_DIR)
    message(FATAL_ERROR "AE_Effect.h not found under ${AE_SDK_ROOT}")
endif()
if(NOT AE_SDK_RESOURCE_DIR)
    message(FATAL_ERROR "AE_General.r not found under ${AE_SDK_ROOT} (expected Examples/Resources)")
endif()

# Rez ships with full Xcode AND, as of macOS 15, with the Command Line Tools --
# so do not gate the build on Xcode being installed. Search both.
find_program(REZ_EXECUTABLE Rez
    HINTS /usr/bin
    PATHS /Library/Developer/CommandLineTools/usr/bin
          /Applications/Xcode.app/Contents/Developer/usr/bin)
if(NOT REZ_EXECUTABLE)
    message(FATAL_ERROR "Rez not found. Try: xcrun --find Rez")
endif()

message(STATUS "AE SDK headers  : ${AE_SDK_INCLUDE_DIR}")
message(STATUS "AE SDK resources: ${AE_SDK_RESOURCE_DIR}")
message(STATUS "Rez             : ${REZ_EXECUTABLE}")
message(STATUS "Architectures   : ${CMAKE_OSX_ARCHITECTURES}")

# ---------------------------------------------------------------- plugins ----
# Derive the list from the .r files that gen_pipl_mac.ps1 produced, keeping only
# those with a matching .cpp. No PowerShell needed on this side, and the list
# cannot drift from the generator's output.
if(ZT_PLUGIN)
    set(ZT_PLUGINS ${ZT_PLUGIN})
else()
    file(GLOB ZT_R_FILES "${CMAKE_CURRENT_SOURCE_DIR}/pipl/*.r")
    set(ZT_PLUGINS "")
    # Windows-only by design: ShapeParts embeds a Windows .exe converter and
    # Rigger reads its JSX from Win32 resources; FanserviceCam and SakugaSoftBody
    # run the ONNX pose camera (Windows ONNX Runtime). Everything else is portable.
    set(ZT_MAC_EXCLUDE ZT_ShapeParts ZT_Rigger ZT_FanserviceCam ZT_SakugaSoftBody)
    foreach(rf ${ZT_R_FILES})
        get_filename_component(nm "${rf}" NAME_WE)
        if(EXISTS "${ZT_SRC_DIR}/${nm}.cpp" AND NOT nm IN_LIST ZT_MAC_EXCLUDE)
            list(APPEND ZT_PLUGINS ${nm})
        endif()
    endforeach()
endif()
list(LENGTH ZT_PLUGINS ZT_PLUGIN_COUNT)
message(STATUS "Plugins         : ${ZT_PLUGIN_COUNT}")

# PkgInfo is 8 bytes and being wrong here makes the plugin silently invisible.
# Staged at configure time and copied at build time: `cmake -E echo_append > f`
# does NOT redirect, because a CMake COMMAND is exec'd directly and never sees a
# shell -- it just passes ">" and the path as arguments.
set(ZT_PKGINFO "${CMAKE_CURRENT_BINARY_DIR}/PkgInfo")
file(WRITE "${ZT_PKGINFO}" "eFKTFXTC")

foreach(PLUGIN ${ZT_PLUGINS})
    if(NOT EXISTS "${ZT_SRC_DIR}/${PLUGIN}.cpp")
        message(WARNING "skipping ${PLUGIN}: no .cpp")
        continue()
    endif()

    set(ZT_BUNDLE_NAME "${PLUGIN}")
    # CFBundleIdentifier may contain only letters, digits, hyphens and periods.
    # Every plugin here is ZT_Something, so the raw name would emit
    # com.zinktools.ztufofx.ZT_ASCIIArt -- an underscore, which Apple rejects.
    # Invalid ids are tolerated by a local ad-hoc install but are a problem for
    # signing and notarisation, so fix it at the source rather than later.
    string(REPLACE "_" "-" ZT_BUNDLE_ID "${PLUGIN}")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/plists/${PLUGIN}.plist" @ONLY)

    # Plugins from other repos (e.g. ZT_Element) carry extra .cpp files in
    # extra_src/<PLUGIN>/ ; that folder is also added as an include root.
    set(ZT_EXTRA_DIR "${ZT_SRC_DIR}/extra_src/${PLUGIN}")
    set(ZT_EXTRA_CPP "")
    if(EXISTS "${ZT_EXTRA_DIR}")
        file(GLOB_RECURSE ZT_EXTRA_CPP "${ZT_EXTRA_DIR}/*.cpp")
    endif()
    add_library(${PLUGIN} MODULE "${ZT_SRC_DIR}/${PLUGIN}.cpp" ${ZT_EXTRA_CPP})
    if(EXISTS "${ZT_EXTRA_DIR}")
        target_include_directories(${PLUGIN} PRIVATE "${ZT_EXTRA_DIR}")
    endif()

    set_target_properties(${PLUGIN} PROPERTIES
        BUNDLE TRUE
        BUNDLE_EXTENSION "plugin"
        OUTPUT_NAME "${PLUGIN}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/plists/${PLUGIN}.plist")

    target_include_directories(${PLUGIN} PRIVATE
        "${ZT_SRC_DIR}"
        "${AE_SDK_INCLUDE_DIR}"
        "${AE_SDK_SP_INCLUDE_DIR}"
        "${AE_SDK_UTIL_INCLUDE_DIR}")

    # EntryPointFunc is extern "C" and AE resolves it by name.
    # -Wno-pragma-pack silences ~10 warnings from Adobe's own A.h / AE_Effect.h;
    # they are the SDK's, not ours, and they bury real diagnostics.
    target_compile_options(${PLUGIN} PRIVATE
        -fvisibility=default -Wall -Wno-pragma-pack)

    add_custom_command(TARGET ${PLUGIN} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_BUNDLE_CONTENT_DIR:${PLUGIN}>/Resources"
        # -d AE_OS_MAC is redundant belt-and-braces, NOT a fix -- do not read it
        # as one. `-d MACH` alone already makes AEConfig.h take the Mac branch:
        # measured 2026-08-12 across all 403 PiPLs on both arches, every .rsrc
        # carries EntryPointFunc twice, and DeRez shows both mi64 and ma64
        # slices. It is kept only so the Rez define list mirrors the Windows
        # .rc tree. Adding it changes no byte of the compiled resource, so it
        # never needs a rebuild to take effect.
        #
        # It was added while chasing "Couldn't find main entry point (48 :: 72)"
        # on Apple Silicon. That theory was WRONG. The real cause was thin
        # binaries: build_mac_x86_64/ and build_mac_arm64/ are each single-arch,
        # and native arm64 AE cannot load an x86_64 bundle. Run
        # lipo_universal.sh (or build with the default arm64;x86_64) and ship
        # the universal tree -- do not ship the two thin trees as separate zips.
        COMMAND "${REZ_EXECUTABLE}"
                -d MACH
                -d AE_OS_MAC
                -i "${AE_SDK_INCLUDE_DIR}"
                -i "${AE_SDK_SP_INCLUDE_DIR}"
                -i "${AE_SDK_UTIL_INCLUDE_DIR}"
                -i "${AE_SDK_RESOURCE_DIR}"
                -useDF
                -o "$<TARGET_BUNDLE_CONTENT_DIR:${PLUGIN}>/Resources/${PLUGIN}.rsrc"
                "${CMAKE_CURRENT_SOURCE_DIR}/pipl/${PLUGIN}.r"
        COMMAND ${CMAKE_COMMAND} -E copy "${ZT_PKGINFO}"
                "$<TARGET_BUNDLE_CONTENT_DIR:${PLUGIN}>/PkgInfo"
        COMMENT "PiPL + PkgInfo: ${PLUGIN}")
endforeach()
