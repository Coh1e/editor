cmake_minimum_required(VERSION 3.20)
include("${CMAKE_CURRENT_LIST_DIR}/render_versions.cmake")
render_identity("${triple}")
if(NOT dist OR NOT consumer)
  message(FATAL_ERROR "Specify dist and consumer directories")
endif()
get_filename_component(dist "${dist}" ABSOLUTE)
get_filename_component(consumer "${consumer}" ABSOLUTE)
if(reuse_release)
  include("${CMAKE_CURRENT_LIST_DIR}/render_bundle.cmake")
  set(EDITOR_RENDER_CACHE "${dist}/published")
  render_resolve("${triple}")
  get_filename_component(dist "${render_archive}" DIRECTORY)
endif()
if(NOT EXISTS "${dist}/${render_name}.tar.gz" OR NOT EXISTS "${dist}/${render_name}.tar.gz.sha256")
  message(FATAL_ERROR "Missing packaged renderer or digest for ${triple}")
endif()

# Keep the producer's tools installed, but out of all consumer processes.
# Run on the host before selecting a cross toolchain, including on Windows.
cmake_path(CONVERT "$ENV{PATH}" TO_CMAKE_PATH_LIST dirs NORMALIZE)
set(clean "")
foreach(dir IN LISTS dirs)
  if(dir AND NOT EXISTS "${dir}/cargo" AND NOT EXISTS "${dir}/rustc"
      AND NOT EXISTS "${dir}/cargo.exe" AND NOT EXISTS "${dir}/rustc.exe")
    list(APPEND clean "${dir}")
  endif()
endforeach()
cmake_path(CONVERT "${clean}" TO_NATIVE_PATH_LIST clean_path)
set(ENV{PATH} "${clean_path}")
foreach(var CARGO CARGO_HOME RUSTC RUSTUP_HOME RUSTUP_TOOLCHAIN RUSTC_WRAPPER)
  unset(ENV{${var}})
endforeach()
foreach(tool cargo rustc)
  find_program(${tool}_path NAMES "${tool}" PATHS ENV PATH NO_DEFAULT_PATH)
  if(${tool}_path)
    message(FATAL_ERROR "Consumer still sees ${tool}: ${${tool}_path}")
  endif()
endforeach()
message(STATUS "Testing ${triple} without cargo or rustc on PATH")

# Have the consumer pick its own ABI from a versioned mirror. A fresh CI
# directory exercises the download path, including the adjacent checksum.
set(mirror "file://${dist}")
if(CMAKE_HOST_WIN32)
  set(mirror "file:///${dist}")
endif()
# Local dry runs can rebuild an unpublished tag. Never overwrite the
# developer's existing download cache or verify a different build of it.
render_verify_pair("${dist}/${render_name}.tar.gz" expected)
string(SUBSTRING "${expected}" 0 16 key)
set(cache "${consumer}/verify-${key}")
set(configure "${CMAKE_COMMAND}")
if(app_version AND NOT reuse_release)
  message(FATAL_ERROR "Application packages require published renderer libraries")
endif()
if(NOT EXISTS "${consumer}/CMakeCache.txt")
  if(triple MATCHES "^wasm32-")
    list(PREPEND configure emcmake)
  endif()
  if(triple MATCHES "apple-darwin$")
    # Intel runners install Ninja and Rust together in /usr/local/bin.
    # Use the system make so the consumer can still exclude that directory.
    list(APPEND configure -G "Unix Makefiles")
  else()
    list(APPEND configure -G Ninja)
  endif()
endif()
execute_process(COMMAND ${configure} -S "${CMAKE_CURRENT_LIST_DIR}/.." -B "${consumer}"
  -DCMAKE_BUILD_TYPE=Release -DEDITOR_DESKTOP=ON -DEDITOR_PREBUILT=ON -DEDITOR_RENDER_BUNDLE:FILEPATH=
  "-DEDITOR_RELEASE_VERSION=${app_version}"
  "-DEDITOR_RENDER_URL=${mirror}" "-DEDITOR_RENDER_CACHE:PATH=${cache}" -DEDITOR_RENDER_SHA256:STRING=
  COMMAND_ERROR_IS_FATAL ANY)
set(cached "${cache}/${render_name}/${render_name}.tar.gz")
file(SHA256 "${cached}" actual)
if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "Consumer used a different renderer archive")
endif()
set(build "${CMAKE_COMMAND}" --build "${consumer}")
set(test "${CMAKE_CTEST_COMMAND}" --test-dir "${consumer}" --no-tests=error --output-on-failure)
if(triple MATCHES "^wasm32-")
  # Build the shipped browser host separately from the SDL compatibility probes.
  execute_process(COMMAND ${configure} -S "${CMAKE_CURRENT_LIST_DIR}/.." -B "${consumer}/web"
    -DEDITOR_WEB=ON "-DEDITOR_RENDER_BUNDLE=${cached}" COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND "${CMAKE_COMMAND}" --build "${consumer}/web" --parallel 2 COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${build} --parallel 2 COMMAND_ERROR_IS_FATAL ANY)
  # Build the browser probes here as well. The dedicated workflow step runs
  # them on the browser host, which may differ from the SDK host locally.
  execute_process(COMMAND ${build} --target browser-ime-dom browser-store-dom
    COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${test} -E "^render-bundle$" COMMAND_ERROR_IS_FATAL ANY)
else()
  execute_process(COMMAND ${build} --parallel 3 --target editor-desktop test_catalog_search test_reader test_edit test_view test_vim test_session test_markdown_tools COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${test} -R "^(desktop-.*|catalog-search|reader|edit|view|vim|session|editor_tools)$" COMMAND_ERROR_IS_FATAL ANY)
endif()
execute_process(COMMAND ${test} -R "^render-bundle$" COMMAND_ERROR_IS_FATAL ANY)
