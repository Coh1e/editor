cmake_minimum_required(VERSION 3.20)
project(editor C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "build type" FORCE)
endif()


add_library(editor_core STATIC EXCLUDE_FROM_ALL src/core/session.c src/core/edit.c src/core/blocks.c
    src/core/buffer.c src/core/fileio.c src/core/undo.c src/core/vim.c)
target_include_directories(editor_core PUBLIC src)
option(EDITOR_CORE_ONLY "Build only portable libraries and tests" OFF)
option(EDITOR_DESKTOP "Build optional SDL desktop host" OFF)
set(web_default OFF)
if(EMSCRIPTEN AND NOT EDITOR_CORE_ONLY AND NOT EDITOR_DESKTOP)
  set(web_default ON)
endif()
option(EDITOR_WEB "Build the standalone and Explorer web editor" ${web_default})
if(EDITOR_WEB)
  if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Use emcmake for EDITOR_WEB")
  endif()
  add_executable(editor_web src/app/web_editor.c third_party/md4c/md4c.c
      third_party/md4c/md4c-html.c third_party/md4c/entity.c)
  target_include_directories(editor_web PRIVATE third_party/md4c)
  target_link_libraries(editor_web PRIVATE editor_core)
  set_target_properties(editor_web PROPERTIES OUTPUT_NAME app SUFFIX ".js")
  target_link_options(editor_web PRIVATE --no-entry -sMODULARIZE -sEXPORT_ES6
      -sALLOW_MEMORY_GROWTH -sENVIRONMENT=web -sDYNAMIC_EXECUTION=0
      "-sEXPORTED_FUNCTIONS=_malloc,_free,_render,_md_open,_md_close,_md_move_register,_md_text,_md_length,_md_select,_md_caret,_md_anchor,_md_insert,_md_indent,_md_history,_md_encode,_md_size,_md_scan,_md_block_end,_md_metadata_end,_md_vim_key,_md_vim_mode,_md_checkpoint,_md_return"
      "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPU8")
  configure_file(src/app/web_editor.html index.html COPYONLY)
  configure_file(src/app/web_editor.js editor.js COPYONLY)
  if(EDITOR_PREBUILT OR EDITOR_RENDER_BUNDLE)
    include(tools/web_preview.cmake)
  endif()
  return()
endif()

enable_testing()
if(MINGW)
  add_link_options(-static)
endif()
add_executable(test_session test/test_session.c)
target_link_libraries(test_session PRIVATE editor_core)
add_test(NAME session COMMAND test_session)
add_library(editor_reader STATIC src/core/reader.c third_party/md4c/md4c.c
    third_party/md4c/md4c-html.c third_party/md4c/entity.c)
target_include_directories(editor_reader PUBLIC src PRIVATE third_party/md4c)
add_library(editor_tools STATIC src/app/check_links.c src/app/export.c
    src/platform/notes.c src/platform/http.c)
target_link_libraries(editor_tools PUBLIC editor_reader editor_core)
add_executable(test_markdown_tools test/test_markdown_tools.c)
target_link_libraries(test_markdown_tools PRIVATE editor_tools)
add_test(NAME editor_tools COMMAND test_markdown_tools)
foreach(name IN ITEMS reader edit vim view)
  add_executable(test_${name} test/test_${name}.c)
  target_link_libraries(test_${name} PRIVATE editor_core editor_reader)
  add_test(NAME ${name} COMMAND test_${name})
endforeach()
target_sources(editor_core PRIVATE src/core/view.c src/core/cell.c
    src/core/display.c src/core/math_text.c src/core/math_grid.c src/core/math_macros.c)
if(EDITOR_DESKTOP)
  include(tools/render_bundle.cmake)
  if(NOT EMSCRIPTEN)
    include(tools/repository.cmake)
  endif()
  target_sources(editor_reader PRIVATE src/platform/http.c)
  include(tools/desktop.cmake)
  if(MINGW)
    configure_file(third_party/winpthreads/LICENSE licenses/winpthreads.txt COPYONLY)
    target_link_options(editor-desktop PRIVATE -static "$<$<CONFIG:Release>:-Wl,--gc-sections,-s>")
  endif()
  if(xie_darwin_fonts)
    add_custom_command(TARGET editor-desktop POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_directory "${xie_darwin_fonts}"
        "$<TARGET_FILE_DIR:editor-desktop>/xie-fonts" VERBATIM)
  endif()
endif()

if(NOT WIN32 OR EDITOR_CORE_ONLY)
  return()
endif()
set(EDITOR_CORE_SOURCES
  src/core/blocks.c
  src/core/buffer.c
  src/core/display.c
  src/core/fileio.c
  src/core/index.c
  src/core/document.c
  src/core/undo.c
  src/core/vault.c
)

add_executable(editor-win32 WIN32
  src/app/main.c
  ${EDITOR_CORE_SOURCES}
  src/ui/editor.c
  src/ui/panels.c
  src/ui/preview.c
  src/ui/settings.c
  src/ui/sysfile.c
  src/ui/tree.c
  src/ui/window.c
  src/ui/com_guids.c
)

target_include_directories(editor-win32 PRIVATE src)
target_compile_definitions(editor-win32 PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(editor-win32 PRIVATE -Wall -Wextra)
target_link_libraries(editor-win32 PRIVATE d2d1 dwrite imm32 ole32 uuid user32 gdi32 shell32 windowscodecs comdlg32 psapi)
target_link_options(editor-win32 PRIVATE -municode)

add_executable(test_core
  test/test_core.c
  ${EDITOR_CORE_SOURCES}
)
target_include_directories(test_core PRIVATE src)
target_compile_options(test_core PRIVATE -Wall -Wextra)
# The fuzz mode samples its own private bytes (SPEC §3 memory criterion).
target_link_libraries(test_core PRIVATE psapi)

# CTest entries for the headless checks. `ctest --test-dir build` is the CMake
# way to run them; check.ps1 drives `core` through ctest and `smoke` through the
# smoke-check target below.
add_test(NAME core COMMAND test_core)
add_test(NAME smoke COMMAND editor-win32 --smoke)

# Verification steps as build targets (AGENTS: tooling is a CMake target).
# check.ps1 runs all four as part of the gate; by hand:
#   cmake --build build --target smoke-check
#   cmake --build build --target bench-check     (writes build/bench.txt)
#   cmake --build build --target fuzz-check      (30 s headless fuzz)
#   cmake --build build --target fuzz-10m        (the acceptance run)
# bench-check exits non-zero when any SPEC §3 budget fails (keystroke, open,
# frames, memory, cold start) or a bench row cannot be written; it also gates
# the M4 10k-file scan budgets. check.ps1 only orchestrates the targets.
add_custom_target(smoke-check
  COMMAND $<TARGET_FILE:editor-win32> --smoke
  DEPENDS editor-win32
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "running editor-win32 --smoke (headless self-check)"
  USES_TERMINAL)

add_custom_target(bench-check
  COMMAND $<TARGET_FILE:editor-win32> --bench
  DEPENDS editor-win32
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "running editor-win32 --bench (budgets, writes bench.txt)"
  USES_TERMINAL)

add_custom_target(fuzz-check
  COMMAND $<TARGET_FILE:test_core> --fuzz 30
  DEPENDS test_core
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "headless core fuzz for 30 s (block/undo/index invariants, leak envelope)"
  USES_TERMINAL)

add_custom_target(fuzz-10m
  COMMAND $<TARGET_FILE:test_core> --fuzz 600
  DEPENDS test_core
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "headless core fuzz for 10 minutes (SPEC §3 acceptance run)"
  USES_TERMINAL)

add_custom_target(ime-soak
  COMMAND $<TARGET_FILE:editor-win32> --ime-soak 600
  DEPENDS editor-win32
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "headless IME/composition soak for 10 minutes (SPEC §3 acceptance run)"
  USES_TERMINAL)

# --- checks used by the commit gate -----------------------------------------
# UTF-8: a text file written back with the ANSI code page is invalid UTF-8, and
# an editor that replaces bad bytes hides the damage (ticket #2). The walker
# skips .git and build* directories plus binary file extensions.
#
# ALL: a corrupted source file still compiles when the bad bytes are in comments
# (a shell rewrite can do that), so the default build checks encoding too. It
# costs a few milliseconds and turns the damage into the next build failing,
# instead of a much later gate surprise.
add_executable(check_utf8 EXCLUDE_FROM_ALL tools/check_utf8.c)
target_compile_options(check_utf8 PRIVATE -Wall -Wextra)
add_custom_target(utf8-check ALL
  COMMAND check_utf8 "${CMAKE_CURRENT_SOURCE_DIR}"
  DEPENDS check_utf8
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "checking every text file is UTF-8"
  VERBATIM)

# Dead API: a declared xie_* function with no caller in src/ was built but never
# wired up (ticket #3).
add_executable(check_dead_api EXCLUDE_FROM_ALL tools/check_dead_api.c)
target_compile_options(check_dead_api PRIVATE -Wall -Wextra)
add_custom_target(dead-api-check
  COMMAND check_dead_api "${CMAKE_CURRENT_SOURCE_DIR}"
  DEPENDS check_dead_api
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "checking every declared xie_* function has a caller"
  VERBATIM)

# Tooling targets. New tooling lives here, not in more scripts: the command is
# `cmake --build build --target <name>`. check.ps1 / commit.ps1 are the
# pre-existing orchestration and call these targets.
#
#   format        rewrite every .c/.h with .clang-format
#   format-check  fail when a file is not formatter-clean (pre-commit gate)
#
# clang-format resolution: $ENV{CLANG_FORMAT}, PATH, the copy bundled with
# VS Code's C/C++ extension, then an LLVM install. The version matters: two
# major versions can disagree about unchanged files, so CI installs the same
# pinned 23.1.1 (see .github/workflows/check.yml).
file(GLOB_RECURSE EDITOR_FORMAT_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/test/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/_probe/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.h"
)

if(DEFINED ENV{CLANG_FORMAT} AND EXISTS "$ENV{CLANG_FORMAT}")
  set(CLANG_FORMAT "$ENV{CLANG_FORMAT}")
else()
  find_program(CLANG_FORMAT NAMES clang-format clang-format.exe)
  if(NOT CLANG_FORMAT)
    file(GLOB _xie_bundled_clang_format
      "$ENV{USERPROFILE}/.vscode/extensions/ms-vscode.cpptools-*/LLVM/bin/clang-format.exe")
    if(_xie_bundled_clang_format)
      list(GET _xie_bundled_clang_format 0 CLANG_FORMAT)
    endif()
  endif()
  if(NOT CLANG_FORMAT)
    find_program(CLANG_FORMAT NAMES clang-format clang-format.exe
      PATHS "C:/Program Files/LLVM/bin" "C:/Program Files (x86)/LLVM/bin")
  endif()
endif()

if(CLANG_FORMAT)
  add_custom_target(format
    COMMAND "${CLANG_FORMAT}" -i --style=file ${EDITOR_FORMAT_SOURCES}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "clang-format: rewrite sources"
    VERBATIM)
  add_custom_target(format-check
    COMMAND "${CLANG_FORMAT}" --dry-run --Werror --style=file ${EDITOR_FORMAT_SOURCES}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "clang-format: check sources"
    VERBATIM)
else()
  add_custom_target(format
    COMMAND ${CMAKE_COMMAND} -E echo "skip: clang-format not found (format)"
    VERBATIM)
  add_custom_target(format-check
    COMMAND ${CMAKE_COMMAND} -E echo "skip: clang-format not found (format-check)"
    VERBATIM)
endif()
