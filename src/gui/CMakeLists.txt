project(cdroid C CXX)

include(cdroid.cmake)
set(CMAKE_LINK_WHAT_YOU_USE TRUE)
option( GUI_STATIC "UI is static link" ON)
# NDK clang raises diagnostics GCC never had (static_assert extensions in the
# vendored minikin, -Wredeclared-class-member, ...); keep -Werror for native
# Linux compilers only, not for the Android cross built from this host.
if(CMAKE_HOST_SYSTEM_NAME MATCHES "Linux" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
   set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror")
   set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Werror")
endif()
file(GLOB_RECURSE SRCS_WIDGETEX RELATIVE "${PROJECT_SOURCE_DIR}" "widgetEx/*")

# i18n is a required dependency (locale-driven text/resources pipeline).
aux_source_directory(content/i18n SRCS_I18N)
aux_source_directory(cairomm  SRCS_CAIROMM)
aux_source_directory(utils SRCS_UTILS)
aux_source_directory(navigation SRCS_NAVIGATION)
add_subdirectory(codecs)
aux_source_directory(codecs SRCS_IMAGEDECODERS)

GetGitVersion(CDROID)
message("VERSION=${CDROID_VERSION} ${CDROID_VERSION_MAJOR}.${CDROID_VERSION_MINOR}.${CDROID_VERSION_PATCH}
CDROID_BUILD_NUMBER=${CDROID_BUILD_NUMBER} COMMIT_ID=${CDROID_COMMITID}")

# Generated build facts belong in the binary tree: writing build.h back into
# the source tree dirtied it on every configure (and made the header-copy glob
# race the generated copy). Two copies keep both consumers honest - the
# library's own <core/build.h> lookup (PROJECT_BINARY_DIR is a BEFORE include
# dir) and the public include tree the cmds/apps compile against.
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/include/gui/core)
configure_file(core/build.h.cmake ${PROJECT_BINARY_DIR}/core/build.h)
configure_file(core/build.h.cmake ${CMAKE_BINARY_DIR}/include/gui/core/build.h)
configure_file(gui_features.h.cmake  ${PROJECT_BINARY_DIR}/gui_features.h)

set(SOURCES_GUI
    ${SRCS_I18N}
    ${SRCS_CAIROMM}
    ${CDROID_SOURCES}
    ${SRCS_UTILS}
)

add_subdirectory(text)
add_library(cdroid SHARED ${SOURCES_GUI})
# The bundled myicu normalizer (minikin/include/myicu) must win over the vcpkg
# ICU headers this target would otherwise see: KeyCharacterMap's dead-key
# composition links against the in-tree unorm2 port, while the system headers
# rename the entry points to *_70 and nothing provides those.
target_include_directories(cdroid BEFORE PRIVATE "${PROJECT_SOURCE_DIR}/text/minikin/include/myicu")
# Visibility diet: everything hidden unless CDROID_PUBLIC_API-marked (see
# gui_features.h.cmake). GNU/clang path only — the MSVC branch keeps
# WINDOWS_EXPORT_ALL_SYMBOLS semantics (below) until the port cares.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_compile_options(cdroid PRIVATE -fvisibility=hidden -fvisibility-inlines-hidden)
    # Vendored cairomm must keep default visibility: its headers have no
    # export macro on GCC (CAIROMM_API is empty outside CAIROMM_DLL) and apps
    # call Cairo::* directly — hiding them breaks every consumer. Upstream
    # files are never edited for this (update-merge hygiene); the exemption
    # lives HERE, in our build glue, as per-source options.
    set_property(SOURCE ${SRCS_CAIROMM} APPEND PROPERTY
        COMPILE_OPTIONS -fvisibility=default)
endif()
# Atomic library publish: the linker writes the .so into a private staging dir
# nobody loads from; POST_BUILD copies it beside the canonical name and flips
# the canonical name with an atomic rename. Live test legs keep their mapped
# inode, new processes see the old or the new library — never a half-write
# (the "ld truncation" family: SIGBUS under running legs, empty DT_NEEDED /
# corrupt .debug_info in freshly linked binaries). Same pattern pakbuilder
# uses for the .pak publish. Executables are left as-is for now: they are
# small, so the in-place link window is milliseconds.
set_target_properties(cdroid PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/cdroid-link)
add_custom_command(TARGET cdroid POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:cdroid>
            ${CMAKE_CURRENT_BINARY_DIR}/libcdroid.so.tmp
    COMMAND ${CMAKE_COMMAND} -E rename ${CMAKE_CURRENT_BINARY_DIR}/libcdroid.so.tmp
            ${CMAKE_CURRENT_BINARY_DIR}/libcdroid.so
    COMMENT "cdroid: atomic publish libcdroid.so"
)
# cdroid compilation must wait for internal_R.h (generated from R.h + styleables)

# Forced includes for every TU: the joined `--include=FILE` spelling is one
# shell word — the two-token `--include FILE` form loses its escaping in the
# generated flags (bare .h names reach the compiler as input files).
# cdtext (add_subdirectory above) predates these add_definitions and does NOT
# inherit them — give the text library the same forced includes + the
# visibility diet (its TUs see CDROID_PUBLIC_API in the shared headers).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_definitions(--include=gui_features.h)
    add_definitions(--include=cdtypes.h)
    add_definitions(--include=cdlog.h)
    add_definitions(--include=stdpatch.h)
else ()#(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_options(cdroid PRIVATE
        --include=gui_features.h
        --include=cdtypes.h
        --include=cdlog.h
        --include=stdpatch.h
        )
endif()

# cdtext: same forced-include + visibility treatment (CDROID_PUBLIC_API lives in
# gui_features.h; the Linux add_definitions above came after its subdirectory).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_options(cdtext PRIVATE
        --include=gui_features.h
        -fvisibility=hidden -fvisibility-inlines-hidden)
endif()

# BEFORE: the generated gui_features.h (${PROJECT_BINARY_DIR}) must win the
# bare-name --include=gui_features.h lookup over any same-named stray that
# lands in ${PROJECT_SOURCE_DIR} (an in-source cmake once dropped one there
# and shadowed the generated header -- the whole lib went red).
target_include_directories(
    cdroid
    BEFORE PRIVATE
    ${PROJECT_BINARY_DIR}
    ${CMAKE_BINARY_DIR}/include
    ${CMAKE_BINARY_DIR}/include/gui
    ${PROJECT_SOURCE_DIR}/
    ${PROJECT_SOURCE_DIR}/content/i18n
    ${PROJECT_SOURCE_DIR}/private
    ${PROJECT_SOURCE_DIR}/core
    ${PROJECT_SOURCE_DIR}/view
    ${PROJECT_SOURCE_DIR}/cairomm
    ${PROJECT_SOURCE_DIR}/codecs
    ${PROJECT_SOURCE_DIR}/../porting/include
    ${PROJECT_SOURCE_DIR}/text/minikin/include
    ${CMAKE_SOURCE_DIR}/src/3rdparty/pinyin/include
    ${CMAKE_BINARY_DIR}/include/porting
    ${CMAKE_BINARY_DIR}/include/pinyin
    ${CDROID_DEPINCLUDES}
)

# The public header face exposes vendored cairomm's font headers, which include
# <cairo-ft.h> under CAIRO_HAS_FT_FONT and put FT_Face/FtSynthesize in their
# API (FtFontFace::create, FtScaledFont::lock_face). Every cdroid consumer
# therefore compiles against freetype headers too — the pkg-config face already
# says so (cdroid.pc Requires.private: freetype2 propagates Cflags); this is
# the CMake-face counterpart. On native hosts /usr/include hides the leak; on
# vcpkg cross trees (rk3506 etc.) app targets only carry CAIRO_INCLUDE_DIRS
# and die with "ft2build.h: No such file or directory".
target_include_directories(cdroid SYSTEM PUBLIC ${FREETYPE_INCLUDE_DIRS})

CreatePAK(cdroid ${PROJECT_SOURCE_DIR}/res  ${PROJECT_BINARY_DIR}/cdroid.pak ${PROJECT_SOURCE_DIR}/widget/R.h)

# widgetEx shared resource pak (package-id 0x02; attrs + compiled res files; built once, loaded by all apps).
# EMIT_SHARED_APK: keep widgetex.apk beside the pak for app -I linking.
add_custom_target(widgetex)
CreatePAK(widgetex ${PROJECT_SOURCE_DIR}/widgetEx  ${PROJECT_BINARY_DIR}/widgetex.pak ${PROJECT_BINARY_DIR}/widgetex_R.h EMIT_SHARED_APK)
add_dependencies(cdroid widgetex_assets)
# styleable tables follow the compiled framework arsc (widget/widget.cmake
# explains the target-level chain; the Make generator survived the old
# file-level DEPENDS only because the checked-in headers never triggered it).
add_dependencies(cdroid framework_styleable_gen)
# NOTE: the root widgetex.apk deploy is NOT a POST_BUILD copy anymore —
# CreatePAK(EMIT_SHARED_APK) copies it inside the pak rule and declares the
# root path as a BYPRODUCT. App pak rules file-depend on that root copy, and a
# POST_BUILD side-effect copy left ninja with an input no rule produces
# (fresh tree: "widgetex.apk ... missing and no known rule to make it").

file(GLOB_RECURSE allfiles RELATIVE "${PROJECT_SOURCE_DIR}/" "*.h")

# i18n headers are internal: the java.text face (content/) wraps the engine,
# so the vendored i18n/*.h must not be copied into the public include tree.
# codecs stays private (codec internals) except imagedecoder.h below —
# android.graphics.ImageDecoder is public SDK and apps load drawables through
# ImageDecoder::decodeDrawable.
SET(exclude_dirs private codecs content/i18n)
set(filtered_files "")

foreach(file ${allfiles})
    set(abs_file "${PROJECT_SOURCE_DIR}/${file}")
    set(should_exclude FALSE)
    foreach(exclude_dir ${exclude_dirs})
        if(abs_file MATCHES "^${PROJECT_SOURCE_DIR}/${exclude_dir}/")
            set(should_exclude TRUE)
            break()
        endif()
    endforeach()
    if(NOT should_exclude)
        list(APPEND filtered_files ${file})
    endif()
endforeach()
# Public-SDK exception: ImageDecoder is the app-facing decode entry
# (decodeDrawable); the rest of codecs stays private.
list(APPEND filtered_files "codecs/imagedecoder.h")
# Build-time header copies: one copy_if_different per header, DEPENDS on the
# source file. This replaces configure-time file(COPY) plus the all-tree
# CMAKE_CONFIGURE_DEPENDS: any header mtime bump used to re-run CMake, which
# rewrote build.ninja and force-recompiled every command-drifted object (a
# one-line .cc edit measured a 13-object rebuild with three pak rounds and a
# ~35s serial floor). Editing a header now updates exactly its own copy;
# ADDING a new header still needs a reconfigure (the glob snapshots at
# configure time) — rare enough to pay on purpose.
set(_public_header_outputs "")
foreach(each_file ${filtered_files})
  STRING(REGEX REPLACE ".*/\(.*\)" "\\1" FILE_NAME ${each_file})
  STRING(LENGTH ${each_file} LEN0)
  STRING(LENGTH ${FILE_NAME} LEN1)
  MATH(EXPR LEN0 "${LEN0}-${LEN1}")
  STRING(SUBSTRING ${each_file} 0 ${LEN0} FILE_PATH)
  set(_hdr_dst "${CMAKE_BINARY_DIR}/include/gui/${FILE_PATH}${FILE_NAME}")
  add_custom_command(OUTPUT "${_hdr_dst}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${PROJECT_SOURCE_DIR}/${each_file}" "${_hdr_dst}"
      DEPENDS "${PROJECT_SOURCE_DIR}/${each_file}"
      COMMENT "Public header ${each_file}")
  list(APPEND _public_header_outputs "${_hdr_dst}")
  # No install() for the build-tree copies: they already live in the SDK's
  # include tree (CMAKE_BINARY_DIR/include/gui) and an install() aimed at that
  # same path only bloated cmake_install.cmake with one no-op line per header.
endforeach(each_file)
add_custom_target(cdroid_public_headers DEPENDS ${_public_header_outputs})
add_dependencies(cdroid cdroid_public_headers)
# Generated headers must be copied AFTER their generators run: widget/R.h and
# widget/internal_R.h are pak BYPRODUCTS, widget/framework_styleable.{h,cc} come
# from the styleable generator. Their copies in the source tree are only
# IDE/CI conveniences - a clean tree that copies them before the pak runs
# compiles against the stale ones, the pak then rewrites the sources and the
# NEXT build re-copies + recompiles (the "no-op" build that still rebuilt three
# TUs and relinked six binaries). Ordering the copies behind both generators
# makes the first build authoritative. The direction also keeps the Makefile
# generator from emitting the pak recipe into two umbrella fragments: CMake
# collapses the rule into one target either way, and this direction additionally
# fixes the first-build staleness. Ninja dedups by output regardless.
add_dependencies(cdroid_public_headers cdroid_assets)
if(TARGET framework_styleable_gen)
    add_dependencies(cdroid_public_headers framework_styleable_gen)
endif()
# cdtext compiles from the same public include tree (its TUs pick up R.h /
# internal_R.h through it). Without this edge its first-build objects are built
# from the stale copies and the next build recompiles them - the residual
# three-TU + six-link catch-up after an otherwise authoritative first build.
if(TARGET cdtext)
    add_dependencies(cdtext cdroid_public_headers)
endif()

# --- pkg-config (cdroid.pc) public/private link split ---
# cairo/cairomm is PUBLIC: cdroid public headers expose Cairo::Context / ImageSurface / RefPtr
# (Canvas is-a cairo_t). Everything else is PRIVATE (internal impl: minikin, image codecs, XML,
# compression, font, system libs). Keep in sync with the find_package() list in cmake/options.cmake
# and the actual link line: fontconfig is gone (runtime reads fonts.xml only); zip/z are linked.
set(PKGCONFIG_LIBS          "cairo")
set(PKGCONFIG_LIBS_PRIVATE  "freetype2 harfbuzz libpng expat libzip zlib")
set(NONPKG_LIBS_PRIVATE     "-lm -pthread -ldl")
configure_file("cdroid.pc.in"  "cdroid.pc"  @ONLY)
file(COPY ${PROJECT_BINARY_DIR}/gui_features.h DESTINATION "${CMAKE_BINARY_DIR}/include/gui/")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/cdroid.pc" DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/pkgconfig")

message("CDROID_DEPLIBS=${CDROID_DEPLIBS}")
target_link_libraries(cdroid
    PUBLIC  ${CDROID_PUBLIC_DEPLIBS} tvhal cdtext androidfw  # androidfw PUBLIC: symbols exported from cdroid.so so tests/apps link ONE copy
    PRIVATE codecs ${CDROID_PRIVATE_DEPLIBS}
    # artemishelper encodes screenshots as JPEG directly (Java-helper parity);
    # resolved transitively via codecs today, explicit for configs
    # that build the decoder set without JPEG.
    ${JPEG_LIBRARIES})
# Prune libcdroid.so's DT_NEEDED to only the libs it actually references. The Find*.cmake modules
# are old-style (return flat ${LIBS}, not imported targets with INTERFACE_LINK_LIBRARIES), so
# transitive sub-deps land on the link line: pixman (via cairo), z/bz2 (via zip),
# webpdecoder/sharpyuv/webpmux (via webp), harfbuzz-icu (via harfbuzz). --as-needed drops those
# from NEEDED at link time; they stay reachable transitively (e.g. cairo.so NEEDED pixman).
# This is also what makes the CMAKE_LINK_WHAT_YOU_USE "unused direct dependencies" warnings
# harmless for genuinely-transitive libs.
if(UNIX AND NOT APPLE)
    target_link_options(cdroid PRIVATE -Wl,--as-needed)
elseif(MSVC)
   set_target_properties(cdroid PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

if(litehtml_FOUND)
   add_subdirectory(widget/html)
endif()

install(TARGETS cdroid  DESTINATION lib)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cdroid.pc
	DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/pkgconfig)

