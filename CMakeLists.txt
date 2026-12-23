#
# Lir - The Message Broker
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

cmake_minimum_required(VERSION 3.24)

project(lir VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Executables at the top of the build tree: ./build/lir_tests.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(LIR_BUILD_TESTING "Build lir_tests (GoogleTest)" OFF)
option(LIR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# Off: only lir::mqtt and lir::client, for a project that builds Lir to talk
# to it (docs/contract.md, section 3).
option(LIR_BUILD_SERVER "Build the broker and the tests; off builds only lir::mqtt and lir::client" ON)
option(LIR_BUILD_FUZZING "Build the libFuzzer targets (lir/fuzz/), with clang" OFF)
# On: the optional Lugh plugin (lir/auth/lugh.h), on Lugh's installed
# client package; Lir builds and serves without it (the maintainer,
# 2026-11-14).
option(LIR_LUGH "Build the Lugh plugin and its tests" OFF)

# Dannan is linked, never copied in: the installed package, or an install
# prefix on CMAKE_PREFIX_PATH (a sanitized Dannan built from its tag by
# tools/ci.sh). Found by minor, at least this patch (Dannan's
# SameMinorVersion). Its configuration brings the Boost it was built with,
# exactly, and Threads. A project that already has Dannan keeps its own: one
# Dannan a process.
set(LIR_DANNAN_VERSION "0.14.1" CACHE STRING "The Dannan release Lir is built against")
if(NOT TARGET dannan::dannan)
  find_package(dannan ${LIR_DANNAN_VERSION} CONFIG REQUIRED)
endif()

# Dagda, the store: the broker's retained messages are its register map.
# Only the broker links it; lir::mqtt and lir::client never do. Linked,
# never copied in, as Dannan is: the installed package or a prefix on
# CMAKE_PREFIX_PATH, found at exactly this release (Dagda's package config
# is ExactVersion, so every patch is a repin). Its release names the Dannan minor it is built on, and
# one Dannan runs in a process, so the two pins move together.
set(LIR_DAGDA_VERSION "0.8.6" CACHE STRING "The Dagda release the broker is built against")
if(LIR_BUILD_SERVER AND NOT TARGET dagda::dagda)
  find_package(dagda ${LIR_DAGDA_VERSION} CONFIG REQUIRED)
endif()
include(GNUInstallDirs)

# Every TSan run passes the stack's one list of suppressions, which Dannan's
# package configuration names; tools/ci.sh reads its path here.
if(DEFINED DANNAN_TSAN_SUPPRESSIONS)
  file(WRITE "${PROJECT_BINARY_DIR}/tsan-suppressions.path" "${DANNAN_TSAN_SUPPRESSIONS}")
endif()

# A fuzz build runs under AddressSanitizer and UndefinedBehaviorSanitizer,
# against a Dannan built the same way: instrumented and plain code sharing
# containers give ASan false reports. Only Lir's own code is instrumented for
# libFuzzer's coverage, so the fuzzer explores Lir's parsers and not Dannan's
# internals.
if(LIR_BUILD_FUZZING)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
  add_compile_options(-fsanitize=fuzzer-no-link)
endif()

add_library(lir_warnings INTERFACE)
target_compile_options(lir_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(lir_warnings INTERFACE -Wthread-safety)
endif()
if(LIR_WARNINGS_AS_ERRORS)
  target_compile_options(lir_warnings INTERFACE -Werror)
endif()

configure_file(lir/include/lir/version.h.in ${PROJECT_BINARY_DIR}/generated/lir/version.h @ONLY)

add_subdirectory(lir)

if(LIR_BUILD_TESTING AND LIR_BUILD_SERVER)
  find_package(GTest 1.14 CONFIG REQUIRED)
  add_subdirectory(lir/test)
endif()

if(LIR_BUILD_FUZZING)
  add_subdirectory(lir/fuzz)
endif()
