include_guard(GLOBAL)
include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
# Compile only the runtime, generated C parsers, and reviewed C scanners.
add_library(xie_languages STATIC)
set(query_header "${CMAKE_BINARY_DIR}/syntax_queries.h")
file(WRITE "${query_header}.in" "/* Generated from pinned Tree-sitter highlights.scm files. */\n")
function(xie_language repo tag digest)
  get_filename_component(name "${repo}" NAME)
  set(url "https://codeload.github.com/${repo}/tar.gz/refs/tags/${tag}")
  if(EXISTS "${CMAKE_BINARY_DIR}/${name}.tar.gz")
    set(url "${CMAKE_BINARY_DIR}/${name}.tar.gz")
  endif()
  FetchContent_Declare(${name} URL "${url}" URL_HASH "SHA256=${digest}"
    SOURCE_SUBDIR xie-no-upstream-build)
  FetchContent_MakeAvailable(${name})
  set(root "${${name}_SOURCE_DIR}")
  configure_file("${root}/LICENSE" "licenses/${name}.txt" COPYONLY)
  if(name STREQUAL "tree-sitter")
    target_sources(xie_languages PRIVATE "${root}/lib/src/lib.c")
    target_include_directories(xie_languages PUBLIC "${root}/lib/include")
    target_include_directories(xie_languages PRIVATE "${root}/lib/src")
  else()
    if(EXISTS "${root}/src/scanner.cc" OR EXISTS "${root}/src/scanner.cpp")
      message(FATAL_ERROR "Unexpected non-C scanner for ${name}")
    endif()
    target_sources(xie_languages PRIVATE "${root}/src/parser.c")
    string(REPLACE "tree-sitter-" "" lang "${name}")
    file(READ "${root}/queries/highlights.scm" query HEX)
    if(lang STREQUAL "javascript")
      # Both intrinsic JSX tags and component names use the type color.
      string(HEX "\n(jsx_opening_element name: (identifier) @tag)\n(jsx_closing_element name: (identifier) @tag)\n(jsx_self_closing_element name: (identifier) @tag)\n" jsx)
      string(APPEND query "${jsx}")
    endif()
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," query "${query}")
    file(APPEND "${query_header}.in"
      "extern const TSLanguage *tree_sitter_${lang}(void);\n"
      "static const char query_${lang}[] = {${query}0};\n")
    if(EXISTS "${root}/src/scanner.c")
      target_sources(xie_languages PRIVATE "${root}/src/scanner.c")
    endif()
  endif()
endfunction()
xie_language(tree-sitter/tree-sitter v0.25.10
  AD5040537537012B16EF6E1210A572B927C7CDC2B99D1EE88D44A7DCDC3FF44C)
xie_language(tree-sitter/tree-sitter-c v0.24.1
  25DD4BB3DEC770769A407E0FC803F424CE02C494A56CE95FEDC525316DCF9B48)
xie_language(tree-sitter/tree-sitter-python v0.25.0
  4609A3665A620E117ACF795FF01B9E965880F81745F287A16336F4CA86CF270C)
xie_language(tree-sitter/tree-sitter-javascript v0.25.0
  9712FC283D3DC01D996D20B6392143445D05867A7AAD76FDD723824468428B86)
xie_language(tree-sitter/tree-sitter-rust v0.24.0
  79C9EB05AF4EBCCE8C40760FC65405E0255E2D562702314B813A5DEC1273B9A2)
xie_language(tree-sitter/tree-sitter-go v0.25.0
  2DC241B97872C53195E01B86542B411A3C1A6201D9C946C78D5C60C063BBA1EF)
xie_language(tree-sitter/tree-sitter-json v0.24.8
  ACF6E8362457E819ED8B613F2AD9A0E1B621A77556C296F3ABEA58F7880A9213)
xie_language(tree-sitter/tree-sitter-bash v0.25.0
  9D6BAD618E712B51FF060515B0CE6872E33727148F35BECB8AA3AD80044C2348)
xie_language(tree-sitter-grammars/tree-sitter-yaml v0.7.2
  AEAFF5731BB8B66C7054C8AED33CD5EDEA5F4CD2AC71654F3F6C2BA2073D8FAC)
xie_language(tree-sitter-grammars/tree-sitter-toml v0.7.0
  7D52A7D4884F307AABC872867C69084D94456D8AFCDC63B0A73031A8B29036DC)
configure_file("${query_header}.in" "${query_header}" COPYONLY)
add_library(xie_syntax STATIC src/core/syntax.c)
target_include_directories(xie_syntax PUBLIC src PRIVATE "${CMAKE_BINARY_DIR}")
target_link_libraries(xie_syntax PRIVATE xie_languages)
add_executable(test_syntax test/test_syntax.c)
target_link_libraries(test_syntax PRIVATE xie_syntax)
if(EMSCRIPTEN)
  add_test(NAME web-syntax COMMAND test_syntax)
else()
  add_test(NAME syntax COMMAND test_syntax)
endif()
