cmake_minimum_required(VERSION 3.10)
project(cdsdbus C)

# The root CMakeLists adds -DDEBUG on Debug builds; the vendored systemd
# sources treat DEBUG as "turn on internal printf instrumentation"
# (siphash24.c dumps the hash state per D-Bus hashmap key). Silence it for
# this subtree only - sources are a snapshot, so flags not edits.
remove_definitions(-DDEBUG)

# Embedded sd-bus — basu, emersion's standalone extraction of libsystemd's
# sd-bus (+ sd-id128 + sd-daemon and the already-trimmed basic/ closure).
# Vendored so cdblue needs NO external libsystemd on ANY platform, including
# musl toolchains (tinat113 gcc 6.4) that cannot build the libsystemd port.
# Sources are a snapshot: do not edit them; re-vendor from basu instead.
#
# Build-time generation mirrors basu's meson:
#   errno-list.txt       <- target libc headers via $(CC) -dM (generate-errno-list.sh)
#   errno-from-name.h    <- gperf over the list (generate-gperfs.py + gperf)
#   errno-to-name.h      <- awk over the list (errno-to-name.awk)
# cap-list is intentionally NOT generated (HAVE_LIBCAP=0, no libcap dep).

include(CheckFunctionExists)
include(CheckTypeSize)
find_package(Threads REQUIRED)

check_function_exists(secure_getenv HAVE_SECURE_GETENV)
check_function_exists(explicit_bzero HAVE_EXPLICIT_BZERO)
check_function_exists(reallocarray HAVE_REALLOCARRAY)

set(CMAKE_EXTRA_INCLUDE_FILES sys/types.h)
check_type_size(pid_t SIZEOF_PID_T)
check_type_size(uid_t SIZEOF_UID_T)
check_type_size(gid_t SIZEOF_GID_T)
check_type_size(dev_t SIZEOF_DEV_T)
unset(CMAKE_EXTRA_INCLUDE_FILES)
check_type_size("void *" SIZEOF_POINTER__)

set(PACKAGE_STRING "basu (cdroid embedded)")
set(GETTEXT_PACKAGE "basu")
set(NOBODY_USER_NAME "nobody")
set(DEFAULT_SYSTEM_BUS_ADDRESS "unix:path=/var/run/dbus/system_bus_socket")
set(GPERF_LEN_TYPE size_t)
configure_file(config.h.in config.h @ONLY)

find_program(GPERF_TOOL gperf REQUIRED)
find_program(PYTHON3_TOOL python3 REQUIRED)
# Enumerate errno with the HOST compiler: Linux errno names/values are a
# kernel-wide ABI, identical across glibc/musl/bionic — a host-generated
# list is valid for every target. (The tinat113 OpenWrt wrapper gcc emits
# nothing for "-dM -include errno.h -", which left the list empty and
# gperf died with "No keywords in input file!".)
find_program(HOST_CC cc gcc REQUIRED)

set(_src ${CMAKE_CURRENT_SOURCE_DIR})
set(_bin ${CMAKE_CURRENT_BINARY_DIR})

add_custom_command(
    OUTPUT ${_bin}/errno-list.txt
    # Same pipeline as generate-errno-list.sh, with -E added inline: modern
    # gcc refuses stdin input without it ("-E or -x required when input is
    # from standard input"), which left the list empty. The vendored script
    # stays untouched.
    COMMAND /bin/sh -c "${HOST_CC} -dM -E -include errno.h - </dev/null | sed -n 's/^#define[ \\t]\\+\\(E[^ _]\\+\\).*/\\1/p' > ${_bin}/errno-list.txt"
    COMMENT "cdsdbus: enumerating errno names (host cc; kernel-wide ABI)"
    VERBATIM)
add_custom_command(
    OUTPUT ${_bin}/errno-from-name.gperf
    COMMAND /bin/sh -c "${PYTHON3_TOOL} ${_src}/src/basic/generate-gperfs.py errno '' ${_bin}/errno-list.txt > ${_bin}/errno-from-name.gperf"
    DEPENDS ${_bin}/errno-list.txt ${_src}/src/basic/generate-gperfs.py
    VERBATIM)
add_custom_command(
    OUTPUT ${_bin}/errno-from-name.h
    COMMAND /bin/sh -c "${GPERF_TOOL} -L ANSI-C -t --ignore-case -N lookup_errno -H hash_errno_name -p -C ${_bin}/errno-from-name.gperf > ${_bin}/errno-from-name.h"
    DEPENDS ${_bin}/errno-from-name.gperf
    VERBATIM)
add_custom_command(
    OUTPUT ${_bin}/errno-to-name.h
    COMMAND /bin/sh -c "awk -f ${_src}/src/basic/errno-to-name.awk ${_bin}/errno-list.txt > ${_bin}/errno-to-name.h"
    DEPENDS ${_bin}/errno-list.txt ${_src}/src/basic/errno-to-name.awk
    VERBATIM)
add_custom_target(cdsdbus_generated DEPENDS
    ${_bin}/errno-from-name.h ${_bin}/errno-to-name.h)

# Fixed snapshot: glob the vendored dirs, keep only the library .c files
# (the sd-bus dir ships fuzz-* / test-* harnesses which are not ours to run).
file(GLOB BASIC_SRCS ${_src}/src/basic/*.c)
file(GLOB SDBUS_SRCS ${_src}/src/libsystemd/sd-bus/*.c)
file(GLOB ID128_SRCS ${_src}/src/libsystemd/sd-id128/*.c)
file(GLOB SDLOGIND_SRCS ${_src}/src/libsystemd/sd-daemon/*.c)
list(FILTER SDBUS_SRCS EXCLUDE REGEX "(test-|fuzz-).*\\.c$")
# HAVE_LIBCAP=0: capability-util.c/cap-list.c are conditionals in basu's
# meson; with no libcap they stay out.
list(FILTER BASIC_SRCS EXCLUDE REGEX "(capability-util|cap-list)\\.c$")

add_library(cdsdbus STATIC ${BASIC_SRCS} ${SDBUS_SRCS} ${ID128_SRCS} ${SDLOGIND_SRCS})
add_dependencies(cdsdbus cdsdbus_generated)
target_include_directories(cdsdbus
    PUBLIC ${_src}/include                    # <systemd/sd-bus.h> compat face
    PRIVATE ${_src}/src/basic
            ${_src}/include/systemd           # quoted "sd-bus.h" (basu meson parity)
            ${_src}/src/libsystemd/sd-bus
            ${_src}/src/libsystemd/sd-id128
            ${_src}/src/libsystemd/sd-daemon
            ${_bin})                          # config.h + generated tables
target_compile_options(cdsdbus PRIVATE -include ${_bin}/config.h -w)
target_link_libraries(cdsdbus PUBLIC Threads::Threads)
