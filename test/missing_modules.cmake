# Leave DLLs in the working directory, outside the copied application's directory.
string(RANDOM LENGTH 12 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/missing-${id}")
file(MAKE_DIRECTORY "${dir}")
file(COPY "${reader}" DESTINATION "${dir}")
file(WRITE "${dir}/note.md" [=[# Plain
$x^2$

~~~mermaid
flowchart LR
A --> B
~~~

~~~c
int a;
~~~
]=])
execute_process(COMMAND "${dir}/xie-tui.exe" --export-html "${dir}/note.md"
  OUTPUT_VARIABLE page COMMAND_ERROR_IS_FATAL ANY)
string(FIND "${page}" "<x-equation>$x^2$</x-equation>" equation)
if(NOT page MATCHES "Plain" OR NOT page MATCHES "flowchart LR" OR NOT page MATCHES "int a;"
    OR equation LESS 0 OR page MATCHES "data:image/|<span class=\"s3\">")
  message(FATAL_ERROR "Expected plain text fallback without runtime modules")
endif()
file(REMOVE_RECURSE "${dir}")
