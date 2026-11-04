project (x86 C CXX)

set(X64_SRCS
     ../common/cdlog.cc
     ../common/input_linux.cc
     cdplayer.c misc.c
    )
# input_linux.cc spawns the evdev reader thread: every tvhal* variant below
# must link pthread, or the shared object leaks pthread_create/pthread_join
# to the final executables (link failure on pre-2.34 glibc hosts where
# pthread is a separate library — Ubuntu 20.04 x64 included).

include(CheckIncludeFile)
check_include_file(poll.h HAVE_POLL_H)
check_include_file(sys/epoll.h  HAVE_EPOLL_H)
check_include_file(linux/input.h HAVE_INPUT_H)
check_include_file(execinfo.h HAVE_EXECINFO_H)
check_include_file(X11/Xcursor/Xcursor.h HAVE_XCURCOR_H)
if(HAVE_POLL_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_POLL_H)
endif()
if(HAVE_EPOLL_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_EPOLL_H)
endif()
if(HAVE_INPUT_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_INPUT_H)
endif()
if(HAVE_EXECINFO_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_EXECINFO_H)
endif()

find_package(PkgConfig)
find_package(X11)
find_package(XCB REQUIRED)
find_package(XCB_IMAGE)
find_package(XCB_CURSOR)
find_package(DRM)
find_package(Pixman)
find_package(OpenGL)

find_package(PkgConfig REQUIRED)
find_path(XCB_IMAGE_INCLUDE_DIR NAMES xcb/xcb_image.h)
find_library(XCB_IMAGE_LIBRARY NAMES xcb-image)
find_library(EXECINFO_LIBRARY NAMES execinfo)
if(HAVE_XCURCOR_H)
    add_definitions(-D HAVE_XCURCOR_H=1)
endif()
pkg_check_modules(PC_XCB_CURSOR xcb-cursor)
find_path(XCB_CURSOR_INCLUDE_DIRS
    NAMES xcb/xcb_cursor.h
    HINTS ${PC_XCB_CURSOR_INCLUDEDIR}
    ${PC_XCB_CURSOR_INCLUDE_DIRS}
)
find_library(XCB_CURSOR_LIBRARIES
    NAMES xcb_cursor
    HINTS ${PC_XCB_CURSOR_LIBDIR}
    ${PC_XCB_CURSOR_LIBRARY_DIRS}
)
include_directories(../common ../include ${PIXMAN_INCLUDE_DIRS})

add_library(tvhal-fb SHARED ${X64_SRCS} ../common/graph_fb.c)
target_link_libraries(tvhal-fb pthread)
list(APPEND X64PORTS tvhal-fb)

if(OPENGL_FOUND AND X11_FOUND)
    include_directories(${OPENGL_INCLUDE_DIRS})
    add_library(tvhal-xgl SHARED ${X64_SRCS} ../common/graph_xgl.c)
    target_link_libraries(tvhal-xgl PRIVATE ${X11_LIBRARIES} ${PIXMAN_LIBRARIES} ${OPENGL_LIBRARIES} pthread)
    list(APPEND X64PORTS tvhal-xgl)
endif()

if(X11_FOUND)
    include_directories(${X11_INCLUDE_DIR})
    # XRender for server-side compositing in graph_xlib.c (optional at
    # runtime: the backend probes the extension and falls back to plain
    # XPutImage when absent). The check needs X11's include path (Xrender.h
    # pulls in Xlib.h), hence CMAKE_REQUIRED_INCLUDES.
    set(CMAKE_REQUIRED_INCLUDES ${X11_INCLUDE_DIR})
    check_include_file(X11/extensions/Xrender.h HAVE_XRENDER_H)
    unset(CMAKE_REQUIRED_INCLUDES)
    if(HAVE_XRENDER_H)
        add_definitions(-D HAVE_XRENDER_H=1)
    endif()
    find_library(XRENDER_LIB Xrender)
    add_library(tvhal-x11 SHARED ${X64_SRCS} ../common/graph_xlib.c)
    target_link_libraries(tvhal-x11 PRIVATE ${X11_LIBRARIES} ${PIXMAN_LIBRARIES} ${X11_Xcursor_LIB} pthread ${XRENDER_LIB})
    list(APPEND X64PORTS tvhal-x11)
    add_library(tvhal SHARED ${X64_SRCS} ../common/graph_xlib.c)
    target_link_libraries(tvhal PRIVATE ${X11_LIBRARIES} ${PIXMAN_LIBRARIES} ${X11_Xcursor_LIB} pthread ${XRENDER_LIB})
    list(APPEND X64PORTS tvhal)
endif()

if(XCB_FOUND AND XCB_IMAGE_LIBRARY AND XCB_CURSOR_LIBRARIES)
    include_directories(${XCB_INCLUDE_DIR})
    add_library(tvhal-xcb SHARED ${X64_SRCS} ../common/graph_xcb.c)
    target_link_libraries(tvhal-xcb ${XCB_LIBRARIES} ${PIXMAN_LIBRARIES} ${XCB_CURSOR_LIBRARIES} ${X11_LIBRARIES} pthread)
    if(NOT TARGET tvhal)
       add_library(tvhal SHARED ${X64_SRCS} ../common/graph_xcb.c)
       target_link_libraries(tvhal PRIVATE ${XCB_LIBRARIES} ${XCB_IMAGE_LIBRARY} ${XCB_CURSOR_LIBRARIES} ${X11_LIBRARIES} pthread)
       list(APPEND X64PORTS tvhal-xcb tvhal)
    endif()
endif(X11_FOUND)

if(DRM_FOUND)
    include_directories(${DRM_INCLUDE_DIRS})
    add_library(tvhal-drm SHARED ${X64_SRCS} ../common/graph_drm.cc)
    target_link_libraries(tvhal-drm PRIVATE ${DRM_LIBRARIES} pthread)
    list(APPEND X64PORTS tvhal-drm)
endif()


if(NOT X64PORTS)
    message(FATAL_ERROR "graph must implemented")
    find_package(ZLIB)
    add_definitions(-DENABLE_RFB=1)
    list(APPEND GRAPH_SRCS graph_rfb.c ../common/rfbcommon.cc)
    list(APPEND X64_LIBRARIES vncserver)
endif()

include_directories(./
    ../common ../include
    ${PIXMAN_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/src/gui/
    ${CMAKE_SOURCE_DIR}/src/gui/core
    ${X64_INCLUDE_DIRS}
)
message("CMAKE_SOURCE_DIR=${CMAKE_SOURCE_DIR} GRAPH_SRCS=${GRAPH_SRCS}")

set(PREFIX ${CMAKE_INSTALL_PREFIX})
set(NONPKG_LIBS "-L${CMAKE_INSTALL_PREFIX}/lib")
configure_file(cdroidhal.pc.in cdroidhal.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cdroidhal.pc
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/pkgconfig)
install (TARGETS ${X64PORTS}  DESTINATION lib)

