string(RANDOM LENGTH 12 suffix)
set(base "${CMAKE_CURRENT_BINARY_DIR}/session-fixtures-${suffix}")
set(root "${base}/笔记")
file(MAKE_DIRECTORY "${root}/子目录" "${base}/state" "${base}/second")
file(WRITE "${base}/second/readme.md" "second project")
string(REPEAT "line\n" 48 lines)
file(WRITE "${root}/长文.md" "${lines}")
file(WRITE "${root}/子目录/摘录.md" "ORIGINAL-CONTENT")
file(WRITE "${root}/missing.md" "removed")
file(WRITE "${base}/outside.md" "outside")
function(run_session phase)
  if(DEFINED tui)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "XIE_TUI_CONFIG=${base}/state" ${emulator} "${tui}" "${phase}"
      WORKING_DIRECTORY "${root}" RESULT_VARIABLE result TIMEOUT 20)
  else()
    execute_process(COMMAND ${emulator} "${desktop}" "--smoke-session-${phase}"
      WORKING_DIRECTORY "${root}" RESULT_VARIABLE result)
  endif()
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Session ${phase} failed (${result})")
  endif()
endfunction()
run_session(write)
file(GLOB files "${base}/state/session-*.bin")
list(LENGTH files n)
if(NOT n EQUAL 1)
  message(FATAL_ERROR "Expected one project state file")
endif()
list(GET files 0 state)
file(READ "${state}" bytes HEX)
foreach(forbidden IN ITEMS "PRIVATE-DRAFT" "ORIGINAL-CONTENT" "outside.md" "untitled.md")
  string(HEX "${forbidden}" pattern)
  if(bytes MATCHES "${pattern}")
    message(FATAL_ERROR "Unexpected session payload")
  endif()
endforeach()
file(RENAME "${root}/missing.md" "${base}/moved.md")
file(WRITE "${root}/子目录/摘录.md" "新")
run_session(read)
if(EXISTS "${root}/missing.md" OR EXISTS "${root}/untitled.md" OR EXISTS "${root}/.xie")
  message(FATAL_ERROR "Restore created unexpected files")
endif()
if(DEFINED tui)
  set(config "${base}/state/config.toml")
  file(WRITE "${base}/state/theme.txt" "Nord")
  file(WRITE "${base}/state/math.txt" "unicode")
  file(WRITE "${base}/state/tables.txt" "compact")
  file(WRITE "${config}" [=[# Defaults
theme = 'solarized_dark'  # keep
text_width = 0  # auto
tree_width = 12
use_hybrid_by_default = false
mermaid_mode = "text"
mermaid_max_height = 5
math_max_height = 13
math_mode = "image"
table_mode = "wrap"
show_line_numbers = false
tree_position = "left"
[updates]
check_for_updates = false
]=])
  run_session(preferences)
  file(READ "${config}" saved)
  set(expected [=[search_preview = "full_line"
show_file_tree = true
# Defaults
theme = "dracula"  # keep
text_width = 42  # auto
tree_width = 26
use_hybrid_by_default = false
mermaid_mode = "text"
mermaid_max_height = 5
math_max_height = 13
math_mode = "auto"
table_mode = "compact"
show_line_numbers = true
tree_position = "right"
[updates]
check_for_updates = false
]=])
  if(NOT saved STREQUAL expected)
    message(FATAL_ERROR "Unexpected updated preferences: ${saved}")
  endif()
  foreach(invalid IN ITEMS "theme = 5" "show_file_tree = true" "tree_position = 'bad'"
      "math_mode = 'bad'" "table_mode = 0" "text_width = 10001" "text_width = -1"
      "text_width = 99999999999999999999" "tree_width = 11" "tree_width = 121"
      "mermaid_mode = 'bad'" "mermaid_max_height = -1" "math_max_height = 10001" "use_hybrid_by_default = 1"
      "tree_width = 024" "tree_width = 20px" "text_width = " "text_width = '42'")
    set(damaged "show_file_tree = true\n${invalid}\n")
    file(WRITE "${config}" "${damaged}")
    run_session(badprefs)
    file(READ "${config}" after)
    if(NOT after STREQUAL damaged)
      message(FATAL_ERROR "Damaged preferences overwritten")
    endif()
  endforeach()
  file(WRITE "${config}" "theme = 'nord'\n[updates] # user preference\ncheck_for_updates = true # opt in\n")
  run_session(updates)
endif()
file(WRITE "${state}" "truncated")
run_session(broken)
file(READ "${state}" after)
if(NOT after STREQUAL "truncated")
  message(FATAL_ERROR "Damaged session overwritten")
endif()
