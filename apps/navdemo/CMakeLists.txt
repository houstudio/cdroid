cmake_minimum_required (VERSION 3.8)
project(navdemo C CXX)

set(CMAKE_CXX_STANDARD 14)

# CDROID includes/libraries come from the parent scope (all apps/ projects
# configure under the cdroid tree; no find_package needed — see kaidu_ms7).
include_directories(
    ./
    ${CDROID_INCLUDE_DIRS}
    ${CAIRO_INCLUDE_DIRS}
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CMAKE_BINARY_DIR}/include/porting
)

# add_cdroid_executable: a plain executable off-Android, an Android-host
# payload (NativeActivity entry shim) on it. IDs come from aapt2 through
# CreatePAK's R.h — no idgen-era values/ID.xml is involved.
add_cdroid_executable(navdemo main.cc)

CreatePAK(navdemo ${PROJECT_SOURCE_DIR}/assets ${PROJECT_BINARY_DIR}/navdemo.pak ${PROJECT_SOURCE_DIR}/R.h)
