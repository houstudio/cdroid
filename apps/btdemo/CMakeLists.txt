cmake_minimum_required(VERSION 3.8)
project(btdemo)

set(CMAKE_CXX_STANDARD 14)

# cdblue end-to-end bench app: one screen exercising the Bluetooth
# transport chain (state / discovery / bonding). Linux talks to BlueZ,
# Android to the framework stack (JNI backend) — the payload-shaped e2e
# vehicle for the Android port. No app pak of its own: the shared paks
# cover it (App::findSharedPak), like the samples.
include_directories(
    ./
    ${CMAKE_SOURCE_DIR}/src/bluetooth  # cdblue
    ${CDROID_INCLUDE_DIRS}
    ${CAIRO_INCLUDE_DIRS}
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CMAKE_BINARY_DIR}/include/porting)

# payload .so on Android, executable elsewhere
add_cdroid_executable(btdemo btdemo.cc)
target_link_libraries(btdemo PRIVATE cdroid cdblue)
install(TARGETS btdemo DESTINATION bin)
