cmake_minimum_required (VERSION 3.8)
project(tvhal C CXX)

include(CheckIncludeFile)
include(CheckFunctionExists)

check_include_file(sys/prctl.h HAVE_SYS_PRCTL_H)
check_include_file(linux/prctl.h HAVE_LINUX_PRCTL_H)

check_function_exists(prctl HAVE_PRCTL)
check_function_exists(pthread_setname_np HAVE_PTHREAD_SETNAME_NP)

if( CMAKE_SYSTEM_NAME MATCHES "Linux" )
    add_definitions(-DLINUX=1)
endif()
if(HAVE_SYS_PRCTL_H)
    add_definitions(-DHAVE_SYS_PRCTL_H=1)
endif()
if(HAVE_LINUX_PRCTL_H)
    add_definitions(-DHAVE_LINUX_PRCTL_H=1)
endif()
if(HAVE_PRCTL)
    add_definitions(-DHAVE_PRCTL=1)
endif()
if(HAVE_PTHREAD_SETNAME_NP)
    add_definitions(-DHAVE_PTHREAD_SETNAME_NP=1)
endif()
message("CDROID_CHIPSET=${CDROID_CHIPSET}")

# androidx64 (emulator flavor) shares the single android backend — the ABI
# comes from the toolchain/triplet, not from a per-arch porting tree.
if(CDROID_CHIPSET STREQUAL "androidx64")
    set(CDROID_PORTING_DIR android)
else()
    set(CDROID_PORTING_DIR ${CDROID_CHIPSET})
endif()

add_subdirectory(${CDROID_PORTING_DIR})

file(GLOB KEYCMAPS   ${PROJECT_SOURCE_DIR}/${CDROID_PORTING_DIR}/*.kcm)
if( NOT(${CDROID_PORTING_DIR} MATCHES "x64") )
    file(GLOB KEYMAP ${PROJECT_SOURCE_DIR}/${CDROID_PORTING_DIR}/*.kl)
endif()

file(GLOB HAL_HEADERS  ${PROJECT_SOURCE_DIR}/include/*.h)
install(FILES ${HAL_HEADERS} common/shared_queue.h DESTINATION include/porting)
file(COPY ${HAL_HEADERS} common/shared_queue.h  DESTINATION ${CMAKE_BINARY_DIR}/include/porting)
file(COPY ${KEYCMAPS} ${KEYMAP} DESTINATION ${CMAKE_BINARY_DIR} PATTERN "*.k*")
