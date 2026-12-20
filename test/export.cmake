get_filename_component(program "${reader}" NAME_WE)
# Node's virtual filesystem cannot open host fixtures. Exercise the same
# UTF-8 CLI paths on every target through stdin.
set(portable "${CMAKE_CURRENT_BINARY_DIR}/${program}-portable.md")
file(WRITE "${portable}" [=[# Earlier
## Straße Москва
$x^2$

~~~mermaid
flowchart LR
A[Start] --> B[End]
~~~
## Later
]=])
execute_process(COMMAND ${emulator} "${reader}" --section "STRASSE мос" -
  INPUT_FILE "${portable}" ENCODING UTF-8 OUTPUT_VARIABLE selected RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR NOT selected MATCHES "^## Straße Москва" OR
    selected MATCHES "Earlier|Later" OR NOT selected MATCHES "flowchart LR")
  message(FATAL_ERROR "Unexpected Unicode section: ${status} [${selected}]")
endif()
if(stdin_only)
  execute_process(COMMAND ${emulator} "${reader}" --export-html --text-render -
    INPUT_FILE "${portable}" ENCODING UTF-8 OUTPUT_VARIABLE html RESULT_VARIABLE status)
  if(NOT status EQUAL 0 OR NOT html MATCHES "x²" OR html MATCHES "data:image/" OR
      (diagram AND (NOT html MATCHES "┌" OR NOT html MATCHES "Start" OR html MATCHES "flowchart LR")))
    message(FATAL_ERROR "Unexpected WASM text export: ${status} [${html}]")
  endif()
  return()
endif()
execute_process(COMMAND ${emulator} "${reader}" --help RESULT_VARIABLE help_status OUTPUT_VARIABLE help)
if(NOT help_status EQUAL 0 OR NOT help MATCHES "${program} --section")
  message(FATAL_ERROR "Missing noninteractive help for ${program}")
endif()
set(section_input "${CMAKE_CURRENT_BINARY_DIR}/${program}-section.md")
file(WRITE "${section_input}" "# Guide\n## 测试\nbody\n### Nested\nmore\n## Other\nend\n## Later\n# Last\n")
foreach(source IN ITEMS path stdin)
  if(source STREQUAL "path")
    execute_process(COMMAND ${emulator} "${reader}" --section "测试" "${section_input}"
      ENCODING UTF-8 OUTPUT_VARIABLE section RESULT_VARIABLE status)
  else()
    execute_process(COMMAND ${emulator} "${reader}" --section "测试" -
      INPUT_FILE "${section_input}" ENCODING UTF-8 OUTPUT_VARIABLE section RESULT_VARIABLE status)
  endif()
  if(NOT status EQUAL 0 OR NOT section STREQUAL "## 测试\nbody\n### Nested\nmore\n")
    message(FATAL_ERROR "Unexpected section via ${source}: ${status} [${section}]")
  endif()
endforeach()
execute_process(COMMAND ${emulator} "${reader}" --section missing "${section_input}"
  OUTPUT_VARIABLE section RESULT_VARIABLE status)
if(NOT status EQUAL 1 OR NOT section STREQUAL "")
  message(FATAL_ERROR "Missing section returned ${status} [${section}]")
endif()
execute_process(COMMAND ${emulator} "${reader}" --section RESULT_VARIABLE status ERROR_VARIABLE usage)
if(NOT status EQUAL 2 OR NOT usage MATCHES "${program} --section")
  message(FATAL_ERROR "Missing section argument returned ${status} [${usage}]")
endif()
string(RANDOM LENGTH 12 suffix)
set(output "${CMAKE_CURRENT_BINARY_DIR}/${program}-${suffix}-章节.html")
execute_process(COMMAND ${emulator} "${reader}" --export-html - --output "${output}"
  INPUT_FILE "${section_input}" RESULT_VARIABLE status OUTPUT_VARIABLE terminal)
if(NOT status EQUAL 0 OR NOT EXISTS "${output}" OR NOT terminal STREQUAL "")
  message(FATAL_ERROR "Redirected export failed or wrote to the terminal")
endif()
file(READ "${output}" html)
if(NOT html MATCHES "<h2 id=\"测试\">测试</h2>" OR NOT html MATCHES "<p>more</p>")
  message(FATAL_ERROR "Missing section in redirected export")
endif()
execute_process(COMMAND ${emulator} "${reader}" --export-html "${section_input}" --output "${output}"
  RESULT_VARIABLE status ERROR_QUIET)
file(READ "${output}" after)
if(NOT status EQUAL 2 OR NOT after STREQUAL html)
  message(FATAL_ERROR "Existing output file was not protected")
endif()
set(input "${CMAKE_CURRENT_BINARY_DIR}/${program}-export.md")
file(WRITE "${input}" [=[~~~tex
\newcommand{\pair}[2]{(#1,#2)}
~~~
]=])
execute_process(COMMAND ${emulator} "${reader}" --export-html "${input}"
  ENCODING UTF-8 OUTPUT_VARIABLE example RESULT_VARIABLE status)
string(FIND "${example}" [=[\newcommand{\pair}[2]{(#1,#2)}]=] literal)
if(NOT status EQUAL 0 OR literal LESS 0 OR example MATCHES "data:image/")
  message(FATAL_ERROR "Macro definition example should stay literal")
endif()
file(WRITE "${input}" [=[---
title: 示例
---
# 示例

[跳到第二节](#Section%20Two-1)

## Section Two

## Section Two

- [x] done

==**中文**== and `==literal==` and a == b

==open
close==

| A | B |
|---|---|
| 1 | 2 |

~~~c
int main(void) { return 2 < 3; }
~~~

`$literal$` and $x^2$

$$\frac{1}{2}$$

~~~MeRmAiD title=demo
flowchart LR
  A --> B
~~~

~~~mermaid
invalid <script>
~~~

[unsafe](javascript:bad)

引用[^注]

[^注]: 说明
]=])
execute_process(COMMAND ${emulator} "${reader}" --export-html --theme Dracula "${input}"
  ENCODING UTF-8 OUTPUT_VARIABLE page RESULT_VARIABLE status)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "Export failed ${status}")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${program}-export.html" "${page}")
if(NOT page MATCHES [[引用<a id="(note:[0-9]+)" href="#(note:[0-9]+)">\[\^注\]</a>]])
  message(FATAL_ERROR "Missing footnote reference")
endif()
string(FIND "${page}" "<a id=\"${CMAKE_MATCH_2}\" href=\"#${CMAKE_MATCH_1}\">[^注]</a>: 说明" backlink)
if(backlink LESS 0)
  message(FATAL_ERROR "Missing return link from footnote")
endif()
function(check token)
  string(FIND "${page}" "${token}" pos)
  if(pos LESS 0)
    message(FATAL_ERROR "Missing ${token}")
  endif()
endfunction()
check("#282a36")
check("<h1 id=\"示例\">示例</h1>")
check("href=\"#section-two-1\"")
check("<h2 id=\"section-two-1\">Section Two</h2>")
check("<table>")
check("<ul")
check("<mark><strong>中文</strong></mark>")
check("<code>==literal==</code>")
check("a == b")
check("==open")
check("close==")
check("<strong>YAML</strong>")
check("<code>$literal$</code>")
check("&lt;")
check("invalid &lt;script&gt;")
if(page MATCHES "<script|javascript:")
  message(FATAL_ERROR "Unsafe HTML")
endif()
if(syntax)
  check("<span class=\"s3\">int</span>")
  check("<span class=\"s7\">title</span>")
endif()
if(diagram)
  check("data:image/svg+xml;base64,")
  set(open_fence "${CMAKE_CURRENT_BINARY_DIR}/${program}-open-fence.md")
  file(WRITE "${open_fence}" "~~~mermaid\nflowchart LR\nA --> B\n")
  execute_process(COMMAND ${emulator} "${reader}" --export-html "${open_fence}"
    OUTPUT_VARIABLE unfinished RESULT_VARIABLE status)
  if(NOT status EQUAL 0 OR unfinished MATCHES "data:image/svg" OR NOT unfinished MATCHES "A --&gt; B")
    message(FATAL_ERROR "Unclosed Mermaid fence must remain code")
  endif()
else()
  check("A --&gt; B")
endif()
if(math)
  check("data:image/png;base64,iVBOR")
  check("<x-equation type=\"display\"><img")
  set(macros "${CMAKE_CURRENT_BINARY_DIR}/${program}-macro.md")
  file(WRITE "${macros}" [=[
$\sq{x}$ and ${x^2}$

| 公式 | 原式 |
| --- | --- |
| $\sq{x}$ | ${x^2}$ |

~~~text
\newcommand{\sq}[1]{#1^9}
~~~

\newcommand{\sq}[1]{#1^2}
\newcommand{\loop}{\loop}

$$\sq{x}$$

$${x^2}$$

~~~tex
\sq{x}
~~~

~~~tex
{x^2}
~~~

\newcommand{\power}[2][2]{#2^#1}

$\power{x}$ $\power[3]{x}$

$\loop$
]=])
  execute_process(COMMAND ${emulator} "${reader}" --export-html "${macros}"
    ENCODING UTF-8 OUTPUT_VARIABLE page RESULT_VARIABLE status)
  string(REGEX MATCHALL "base64,iVBOR[A-Za-z0-9+/=]+" images "${page}")
  list(LENGTH images count)
  if(NOT status EQUAL 0 OR NOT count EQUAL 10)
    message(FATAL_ERROR "Expected ten macro/reference images, got ${count} (status ${status})")
  endif()
  foreach(i IN ITEMS 0 2 4 6)
    math(EXPR j "${i}+1")
    list(GET images ${i} call)
    list(GET images ${j} reference)
    if(NOT call STREQUAL reference)
      message(FATAL_ERROR "Macro image ${i} differs from its expanded expression")
    endif()
  endforeach()
  list(GET images 0 squared)
  list(GET images 8 default_power)
  list(GET images 9 cubed)
  if(NOT default_power STREQUAL squared OR cubed STREQUAL squared)
    message(FATAL_ERROR "Optional exponent did not select the requested image")
  endif()
  check([=[alt="\sq{x}"]=])
  check([=[$\loop$]=])
  execute_process(COMMAND ${emulator} "${reader}" --export-html - INPUT_FILE "${macros}"
    ENCODING UTF-8 OUTPUT_VARIABLE piped RESULT_VARIABLE status)
  if(NOT status EQUAL 0 OR NOT piped STREQUAL page)
    message(FATAL_ERROR "Piped macro export differs from file export")
  endif()
else()
  check("x²")
endif()
set(text_input "${CMAKE_CURRENT_BINARY_DIR}/${program}-text.md")
file(WRITE "${text_input}" [=[
\newcommand{\sq}[1]{#1^2}
\newcommand{\loop}{\loop}

$\sq{x}$ and $\alpha < \beta$ and $\loop$ and `$x^2$`

$$y^2$$

~~~tex
z^2
~~~

~~~mermaid
flowchart LR
  A[Start] --> B[End]
~~~

~~~mermaid
invalid <script>
~~~
]=])
execute_process(COMMAND ${emulator} "${reader}" --export-html --text-render -
  INPUT_FILE "${text_input}" ENCODING UTF-8 OUTPUT_VARIABLE page RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR page MATCHES "data:image/|<script")
  message(FATAL_ERROR "Text export failed or produced embedded images or unsafe markup")
endif()
check("x²")
check("α &lt; β")
check("y²")
check("z²")
check([=[$\loop$]=])
check("<code>$x^2$</code>")
check("invalid &lt;script&gt;")
if(diagram)
  check("Start")
  check("End")
  check("┌")
  if(page MATCHES "flowchart LR")
    message(FATAL_ERROR "Expected a text diagram, got source")
  endif()
else()
  check("A[Start] --&gt; B[End]")
endif()
execute_process(COMMAND ${emulator} "${reader}" --export-html "${input}" --output "${input}"
  RESULT_VARIABLE status ERROR_QUIET)
if(NOT status EQUAL 2)
  message(FATAL_ERROR "Overwrote input")
endif()
