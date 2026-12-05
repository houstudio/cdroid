cmake_minimum_required (VERSION 3.8)
project(gui_test C CXX)

set(CMAKE_CXX_STANDARD 14)
find_package(PLPLOT)
find_package(CDROID)
find_package(Freetype)
include_directories(
   ./
   ${CDROID_INCLUDE_DIRS}
   ${CAIRO_INCLUDE_DIRS}
   ${FONTCONFIG_INCLUDE_DIRS}
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/porting
   ${PLPLOT_INCLUDE_DIR}
   ${CAIRO_INCLUDE_DIRS}
   ${FREETYPE_INCLUDE_DIRS}
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    #set(CMAKE_CXX_FLAGS "-Wl,--copy-dt-needed-entries")  #prevent error adding symbols: DSO missing from command line
endif()
link_directories(${CMAKE_BINARY_DIR}/lib)
file(GLOB ExamplesFileList  RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} "*.cc")
add_custom_target(build_app_examples COMMENT A target that requires all the examples.)

if(NOT ENABLE_PLPLOT)
   list(REMOVE_ITEM ExamplesFileList plot.cc)
endif()
#add_definitions(--include cdtypes.h)
#add_definitions(--include cdlog.h)
#add_definitions(--include core/stdpatch.h)
link_directories({CMAKE_BINARY_DIR}/src/gui/Debug)
if(BUILD_EXAMPLES)
# Android builds only the whitelist (as NativeActivity payload .so); desktop
# builds every sample as an executable. add_cdroid_executable picks the shape.
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(ANDROID_SAMPLES edittext)
endif()
foreach(Example ${ExamplesFileList})
  message(STATUS "\tCreating build rule for ${Example}")
  get_filename_component(ExampleName ${Example} NAME_WE)
  if(CMAKE_SYSTEM_NAME STREQUAL "Android" AND NOT ExampleName IN_LIST ANDROID_SAMPLES)
    continue()
  endif()
  # payload .so on Android, executable elsewhere; links cdroid either way
  add_cdroid_executable(${ExampleName} ${Example})
  # tzdemo is a GUI-less engine smoke: no App bootstrap ever runs, so the
  # tz engine's designed fallback (a ./tzdata.dat sidecar beside the
  # binary, core/timezone.cc loadInto) needs the blob deployed next to it.
  if(ExampleName STREQUAL "tzdemo")
    add_custom_command(TARGET tzdemo POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              ${CMAKE_SOURCE_DIR}/src/gui/core/tzdata.dat
              $<TARGET_FILE_DIR:tzdemo>/tzdata.dat)
  endif()
  # make the meta target depend on this example.
  add_dependencies(build_app_examples ${ExampleName})
  install(TARGETS ${ExampleName} DESTINATION bin/examples)
endforeach(Example ${ExamplesFileList})
endif(BUILD_EXAMPLES)
