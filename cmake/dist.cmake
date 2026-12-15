# Binary assets from the player's ROM (docs/DISTRIBUTION.md, D1–D4).
#
# ESMERALDA_ASSETS_FROM_ROM=ON builds every INCBIN/INCGFX object and every
# .incbin and encoded game string as empty storage of the same name and size,
# and zeroes the data tables equal to the ROM (D4, tools/dist/romtables.py), which
# platform/main.c fills from the verified ROM at boot (platform/rom_assets.c),
# so the binary carries none of their bytes. tools/pretcc and
# tools/asm/pretas do it through tools/dist/romassets.py when
# ESMERALDA_ROM_TABLE names the table of ROM offsets
# (platform/dist/rom_assets.tsv, written by tools/dist/gen-rom-table.py).
#
# CMakeLists.txt also replaces the songs with romsongs.py's empty objects.
# The NRO, the build that is distributed, is from-ROM by default; the host
# dev build keeps the assets compiled in.
#
# Sets ROM_ASSET_DEPENDS (the inputs a from-ROM object depends on) and
# appends the table to PRET_TOOL_ENV.
if(NINTENDO_SWITCH)
  set(ESMERALDA_ASSETS_FROM_ROM_DEFAULT ON)
else()
  set(ESMERALDA_ASSETS_FROM_ROM_DEFAULT OFF)
endif()
option(ESMERALDA_ASSETS_FROM_ROM "Copy pret's binary assets from the ROM at boot instead of compiling them in"
  ${ESMERALDA_ASSETS_FROM_ROM_DEFAULT})

set(ROM_ASSET_DEPENDS)
if(ESMERALDA_ASSETS_FROM_ROM)
  set(ROM_ASSET_TABLE "${CMAKE_SOURCE_DIR}/platform/dist/rom_assets.tsv")
  if(NOT EXISTS "${ROM_ASSET_TABLE}")
    message(FATAL_ERROR "ESMERALDA_ASSETS_FROM_ROM needs ${ROM_ASSET_TABLE} (tools/dist/gen-rom-table.py)")
  endif()
  # own_assets.txt: INCBIN'd files our patches change or add, kept compiled in.
  set(ROM_ASSET_DEPENDS "${ROM_ASSET_TABLE}" "${CMAKE_SOURCE_DIR}/platform/dist/own_assets.txt"
    "${CMAKE_SOURCE_DIR}/tools/dist/romtext.py" "${CMAKE_SOURCE_DIR}/platform/dist/rom_text.tsv"
    "${CMAKE_SOURCE_DIR}/tools/dist/romfonts.py"
    "${CMAKE_SOURCE_DIR}/tools/dist/romtables.py" "${CMAKE_SOURCE_DIR}/platform/dist/rom_tables.tsv"
    "${CMAKE_SOURCE_DIR}/tools/dist/romassets.py" "${CMAKE_SOURCE_DIR}/tools/dist/incbin.py")
  list(APPEND PRET_TOOL_ENV "ESMERALDA_ROM_TABLE=${ROM_ASSET_TABLE}")
  set_source_files_properties(${PRET_C_SOURCES} PROPERTIES OBJECT_DEPENDS "${ROM_ASSET_DEPENDS}")
  message(STATUS "Assets from the ROM: ${ROM_ASSET_TABLE}")
endif()
