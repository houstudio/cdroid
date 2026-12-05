cmake_minimum_required (VERSION 3.8)
project(preferencedemo)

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
   ${CMAKE_SOURCE_DIR}/src/net        # cdnet (network settings screen)
   ${CMAKE_SOURCE_DIR}/src/bluetooth  # cdblue (connected devices screen)
)

# cdblue/BlueZ is Linux-only; on Android the connected-devices screens stay
# out (main.cc's bluetooth wiring is not android-gated yet — deferred)
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(PREFDEMO_BT_SRCS "")
else()
    set(PREFDEMO_BT_SRCS
        bluetooth/localbluetoothmanager.cc
        bluetooth/localbluetoothprofilemanager.cc
        bluetooth/cachedbluetoothdevice.cc
        bluetooth/cachedbluetoothdevicemanager.cc
        bluetooth/bluetoothutils.cc
        bluetooth/bluetoothdevicepreference.cc
        bluetooth/bluetoothprogresscategory.cc
        bluetooth/devicelistpreferencefragment.cc
        bluetoothscreen.cc)
endif()
add_cdroid_executable(preferencedemo main.cc settingsfragment.cc networkscreen.cc prefdialogfragments.cc ${PREFDEMO_BT_SRCS})

# App pak: the settings preference XMLs + value arrays, compiled to binary
# AXML/arsc (aapt2, -I framework.apk + widgetex.apk) and loaded at runtime
# as preferencedemo.pak beside the binary.
CreatePAK(preferencedemo ${PROJECT_SOURCE_DIR}/assets ${PROJECT_BINARY_DIR}/preferencedemo.pak ${PROJECT_SOURCE_DIR}/R.h RES_FILTER ${CMAKE_CURRENT_SOURCE_DIR}/res_filter.json)

target_link_libraries(preferencedemo PRIVATE cdroid cdnet)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
    target_link_libraries(preferencedemo PRIVATE cdblue)
endif()
install(TARGETS preferencedemo DESTINATION bin)
