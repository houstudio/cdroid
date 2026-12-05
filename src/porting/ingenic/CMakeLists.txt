project (ingenic C CXX)
#for inegnic X2600
set(INGENIC_SRCS
	../common/cdlog.cc
	../common/input_linux.cc
	)
include(CheckIncludeFile)

check_include_file(poll.h HAVE_POLL_H)
check_include_file(sys/epoll.h  HAVE_EPOLL_H)
check_include_file(linux/input.h HAVE_INPUT_H)
check_include_file(execinfo.h HAVE_EXECINFO_H)
check_include_file(drm.h HAVE_DRM_H)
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

list(APPEND INGENIC_INCLUDE_DIRS ../common)
list(APPEND INGENIC_INCLUDE_DIRS ../include)

include_directories(./
    ./ ../common ../include
    ./include/lib2d ./include/
    ${CMAKE_SOURCE_DIR}/src/gui/
    ${CMAKE_SOURCE_DIR}/src/gui/core
    ${INGENIC_INCLUDE_DIRS}
)
set(PREFIX ${CMAKE_INSTALL_PREFIX})

add_library(tvhal SHARED ${INGENIC_SRCS} ../common/graph_fb.c)
add_library(tvhal-g2d SHARED ${INGENIC_SRCS} ./graph_g2d.c)
# input_linux.cc (in INGENIC_SRCS) needs pthread: without it the shared
# object leaks pthread_create/pthread_join to the final executables.
target_link_libraries(tvhal ${INGENIC_LIBS} dl pthread)
target_link_libraries(tvhal-g2d ${INGENIC_LIBS} 2d pthread)
add_dependencies(tvhal tvhal-g2d)
install (TARGETS tvhal tvhal-g2d  DESTINATION lib)
