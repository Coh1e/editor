include_guard(GLOBAL)
file(DOWNLOAD
  "https://raw.githubusercontent.com/nothings/stb/f0569113c93ad095470c54bf34a17b36646bbbb5/stb_image.h"
  "${CMAKE_BINARY_DIR}/stb_image.h"
  EXPECTED_HASH SHA256=594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3
  TLS_VERIFY ON)
configure_file("${CMAKE_BINARY_DIR}/stb_image.h" licenses/stb_image.h COPYONLY)
