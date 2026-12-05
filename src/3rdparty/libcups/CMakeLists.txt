# Vendored AOSP libcups subset (CUPS 2.2.9) — android.print port dependency.
# Sources are UNMODIFIED copies from external/libcups (Android 12 tree).
# Local configuration lives in config.h only; warnings are suppressed at the
# target level (vendored code must not be edited — house vendored-minimal-touch
# rule; diagnostics belong in commit messages).
project(libcups C)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

set(CUPS_SOURCES
    cups/array.c cups/auth.c cups/backchannel.c cups/debug.c cups/dest.c
    cups/dest-job.c cups/dest-localization.c cups/dest-options.c cups/dir.c
    cups/encode.c cups/file.c cups/getdevices.c cups/getputfile.c cups/globals.c
    cups/hash.c cups/http.c cups/http-addr.c cups/http-addrlist.c
    cups/http-support.c cups/ipp.c cups/ipp-support.c cups/langprintf.c
    cups/language.c cups/md5.c cups/md5passwd.c cups/notify.c cups/options.c
    cups/pwg-media.c cups/raster-error.c cups/raster-stream.c cups/raster-stubs.c
    cups/request.c cups/sidechannel.c cups/snmp.c cups/string.c cups/tempfile.c
    cups/thread.c cups/tls.c cups/transcode.c cups/usersys.c cups/util.c
    # Host-tool extras (ippeveprinter's PPD/ipp-conf paths; only linked into
    # the test tools — STATIC-archive consumers pull just what they reference):
    cups/ipp-vars.c cups/ipp-file.c cups/ppd.c cups/ppd-attr.c
    cups/ppd-cache.c cups/ppd-conflicts.c cups/ppd-custom.c cups/ppd-emit.c
    cups/ppd-localize.c cups/ppd-mark.c cups/ppd-page.c cups/ppd-util.c
)

add_library(cups STATIC ${CUPS_SOURCES})
target_include_directories(cups PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/cups
)
# -D_PPD_DEPRECATED= comes from the AOSP Android.bp cflags; -w keeps the
# vendored C quiet under the project's host warning flags.
target_compile_definitions(cups PRIVATE _PPD_DEPRECATED=)
target_compile_options(cups PRIVATE -w)
target_link_libraries(cups PUBLIC ZLIB::ZLIB Threads::Threads m)

# Host-only test tools: ippeveprinter = localhost software IPP printer for the
# no-hardware full-loop (see plan Phase A); never built for the target device.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(ippeveprinter tools/ippeveprinter.c)
    target_include_directories(ippeveprinter PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/cups ${CMAKE_CURRENT_SOURCE_DIR}/tools
    )
    target_compile_definitions(ippeveprinter PRIVATE _PPD_DEPRECATED=)
    target_compile_options(ippeveprinter PRIVATE -w)
    target_link_libraries(ippeveprinter cups ZLIB::ZLIB m)

    # IPP protocol oracle for debugging attribute-level rejections.
    add_executable(ipptool tools/ipptool.c)
    target_include_directories(ipptool PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/cups ${CMAKE_CURRENT_SOURCE_DIR}/tools
    )
    target_compile_definitions(ipptool PRIVATE _PPD_DEPRECATED=)
    target_compile_options(ipptool PRIVATE -w)
    target_link_libraries(ipptool cups ZLIB::ZLIB m)
endif()
