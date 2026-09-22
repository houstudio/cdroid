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
