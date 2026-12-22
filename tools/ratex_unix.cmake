# Resolve Rust 1.100.1 fat LTO runtime globals from the target's symbol table.
cmake_minimum_required(VERSION 3.20)
if(input STREQUAL output)
  message(FATAL_ERROR "Refusing to modify the original RaTeX archive")
endif()
execute_process(COMMAND "${nm}" -g --defined-only -j "${input}"
  OUTPUT_VARIABLE symbols ERROR_VARIABLE nm_messages RESULT_VARIABLE nm_status)
# llvm-nm reports "no symbols" for many empty compiler_builtins members.
if(NOT nm_status STREQUAL "0")
  message(FATAL_ERROR "Cannot inspect ${input}: ${nm_status} ${nm_messages}")
endif()
string(REPLACE "\r" "" symbols "${symbols}")
string(REPLACE "\n" ";" symbols "${symbols}")
set(options)
if(macho)
  set(patterns "^_rust_eh_personality$" "^__RNvNtCs[A-Za-z0-9]+_3std9panicking11EMPTY_PANIC$")
else()
  set(patterns "^rust_eh_personality$"
    "^_RNvNtCs[A-Za-z0-9]+_3std9panicking11EMPTY_PANIC$"
    "^_RNvNtNtNtNtCs[A-Za-z0-9]+_3std3sys4args4unix3imp15ARGV_INIT_ARRAY$")
endif()
foreach(pattern IN LISTS patterns)
  set(matches "${symbols}")
  list(FILTER matches INCLUDE REGEX "${pattern}")
  list(LENGTH matches count)
  if(NOT count EQUAL 1)
    message(FATAL_ERROR "Expected one ${pattern} in ${input}. Check the Rust build or set EDITOR_RATEX_ARCHIVE to a compatible archive.")
  endif()
  list(APPEND options "--redefine-sym" "${matches}=xie_ratex_${matches}")
endforeach()
execute_process(COMMAND "${objcopy}" ${options} "${input}" "${output}"
  COMMAND_ERROR_IS_FATAL ANY)
