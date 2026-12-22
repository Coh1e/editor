# SDL 3.2.28 prevents browser copy/paste events. The browser callbacks
# deliver these operations once, so skip SDL's duplicate key dispatch.
# Keep the upstream checkout immutable and retain the source license.
set(events_dir "${sdl3_SOURCE_DIR}/src/video/emscripten")
set(events_src "${events_dir}/SDL_emscriptenevents.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${events_src}")
file(READ "${events_src}" events)
set(anchor "SDL_Scancode scancode = Emscripten_MapScanCode(keyEvent->code);")
string(FIND "${events}" "${anchor}" pos)
if(pos LESS 0)
  message(FATAL_ERROR "Review SDL browser paste handling for the new backend")
endif()
string(REPLACE "${anchor}" "${anchor}
    /* xie modification: the input method owns composition keystrokes. */
    if (keyEvent->keyCode == 229) return false;
    /* xie modification: leave system copy and paste to the browser. */
    if ((keyEvent->ctrlKey || keyEvent->metaKey) && !keyEvent->altKey &&
        !keyEvent->key[1] && (keyEvent->key[0] == 'v' || keyEvent->key[0] == 'V' ||
                              keyEvent->key[0] == 'c' || keyEvent->key[0] == 'C' ||
                              keyEvent->key[0] == 'x' || keyEvent->key[0] == 'X'))
        return false;" events "${events}")
set(patched "${CMAKE_CURRENT_BINARY_DIR}/xie_sdl_events.c")
file(CONFIGURE OUTPUT "${patched}" CONTENT "${events}" @ONLY)
set_source_files_properties("${events_src}" TARGET_DIRECTORY SDL3-static PROPERTIES HEADER_FILE_ONLY YES)
set_source_files_properties("${patched}" TARGET_DIRECTORY SDL3-static PROPERTIES INCLUDE_DIRECTORIES "${events_dir}")
target_sources(SDL3-static PRIVATE "${patched}")
configure_file(third_party/sokol/clipboard.h licenses/sokol-clipboard.h COPYONLY)
configure_file(third_party/armchair/LICENSE licenses/armchair-clipboard.txt COPYONLY)
# Cut uses the same synchronous data-transfer contract as copy. Instantiate
# the vendor handler under a distinct name, with its own C callback.
set(copy_header "${CMAKE_CURRENT_SOURCE_DIR}/third_party/armchair/copy.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${copy_header}")
file(READ "${copy_header}" cut)
string(REPLACE "copy_js" "cut_js" cut "${cut}")
string(REPLACE "sokol_copy" "sokol_cut" cut "${cut}")
string(REPLACE "'copy'" "'cut'" cut "${cut}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/xie_cut.h" CONTENT "${cut}" @ONLY)
target_link_options(editor-desktop PRIVATE "-sEXPORTED_RUNTIME_METHODS=ccall")
