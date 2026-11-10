cmake_minimum_required(VERSION 3.8)
project(cdblue CXX)

# cdblue — android.bluetooth port, laid out by the android package tree
# (the cdnet template):
#   bluetoothadapter.cc   android.bluetooth.BluetoothAdapter
#   bluetoothdevice.cc    android.bluetooth.BluetoothDevice
#   bluetoothclass.h      android.bluetooth.BluetoothClass (CoD constants)
#   bluezclient.cc        sd-bus transport to bluetoothd (org.bluez)   [Linux]
#   jniclient.cc          framework android.bluetooth over JNI        [Android]
# Self-contained: does not link cdroid, so it can be consumed (and later
# graduated into src/gui/bluetooth) without touching other modules.
#
# The transport is the platform seam (bluetoothclient.h): the public .cc
# list is shared verbatim, only the client + benches split per platform.
# On Android BlueZ/libsystemd do not exist — the framework's own stack is
# the radio and BtBridge.java (dex in the host APK) is its callback face.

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

# ---- Linux: BlueZ over sd-bus (libsystemd) --------------------------------
# Dependency: libsystemd (sd-bus) from the vcpkg installed tree — the same
# classic-mode resolution every other dependency uses (CMAKE_PREFIX_PATH).

find_path(SDBUS_INCLUDE_DIR systemd/sd-bus.h)
find_library(SDBUS_LIBRARY NAMES systemd)
# sd-bus has no library of its own — its symbols live inside libsystemd (see
# bluezclient.h). Resolution order: the vcpkg installed tree via classic-mode
# CMAKE_PREFIX_PATH (this project's convention), then the distro libsystemd.so
# (libsystemd-dev), then the distro RUNTIME soname libsystemd.so.0 — the
# libsystemd0 package ships it on every systemd host, and linking the full
# versioned path works without the dev package's .so symlink. sd-bus symbols
# are append-only stable, so a .so.0 link is ABI-safe. This fallback keeps
# checkouts whose installed tree carries the headers but not the library
# (find_path ok, find_library NOTFOUND -> -lSDBUS_LIBRARY-NOTFOUND) linking.
find_library(SDBUS_LIBRARY
             NAMES systemd libsystemd.so.0
             PATHS /usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}
                   /lib/${CMAKE_LIBRARY_ARCHITECTURE}
                   /usr/lib /lib /usr/lib64 /lib64)

add_library(cdblue
    ${CDBLUE_PUBLIC_SOURCES}
    bluezclient.cc)
target_include_directories(cdblue PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SDBUS_INCLUDE_DIR}
    ${CDROID_INCLUDE_DIRS}
    ${CDROID_DEPINCLUDES}
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CMAKE_BINARY_DIR}/include/porting)
target_link_libraries(cdblue PUBLIC pthread ${SDBUS_LIBRARY})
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
target_link_libraries(btmock ${SDBUS_LIBRARY})
target_include_directories(btmock PRIVATE ${SDBUS_INCLUDE_DIR})

# Pure-logic suite (no daemon / privileges required) — the wifitests analog.
add_executable(bluetoothtests bluetoothtests.cc)
target_link_libraries(bluetoothtests cdblue)

# The javax.obex port suite: the ObexHelper wire codec round trips plus a
# full ClientSession <-> ServerSession loopback over obex/pipetransport.h.
add_executable(obextests obextests.cc)
target_link_libraries(obextests cdblue)
