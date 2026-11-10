cmake_minimum_required(VERSION 3.8)
project(cdblue CXX)

# cdblue — android.bluetooth port, laid out by the android package tree
# (the cdnet template):
#   bluetoothadapter.cc   android.bluetooth.BluetoothAdapter
#   bluetoothdevice.cc    android.bluetooth.BluetoothDevice
#   bluetoothclass.h      android.bluetooth.BluetoothClass (CoD constants)
#   bluezclient.cc        sd-bus transport to bluetoothd (org.bluez)   [Linux]
#   sd-bus/               EMBEDDED standalone sd-bus (basu snapshot)   [Linux]
#   jniclient.cc          framework android.bluetooth over JNI        [Android]
# Self-contained: does not link cdroid, so it can be consumed (and later
# graduated into src/gui/bluetooth) without touching other modules.
#
# The transport is the platform seam (bluetoothclient.h): the public .cc
# list is shared verbatim, only the client + benches split per platform.
# On Android BlueZ does not exist — the framework's own stack is the radio
# and BtBridge.java (dex in the host APK) is its callback face. On Linux the
# sd-bus transport rides the EMBEDDED basu snapshot (sd-bus/): no external
# libsystemd dependency on any platform, musl toolchains included — the
# vcpkg libsystemd port is not needed for bluetooth anywhere anymore.
# (A no-radio stub transport existed briefly while libsystemd was an
# external dep; the embedded sd-bus made every Linux platform a real-BlueZ
# build and the stub was removed with its CDROID_HAVE_BLUEZ seam.)

set(CDBLUE_PUBLIC_SOURCES
    bluetoothadapter.cc
    bluetoothdevice.cc
    bluetoothsocket.cc
    bluetoothgatt.cc
    bluetoothle.cc
    bluetoothprofile.cc
    bluetoothpan.cc
    bluetoothopp.cc
    obex/obexpacket.cc
    obex/applicationparameter.cc
    obex/headerset.cc
    obex/obexhelper.cc
    obex/clientsession.cc
    obex/clientoperation.cc
    obex/privateinputstream.cc
    obex/privateoutputstream.cc
    obex/serveroperation.cc
    obex/serversession.cc
    obex/pipetransport.cc
    internal/sdppdu.cc
    internal/sdpclient.cc)

if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    add_library(cdblue ${CDBLUE_PUBLIC_SOURCES} jniclient.cc)
    target_include_directories(cdblue PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CDROID_INCLUDE_DIRS}
        ${CDROID_DEPINCLUDES}
        ${CMAKE_BINARY_DIR}/include
        ${CMAKE_BINARY_DIR}/include/gui
        ${CMAKE_BINARY_DIR}/include/porting)
    # cdlog.h maps LOGx to __android_log_print on Android
    target_link_libraries(cdblue PUBLIC log)
    return()
endif()

# ---- Linux: BlueZ over the EMBEDDED sd-bus (sd-bus/, basu snapshot) --------
add_subdirectory(sd-bus)

add_library(cdblue
    ${CDBLUE_PUBLIC_SOURCES}
    bluezclient.cc)
target_include_directories(cdblue PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    # FIRST, ahead of the vcpkg include dirs below: platforms whose vcpkg
    # tree still carries the libsystemd port would otherwise win the
    # <systemd/sd-bus.h> resolution with the wrong (255) headers — SIGMA
    # linked sd_bus_object_vtable_format from them while linking basu.
    # The embedded sd-bus headers are the only ones cdblue may compile
    # against on every platform.
    ${CMAKE_CURRENT_SOURCE_DIR}/sd-bus/include
    ${CDROID_INCLUDE_DIRS}
    ${CDROID_DEPINCLUDES}
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CMAKE_BINARY_DIR}/include/porting)
target_link_libraries(cdblue PRIVATE cdsdbus)
# cdblue is self-contained (does not link cdroid) but its public headers
# include <core/callbackbase.h> & co. from the copied public header tree —
# cdroid_public_headers produces include/gui at BUILD time. Without this
# edge a fresh tree raced: cdblue objects compiled before the header copies
# and died on "core/callbackbase.h: No such file or directory".
add_dependencies(cdblue cdroid_public_headers)

add_executable(bttest bttest.cc)
target_link_libraries(bttest cdblue)

# org.bluez stand-in for the no-hardware transport bench (dbus-run-session).
add_executable(btmock btmock.cc)
target_link_libraries(btmock cdsdbus)
target_include_directories(btmock PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sd-bus/include)

# Pure-logic suite (no daemon / privileges required) — the wifitests analog.
add_executable(bluetoothtests bluetoothtests.cc)
target_link_libraries(bluetoothtests cdblue)

# The javax.obex port suite: the ObexHelper wire codec round trips plus a
# full ClientSession <-> ServerSession loopback over obex/pipetransport.h.
add_executable(obextests obextests.cc)
target_link_libraries(obextests cdblue)
