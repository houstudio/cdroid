project (rk3506 C CXX)

set(RK3506_SRCS
	../common/cdlog.cc
	../common/input_linux.cc
	)
include(CheckIncludeFile)

check_include_file(poll.h HAVE_POLL_H)
check_include_file(sys/epoll.h  HAVE_EPOLL_H)
check_include_file(linux/input.h HAVE_INPUT_H)
check_include_file(execinfo.h HAVE_EXECINFO_H)
check_include_file(drm/drm.h HAVE_DRM_H)

find_library(EXECINFO_LIBRARY NAMES execinfo)

if(HAVE_POLL_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_POLL_H)
endif()
if(HAVE_EPOLL_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_EPOLL_H)
endif()
if(HAVE_INPUT_H)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_INPUT_H)
endif()
if(HAVE_EXECINFO_H AND EXECINFO_LIBRARY)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -DHAVE_EXECINFO_H)
endif()

list(APPEND RK3506_INCLUDE_DIRS ../common)
list(APPEND RK3506_INCLUDE_DIRS ../include)
find_package(DRM)

if(EXECINFO_LIBRARY)
    list(APPEND RK3506_LIBS ${EXECINFO_LIBRARY})
endif()

# input_linux.cc spawns the evdev reader thread: without pthread the shared
# object leaks pthread_create/pthread_join to whoever links it (final exes
# fail on pre-2.34 glibc where pthread is not folded into libc).
list(APPEND RK3506_LIBS pthread)

include_directories(./
    ../common
    ../include
    ./include
    ${DRM_INCLUDE_DIRS}
    ${PIXMAN_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/src/gui/
    ${CMAKE_SOURCE_DIR}/src/gui/core
    ${RK3506_INCLUDE_DIRS}
)
set(PREFIX ${CMAKE_INSTALL_PREFIX})

add_library(tvhal-fb SHARED ${RK3506_SRCS} ../common/graph_fb.c)
target_link_libraries(tvhal-fb ${RK3506_LIBS} dl)
if(HAVE_DRM_H AND DRM_FOUND)
   add_library(tvhal-drm SHARED ${RK3506_SRCS} ../common/graph_drm.cc)
   target_link_libraries(tvhal-drm ${RK3506_LIBS} ${DRM_LIBRARIES} dl)
endif()
add_library(tvhal SHARED ${RK3506_SRCS} ../common/graph_fb.c)
target_link_libraries(tvhal ${RK3506_LIBS} dl)

# RGA2-Lite2-accelerated DRM backend (librga im2d): display is
# common/graph_drm.cc semantics (dumb buffers + pageflip on card0 - the
# board ships no /dev/fb0); hardware blit/fill/scale via improcess() over
# dma-buf exports (drmPrimeHandleToFD -> wrapbuffer_fd_t). librga submits
# through its own renderD* node. Builds software-only (HAVE_RGA undefined)
# when librga is absent from the sysroot.
find_path(RGA_INCLUDE_DIR rga/im2d.h)
find_library(RGA_LIBRARY NAMES rga)
if(RGA_INCLUDE_DIR AND RGA_LIBRARY)
    message(STATUS "rk3506: librga found (${RGA_LIBRARY}) - building tvhal-rga")
    add_library(tvhal-rga SHARED ${RK3506_SRCS} graph_rga.cc)
    target_compile_definitions(tvhal-rga PRIVATE HAVE_RGA=1)
    target_include_directories(tvhal-rga PRIVATE ${RGA_INCLUDE_DIR})
    target_link_libraries(tvhal-rga ${RK3506_LIBS} ${RGA_LIBRARY} ${DRM_LIBRARIES} dl)
    install (TARGETS tvhal-rga DESTINATION lib)
else()
    message(STATUS "rk3506: librga not found - tvhal-rga skipped")
endif()

install (TARGETS tvhal DESTINATION lib)
