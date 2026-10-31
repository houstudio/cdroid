# Device-side package-management CLI tools — the AOSP frameworks/base/cmds
# role: pm (install/uninstall/list, the PackageManagerService face) and am
# (start/force-stop, the ActivityManagerService face) for adb-installable pak
# bundles. Both link cdroid ONLY for XmlPullParser (bundle manifest /
# packages.xml parsing — zip access goes through libzip directly); they never
# instantiate App and pull no graphics stack.
project(cdroid-cmds CXX)

set(CMAKE_CXX_STANDARD 14)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_SOURCE_DIR}/src/gui/private
    ${CMAKE_SOURCE_DIR}/src/porting/include
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CMAKE_BINARY_DIR}/include/porting
)

# Registry-backed tools — pm/am/dumpsys all read (or write) packages.xml.
foreach(tool pm am dumpsys)
    add_executable(${tool} ${tool}/main.cc packagedb.cc)
    target_link_libraries(${tool} PRIVATE cdroid)
    install(TARGETS ${tool} DESTINATION bin)
endforeach()

# Freestanding tools — no registry, no framework link. settings/svc share
# the header-only settings store; wm reads the framebuffer; getprop only
# pulls constexpr facts out of the generated build header.
foreach(tool settings svc wm getprop)
    add_executable(${tool} ${tool}/main.cc)
    install(TARGETS ${tool} DESTINATION bin)
endforeach()

# screencap/input — the argv fallback pair (the ARTEMIS degraded path).
# screencap encodes PNG with its own zlib-based writer (cairo's libpng
# backend is optional in deployed cairos and must not be a link
# requirement); input compiles the framework's own uinput writer in.
# Embedded capture order: /dev/fb0 first, then DRM dumb-buffer planes
# (libdrm when found); X11 is the desktop/dev fallback.
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(CMDS_CAIRO cairo)
    pkg_check_modules(CMDS_DRM libdrm)
endif()
find_package(X11 QUIET)
find_package(ZLIB REQUIRED)
add_executable(screencap screencap/main.cc)
target_link_libraries(screencap PRIVATE cdroid)
target_include_directories(screencap PRIVATE ${ZLIB_INCLUDE_DIRS})
target_link_libraries(screencap PRIVATE ${ZLIB_LIBRARIES})
if(CMDS_CAIRO_FOUND)
    target_include_directories(screencap PRIVATE ${CMDS_CAIRO_INCLUDE_DIRS})
    target_link_libraries(screencap PRIVATE ${CMDS_CAIRO_LIBRARIES})
endif()
if(CMDS_DRM_FOUND)
    target_compile_definitions(screencap PRIVATE HAVE_DRM=1)
    target_include_directories(screencap PRIVATE ${CMDS_DRM_INCLUDE_DIRS})
    target_link_libraries(screencap PRIVATE ${CMDS_DRM_LIBRARIES})
endif()
if(X11_FOUND)
    target_compile_definitions(screencap PRIVATE HAVE_X11=1)
    target_link_libraries(screencap PRIVATE ${X11_LIBRARIES})
endif()
install(TARGETS screencap DESTINATION bin)

add_executable(input input/main.cc
        ${CMAKE_SOURCE_DIR}/src/gui/core/virtualinputdevice.cc)
target_link_libraries(input PRIVATE cdroid)
if(CMDS_CAIRO_FOUND)
    # view/motionevent.h pulls cairomm/matrix.h -> cairo.h; the gui tree's
    # own pkg-config include dirs do not ride the cdroid link.
    target_include_directories(input PRIVATE ${CMDS_CAIRO_INCLUDE_DIRS})
endif()
install(TARGETS input DESTINATION bin)
