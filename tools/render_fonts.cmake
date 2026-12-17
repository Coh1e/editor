# The browser and the Darwin renderer packages need the same glyph coverage.
macro(render_fonts destination symbols)
  set(font_dir "${destination}")
  file(MAKE_DIRECTORY "${font_dir}")
  set(noto "https://raw.githubusercontent.com/notofonts/noto-cjk/Sans2.004")
  set(font "${font_dir}/NotoSansCJKsc-Regular.otf")
  set(license "${font_dir}/Noto-LICENSE.txt")
  file(DOWNLOAD "${noto}/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf" "${font}"
    EXPECTED_HASH SHA256=2C76254F6FC379FDDFCE0A7E84FB5385BB135D3E399294F6EEB6680D0365B74B TLS_VERIFY ON)
  file(DOWNLOAD "${noto}/LICENSE" "${license}"
    EXPECTED_HASH SHA256=6A73F9541C2DE74158C0E7CF6B0A58EF774F5A780BF191F2D7EC9CC53EFE2BF2 TLS_VERIFY ON)
  if(${symbols})
    set(symbol_base "https://raw.githubusercontent.com/google/fonts/main/ofl/notosanssymbols2")
    set(symbol_font "${font_dir}/symbols-NotoSansSymbols2-Regular.ttf")
    set(symbol_license "${font_dir}/symbols-OFL.txt")
    file(DOWNLOAD "${symbol_base}/NotoSansSymbols2-Regular.ttf" "${symbol_font}"
      EXPECTED_HASH SHA256=7D5FB73B7CA67A6798101741F5D280A3D016A56A197AFCD4199DBB57B4B82A21 TLS_VERIFY ON)
    file(DOWNLOAD "${symbol_base}/OFL.txt" "${symbol_license}"
      EXPECTED_HASH SHA256=B118DD41337806A5D4797052C77CAF3BD096AED783E5EB21B4D11154351E1AC0 TLS_VERIFY ON)
  endif()
endmacro()

