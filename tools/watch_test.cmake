# Compile a private copy of the pinned Darwin backend into the test only.
# Stop the CF thread before it chooses "since now" until the watcher requests
# a synchronous close. The normal uv_a archive and desktop are untouched.
set(unix_dir "${libuv_SOURCE_DIR}/src/unix")
file(READ "${unix_dir}/fsevents.c" backend)
foreach(anchor IN ITEMS "ref = pFSEventStreamCreate(NULL," "state->fsevent_stream = ref;"
    "item->type = type;")
  string(FIND "${backend}" "${anchor}" pos)
  if(pos LESS 0)
    message(FATAL_ERROR "Review Darwin watch synchronization for the new libuv backend")
  endif()
endforeach()
string(REPLACE "ref = pFSEventStreamCreate(NULL,"
  "watch_test_wait(); ref = pFSEventStreamCreate(NULL," backend "${backend}")
string(REPLACE "state->fsevent_stream = ref;"
  "state->fsevent_stream = ref; watch_test_started();" backend "${backend}")
string(REPLACE "item->type = type;"
  "item->type = type; if (type == kUVCFLoopSignalClosing) watch_test_close();" backend "${backend}")
set(instrumented "${CMAKE_CURRENT_BINARY_DIR}/test_fsevents.c")
file(CONFIGURE OUTPUT "${instrumented}" CONTENT
  "void watch_test_wait(void), watch_test_started(void), watch_test_close(void);\n${backend}" @ONLY)
add_executable(test_watch_start test/test_watch_start.c src/platform/watch.c
  src/platform/notes.c "${instrumented}")
target_include_directories(test_watch_start PRIVATE src "${libuv_SOURCE_DIR}/src" "${unix_dir}")
target_compile_definitions(test_watch_start PRIVATE $<TARGET_PROPERTY:uv_a,COMPILE_DEFINITIONS>)
target_link_libraries(test_watch_start PRIVATE uv_a SDL3::SDL3)
add_test(NAME watch-start COMMAND test_watch_start)
set_tests_properties(watch-start PROPERTIES TIMEOUT 12)
add_custom_target(watch-stress
  COMMAND ${CMAKE_CTEST_COMMAND} --no-tests=error --output-on-failure
    --repeat until-fail:10 -R "^(desktop-watch|watch-start)$"
  DEPENDS editor-desktop test_watch_start VERBATIM)
