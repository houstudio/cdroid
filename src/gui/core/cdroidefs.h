/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __CDROID_DEFS_H__
#define __CDROID_DEFS_H__
/*
 * cdroidefs.h — environment/toolchain-adaptive definitions (the OpenCV
 * cvdef.h / glib gmacros.h seat). FIXED by toolchain, NOT by configure:
 * gui_features.h stays the home of configure-time feature switches
 * (ENABLE_*), this header stays the home of compiler/arch adaption.
 * Zero dependencies — a leaf every TU can include unconditionally.
 */

/* ---- compiler identification ------------------------------------------ */
#if defined(_MSC_VER)
#  define CDROID_COMPILER_MSVC 1
#elif defined(__clang__)
#  define CDROID_COMPILER_CLANG 1
#elif defined(__GNUC__)
#  define CDROID_COMPILER_GCC 1
#else
#  define CDROID_COMPILER_UNKNOWN 1
#endif

#if defined(CDROID_COMPILER_CLANG) || defined(CDROID_COMPILER_GCC)
#  define CDROID_COMPILER_GNUC_FAMILY 1
#endif

/* ---- architecture ------------------------------------------------------ */
#if defined(__x86_64__) || defined(_M_X64)
#  define CDROID_ARCH_X86_64 1
#elif defined(__i386__) || defined(_M_IX86)
#  define CDROID_ARCH_X86 1
#elif defined(__aarch64__) || defined(_M_ARM64)
#  define CDROID_ARCH_ARM64 1
#elif defined(__arm__) || defined(_M_ARM)
#  define CDROID_ARCH_ARM 1
#elif defined(__riscv)
#  define CDROID_ARCH_RISCV 1
#endif

#if defined(CDROID_ARCH_ARM64) || defined(CDROID_ARCH_ARM)
#  define CDROID_ARCH_ARM_FAMILY 1
#endif
/* ILP32-on-64-bit-capable-ABI worlds (aarch64 ilp32, x32) pack pointers in
 * 32 bits — long is 32-bit there even though the CPU is 64-bit. */
#if defined(__ILP32__) || defined(_ILP32)
#  define CDROID_ABI_ILP32 1
#endif

/* ---- platform ---------------------------------------------------------- */
#if defined(_WIN32) || defined(_WIN64)
#  define CDROID_PLATFORM_WINDOWS 1
#elif defined(__ANDROID__) || defined(ANDROID)
#  define CDROID_PLATFORM_ANDROID 1
#elif defined(__linux__) || defined(__linux)
#  define CDROID_PLATFORM_LINUX 1
#elif defined(__APPLE__)
#  define CDROID_PLATFORM_APPLE 1
#endif

/* ---- symbol visibility -------------------------------------------------- *
 * The library builds with -fvisibility=hidden; the public surface is
 * explicit. Placement (rtaudio/OpenCV idiom): the attribute sits between
 * the class keyword and the class name —
 *     class CDROID_PUBLIC_API Foo { ... };
 * On the definition. NEVER on a forward declaration (GCC warns and drops
 * it), never before `class`.
 */
#if defined(CDROID_COMPILER_MSVC)
#  if defined(cdroid_EXPORTS)          /* building the DLL itself */
#    define CDROID_PUBLIC_API __declspec(dllexport)
#  else
#    define CDROID_PUBLIC_API __declspec(dllimport)
#  endif
#elif defined(CDROID_COMPILER_GNUC_FAMILY) && ((__GNUC__ >= 4) || defined(__clang__))
#  define CDROID_PUBLIC_API __attribute__((visibility("default")))
#else
#  define CDROID_PUBLIC_API            /* unknown toolchain: export everything */
#endif

/* Force-export for entities the attribute cannot reach (static data
 * members, out-of-class statics and file-scope constants referenced from
 * other TUs). Same placement rules; use sparingly — class-level marking
 * carries the whole member function surface. */
#define CDROID_EXPORT CDROID_PUBLIC_API

/* ---- inline/deprecated helpers ----------------------------------------- */
#if defined(CDROID_COMPILER_GNUC_FAMILY)
#  define CDROID_INLINE inline __attribute__((always_inline))
#  define CDROID_DEPRECATED __attribute__((deprecated))
#elif defined(CDROID_COMPILER_MSVC)
#  define CDROID_INLINE __forceinline
#  define CDROID_DEPRECATED __declspec(deprecated)
#else
#  define CDROID_INLINE inline
#  define CDROID_DEPRECATED
#endif

#endif /* __CDROID_DEFS_H__ */
