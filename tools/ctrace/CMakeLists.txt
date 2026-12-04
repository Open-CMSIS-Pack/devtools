# Copyright (c) 2026 Arm Limited. All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0

include(DumpCMakeProjectVersion)
include(ProjectVersionFromGitTag)
get_version_from_git_tag("tools/ctrace/")

project(ctrace VERSION "${PROJECT_VERSION}")
dump_cmake_project_version()

configure_file(src/cli/ProductInfo.h.in ProductInfo.h)

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ctrace)

add_subdirectory(src)

set(CTRACE_HEADER_FILES
  src/CtraceMain.h
)
source_group("Header Files" FILES ${CTRACE_HEADER_FILES})

add_library(ctracelib OBJECT
  src/CtraceMain.cpp
  ${CTRACE_HEADER_FILES}
)
target_link_libraries(ctracelib PUBLIC
  ctrace::control
)
target_include_directories(ctracelib PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

add_executable(ctrace src/main.cpp)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  target_sources(ctrace PRIVATE src/ctrace.manifest)
endif()
target_link_libraries(ctrace PRIVATE
  ctracelib
)

# GCC/gcov attributes optional NRVO cleanup and return epilogues to otherwise
# covered source lines. Stabilize that attribution only in coverage-instrumented
# ctrace objects; release, debug, and external-dependency builds stay unchanged.
if(COVERAGE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set(CTRACE_COVERAGE_TARGETS
    ctrace-model
    ctrace-image
    ctrace-cli
    ctrace-trace-run
    ctrace-diagnostics
    ctrace-decode
    ctrace-output
    ctrace-control
    ctracelib
    ctrace
  )
  foreach(target IN LISTS CTRACE_COVERAGE_TARGETS)
    target_compile_options(${target} PRIVATE -fno-elide-constructors)
  endforeach()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR
    CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
  target_link_options(ctrace PRIVATE "-static")
endif()

add_subdirectory(test)
