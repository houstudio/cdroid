cmake_minimum_required (VERSION 3.8)
project(printerdemo C CXX)
set(CMAKE_CXX_STANDARD 14)
include_directories(
   ./
   ${CDROID_INCLUDE_DIRS}
   ${CDROID_DEPINCLUDES}
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/porting
   ${CMAKE_SOURCE_DIR}/src/net        # cdnet (android.net.wifi trial page)
)
# Explicit source list (aux_source_directory globs at configure time, so newly
# added page files would not be picked up without a manual reconfigure).
set(DEMO_SRCS
   main.cc
   printer_common.cc
   home_fragment.cc
   print_fragment.cc
   print_options_fragment.cc
   printers_fragment.cc
   copy_fragment.cc
   scan_fragment.cc
   maintain_fragment.cc
   settings_fragment.cc
   about_fragment.cc
   wifi_fragment.cc
)
link_directories(${CMAKE_BINARY_DIR}/lib ${CMAKE_BINARY_DIR}/src/net)
# payload .so on Android, executable elsewhere; cdnet builds for android,
# the cdprint stack links in whenever the print module built (see below)
add_cdroid_executable(printerdemo ${DEMO_SRCS})
CreatePAK(printerdemo ${PROJECT_SOURCE_DIR}/assets ${PROJECT_BINARY_DIR}/printerdemo.pak ${PROJECT_SOURCE_DIR}/R.h RES_FILTER ${CMAKE_CURRENT_SOURCE_DIR}/res_filter.json)
target_link_libraries(printerdemo PRIVATE cdroid cdnet)

# android.print port trial (src/print module): the app opts in by linking.
# No global switch - the module builds whenever its vcpkg mdns dependency
# is present, so gate on the target's existence; printerportal.h degrades
# to inline no-ops without CDROID_PRINT_ENABLED defined.
if(TARGET cdprintnet)
    target_sources(printerdemo PRIVATE printerportal.cc)
    target_compile_definitions(printerdemo PRIVATE CDROID_PRINT_ENABLED)
    target_include_directories(printerdemo PRIVATE ${CMAKE_SOURCE_DIR}/src/print)
    target_link_libraries(printerdemo PRIVATE cdprint cdprintbuiltin cdprintnet)
endif()

install(TARGETS printerdemo DESTINATION bin)
