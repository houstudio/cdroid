project(gui_test C CXX)
# Root-level test sources (non-recursive).
file(GLOB SRCS_GUI_TESTS *.cc *.cpp)  # no CONFIGURE_DEPENDS: per-build glob re-checks cost more than they save; a NEW test file needs one manual cmake re-config
# Android CTS-style grouping: widget/ (android.widget suites), text/,
# animation/, view/, core/ (app/os/util level), res/ (resources/pak system),
# graphics/, navigation/ (androidx.navigation), keynav/ (AOSP framework
# coretests KeyboardFocusNavigationTest family), drawable/,
# constraintlayout/ (androidx.constraintlayout.core; motion_tests.cc here is
# its motion math oracle). NB: the ROOT GLOB below is non-recursive — a new
# top-level test directory needs its own line in GLOB_RECURSE.
file(GLOB_RECURSE SRCS_GUI_TESTS_SUB  # no CONFIGURE_DEPENDS (build-time recheck retired; new file = re-config once)
    ${CMAKE_CURRENT_SOURCE_DIR}/animation/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/res/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/constraintlayout/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/content/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/drawable/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/graphics/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/keynav/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/navigation/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/preference/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/text/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/theme/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/transition/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/view/*.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/widget/*.cc)
list(APPEND SRCS_GUI_TESTS ${SRCS_GUI_TESTS_SUB})
find_package(GTEST REQUIRED)
find_package(Pixman REQUIRED)
include_directories(
   ./
   ${CDROID_INCLUDE_DIRS}
   ${CDROID_DEPINCLUDES}
   ${GTEST_INCLUDE_DIRS}
   ${PIXMAN_INCLUDE_DIRS}
   ${CMAKE_BINARY_DIR}/include/porting
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_SOURCE_DIR}/src/gui/text/minikin/include/myicu
   # text tests introspect MinikinPaint::localeListId (paint_locale_tests.cc)
   ${CMAKE_SOURCE_DIR}/src/gui/text/minikin/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/uriparser
)
link_directories(${CMAKE_BINARY_DIR}/lib)
add_executable(gui_test ${SRCS_GUI_TESTS})
# Typeface cases read the host font snapshot. gui_test is hand-rolled (not via
# add_cdroid_executable), so declare/attach the out-root default here too.
cdroid_ensure_host_fonts()
if(TARGET cdroid_host_fonts)
    add_dependencies(gui_test cdroid_host_fonts)
endif()
# TimeZone engine sidecar: tests read ./tzdata.dat next to the binary
# (registry fallback path), so calendar/datetime suites exercise real zones.
add_custom_command(TARGET gui_test POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/src/gui/res/raw/tzdata.dat
            $<TARGET_FILE_DIR:gui_test>/tzdata.dat)
# Pack the test assets (navigation graphs, etc.) into gui_test.pak. App auto-loads
# <exe-name>.pak (src/gui/core/app.cc), so @navigation/* and idgen IDs become reachable.
CreatePAK(gui_test ${PROJECT_SOURCE_DIR}/assets ${PROJECT_BINARY_DIR}/gui_test.pak ${PROJECT_SOURCE_DIR}/R.h)
target_link_libraries(gui_test PRIVATE ${PIXMAN_LIBRAIRES} ${CDROID_DEPLIBS} ${GTEST_LIBRARIES} cdroid tvhal)

install(TARGETS gui_test DESTINATION bin/tests)

