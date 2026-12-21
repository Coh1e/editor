cmake_minimum_required(VERSION 3.20)
project(xie C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "build type" FORCE)
endif()


option(XIE_WEB_READER_ONLY "Build the standalone read-only Markdown site" OFF)
if(XIE_WEB_READER_ONLY)
  if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Use emcmake for XIE_WEB_READER_ONLY")
  endif()
  add_executable(xie_web_reader src/app/web_reader.c third_party/md4c/md4c.c
      third_party/md4c/md4c-html.c third_party/md4c/entity.c)
  target_include_directories(xie_web_reader PRIVATE third_party/md4c)
  set_target_properties(xie_web_reader PROPERTIES OUTPUT_NAME app SUFFIX ".js")
  target_link_options(xie_web_reader PRIVATE --no-entry -sMODULARIZE -sEXPORT_ES6
      -sALLOW_MEMORY_GROWTH -sENVIRONMENT=web -sDYNAMIC_EXECUTION=0
      "-sEXPORTED_FUNCTIONS=_malloc,_free,_render" "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPU8")
  configure_file(src/app/web_reader.html index.html COPYONLY)
  configure_file(src/app/web_reader.js reader.js COPYONLY)
  return()
endif()

enable_testing()
include(tools/render_bundle.cmake)
set(reader_commands src/app/reader.c src/app/check_links.c src/app/export.c)
add_library(xie_edit STATIC src/core/edit.c src/core/vim.c src/core/buffer.c src/core/fileio.c src/core/undo.c
  src/core/view.c src/core/cell.c src/core/blocks.c src/core/display.c src/core/math_text.c src/core/math_grid.c src/core/math_macros.c)
target_include_directories(xie_edit PUBLIC src)
add_executable(test_edit test/test_edit.c)
target_link_libraries(test_edit PRIVATE xie_edit)
add_test(NAME edit COMMAND test_edit)
add_executable(test_vim test/test_vim.c)
target_link_libraries(test_vim PRIVATE xie_edit)
add_test(NAME vim COMMAND test_vim)
add_executable(test_view test/test_view.c)
target_link_libraries(test_view PRIVATE xie_edit)
add_test(NAME view COMMAND test_view)
if(NOT EMSCRIPTEN)
  include(tools/repository.cmake)
  include(tools/syntax.cmake)
  add_library(xie_terminal STATIC ${reader_commands}
    src/tui/page.c src/tui/table.c src/tui/store.c src/tui/tabs.c src/tui/picker.c
    src/tui/scan.c src/tui/reload.c src/app/relations.c src/app/completion.c src/platform/notes.c src/platform/changes.c
    src/platform/worker.c src/platform/atomic_file.c src/app/session.c
    src/platform/config.c src/tui/project.c src/tui/theme.c src/tui/update.c src/tui/sidebar.c src/app/tree.c
    src/tui/chart.c src/app/highlight.c)
  set(XIE_TUI_MERMAN_ARCHIVE "" CACHE FILEPATH "Merman staticlib built with ascii for the terminal")
  if(XIE_TUI_MERMAN_ARCHIVE)
    if(NOT XIE_MERMAN_ROOT)
      message(FATAL_ERROR "Set XIE_MERMAN_ROOT to the Merman source directory")
    endif()
    foreach(license IN ITEMS LICENSE-APACHE LICENSE-MIT)
      configure_file("${XIE_MERMAN_ROOT}/${license}" "licenses/merman-${license}" COPYONLY)
    endforeach()
    target_compile_definitions(xie_terminal PUBLIC XIE_TUI_MERMAN=1 PRIVATE XIE_MERMAN=1)
    target_include_directories(xie_terminal SYSTEM PRIVATE "${XIE_MERMAN_ROOT}/crates/merman-ffi/include")
    option(XIE_TUI_LAZY_RENDER "Load Windows terminal renderers on first use" ON)
    if(MINGW AND XIE_TUI_LAZY_RENDER AND XIE_RATEX_ROOT)
      add_library(xie_render_module SHARED src/platform/render_win.c)
      set_target_properties(xie_render_module PROPERTIES PREFIX "" OUTPUT_NAME xie-render-1)
      target_compile_definitions(xie_render_module PRIVATE XIE_RENDER_MODULE)
      target_include_directories(xie_render_module SYSTEM PRIVATE
        "${XIE_MERMAN_ROOT}/crates/merman-ffi/include" "${XIE_RATEX_ROOT}/crates/ratex-ffi/include")
      target_link_options(xie_render_module PRIVATE -static "$<$<CONFIG:Release>:-Wl,--gc-sections,-s>")
      target_link_libraries(xie_render_module PRIVATE "${XIE_TUI_MERMAN_ARCHIVE}")
      target_sources(xie_terminal PRIVATE src/platform/render_win.c)
      add_dependencies(xie_terminal xie_render_module)
    else()
      target_link_libraries(xie_terminal PUBLIC "${XIE_TUI_MERMAN_ARCHIVE}")
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      target_link_libraries(xie_terminal PUBLIC m ${CMAKE_DL_LIBS})
    endif()
    if(MINGW)
      target_link_options(xie_terminal INTERFACE "-Wl,--stack,8388608")
      target_link_libraries(xie_terminal PUBLIC ws2_32 userenv bcrypt ntdll advapi32 synchronization)
    endif()
  endif()
  include(tools/picture.cmake)
  target_include_directories(xie_terminal SYSTEM PRIVATE "${CMAKE_BINARY_DIR}")
  target_compile_definitions(xie_terminal PUBLIC XIE_TUI=1 PRIVATE XIE_SYNTAX=1)
  find_package(Threads REQUIRED)
  target_link_libraries(xie_terminal PUBLIC xie_edit xie_reader Threads::Threads)
  if(TARGET xie_render_module)
    add_library(xie_project_module SHARED src/platform/project_win.c
      src/platform/notes.c src/platform/repository.c)
    set_target_properties(xie_project_module PROPERTIES PREFIX "" OUTPUT_NAME xie-project-1)
    target_compile_definitions(xie_project_module PRIVATE XIE_PROJECT_MODULE)
    target_link_libraries(xie_project_module PRIVATE xie_syntax libgit2package)
    target_link_options(xie_project_module PRIVATE -static "$<$<CONFIG:Release>:-Wl,--gc-sections,-s>")
    target_sources(xie_terminal PRIVATE src/platform/project_win.c)
    target_compile_options(xie_terminal PRIVATE "$<$<CONFIG:Release>:-Os>")
    set_property(TARGET xie_terminal PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    add_dependencies(xie_terminal xie_project_module)
  else()
    target_sources(xie_terminal PRIVATE src/platform/repository.c)
    target_link_libraries(xie_terminal PUBLIC xie_syntax libgit2package)
  endif()
  add_executable(xie-tui src/tui/main.c src/tui/terminal.c)
  target_link_libraries(xie-tui PRIVATE xie_terminal)
  set(XIE_RELEASE_VERSION "" CACHE STRING "Stable xie version (major.minor.patch), empty for development")
  if(NOT XIE_RELEASE_VERSION STREQUAL "")
    if(NOT XIE_RELEASE_VERSION MATCHES "^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$")
      message(FATAL_ERROR "Expected XIE_RELEASE_VERSION=major.minor.patch")
    endif()
    target_compile_definitions(xie-tui PRIVATE XIE_RELEASE_VERSION="${XIE_RELEASE_VERSION}")
  endif()
  add_executable(test_tui test/test_tui.c)
  target_link_libraries(test_tui PRIVATE xie_terminal)
  if(TARGET xie_project_module)
    target_compile_definitions(test_tui PRIVATE XIE_TEST_MODULES)
    add_test(NAME tui-lazy COMMAND test_tui --lazy)
    add_test(NAME tui-missing COMMAND ${CMAKE_COMMAND}
      "-Dreader=$<TARGET_FILE:xie-tui>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test/missing_modules.cmake")
  endif()
  if(WIN32)
    target_link_libraries(test_tui PRIVATE psapi)
  endif()
  if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME tui-resources COMMAND test_tui --usage)
  endif()
  add_test(NAME tui COMMAND test_tui)
  add_test(NAME tui-typing-replay COMMAND test_tui --typing-fuzz 0 4)
  add_custom_target(tui-fuzz-check
    COMMAND test_tui --typing-fuzz 30
    DEPENDS test_tui VERBATIM)
  add_custom_target(tui-fuzz-10m
    COMMAND test_tui --typing-fuzz 600
    DEPENDS test_tui VERBATIM)
  if(XIE_TUI_MERMAN_ARCHIVE)
    add_custom_target(tui-chart-gallery
      COMMAND test_tui --chart-gallery
      DEPENDS test_tui
      VERBATIM)
  endif()
  add_executable(test_tui_session test/test_tui_session.c)
  target_link_libraries(test_tui_session PRIVATE xie_terminal)
  add_test(NAME tui-session COMMAND "${CMAKE_COMMAND}" "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dtui=$<TARGET_FILE:test_tui_session>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/test/session.cmake")
  add_executable(test_tui_repository test/test_tui_repository.c)
  target_link_libraries(test_tui_repository PRIVATE xie_terminal libgit2package)
  add_custom_target(tui-index-bench
    COMMAND "${CMAKE_COMMAND}" "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" -DPROGRAM=$<TARGET_FILE:test_tui_repository>
      -DBENCH=ON -P "${CMAKE_CURRENT_SOURCE_DIR}/test/repository.cmake"
    DEPENDS test_tui_repository VERBATIM)
  add_test(NAME tui-repository COMMAND "${CMAKE_COMMAND}" "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" -DPROGRAM=$<TARGET_FILE:test_tui_repository>
    -P "${CMAKE_CURRENT_SOURCE_DIR}/test/repository.cmake")
  if(WIN32)
    add_executable(test_clipboard test/test_clipboard.c src/tui/terminal.c)
    target_link_libraries(test_clipboard PRIVATE xie_terminal)
    add_test(NAME tui-clipboard-memory COMMAND test_clipboard --memory)
    add_executable(test_clipboard_transfer test/test_clipboard_transfer.c)
    target_link_libraries(test_clipboard_transfer PRIVATE xie_terminal)
    add_test(NAME tui-clipboard-transfer COMMAND test_clipboard_transfer)
    add_test(NAME tui-clipboard COMMAND test_clipboard)
    set_tests_properties(tui-clipboard PROPERTIES SKIP_RETURN_CODE 77)
    add_executable(test_conpty test/test_conpty.c)
    add_dependencies(test_conpty xie-tui)
    add_executable(tui_timed EXCLUDE_FROM_ALL src/tui/main.c src/tui/terminal.c test/tui_timing.c)
    target_include_directories(tui_timed PRIVATE test)
    target_link_libraries(tui_timed PRIVATE xie_terminal)
    target_compile_definitions(tui_timed PRIVATE XIE_TUI_TIMING)
    if(MINGW)
      target_link_options(tui_timed PRIVATE -municode)
    endif()
    # The ignored build directory bypasses Git status. Exercise an untracked
    # project under the checkout, using the harness's exclusive PID directory.
    add_custom_target(tui-wiki-bench
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --wiki-large 1
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
      DEPENDS test_conpty tui_timed VERBATIM)
    add_custom_target(tui-navigation-bench
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --navigation 1
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --navigation 10
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --wiki 1
      DEPENDS test_conpty tui_timed VERBATIM)
    add_custom_target(tui-queued-input
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --queued 0
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --queued 1
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --queued 10
      DEPENDS test_conpty tui_timed VERBATIM)
    add_custom_target(tui-latency
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --latency 0
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --latency 1
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --latency 10
      COMMAND test_conpty "$<TARGET_FILE:tui_timed>" --busy 10
      DEPENDS test_conpty tui_timed VERBATIM)
    target_link_libraries(test_conpty PRIVATE xie_terminal psapi)
    add_test(NAME tui-console COMMAND test_conpty "$<TARGET_FILE:xie-tui>")
    add_test(NAME tui-stdin COMMAND test_conpty "$<TARGET_FILE:xie-tui>" --stdin)
    if(NOT XIE_RELEASE_VERSION STREQUAL "")
      add_test(NAME tui-release-notice COMMAND test_conpty "$<TARGET_FILE:xie-tui>" --updates)
      set_tests_properties(tui-release-notice PROPERTIES TIMEOUT 20)
    endif()
    set_tests_properties(tui-stdin PROPERTIES TIMEOUT 25)
  elseif(UNIX)
    add_executable(test_pty test/test_pty.c)
    add_dependencies(test_pty xie-tui)
    if(NOT APPLE)
      # libgit2 defines an object target called util. Request the system
      # library explicitly so forkpty does not pull in libgit2's objects.
      target_link_libraries(test_pty PRIVATE -lutil)
    endif()
    add_test(NAME tui-console COMMAND test_pty "$<TARGET_FILE:xie-tui>" ${CMAKE_CROSSCOMPILING_EMULATOR})
  endif()
  if(TEST tui-console)
    set_tests_properties(tui-console PROPERTIES TIMEOUT 25)
  endif()
  if(MINGW)
    target_link_options(xie-tui PRIVATE -municode)
  endif()
  if(NOT MSVC)
    target_compile_options(xie-tui PRIVATE -Wall -Wextra)
    target_compile_options(xie_terminal PRIVATE -Wall -Wextra)
  endif()
endif()
option(XIE_DESKTOP "Build the SDL3 editor" OFF)
if(XIE_DESKTOP)
  include(tools/desktop.cmake)
elseif(NOT EMSCRIPTEN)
  include(tools/ratex.cmake)
endif()
add_library(xie_reader STATIC src/core/reader.c src/platform/http.c third_party/md4c/md4c.c
  third_party/md4c/md4c-html.c third_party/md4c/entity.c)
target_include_directories(xie_reader PUBLIC src PRIVATE third_party/md4c)
if(TARGET xie_project_module)
  foreach(component IN ITEMS xie-tui tui_timed xie_reader)
    if(TARGET ${component})
      target_compile_options(${component} PRIVATE "$<$<CONFIG:Release>:-Os>")
      set_property(TARGET ${component} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    endif()
  endforeach()
endif()
add_executable(xie-reader src/app/reader_main.c ${reader_commands} src/platform/notes.c)
target_link_libraries(xie-reader PRIVATE xie_reader xie_edit)
if(TARGET xie_syntax)
  target_link_libraries(xie-reader PRIVATE xie_syntax)
  target_compile_definitions(xie-reader PRIVATE XIE_SYNTAX=1)
endif()
if(xie_darwin_fonts)
  add_custom_target(darwin-fonts
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${xie_darwin_fonts}"
      "$<TARGET_FILE_DIR:xie-tui>/xie-fonts" VERBATIM)
  foreach(target xie-desktop xie-tui test_tui)
    if(TARGET ${target})
      add_dependencies(${target} darwin-fonts)
    endif()
  endforeach()
endif()
# Prefer the archive with ASCII support when separate GUI and TUI builds coexist.
if(XIE_TUI_MERMAN_ARCHIVE AND NOT EMSCRIPTEN)
  set(export_merman "${XIE_TUI_MERMAN_ARCHIVE}")
elseif(XIE_DESKTOP AND XIE_MERMAN_ROOT)
  set(export_merman "${XIE_MERMAN_ROOT}/target/${merman_target}/release/libmerman_ffi.a")
endif()
if(export_merman)
  target_link_libraries(xie-reader PRIVATE "${export_merman}")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(xie-reader PRIVATE m ${CMAKE_DL_LIBS} Threads::Threads)
  endif()
  target_include_directories(xie-reader PRIVATE "${XIE_MERMAN_ROOT}/crates/merman-ffi/include")
  target_compile_definitions(xie-reader PRIVATE XIE_MERMAN=1)
  if(MINGW)
    target_link_libraries(xie-reader PRIVATE ws2_32 userenv bcrypt ntdll advapi32 synchronization)
    target_link_options(xie-reader PRIVATE -Wl,--stack,8388608)
  endif()
endif()
if(NOT EMSCRIPTEN OR (XIE_RATEX_ROOT AND COMMAND xie_link_ratex))
  set(writer "${CMAKE_BINARY_DIR}/stb_image_write.h")
  file(DOWNLOAD "https://raw.githubusercontent.com/nothings/stb/f0569113c93ad095470c54bf34a17b36646bbbb5/stb_image_write.h"
    "${writer}" EXPECTED_HASH SHA256=CBD5F0AD7A9CF4468AFFB36354A1D2338034F2C12473CF1A8E32053CB6914A05 TLS_VERIFY ON)
  configure_file("${writer}" licenses/stb_image_write.h COPYONLY)
endif()
if(XIE_RATEX_ROOT AND COMMAND xie_link_ratex)
  target_include_directories(xie-reader SYSTEM PRIVATE "${CMAKE_BINARY_DIR}")
  xie_link_ratex(xie-reader)
  if(NOT EMSCRIPTEN)
    target_compile_definitions(xie-reader PRIVATE XIE_TUI=1)
    target_sources(xie-reader PRIVATE src/platform/config.c)
  endif()
endif()
if(EMSCRIPTEN)
  target_compile_options(xie-reader PRIVATE -fwasm-exceptions)
  target_link_options(xie-reader PRIVATE -fwasm-exceptions -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=8388608)
  add_test(NAME reader-stdin COMMAND ${CMAKE_COMMAND}
    "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dreader=$<TARGET_FILE:xie-reader>"
    "-Ddiagram=${export_merman}" -Dstdin_only=ON -P "${CMAKE_CURRENT_SOURCE_DIR}/test/export.cmake")
else()
  add_test(NAME reader-export COMMAND ${CMAKE_COMMAND}
    "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dreader=$<TARGET_FILE:xie-reader>" "-Ddiagram=${export_merman}" "-Dmath=${XIE_RATEX_ROOT}"
    "-Dsyntax=$<TARGET_EXISTS:xie_syntax>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test/export.cmake")
endif()
if(MINGW)
  target_link_options(xie-reader PRIVATE -municode)
  # GCC may add a dynamic winpthread dependency even for C-only consumers.
  configure_file(third_party/winpthreads/LICENSE licenses/winpthreads.txt COPYONLY)
  foreach(program IN ITEMS xie-reader xie-tui xie-desktop tui_timed)
    if(TARGET ${program})
      target_link_options(${program} PRIVATE -static "$<$<CONFIG:Release>:-Wl,--gc-sections,-s>")
      if(CMAKE_HOST_WIN32 AND NOT CMAKE_CROSSCOMPILING AND NOT program STREQUAL "tui_timed")
        if(program STREQUAL "xie-desktop")
          add_test(NAME portable-${program} COMMAND ${program} --smoke-emoji)
          set_tests_properties(portable-${program} PROPERTIES ENVIRONMENT "${desktop_env}")
        else()
          add_test(NAME portable-${program} COMMAND ${program} --help)
          set_tests_properties(portable-${program} PROPERTIES PASS_REGULAR_EXPRESSION "--section")
        endif()
        set_property(TEST portable-${program} APPEND PROPERTY ENVIRONMENT "PATH=$ENV{SystemRoot}/System32")
      endif()
    endif()
  endforeach()
endif()
add_executable(test_reader test/test_reader.c)
target_link_libraries(test_reader PRIVATE xie_reader)
add_test(NAME reader COMMAND test_reader)
if(NOT EMSCRIPTEN)
  add_test(NAME reader-links COMMAND ${CMAKE_COMMAND}
    "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dreader=$<TARGET_FILE:xie-reader>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test/check_links.cmake")
  add_test(NAME tui-links COMMAND ${CMAKE_COMMAND}
    "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dreader=$<TARGET_FILE:xie-tui>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test/check_links.cmake")
  add_test(NAME tui-export COMMAND ${CMAKE_COMMAND}
    "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}" "-Dreader=$<TARGET_FILE:xie-tui>" "-Ddiagram=${XIE_TUI_MERMAN_ARCHIVE}" "-Dmath=${XIE_RATEX_ROOT}"
    "-Dsyntax=1" -P "${CMAKE_CURRENT_SOURCE_DIR}/test/export.cmake")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND CMAKE_OSX_ARCHITECTURES)
  find_program(XIE_LIPO NAMES lipo llvm-lipo REQUIRED)
  foreach(program IN ITEMS xie-reader xie-tui xie-desktop)
    if(TARGET ${program})
      add_test(NAME ${program}-architecture
        COMMAND "${XIE_LIPO}" "$<TARGET_FILE:${program}>" -verify_arch ${CMAKE_OSX_ARCHITECTURES})
    endif()
  endforeach()
endif()
if(NOT WIN32)
  return()
endif()
add_executable(test_http test/test_http.c)
target_link_libraries(test_http PRIVATE ws2_32 xie_terminal)
add_dependencies(test_http xie-reader)
if(TARGET xie-desktop)
  add_dependencies(test_http xie-desktop)
  add_test(NAME reader-http COMMAND test_http --desktop)
else()
  add_test(NAME reader-http COMMAND test_http)
endif()
set_tests_properties(reader-http PROPERTIES TIMEOUT 25
  WORKING_DIRECTORY "$<TARGET_FILE_DIR:xie-reader>"
  ENVIRONMENT "NO_PROXY=127.0.0.1;no_proxy=127.0.0.1;SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software")

set(XIE_CORE_SOURCES
  src/core/blocks.c
  src/core/buffer.c
  src/core/display.c
  src/core/fileio.c
  src/core/index.c
  src/core/document.c
  src/core/undo.c
  src/core/vault.c
)

add_executable(xie WIN32
  src/app/main.c
  ${XIE_CORE_SOURCES}
  src/ui/editor.c
  src/ui/panels.c
  src/ui/preview.c
  src/ui/settings.c
  src/ui/sysfile.c
  src/ui/tree.c
  src/ui/window.c
  src/ui/com_guids.c
)

target_include_directories(xie PRIVATE src)
target_compile_definitions(xie PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(xie PRIVATE -Wall -Wextra)
target_link_libraries(xie PRIVATE d2d1 dwrite imm32 ole32 uuid user32 gdi32 shell32 windowscodecs comdlg32 psapi)
target_link_options(xie PRIVATE -municode)

add_executable(test_core
  test/test_core.c
  ${XIE_CORE_SOURCES}
)
target_include_directories(test_core PRIVATE src)
target_compile_options(test_core PRIVATE -Wall -Wextra)
# The fuzz mode samples its own private bytes (SPEC §3 memory criterion).
target_link_libraries(test_core PRIVATE psapi)

# CTest entries for the headless checks. `ctest --test-dir build` is the CMake
# way to run them; check.ps1 drives `core` through ctest and `smoke` through the
# smoke-check target below.
add_test(NAME core COMMAND test_core)
add_test(NAME smoke COMMAND xie --smoke)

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
  COMMAND $<TARGET_FILE:xie> --smoke
  DEPENDS xie
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "running xie --smoke (headless self-check)"
  USES_TERMINAL)

add_custom_target(bench-check
  COMMAND $<TARGET_FILE:xie> --bench
  DEPENDS xie
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "running xie --bench (budgets, writes bench.txt)"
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
  COMMAND $<TARGET_FILE:xie> --ime-soak 600
  DEPENDS xie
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
file(GLOB_RECURSE XIE_FORMAT_SOURCES CONFIGURE_DEPENDS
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
    COMMAND "${CLANG_FORMAT}" -i --style=file ${XIE_FORMAT_SOURCES}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "clang-format: rewrite sources"
    VERBATIM)
  add_custom_target(format-check
    COMMAND "${CLANG_FORMAT}" --dry-run --Werror --style=file ${XIE_FORMAT_SOURCES}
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
