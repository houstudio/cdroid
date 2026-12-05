# CMake does not automatically add --whole-archive when building shared objects from
# a list of convenience libraries. This can lead to missing symbols in the final output.
# We add --whole-archive to all libraries manually to prevent the linker from trimming
# symbols that we actually need later.

# Compiler-flag probing: an option is only added when the C++ compiler accepts it.
# Some flags are toolchain-family specific (the -f*-prefix-map pair is GCC/Clang
# only - MSVC and older compilers reject them), so unconditional
# add_compile_options() would break those builds. The probe result lands in a
# cache variable (SUPPORT_<mangled flag>), so repeated configure runs are cheap.
include(CheckCXXCompilerFlag)
function(add_cxx_flag_if_supported flag)
    string(MAKE_C_IDENTIFIER "SUPPORT_${flag}" var)
    check_cxx_compiler_flag("${flag}" ${var})
    if(${var})
        add_compile_options(${flag})
    endif()
endfunction()

macro(ADD_WHOLE_ARCHIVE_TO_LIBRARIES _list_name)
    foreach (library IN LISTS ${_list_name})
      list(APPEND ${_list_name}_TMP -Wl,--whole-archive ${library} -Wl,--no-whole-archive)
    endforeach ()
    set(${_list_name} "${${_list_name}_TMP}")
endmacro()

MACRO(SUBDIRLIST result curdir)
    FILE(GLOB children RELATIVE ${curdir} ${curdir}/*)
    SET(dirlist "")
    FOREACH(child ${children})
        IF(IS_DIRECTORY ${curdir}/${child} AND
            EXISTS ${curdir}/${child}/CMakeLists.txt)
                LIST(APPEND dirlist ${child})
        ENDIF()
    ENDFOREACH()
    SET(${result} ${dirlist})
ENDMACRO()

if(NOT Python_EXECUTABLE)
    #compiled error with vcpkg (for Android platform)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    # find_package(Python3) sets Python3_EXECUTABLE, not Python_EXECUTABLE — wire it up
    # so the lxml/Pillow checks and the packaging scripts are invoked with a real interpreter
    # (otherwise ${Python_EXECUTABLE} expands empty and every script silently falls back).
    set(Python_EXECUTABLE ${Python3_EXECUTABLE})
endif()

function(CreatePAK project ResourceDIR PakPath rhpath)
    # One Python class (scripts/pakbuilder.py) does it all: generates R.h/ID.xml
    # (reusing idgen.py) and builds the pak — stripped XML + aapt-compiled 9-patch
    # (cdNp chunk, borderless) + verbatim binaries. lxml+Pillow are hard deps;
    # pakbuilder.py fails loud if either is missing (no silent half-broken path).
    #
    # Binary AXML is the only mode: pakbuilder gets the extra aapt2 args and
    # produces binary AXML layouts + resources.arsc (no ENABLE_BINARY_XML gate
    # anymore — the text-XML path is retired).
    #
    # Shared-lib mode (SHARED_LIB): for plugin libraries that ship their OWN pak
    # at a fixed package id (multi-pak recipe: framework 0x01 / widgetEx 0x02 /
    # plugins 0x03+ / app 0x7f — runtime ResTable dedups by id). Same call shape
    # as app paks; no executable target required, so a project that packages
    # ONLY a shared pak works too. NAMESPACE feeds the R.h namespace and the
    # manifest package (dotted-qualified, e.g. cdroid.<ns>); PACKAGE_ID
    # defaults to 0x03.
    # RES_FILTER (optional): densities/locales/orientations keep-list json
    # applied to THIS pak ({"densities":["mdpi"],"locales":["zh-rCN"],
    # "orientations":["land"]}). Defaults to the global CDROID_SDK_RES_FILTER
    # so one product json trims the framework cdroid.pak AND every app pak
    # consistently; pass a different json to widen/narrow a single app (e.g.
    # one bundling extra translations).
    set(_pak_options SHARED_LIB EMIT_SHARED_APK)
    set(_pak_one_value NAMESPACE PACKAGE_ID RES_FILTER SHARED_RES_MODE RES_BIN_EXTS)
    cmake_parse_arguments(PAK "${_pak_options}" "${_pak_one_value}" "" ${ARGN})
    # Extra args (e.g. kaidu_ms7's PIXMAN_INCLUDE_DIRS) were silently ignored
    # by design; now they are still ignored but SAY so.
    if(PAK_UNPARSED_ARGUMENTS)
        message(WARNING "CreatePAK(${project}): ignoring extra arguments: ${PAK_UNPARSED_ARGUMENTS}")
    endif()
    # Fail loud on dangling filter paths. A filter json that silently stops
    # existing would (a) rebuild this app's pak FULL (no --filter passed),
    # (b) make the private-framework-pak target vanish at reconfigure while
    # the previously-deployed <app>/cdroid.pak — which findSharedPak probes
    # FIRST — stays trimmed, and (c) hit pakbuilder's up-to-date skip. Net:
    # two paks from different filter states, green build, wrong resources.
    if(PAK_RES_FILTER AND NOT EXISTS "${PAK_RES_FILTER}")
        message(FATAL_ERROR "CreatePAK(${project}): RES_FILTER '${PAK_RES_FILTER}' does not exist")
    endif()
    if(CDROID_SDK_RES_FILTER AND NOT EXISTS "${CDROID_SDK_RES_FILTER}")
        message(FATAL_ERROR "CreatePAK(${project}): CDROID_SDK_RES_FILTER '${CDROID_SDK_RES_FILTER}' does not exist")
    endif()
    # R.h is a pure build artifact. Callers historically passed a source-tree
    # path (${PROJECT_SOURCE_DIR}/R.h), which made every reconfigure churn
    # git-tracked generated headers and ship stale copies in diffs. When the
    # requested path sits flat in the CALLING source dir, generate into the
    # binary dir instead and put that dir on the consumer's include path, so
    # #include <R.h> resolves without touching the source tree. Subdir-shaped
    # paths (framework widget/R.h, *_styleable) keep their historical
    # destination on purpose: their consumers include them by real path.
    get_filename_component(_rh_dir "${rhpath}" DIRECTORY)
    if("${_rh_dir}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
        get_filename_component(_rh_name "${rhpath}" NAME)
        set(rhpath "${CMAKE_CURRENT_BINARY_DIR}/${_rh_name}")
        if(TARGET ${project})
            target_include_directories(${project} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        else()
            include_directories("${CMAKE_CURRENT_BINARY_DIR}")
        endif()
    endif()
    if(PAK_SHARED_LIB)
        if(NOT PAK_NAMESPACE)
            set(PAK_NAMESPACE ${project})
        endif()
        if(NOT PAK_PACKAGE_ID)
            set(PAK_PACKAGE_ID 0x03)
        endif()
        # OUTPUT-based rule: rerun only when the res tree, the builder script
        # or the framework link input changes (the old always-run custom
        # target repacked on every build — and repacked AGAIN each time CMake
        # restarted ninja). New res files require a reconfigure (glob
        # snapshots at configure time).
        file(GLOB_RECURSE _pak_res_files CONFIGURE_DEPENDS
             LIST_DIRECTORIES FALSE "${ResourceDIR}/*")
        add_custom_command(
            OUTPUT "${PakPath}"
            COMMAND ${Python_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py --shared-lib
                    ${ResourceDIR} ${PakPath} ${rhpath}
                    --namespace ${PAK_NAMESPACE} --package-id ${PAK_PACKAGE_ID}
                    --aapt2 ${CDROID_AAPT2} -I ${CDROID_FRAMEWORK_APK}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PakPath} ${CMAKE_BINARY_DIR}
            DEPENDS ${_pak_res_files} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py
                    ${CDROID_FRAMEWORK_APK}
            WORKING_DIRECTORY ${ResourceDIR}
            COMMENT "Package ${project} assets (shared-lib package-id ${PAK_PACKAGE_ID})")
        add_custom_target(${project}_assets DEPENDS "${PakPath}")
        if(TARGET ${project})
            add_dependencies(${project} ${project}_assets)
        endif()
        # The -I framework.apk input is produced by cdroid_assets — build it first.
        if(TARGET cdroid_assets AND NOT "${project}" STREQUAL "cdroid")
            add_dependencies(${project}_assets cdroid_assets)
        endif()
        # The early return below used to skip the tail install() entirely, so
        # plugin paks were never installed. Keep the tail install (it serves
        # every non-SHARED_LIB pak) and ADD one here for plugin paks too.
        install(FILES ${PakPath} DESTINATION data)
        return()
    endif()
    set(extra_args "")
    if(EXISTS "${CDROID_SDK_RES}")
        if("${project}" STREQUAL "cdroid")
            # Only cdroid.pak gets the full SDK framework res. The built framework.apk
            # is also persisted (--framework-apk-out) so app paks can -I CDROID's own
            # framework: package 'android', real public ids, plus the 0x010d CDROID
            # extension attrs (pattern/frameDuration/wheelItemCount/...) that a stock
            # android.jar doesn't expose (private or absent).
            set(extra_args "${CDROID_AAPT2}" "${CDROID_ANDROID_JAR}" "${CDROID_SDK_RES}"
                           "--framework-apk-out" "${CDROID_FRAMEWORK_APK}")
            if(CDROID_SDK_RES_FILTER AND EXISTS "${CDROID_SDK_RES_FILTER}")
                list(APPEND extra_args "${CDROID_SDK_RES_FILTER}")
            endif()
            # Global overlay (all apps of this build): shadow the shared cdroid.pak
            # values, e.g. per-chipset touch/fling tuning via the <product>.txt
            # options file.
            if(CDROID_OVERLAY AND EXISTS "${CDROID_OVERLAY}")
                list(APPEND extra_args "--overlay" "${CDROID_OVERLAY}")
                message(STATUS "CreatePAK(${project}): global overlay ${CDROID_OVERLAY}")
            endif()
            message(STATUS "CreatePAK(${project}): SDK framework res mode")
        else()
            # App paks: compile their own XML via aapt2 (binary AXML), no SDK res.
            # Framework -I = CDROID's own framework.apk (NOT android.jar): it carries
            # the same public attr table the runtime arsc was built from, including
            # the 0x010d extensions, so compiled attr ids match the runtime exactly.
            # --widgetex-apk lets app aapt2 link -I the fixed-id 0x02 shared lib so
            # widgetEx attrs resolve to 0x02 (matching the runtime styleable) instead
            # of being re-declared at 0x7f in the app's own arsc.
            set(extra_args "${CDROID_AAPT2}" "${CDROID_FRAMEWORK_APK}"
                           "--widgetex-apk" "${CMAKE_BINARY_DIR}/widgetex.apk")
            # Optional per-app knobs forwarded to pakbuilder:
            #   SHARED_RES_MODE link|merge — how shared resource libs reach the
            #     app pak (default link: -I the 0x02 lib + res-auto rewrite).
            #   RES_BIN_EXTS ".a;.b" — extra verbatim (STORED) extensions for
            #     user-defined resources (same role as the filter json's
            #     "bin_exts" key).
            if(PAK_SHARED_RES_MODE)
                list(APPEND extra_args "--shared-res-mode" "${PAK_SHARED_RES_MODE}")
            endif()
            if(PAK_RES_BIN_EXTS)
                string(REPLACE ";" "," _res_bin_exts_csv "${PAK_RES_BIN_EXTS}")
                list(APPEND extra_args "--bin-exts" "${_res_bin_exts_csv}")
            endif()
            # Product res filter reaches app paks too — but ONLY for apps that
            # declare one. No private filter means the app's OWN pak ships
            # FULL: the tree is the statement of what it carries (a global
            # filter trimming an app's own translations is how preferencedemo
            # lost ja/ko/zh-rTW). The private framework cdroid.pak below is
            # where the app's language set drives a trim (--auto-locales).
            if(PAK_RES_FILTER)
                if(EXISTS "${PAK_RES_FILTER}")
                    list(APPEND extra_args "--filter" "${PAK_RES_FILTER}")
                    message(STATUS "CreatePAK(${project}): res filter ${PAK_RES_FILTER}")
                endif()
            else()
                message(STATUS "CreatePAK(${project}): no private res filter — app pak ships full")
            endif()
            message(STATUS "CreatePAK(${project}): app binary AXML mode (own res only)")
        endif()
    endif()
    # Build the dependency set for the OUTPUT rule below: the app's res tree,
    # the builder script, plus every input the branch above baked into
    # extra_args (aapt2 jars, the framework/widgetex link apks, filter jsons,
    # overlays). CONFIGURE_DEPENDS refreshes the res tree for newly added or
    # removed files, so PAK/R.h regenerate without a manual CMake reconfigure.
    file(GLOB_RECURSE _pak_res_files CONFIGURE_DEPENDS
         LIST_DIRECTORIES FALSE "${ResourceDIR}/*")
    set(_pak_dep_extra "")
    set(_pak_byproducts "")
    set(_pak_extra_outputs "")
    if(EXISTS "${CDROID_SDK_RES}")
        list(APPEND _pak_dep_extra "${CDROID_AAPT2}" "${CDROID_ANDROID_JAR}")
        if("${project}" STREQUAL "cdroid")
            file(GLOB_RECURSE _sdk_res_files CONFIGURE_DEPENDS
                 LIST_DIRECTORIES FALSE "${CDROID_SDK_RES}/*")
            list(APPEND _pak_dep_extra ${_sdk_res_files})
            if(CDROID_SDK_RES_FILTER AND EXISTS "${CDROID_SDK_RES_FILTER}")
                list(APPEND _pak_dep_extra "${CDROID_SDK_RES_FILTER}")
            endif()
            if(CDROID_OVERLAY)
                if(IS_DIRECTORY "${CDROID_OVERLAY}")
                    file(GLOB_RECURSE _ovl_files CONFIGURE_DEPENDS
                         LIST_DIRECTORIES FALSE "${CDROID_OVERLAY}/*")
                    list(APPEND _pak_dep_extra ${_ovl_files})
                else()
                    list(APPEND _pak_dep_extra "${CDROID_OVERLAY}")
                endif()
            endif()
            # --framework-apk-out artifact (root framework.apk): a real OUTPUT.
            # Rules elsewhere file-depend on it (app paks -I it, the styleable
            # check dumps it) and BYPRODUCTS give the Make generator no rule —
            # a fresh Make tree died with "No rule to make target
            # 'framework.apk'". pakbuilder writes it on every run, so
            # declaring it as an OUTPUT is honest for both generators.
            list(APPEND _pak_extra_outputs "${CDROID_FRAMEWORK_APK}")
        else()
            list(APPEND _pak_dep_extra "${CDROID_FRAMEWORK_APK}")
            # App paks -I the root widgetex.apk, so they file-depend on it.
            # The shared widgetex build itself PRODUCES that root copy (see
            # the EMIT_SHARED_APK byproduct below) — adding it as its own
            # input would be a dependency cycle (ninja: cycle widgetex.apk ->
            # widgetex.apk), matching the target-level guard further down.
            if(NOT "${project}" STREQUAL "widgetex")
                list(APPEND _pak_dep_extra "${CMAKE_BINARY_DIR}/widgetex.apk")
            endif()
            if(PAK_RES_FILTER AND EXISTS "${PAK_RES_FILTER}")
                list(APPEND _pak_dep_extra "${PAK_RES_FILTER}")
            endif()
        endif()
    endif()
    set(_pak_shared_apk_cmd "")
    if(PAK_EMIT_SHARED_APK)
        # The shared widgetex apk is written beside the pak AND deployed to the
        # out root by this same rule: app pak rules file-depend on the root
        # copy (see _pak_dep_extra), and a POST_BUILD side-effect copy gives
        # ninja no producing rule — on a fresh tree ninja aborted with
        # "widgetex.apk ... missing and no known rule to make it" before any
        # command could run. Both copies are real OUTPUTs (produced on every
        # run) so BOTH generators get a rule; Make fresh trees need it just as
        # ninja fresh trees do.
        list(APPEND _pak_extra_outputs "${PROJECT_BINARY_DIR}/${project}.apk"
                                  "${CMAKE_BINARY_DIR}/${project}.apk")
        set(_pak_shared_apk_cmd COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${PROJECT_BINARY_DIR}/${project}.apk" "${CMAKE_BINARY_DIR}/${project}.apk")
    endif()
    # EMIT_SHARED_APK: this pak IS the shared widgetex build — pakbuilder keeps
    # the aapt2 intermediate apk beside the pak (deployed to the out root for
    # app -I linking). Never set on per-app private copies.
    if(PAK_EMIT_SHARED_APK)
        list(APPEND extra_args "--emit-shared-apk")
    endif()
    # Apps that bundle their own fonts/ directory (beside assets/, with or
    # without a legacy fonts.conf) get an Android-format fonts.xml generated
    # next to the app binary at build time — Typeface probes it by walking up
    # from the executable, so the app's own font world wins over the shared
    # out-root snapshot without any runtime configuration.
    #
    # Executable projects only: the snapshot is consumed by a process at run
    # time (Typeface walks up from argv[0]); paks built for libraries — plugin
    # shared libs, widgetex — must not drop a fonts.xml into their subproject
    # build dir. Shared-lib paks already returned above; this guard also keeps
    # any other library-side CreatePAK call clean.
    set(_app_fonts_cmd "")
    set(_app_fonts_dir "${ResourceDIR}/../fonts")
    set(_app_fonts_is_exe FALSE)
    if(TARGET ${project})
        get_target_property(_app_fonts_target_type ${project} TYPE)
        if("${_app_fonts_target_type}" STREQUAL "EXECUTABLE")
            set(_app_fonts_is_exe TRUE)
        endif()
    endif()
    if(_app_fonts_is_exe AND EXISTS "${_app_fonts_dir}" AND NOT DEFINED CDROID_FC_SCAN)
        find_program(CDROID_FC_SCAN fc-scan)
    endif()
    if(_app_fonts_is_exe AND EXISTS "${_app_fonts_dir}" AND CDROID_FC_SCAN)
        set(_app_fonts_cmd COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/genfontsxml.sh
                --dir "${_app_fonts_dir}" "${CMAKE_CURRENT_BINARY_DIR}/fonts.xml")
        message(STATUS "CreatePAK(${project}): app fonts -> ${CMAKE_CURRENT_BINARY_DIR}/fonts.xml")
    endif()
    # Out-root framework.apk staging: a plain in-recipe copy, the same way the
    # root cdroid.pak is staged below. Declaring the root path as a second
    # OUTPUT is what made the Makefile generator duplicate the whole pak rule
    # (its OUTPUT list spanned two directories); the file still lands in the
    # out root for the runtime and for anything that keys off the path.
    set(_framework_apk_cmd "")
    if("${project}" STREQUAL "cdroid" AND EXISTS "${CDROID_SDK_RES}")
        set(_framework_apk_cmd COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CDROID_FRAMEWORK_APK}" "${CMAKE_BINARY_DIR}")
    endif()
    # OUTPUT-based rule (was an always-run custom target + unconditional cp):
    # rerun only when inputs change; the root copy is copy_if_different so an
    # unchanged pak stops bumping the root file's mtime (that churn relinked
    # every app on each build). New res files require a reconfigure.
    add_custom_command(
        OUTPUT "${PakPath}" ${_pak_extra_outputs}
        COMMAND ${Python_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py
                ${project} ${ResourceDIR} ${PakPath} ${rhpath} ${extra_args}
        ${_app_fonts_cmd}
        ${_pak_shared_apk_cmd}
        ${_framework_apk_cmd}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PakPath} ${CMAKE_BINARY_DIR}
        DEPENDS ${_pak_res_files} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py ${_pak_dep_extra}
        BYPRODUCTS ${_pak_byproducts} "${rhpath}"
        WORKING_DIRECTORY ${ResourceDIR}
        COMMENT "Package Assets from ${ResourceDIR} to:${PakPath}")
    add_custom_target(${project}_assets DEPENDS "${PakPath}")
    # Pak-only projects (no executable named ${project}) skip this link.
    if(TARGET ${project})
        add_dependencies(${project} ${project}_assets)
    endif()
    # Host out-root font default: every EXECUTABLE app build produces it, even
    # a single-target one - apps without their own fonts/ fall back to that
    # snapshot at run time. Library paks (widgetex/plugin libs) never do: their
    # build dir must not grow a fonts.xml.
    if(_app_fonts_is_exe)
        cdroid_ensure_host_fonts()
    endif()
    if(_app_fonts_is_exe AND TARGET cdroid_host_fonts)
        add_dependencies(${project}_assets cdroid_host_fonts)
    endif()
    # App paks need widgetex.apk (for -I linking); ensure widgetex builds first.
    if(TARGET widgetex_assets AND NOT "${project}" STREQUAL "widgetex" AND NOT "${project}" STREQUAL "cdroid")
        add_dependencies(${project}_assets widgetex_assets)
    endif()
    # App paks -I framework.apk, which the cdroid SDK pak produces — build it first.
    if(TARGET cdroid_assets AND NOT "${project}" STREQUAL "cdroid")
        add_dependencies(${project}_assets cdroid_assets)
    endif()
    # Per-app framework pak: an app declares a PRIVATE res filter
    # (CreatePAK ... RES_FILTER <json>) and/or an apps/<name>/overlay/ dir;
    # EITHER builds a dedicated cdroid.pak into the app's binary dir, trimmed
    # by that filter (app filter wins over the global one) — App::findSharedPak
    # probes the binary's own directory first, so the private pak applies to
    # THIS app only; other apps/samples keep the shared out-dir-root cdroid.pak
    # (which the default empty filter ships FULL). The app's OWN pak is
    # filtered by the same json (the --filter line in the app branch above),
    # so one RES_FILTER declaration trims both paks of that app. Details
    # worth keeping straight:
    #  - namespace "cdroid" reuses the SDK -x pipeline (scrubs + pinned ids);
    #    its work dir <app>/cdroid_pakbuild cannot collide with the shared build.
    #  - rh_path points into that work dir: R.h/internal_R.h regenerate there and
    #    never race the shared build's source-tree headers. Id equality is
    #    STRUCTURAL: public ids are pinned, and the orientation filter rescues
    #    only-variant files / unique @+id carriers so internal ids never
    #    renumber (verified byte-identical internal_R.h under all filters).
    #  - NO --framework-apk-out: the shared framework.apk that app paks -I stays
    #    the base one; ids match, only configs/values differ.
    #  - No cp to the binary root and no install: must not shadow the shared pak.
    #  - If a global CDROID_OVERLAY is set it applies first, the app overlay wins.
    # An app that ships values-<locale> dirs but declares NO private filter
    # still names its languages — that set trims the private framework pak
    # (--auto-locales). Configure-time glob: a locale dir added later without
    # a reconfigure just means no private pak (the shared FULL pak serves —
    # benign, only fatter).
    set(_app_has_locales FALSE)
    file(GLOB _app_values_dirs CONFIGURE_DEPENDS LIST_DIRECTORIES TRUE RELATIVE "${ResourceDIR}"
            "${ResourceDIR}/values-*")
    foreach(_d ${_app_values_dirs})
        # NOTE: cmake's regex has NO {n,m} interval syntax — the old
        # "[a-zA-Z]{2,3}" never matched, so _app_has_locales was always FALSE
        # and the --auto-locales private framework pak never built for
        # locale-only apps. Spell the bounds out with optional single chars.
        if(_d MATCHES "^values-[a-zA-Z][a-zA-Z][a-zA-Z]?(-r?[a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9]?)?(-v[0-9]+)?$"
           AND NOT _d MATCHES "^values-(car|tv|ltr|vr)(-|$)")
            set(_app_has_locales TRUE)
        endif()
    endforeach()
    if(NOT "${project}" STREQUAL "cdroid" AND NOT "${project}" STREQUAL "widgetex"
       AND EXISTS "${CDROID_SDK_RES}"
       AND (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/overlay"
            OR (PAK_RES_FILTER AND EXISTS "${PAK_RES_FILTER}")
            OR _app_has_locales))
        set(_fw_filter "")
        set(_fw_auto FALSE)
        if(PAK_RES_FILTER AND EXISTS "${PAK_RES_FILTER}")
            set(_fw_filter "${PAK_RES_FILTER}")
        elseif(CDROID_SDK_RES_FILTER AND EXISTS "${CDROID_SDK_RES_FILTER}")
            # Product filter for densities/orientations; the locales axis is
            # overridden by the app's own dirs (--auto-locales).
            set(_fw_filter "${CDROID_SDK_RES_FILTER}")
            set(_fw_auto TRUE)
        elseif(_app_has_locales)
            # No product json at all: a locales-only trim from the app's set.
            set(_fw_auto TRUE)
        endif()
        set(_fw_flags "")
        if(_fw_auto)
            # Derive the locales keep-list from the REQUESTING APP's res tree,
            # not the SDK tree being packed (the SDK ships ~149 locales —
            # deriving from it trims nothing; the app's set is the trim).
            list(APPEND _fw_flags "--auto-locales-from" "${ResourceDIR}")
        endif()
        if(_fw_filter)
            list(APPEND _fw_flags "--filter" "${_fw_filter}")
        endif()
        set(_fw_overlay "")
        if(CDROID_OVERLAY AND EXISTS "${CDROID_OVERLAY}")
            list(APPEND _fw_flags "--overlay" "${CDROID_OVERLAY}")
            set(_fw_overlay "${CDROID_OVERLAY}")
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/overlay")
            list(APPEND _fw_flags "--overlay" "${CMAKE_CURRENT_SOURCE_DIR}/overlay")
            set(_fw_overlay "${CMAKE_CURRENT_SOURCE_DIR}/overlay")
        endif()
        file(GLOB_RECURSE _fw_res_files LIST_DIRECTORIES FALSE "${CDROID_SDK_RES}/*")
        set(_fw_dep_extra "${CDROID_AAPT2}" "${CDROID_ANDROID_JAR}")
        if(_fw_filter)
            list(APPEND _fw_dep_extra "${_fw_filter}")
        endif()
        if(_fw_overlay)
            if(IS_DIRECTORY "${_fw_overlay}")
                file(GLOB_RECURSE _fw_ovl_files LIST_DIRECTORIES FALSE "${_fw_overlay}/*")
                list(APPEND _fw_dep_extra ${_fw_ovl_files})
            else()
                list(APPEND _fw_dep_extra "${_fw_overlay}")
            endif()
        endif()
        # OUTPUT-based rule (was always-run): the private framework pak
        # repacks only when the SDK res tree / filter / overlay changes.
        add_custom_command(
            OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cdroid.pak"
            COMMAND ${Python_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py cdroid
                    ${CDROID_SDK_RES} ${CMAKE_CURRENT_BINARY_DIR}/cdroid.pak
                    ${CMAKE_CURRENT_BINARY_DIR}/cdroid_pakbuild/R.h
                    ${CDROID_AAPT2} ${CDROID_ANDROID_JAR} ${CDROID_SDK_RES}
                    ${_fw_flags}
            DEPENDS ${_fw_res_files} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py ${_fw_dep_extra}
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/cdroid_pakbuild/R.h"
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Framework pak for ${project} (filter:${_fw_filter} overlay:${_fw_overlay})")
        add_custom_target(${project}_framework_assets DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/cdroid.pak")
        add_custom_command(TARGET ${project} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CMAKE_CURRENT_BINARY_DIR}/cdroid.pak
                    $<TARGET_FILE_DIR:${project}>/cdroid.pak
            COMMENT "Deploy private cdroid.pak beside ${project} binary")
        add_dependencies(${project} ${project}_framework_assets)
        # Private widgetex pak: the SAME filter must reach the 0x02 shared-lib
        # table beside the app binary — App::findSharedPak probes the binary's
        # own directory first for widgetex.pak too. Without this, a trimmed
        # private cdroid.pak runs against a FULL shared widgetex.pak. Id
        # equality is structural: the 0x02 entries are pinned in each
        # component's res/values/public.xml, so the private table matches the
        # ids compiled into libcdroid under any filter. Overlays are framework
        # values only — the widgetex copy exists only when a FILTER is set.
        if(_fw_filter AND TARGET widgetex_assets)
            file(GLOB_RECURSE _pwx_res_files LIST_DIRECTORIES FALSE
                    "${CMAKE_SOURCE_DIR}/src/gui/widgetEx/*")
            # OUTPUT-based rule (was always-run): repacks only when the
            # widgetEx res tree, link apks or the filter change.
            add_custom_command(
                OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/widgetex.pak"
                COMMAND ${Python_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py widgetex
                        ${CMAKE_SOURCE_DIR}/src/gui/widgetEx
                        ${CMAKE_CURRENT_BINARY_DIR}/widgetex.pak
                        ${CMAKE_CURRENT_BINARY_DIR}/widgetex_pakbuild/widgetex_R.h
                        ${CDROID_AAPT2} ${CDROID_FRAMEWORK_APK}
                        --widgetex-apk ${CMAKE_BINARY_DIR}/widgetex.apk
                        --filter ${_fw_filter}
                DEPENDS ${_pwx_res_files} ${CMAKE_SOURCE_DIR}/scripts/pakbuilder.py
                        ${CDROID_AAPT2} ${CDROID_FRAMEWORK_APK}
                        ${CMAKE_BINARY_DIR}/widgetex.apk ${_fw_filter}
                BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/widgetex_pakbuild/widgetex_R.h"
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                COMMENT "widgetex pak for ${project} (filter:${_fw_filter})")
            add_custom_target(${project}_widgetex_assets DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/widgetex.pak")
            add_custom_command(TARGET ${project} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CMAKE_CURRENT_BINARY_DIR}/widgetex.pak
                        $<TARGET_FILE_DIR:${project}>/widgetex.pak
                COMMENT "Deploy private widgetex.pak beside ${project} binary")
            add_dependencies(${project} ${project}_widgetex_assets)
            add_dependencies(${project}_widgetex_assets widgetex_assets)
        endif()
        message(STATUS "CreatePAK(${project}): private framework pak (filter:${_fw_filter} overlay:${_fw_overlay})")
    endif()
    install(FILES ${PakPath} DESTINATION data)
endfunction()

function(GetGitVersion TARGET)
    # WORKING_DIRECTORY is not optional here: the Makefile generator re-runs
    # CMake from the build directory (cmake_check_build_system), where a bare
    # `git` has no repository and every probe comes back empty - configure then
    # died on `string(TOUPPER ${LAST_COMMIT_HASH})`. Pin the source dir so the
    # version is the same whichever generator (or cwd) drives the configure.
    execute_process(
        COMMAND git describe --tags
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE LATEST_TAG
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    execute_process(
        COMMAND git rev-parse --short ${LATEST_TAG}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE LAST_COMMIT_HASH
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    execute_process(
        COMMAND git rev-list --count ${LATEST_TAG}
        #We can change LATEST_TAG to CDVERSION to get commit count since your TAG is created"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE COMMIT_COUNT
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    set(CHANGELOG_FILE "${CMAKE_SOURCE_DIR}/ChangeLog.md")
    set(CHANGELOG_CONTENT "")
    if(EXISTS "${CHANGELOG_FILE}")
        file(READ "${CHANGELOG_FILE}" CHANGELOG_CONTENT)
    endif()
    set(VERSION_REGEX "([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    string(REGEX MATCH "${VERSION_REGEX}" FULL_MATCH "${CHANGELOG_CONTENT}")
    if(FULL_MATCH)
        set(CDVERSION "${FULL_MATCH}")
    else()
        execute_process(
            COMMAND git describe --tags --abbrev=0
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE CDVERSION
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()

    # Extract MAJOR, MINOR, PATCH from VERSION if MAJOR, MINOR, PATCH are provided
    if(CDVERSION)
        string(REGEX MATCHALL "([0-9]+)\\.([0-9]+)(\\.[0-9]+)?" matches ${CDVERSION})
        set(${TARGET}_VERSION_MAJOR ${CMAKE_MATCH_1} PARENT_SCOPE)
        set(${TARGET}_VERSION_MINOR ${CMAKE_MATCH_2} PARENT_SCOPE)
        #message(FATAL_ERROR "${TARGET}_MAJOR=${${TARGET}_MAJOR}=${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_3)
            string(REPLACE "." "" CMAKE_MATCH_3 ${CMAKE_MATCH_3})
            set(${TARGET}_VERSION_PATCH ${CMAKE_MATCH_3} PARENT_SCOPE)
            set(${TARGET}_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}" PARENT_SCOPE)
        else()
            set(${TARGET}_PATCH "0" PARENT_SCOPE)
            set(${TARGET}_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.0" PARENT_SCOPE)
        endif()
    endif()
    if(COMMIT_COUNT AND LAST_COMMIT_HASH)
        set(${TARGET}_BUILD_NUMBER ${COMMIT_COUNT}  PARENT_SCOPE)
        string(TOUPPER ${LAST_COMMIT_HASH} LAST_COMMIT_HASH)
        set(${TARGET}_COMMITID ${LAST_COMMIT_HASH} PARENT_SCOPE)
    endif()
endfunction()

# add_cdroid_executable(<target> <sources...>)
#
# Platform-agnostic CDROID app target; call sites stay a single line:
#
# - Android: payload .so for the NativeActivity host (src/porting/android/
#   nativeapp.cc dlopens it and calls the C entry). main() is renamed at
#   preprocess time (-Dmain=cdroid_app_main, SDL-style, zero touch on the
#   app sources) and a GENERATED shim re-exports it as the stable C symbol
#   cdroid_payload_main plus the cdroid_payload_quit teardown hook, so no
#   shim source file ever needs to exist in the repo. -fvisibility=default
#   keeps the entry reachable by dlsym under the vcpkg android toolchain
#   (which compiles hidden by default).
#
# - Other platforms: plain add_executable, sources untouched.
#
# Notes:
# - main() must be `int main(int argc, const char* argv[])`; any other
#   signature fails at link time (undefined cdroid_app_main reference)
#   instead of crashing at runtime.
# Host out-root font default: the snapshot every app WITHOUT its own fonts/
# directory falls back to at run time (apps WITH fonts/ get a per-app snapshot
# from CreatePAK instead).
#
# Declared lazily from the two executable choke points - add_cdroid_executable
# and CreatePAK when the pak belongs to an executable project - so libraries and
# library-side paks can never grow a fonts.xml, and a single-target app build
# still leaves a runnable tree. Generated as a build step (not at configure): a
# re-installed host font set refreshes on the next build, and the file only
# rebuilds when missing so no-op builds stay no-ops.
function(cdroid_ensure_host_fonts)
    if(TARGET cdroid_host_fonts)
        return()
    endif()
    if(NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "Android")
        return()
    endif()
    find_program(CDROID_FC_MATCH fc-match)
    if(NOT CDROID_FC_MATCH)
        return()
    endif()
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/fonts.xml
        COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/genfontsxml.sh ${CMAKE_BINARY_DIR}/fonts.xml
        COMMENT "Generating the host fonts.xml snapshot (out-root default)")
    add_custom_target(cdroid_host_fonts ALL DEPENDS ${CMAKE_BINARY_DIR}/fonts.xml)
endfunction()

function(add_cdroid_executable target)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
        add_executable(${target} ${ARGN})
        # Host builds: produce the out-root default font snapshot. Declared
        # lazily here (this function only ever creates executables), so every
        # app build - including a single-target one - leaves a runnable tree.
        cdroid_ensure_host_fonts()
        if(TARGET cdroid_host_fonts)
            add_dependencies(${target} cdroid_host_fonts)
        endif()
        # pthread at the final-executable level: the hal chain (cdroid ->
        # tvhal's evdev reader thread) and app-side threads alike resolve
        # here on pre-2.34 glibc hosts where pthread is a separate library;
        # on newer hosts -lpthread is a no-op.
        target_link_libraries(${target} PRIVATE cdroid pthread)
        return()
    endif()

    set(_shim ${CMAKE_BINARY_DIR}/generated/${target}_android_payload_entry.cc)
    file(WRITE "${_shim}"
[[/* GENERATED by cmake/common_functions.cmake — do not edit.
 *
 * Entry shim for the Android NativeActivity host: the payload target
 * compiles with -Dmain=cdroid_app_main, which renames main() at preprocess
 * time but leaves a C++-mangled symbol. This shim re-exports it as a
 * stable C symbol the host dlsym()s, so the ABI does not depend on name
 * mangling. */
#include <core/app.h>
#include <core/timezone.h>
#include <core/intent.h>

extern "C" __attribute__((visibility("default")))
int cdroid_payload_main(int argc, const char** argv);

/* Host-side teardown: App::exit() flips the quit flag so the payload's
 * exec() loop returns and cdroid_payload_main comes back. */
extern "C" __attribute__((visibility("default")))
void cdroid_payload_quit();

int cdroid_app_main(int argc, const char** argv);

extern "C" int cdroid_payload_main(int argc, const char** argv) {
    return cdroid_app_main(argc, argv);
}

extern "C" void cdroid_payload_quit() {
    cdroid::App::getInstance().exit();
}

/* Host-side runtime zone change (APP_CMD_CONFIG_CHANGED after
 * persist.sys.timezone moves): refresh CDROID's default zone and broadcast
 * ACTION_TIMEZONE_CHANGED so attached clocks re-derive. Optional from the
 * host's view — dlsym'ed, absent in payloads built before it existed. */
extern "C" __attribute__((visibility("default")))
void cdroid_notify_timezone_changed(const char* tzid);

extern "C" void cdroid_notify_timezone_changed(const char* tzid) {
    if (tzid == nullptr || tzid[0] == '\0') return;
    cdroid::TimeZone::setDefault(tzid);
    cdroid::Intent intent;
    intent.setAction(cdroid::Intent::ACTION_TIMEZONE_CHANGED);
    intent.putExtra(cdroid::Intent::EXTRA_TIMEZONE, tzid);
    cdroid::App::getInstance().sendBroadcast(intent);
}
]])
    add_library(${target} SHARED ${ARGN} "${_shim}")
    target_compile_definitions(${target} PRIVATE main=cdroid_app_main)
    target_compile_options(${target} PRIVATE -fvisibility=default)
    # keyword signature: payload targets also link PRIVATE at their call sites
    target_link_libraries(${target} PRIVATE cdroid)
    # The app's APK as a build artifact: <target>_apk packages host+payload
    # into apps/<name>/<name>.apk (apksigner-friendly: script mkdirs parents)
    add_custom_target(${target}_apk
        COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/build_android_apk.sh
                ${CMAKE_BINARY_DIR} ${target} ${CMAKE_ANDROID_ARCH_ABI}
                ${CMAKE_CURRENT_BINARY_DIR}/${target}.apk
        DEPENDS ${target} tvhal
        COMMENT "Package ${target}.apk (NativeActivity host + payload)"
        VERBATIM)
endfunction()

