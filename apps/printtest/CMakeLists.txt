# printtest: standalone GUI debug harness for the android.print port.
# Exercises ONLY the Wave-1 surface (cdprint + cdprintnet are linked for the
# module shape; cdprintbuiltin comes later and is NOT referenced).
#
# Self-gated: apps/CMakeLists.txt adds every app directory, so this file must
# turn itself into a no-op when the print module did not build (no vcpkg
# mdns on this machine - src/print skips itself).
if(NOT TARGET cdprintnet)
    return()
endif()

cmake_minimum_required (VERSION 3.8)
project(printtest C CXX)
set(CMAKE_CXX_STANDARD 14)
include_directories(
   ./
   ${CDROID_INCLUDE_DIRS}
   ${CDROID_DEPINCLUDES}
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/porting
   ${CMAKE_SOURCE_DIR}/src/print        # <print/...> <printservice/...> <os/...>
)
link_directories(${CMAKE_BINARY_DIR}/lib ${CMAKE_BINARY_DIR}/src/print)
# Explicit source list (glob-at-configure trap: a new file would silently be
# dropped without a manual reconfigure).
set(PRINTTEST_SRCS
   main.cc
)
add_executable(printtest ${PRINTTEST_SRCS})
target_link_libraries(printtest PRIVATE cdroid cdprint cdprintnet)
install(TARGETS printtest DESTINATION bin)
