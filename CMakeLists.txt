cmake_minimum_required (VERSION 3.22)
project(CDROID C CXX)

# Binary AXML mode: when ON, pakbuilder uses aapt2 to produce binary AXML
# layouts + resources.arsc in the pak. Default OFF (text XML).
#
# aapt2 is auto-located on PATH (Ubuntu's aapt2 2.19 works with the android-34
# framework jar). No android-sdk dependency: the framework jar ships in-tree at
# src/gui/res/android.jar (jar is not in pakbuilder's BIN_EXTS, so it is never
# packed into cdroid.pak — it is a build input only).
find_program(CDROID_AAPT2_CMD aapt2)
if(NOT CDROID_AAPT2_CMD)
    set(CDROID_AAPT2_CMD "/opt/android-sdk/build-tools/36.0.0/aapt2")
endif()
set(CDROID_AAPT2 "${CDROID_AAPT2_CMD}" CACHE PATH "aapt2 binary")
set(CDROID_ANDROID_JAR "${CMAKE_SOURCE_DIR}/src/gui/res/android.jar" CACHE PATH "android.jar")
set(CDROID_SDK_RES "${CMAKE_SOURCE_DIR}/src/gui/res" CACHE PATH "framework res dir (slim base, ex-gui/assets)")
set(CDROID_SDK_RES_FILTER "${CMAKE_SOURCE_DIR}/scripts/sdk_res_filter.json" CACHE FILEPATH "JSON densities/locales keep-list. Default json is EMPTY = shared cdroid.pak ships FULL; per-app: CreatePAK(RES_FILTER) trims that app's pak + builds a private cdroid.pak beside its binary")
# Global build-time res overlay (AOSP static device-overlay semantics) applied
# to the shared cdroid.pak: values* files merge per (type,name) entry, other
# files shadow whole-file by relative path. Per-app overlays live in
# apps/<name>/overlay/ and build a dedicated cdroid.pak beside that app's
# binary instead. ID-defining entries (attr/public/symbols) are rejected.
set(CDROID_OVERLAY "" CACHE PATH "optional global res overlay dir applied to the shared cdroid.pak")

# i18n data carried as an internal cdroid.pak resource (res/raw/i18n.dat) so
# DataResource::Init can read from the pak instead of a sidecar .dat file —
# lowers deployment friction (one fewer loose file to ship). The canonical
# blob IS res/raw/i18n.dat (generate_i18dat.py writes it directly; no
# intermediate copy under content/i18n/). Endianness: the format is stored
# big-endian and the reader assembles bytes explicitly (ConvertUChar), so
# ONE file serves both LE and BE targets — no byte-order twin, no selection
# branch.

# tz data for core/timezone.cc: unlike i18n.dat, the CDTZ blob is stored in
# the TARGET's native order (packed structs cast directly onto the blob, so
# a mismatched order is refused at runtime) — hence BOTH byte orders are
# checked in (one-shot product of scripts/tzbuilder.py) and the target's
# order is picked here. The build-time locale-column trim (pakbuilder, and
# paktrim's offline --locales) is endian-symmetric: either twin trims.
# Same pak-packing pattern as i18n.dat above either way.
if(DEFINED CMAKE_CXX_BYTE_ORDER AND CMAKE_CXX_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    set(CDROID_TZDATA_SRC "${CMAKE_SOURCE_DIR}/src/gui/core/tzdata.be.dat")
else()
    set(CDROID_TZDATA_SRC "${CMAKE_SOURCE_DIR}/src/gui/core/tzdata.dat")
endif()
configure_file("${CDROID_TZDATA_SRC}"
               "${CMAKE_SOURCE_DIR}/src/gui/res/raw/tzdata.dat" COPYONLY)

# Enable ctest at the top level so registered tests (the tests/ gtest suites)
# are discoverable via `ctest` from the build root.
enable_testing()

set(CMAKE_POLICY_DEFAULT_CMP0012 NEW)
if(COMMAND cmake_policy)
   cmake_policy(SET CMP0003 NEW)
   cmake_policy(SET CMP0012 NEW)
   #make vcpkg happy:)
endif(COMMAND cmake_policy)
set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${CMAKE_SOURCE_DIR}/cmake/modules)

#LeakSanitizer does not work under ptrace (strace, gdb ,valgrind,...)
#set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -fsanitize=address -g")
#set(CMAKE_LINKER_FLAGS_DEBUG "${CMAKE_LINKER_FLAGS_DEBUG} -fsanitize=address")

# Canonical framework.apk path (one definition for the whole tree): it lives
# beside cdroid.pak in src/gui's binary dir so every pak rule keeps its OUTPUTs
# in one directory - the Makefile generator duplicates a rule whose outputs are
# reachable from several directory fragments. The out-root framework.apk is an
# in-recipe copy (see CreatePAK). Read by CreatePAK, the app/shared-lib paks and
# the styleable generator.
set(CDROID_FRAMEWORK_APK "${CMAKE_BINARY_DIR}/src/gui/framework.apk"
    CACHE PATH "built framework.apk: the aapt2 -I input of every pak")
include(cmake/depchecks.cmake)
include(cmake/common_functions.cmake)
include(cmake/options.cmake)
include(cmake/check_cdroiddeps.cmake)

# Host font snapshot (the out-root fonts.xml default) is declared by
# cdroid_ensure_host_fonts() in cmake/common_functions.cmake, from the two
# executable choke points (add_cdroid_executable, CreatePAK) - libraries and
# library-side paks never reach it.

# Release path hygiene + size: rewrite absolute source paths (__FILE__, assert
# messages, LOG location tokens) to relative ones — keeps build-machine paths
# out of the artifacts and saves the ~80KB of /home/... strings. Debug keeps
# full paths (IDE/gdb navigation).
if(CMAKE_BUILD_TYPE MATCHES "Rel")
    # Probe before adding: the -f*-prefix-map pair is GCC/Clang specific (MSVC
    # and older compilers reject it outright). The helper lives in
    # cmake/common_functions.cmake.
    add_cxx_flag_if_supported("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
    add_cxx_flag_if_supported("-fmacro-prefix-map=${CMAKE_SOURCE_DIR}=.")
endif()
add_compile_options(-Wno-deprecated-declarations)
add_compile_options(-Wno-unused-parameter)

set(DISABLE_FORCE_DEBUG_POSTFIX ON)
if (CMAKE_BUILD_TYPE STREQUAL Debug)
   add_definitions(-DDEBUG) 
endif()
if(CMAKE_HOST_SYSTEM_NAME MATCHES "Linux")
   add_link_options("LINKER:-rpath-link,${CMAKE_SOURCE_DIR}/src/porting/${CDROID_CHIPSET}/lib")
   # 64-bit atomics lower to libatomic calls on 32-bit MIPS (__atomic_fetch_add_8
   # from e.g. printspooler.cc); the final exe link must list the DSO explicitly
   # or ld rejects it as "DSO missing from command line" even though the
   # sysroot ships it. No-op elsewhere (64-bit targets inline all atomics).
   if(CMAKE_SYSTEM_PROCESSOR MATCHES "mips" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
      add_link_options(-latomic)
   endif()
   # vcpkg triplet roots arrive via CMAKE_PREFIX_PATH (build.sh DEPLIBS map).
   # Linking executables must resolve the DT_NEEDED closure of the shared
   # deps (png/jpeg/gif/webp/freetype behind libcdroid/libcairo); the
   # build-tree -rpath is not consulted for indirect deps, only -rpath-link
   # is, so every prefix that ships a lib/ needs an explicit entry.
   foreach(_cdroid_prefix ${CMAKE_PREFIX_PATH})
      if(EXISTS "${_cdroid_prefix}/lib")
         add_link_options("LINKER:-rpath-link,${_cdroid_prefix}/lib")
      endif()
   endforeach()
endif()
# In-tree seed for find_package(CDROID): apps/tests resolve to the build
# tree's exported public header face (<build>/include/gui, the auto-synced
# install-parity copies) instead of NOTFOUND on a fresh configure. Deliberately
# a seed, not FORCE: an explicit -DCDROID_INCLUDE_DIRS=<installed cdroid>
# enters the cache before this runs and wins — the two entry points (in-tree
# face vs installed cdroid via FindCDROID/pkg-config) never fight. The paths
# need not exist at configure time; headers are synced while building cdroid.
set(CDROID_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/include/gui" CACHE PATH "cdroid public header face (in-tree seed)")
set(CDROID_PORTING_DIRS "${CMAKE_BINARY_DIR}/include"     CACHE PATH "cdroid porting headers (in-tree seed)")

# android.net stack (wifi/ethernet/connectivity) — standalone cdnet lib,
# consumed by apps/tests; the gui integration hooks land separately.
add_subdirectory(src/net)
add_subdirectory(src/print)
# android.bluetooth stack — standalone cdblue lib, same module-phase shape
# as cdnet. The transport is the platform seam (src/bluetooth/
# bluetoothclient.h): BlueZ over sd-bus on Linux, the framework's own
# android.bluetooth over JNI on Android (jniclient.cc + BtBridge.java).
add_subdirectory(src/bluetooth)
add_subdirectory(src/porting)
# androidfw must be defined before src/gui so cdroid can link it.
add_subdirectory(src/gui/content/androidfw)
add_subdirectory(src/gui)
# testkit (the Espresso port) lives under gui/app next to autotest/uiautomation,
# but stays OUT of libcdroid: its own SHARED lib, product apps don't link it.
add_subdirectory(src/gui/app/espresso)
add_subdirectory(src/3rdparty)
# pm/am device-side CLI tools (adb-install chain) — after src/gui: they link cdroid.
# Linux-process form only: on real Android every one of these (pm/am/dumpsys/
# settings/svc/wm/getprop/screencap/input) impersonates an existing
# /system/bin tool — shipping them there shadows the real ones (the ARTEMIS
# argv gate exists precisely to fake an adb environment that Android
# already has for real). Payload APKs embed none of them.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
add_subdirectory(src/cmds)
endif()

add_subdirectory(apps)

add_subdirectory(tests)
GetGitVersion(CDROID)
string(TIMESTAMP COMPILE_TIME "%Y%m%d_%H%M%S")
set(CPACK_PACKAGE_NAME "CDROID-${COMPILE_TIME}-${CDROID_COMMITID}")
set(CPACK_PACKAGE_VERSION ${CDROID_VERSION})
set(CPACK_GENERATOR "ZIP")  # Choose the desired generator (e.g., ZIP, TGZ, NSIS, etc.)
include(CPack)

if(BUILD_DOCS)
  include(cmake/build_doxygen.cmake)
  build_doxygen()
endif()

