# android.print port module (see module plan): android.print/printservice API
# (cdprint, links cdroid) + headless network engine (cdprintnet, NO cdroid).
# Explicit source lists — a new .cc is added here in the same commit as the
# file (text-module trap). File names are all-lowercase per house convention.
#
# Include roots:
#   src/print            -> <print/...> <printservice/...> <os/...> <net/...>
#                           <fileutil.h> (module-internal POSIX file helpers)
#   src/gui              -> <core/bundle.h> <content/componentname.h> ... (cdroid's
#                           own include dirs are PRIVATE, do not propagate)
#   ${CMAKE_BINARY_DIR}/include -> <porting/cdlog.h>
#   vcpkg mdns           -> <mdns.h> (find_path; vcpkg's mdns port is
#                           header-only with no exported CMake target)
#   vendored libcups     -> <cups/cups.h> etc.

# --- cdprintnet: mDNS (NsdManager port) + IPP client (bips ipphelper re-face)
# No global switch: this module is one dependency island (bips -> nsd ->
# vcpkg mdns; ipphelper -> vendored libcups, registered in src/3rdparty).
# mdns is the only external optional piece - when it is absent the whole
# module degrades to nothing and apps fall back to their no-print stubs
# (they gate on TARGET cdprintnet).
find_path(MDNS_INCLUDE_DIR mdns.h)
if(NOT MDNS_INCLUDE_DIR)
    message(STATUS "print: vcpkg mdns not found - skipping the print module "
            "(printer apps degrade to no-print stubs)")
    return()
endif()
# Imported targets do not cross sibling directories (libcups's find_package
# is invisible here) — without this, Threads::Threads degrades to a literal
# -lThreads::Threads on the link line.
find_package(Threads REQUIRED)

add_library(cdprintnet STATIC
    net/nsd/nsdserviceinfo.cc
    net/nsd/nsdmanager.cc
    net/nsd/mdnsengine.cc
    net/ipp/ipphelper.cc
    net/ipp/localprintercapabilities.cc
    net/ipp/mediasizes.cc
)
target_include_directories(cdprintnet PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(cdprintnet PRIVATE
    ${MDNS_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups/cups
)
# PRIVATE on a STATIC lib: symbols still propagate to the final link
# ($<LINK_ONLY:...>) but cups's interface include dirs no longer leak to
# cdprintnet's consumers - only ipphelper.cc (with the PRIVATE include paths
# above) compiles against the vendored libcups headers.
target_link_libraries(cdprintnet PRIVATE cups Threads::Threads)

# --- cdprint: android.print + android.printservice + android.os mini-ports
add_library(cdprint STATIC
    os/parcelfiledescriptor.cc
    os/cancellationsignal.cc
    print/pagerange.cc
    print/printattributes.cc
    print/printdocumentinfo.cc
    print/printerinfo.cc
    print/printercapabilitiesinfo.cc
    print/printjobinfo.cc
    print/printdocumentadapter.cc
    print/printfiledocumentadapter.cc
    print/printjob.cc
    print/printerdiscoverysession.cc
    print/printmanager.cc
    print/printspooler.cc
    print/pdf/printedpdfdocument.cc
    printservice/printerdiscoverysession.cc
    printservice/printjob.cc
    printservice/printserviceinfo.cc
)
target_include_directories(cdprint PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(cdprint PRIVATE
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_BINARY_DIR}/include
)
target_link_libraries(cdprint PUBLIC cdroid)
# options.cmake's FindCairo/FindFreetype expose plain variables, not imported
# targets (they are PRIVATE on cdroid and do not propagate through the link).
target_include_directories(cdprint PRIVATE ${CAIRO_INCLUDE_DIRS})
target_link_libraries(cdprint PRIVATE ${CAIRO_LIBRARIES} ${FREETYPE_LIBRARIES})

# --- cdprintbuiltin: the BuiltInPrintService (bips) port
add_library(cdprintbuiltin STATIC
    bips/builtinprintservice.cc
    bips/delayedaction.cc
    bips/discoveredprinter.cc
    bips/discovery/discovery.cc
    bips/discovery/manualdiscovery.cc
    bips/discovery/mdnsdiscovery.cc
    bips/discovery/multidiscovery.cc
    bips/discovery/nsdresolvequeue.cc
    bips/discovery/saveddiscovery.cc
    bips/ipp/backend.cc
    bips/ipp/capabilitiescache.cc
    bips/ipp/jobstatus.cc
    bips/jobqueue.cc
    bips/localdiscoverysession.cc
    bips/localprinter.cc
    bips/localprintjob.cc
)
target_include_directories(cdprintbuiltin PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_include_directories(cdprintbuiltin PRIVATE
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups/cups
)
target_link_libraries(cdprintbuiltin PUBLIC cdprint cdprintnet)

# --- console framework test (spooler pipeline asserts, no GUI)
add_executable(printtests printtests.cc)
target_include_directories(printtests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CAIRO_INCLUDE_DIRS}
    ${MDNS_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups/cups
)
target_link_libraries(printtests PRIVATE cdprint cdprintnet ${CAIRO_LIBRARIES} ${FREETYPE_LIBRARIES})

# --- headless bips/network verification harness (C/D levels)
add_executable(bipstests bipstests.cc)
target_include_directories(bipstests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/gui
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${CAIRO_INCLUDE_DIRS}
    ${MDNS_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups/cups
)
target_link_libraries(bipstests PRIVATE cdprint cdprintbuiltin cdprintnet
    ${CAIRO_LIBRARIES} ${FREETYPE_LIBRARIES})

# --- headless smoke test (Phase A verification binary)
add_executable(printnettests printnettests.cc)
target_include_directories(printnettests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups
    ${CMAKE_SOURCE_DIR}/src/3rdparty/libcups/cups
)
target_link_libraries(printnettests cups ZLIB::ZLIB m)
