# knightscontract - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(knightscontract LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to the SDK submodule; pass -DREXSDK_DIR=... to use another checkout.
if(NOT REXSDK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/CMakeLists.txt")
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")
    include(generated/rexglue.cmake)
else()
    # Fresh clone: codegen hasn't run yet. Configure only the SDK so the
    # `rexglue` tool can be built; reconfigure after `rexglue codegen`.
    if(NOT REXSDK_DIR)
        message(FATAL_ERROR "generated/rexglue.cmake is missing and REXSDK_DIR is not set.")
    endif()
    add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
    message(STATUS "generated/rexglue.cmake not found: configured the SDK only. "
        "Build the rexglue target, run codegen, then reconfigure.")
    return()
endif()

set(KC_SOURCES
    src/main.cpp
    src/kc_hooks.cpp
    src/kc_menu.cpp
    src/kc_pause.cpp
    src/kc_shader_prep.cpp
    src/kc_launcher.cpp
    src/kc_icon.cpp
    src/kc_install.cpp
    src/kc_menu_rows.cpp
    src/kc_mouse.cpp
    src/kc_prompts.cpp
    src/kc_probe.cpp
    src/kc_frame_rate.cpp
    src/kc_perf_overlay.cpp
    src/kc_wide.cpp
    src/kc_stage.cpp
    src/kc_ptrace.cpp
    src/kc_fence_wait.cpp
    src/kc_memory.cpp
)

if(WIN32)
    add_executable(knightscontract WIN32 ${KC_SOURCES})
else()
    add_executable(knightscontract ${KC_SOURCES})
endif()

# Since SDK 0.10 the Xenos GPU emulation is a runtime-loaded plugin.
rexglue_setup_target(knightscontract GPU_PLUGINS xenos)
# xxHash (header only, inlined) for the shader preparation's checks.
target_include_directories(knightscontract PRIVATE ${REXSDK_DIR}/thirdparty/xxHash)
if(WIN32)
    target_link_libraries(knightscontract PRIVATE dbghelp winmm)
endif()

if(NOT WIN32 AND TARGET rexruntime)
    add_custom_command(TARGET knightscontract POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rexruntime> $<TARGET_FILE_DIR:knightscontract>
        VERBATIM
    )
endif()

# Trial (tools/locals.sh): the same program from code that keeps guest registers in C++ locals, beside the normal one.
option(KC_LOCALS "Add knightscontract_locals, built from generated/locals" OFF)
if(KC_LOCALS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/locals/sources.cmake")
    include(generated/locals/sources.cmake)
    set_source_files_properties(${GENERATED_SOURCES} PROPERTIES COMPILE_OPTIONS "${REXGLUE_RECOMP_OPTIONS}")
    set(KC_LOCALS_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/generated/locals)
    add_library(knightscontract_locals_recomp OBJECT EXCLUDE_FROM_ALL ${GENERATED_SOURCES})
    target_include_directories(knightscontract_locals_recomp PRIVATE ${KC_LOCALS_INCLUDES})
    target_link_libraries(knightscontract_locals_recomp PRIVATE rex::runtime)
    rexglue_apply_target_settings(knightscontract_locals_recomp)
    rexglue_apply_recomp_settings(knightscontract_locals_recomp
        "${CMAKE_CURRENT_SOURCE_DIR}/generated/locals/knightscontract_pch.h")
    add_executable(knightscontract_locals EXCLUDE_FROM_ALL WIN32 ${KC_SOURCES})
    target_include_directories(knightscontract_locals PRIVATE ${KC_LOCALS_INCLUDES} ${REXSDK_DIR}/thirdparty/xxHash)
    target_link_libraries(knightscontract_locals PRIVATE knightscontract_locals_recomp rex::runtime)
    rexglue_configure_target(knightscontract_locals GPU_PLUGINS xenos)
    if(WIN32)
        target_link_libraries(knightscontract_locals PRIVATE dbghelp winmm)
    endif()
    set_target_properties(knightscontract_locals PROPERTIES OUTPUT_NAME knightscontract
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/locals)
    # The game's memcpy and memset against the host's, without the game (tests/memory_test.cpp, tools/locals.sh memory).
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/work/memtest_functions.inc")
        add_executable(kc_memory_test EXCLUDE_FROM_ALL tests/memory_test.cpp)
        target_include_directories(kc_memory_test PRIVATE ${KC_LOCALS_INCLUDES} ${CMAKE_CURRENT_SOURCE_DIR}/work)
        target_link_libraries(kc_memory_test PRIVATE rex::runtime)
        rexglue_apply_target_settings(kc_memory_test)
        target_compile_options(kc_memory_test PRIVATE ${REXGLUE_RECOMP_OPTIONS})
        set_target_properties(kc_memory_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/locals)
    endif()
endif()
