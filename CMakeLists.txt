cmake_minimum_required(VERSION 3.20)
project(esmeralda-nx C)

# The Switch NRO: configured with devkitA64's toolchain file in the pinned
# image (tools/build-nx.sh). Only the game and the platform are cross-
# compiled; pret's tools and assets come from a host build of the same
# PRET_DIR, done before this configure. libEGL needs CXX for the final link.
if(NINTENDO_SWITCH)
  enable_language(CXX)
  include("${CMAKE_SOURCE_DIR}/cmake/switch.cmake")
endif()

# pret's config.h defines NDEBUG itself; the build types must not.
foreach(config RELEASE RELWITHDEBINFO MINSIZEREL)
  string(REPLACE "-DNDEBUG" "" CMAKE_C_FLAGS_${config} "${CMAKE_C_FLAGS_${config}}")
endforeach()

# ---------------------------------------------------------------------------
# pret build copy
#
# third_party/pokeemerald stays untouched. tools/apply_patches.sh copies it
# to PRET_DIR and applies patches/*.patch there (re-run on every configure;
# it is a no-op when the pin and the patches are unchanged). For patch
# development, point PRET_DIR at a git checkout of pret with
# -DPRET_DIR=<dir> -DPRET_APPLY_PATCHES=OFF (docs/BUILDING.md).
# ---------------------------------------------------------------------------
set(PRET_DIR "${CMAKE_BINARY_DIR}/pret" CACHE PATH "Patched pret build copy")
option(PRET_APPLY_PATCHES "Create PRET_DIR from the submodule and patches/" ON)
if(DEFINED ESMERALDA_LANG AND NOT ESMERALDA_LANG STREQUAL "en")
  message(WARNING "ESMERALDA_LANG is obsolete. Set language=pt-BR in settings.txt at runtime.")
endif()

if(PRET_APPLY_PATCHES)
  execute_process(
    COMMAND "${CMAKE_SOURCE_DIR}/tools/apply_patches.sh" "${PRET_DIR}"
    RESULT_VARIABLE apply_result)
  if(NOT apply_result EQUAL 0)
    message(FATAL_ERROR "tools/apply_patches.sh failed")
  endif()
  file(GLOB patch_files CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/*")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patch_files})
elseif(NOT NINTENDO_SWITCH)
  # The developer's patch workspace has the same includes, but no copy
  # step. Generate only the ignored headers, leaving tracked files alone.
  execute_process(COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/translation/apply.py"
    "${PRET_DIR}" "${CMAKE_SOURCE_DIR}/translations/pt-BR" COMMAND_ERROR_IS_FATAL ANY)
endif()
if(NOT NINTENDO_SWITCH)
  file(GLOB catalog_files CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/translations/pt-BR/*.tr"
    "${CMAKE_SOURCE_DIR}/tools/translation/*.py")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${catalog_files} "${CMAKE_SOURCE_DIR}/tools/apply_patches.sh")
endif()

if(NOT EXISTS "${PRET_DIR}/Makefile")
  message(FATAL_ERROR "PRET_DIR=${PRET_DIR} is not a pret checkout")
endif()

# pret's own rules build its tools, generated headers and every asset the
# sources include (tools/pret_assets.mk). make is incremental, so this is
# cheap when nothing changed.
include(ProcessorCount)
ProcessorCount(NPROC)
if(NINTENDO_SWITCH)
  # The image's glibc is older than the host's, so the host-built preproc
  # does not run here; build pret's preproc again for the image.
  find_program(HOST_CXX NAMES g++ c++ REQUIRED NO_CMAKE_FIND_ROOT_PATH)
  set(PRET_PREPROC "${CMAKE_BINARY_DIR}/host-tools/preproc")
  file(GLOB PREPROC_SOURCES "${PRET_DIR}/tools/preproc/*.cpp")
  file(GLOB PREPROC_HEADERS "${PRET_DIR}/tools/preproc/*.h")
  add_custom_command(OUTPUT "${PRET_PREPROC}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/host-tools"
    COMMAND "${HOST_CXX}" -std=c++11 -O2 -o "${PRET_PREPROC}" ${PREPROC_SOURCES}
    DEPENDS ${PREPROC_SOURCES} ${PREPROC_HEADERS}
    COMMENT "Building pret's preproc for the build image")
  add_custom_target(pret_assets DEPENDS "${PRET_PREPROC}"
    COMMAND ${CMAKE_COMMAND} -E echo "pret assets: from the host build, tools/build-nx.sh"
    VERBATIM)
  string(REGEX REPLACE "gcc$" "as" PRET_AS "${CMAKE_C_COMPILER}")
  set(PRET_TOOL_ENV ${CMAKE_COMMAND} -E env PRET_PREPROC=${PRET_PREPROC} PRET_AS=${PRET_AS}
    PRET_OBJCOPY=${CMAKE_OBJCOPY})
else()
  add_custom_target(pret_assets
    COMMAND make -f "${CMAKE_SOURCE_DIR}/tools/pret_assets.mk" -j${NPROC} native-assets
    WORKING_DIRECTORY "${PRET_DIR}"
    COMMENT "pret: tools, generated headers and assets"
    USES_TERMINAL)
  set(PRET_TOOL_ENV ${CMAKE_COMMAND} -E env PRET_OBJCOPY=${CMAKE_OBJCOPY})
endif()

# ---------------------------------------------------------------------------
# Game code: pret's src/*.c, compiled for the host
# ---------------------------------------------------------------------------
file(GLOB PRET_C_SOURCES "${PRET_DIR}/src/*.c")
include("${CMAKE_SOURCE_DIR}/cmake/dist.cmake")

# Flags that decide the meaning of pret's code (shared with any platform file
# that includes pret's headers).
set(GAME_DEFINES MODERN=1 PLATFORM_NATIVE=1)
# Plain char is unsigned on ARM, and the game was written for that.
set(GAME_CHAR_FLAGS -funsigned-char)

# D1 (docs/DECISIONS.md): every pointer/integer conversion in game code is a
# hard error, so each 32-bit pointer assumption is found and fixed.
set(GAME_POINTER_ERRORS
  -Werror=pointer-to-int-cast
  -Werror=int-to-pointer-cast
  -Werror=int-conversion)

set(PRET_LAUNCHER ${PRET_TOOL_ENV} "${CMAKE_SOURCE_DIR}/tools/pretcc" "${PRET_DIR}")
add_library(pret_game OBJECT ${PRET_C_SOURCES})
add_dependencies(pret_game pret_assets)
target_compile_definitions(pret_game PRIVATE ${GAME_DEFINES})
# pret includes its own headers with "" (pret: -iquote include).
target_compile_options(pret_game PRIVATE -iquote "${PRET_DIR}/include")
target_compile_options(pret_game PRIVATE
  ${GAME_CHAR_FLAGS}
  -std=gnu17 -fno-strict-aliasing -fwrapv
  ${GAME_POINTER_ERRORS}
  -Wno-trigraphs)
set_target_properties(pret_game PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  C_COMPILER_LAUNCHER "${PRET_LAUNCHER}")

# ---------------------------------------------------------------------------
# Game data: pret's data/*.s and mid2agb songs, assembled for the host with
# the native layout (D1: struct pointers 8 bytes, bytecode pointers
# slot-relative; tools/asm/asm_filter.py and patch 0006's macros).
# ---------------------------------------------------------------------------
set(PRETAS "${CMAKE_SOURCE_DIR}/tools/asm/pretas")
set(ASM_FILTER_FILES
  "${CMAKE_SOURCE_DIR}/tools/asm/asm_filter.py"
  "${CMAKE_SOURCE_DIR}/tools/asm/asm_syntax.py"
  "${CMAKE_SOURCE_DIR}/tools/asm/check_support.py"
  "${PRETAS}")
set(DATA_DIR "${CMAKE_BINARY_DIR}/data")

# Everything a data file can .include, so an edit reassembles it.
file(GLOB_RECURSE PRET_ASM_INCLUDES CONFIGURE_DEPENDS
  "${PRET_DIR}/asm/*.inc" "${PRET_DIR}/data/*.inc" "${PRET_DIR}/sound/*.inc"
  "${PRET_DIR}/constants/*.inc")

# Every 4-byte operand of the battle, battle AI and contest AI scripts must be
# emitted as its C interpreter reads it (slotptr or a value).
set(OPERANDS_CHECKED "${DATA_DIR}/bytecode_operands.checked")
add_custom_command(OUTPUT "${OPERANDS_CHECKED}"
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/asm/check_bytecode_operands.py" --self-test
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/asm/check_bytecode_operands.py" "${PRET_DIR}"
  COMMAND ${CMAKE_COMMAND} -E touch "${OPERANDS_CHECKED}"
  DEPENDS "${CMAKE_SOURCE_DIR}/tools/asm/check_bytecode_operands.py"
          "${PRET_DIR}/asm/macros/battle_script.inc" "${PRET_DIR}/asm/macros/battle_ai_script.inc"
          "${PRET_DIR}/asm/macros/contest_ai_script.inc" "${PRET_DIR}/src/battle_script_commands.c"
          "${PRET_DIR}/src/battle_ai_script_commands.c" "${PRET_DIR}/src/contest_ai.c"
  COMMENT "Checking bytecode operand kinds against their C readers")

file(GLOB PRET_DATA_SOURCES RELATIVE "${PRET_DIR}" "${PRET_DIR}/data/*.s")
set(PRET_DATA_OBJECTS)
foreach(src IN LISTS PRET_DATA_SOURCES)
  get_filename_component(name "${src}" NAME_WE)
  set(obj "${DATA_DIR}/${name}.o")
  add_custom_command(OUTPUT "${obj}"
    COMMAND ${PRET_TOOL_ENV} "${PRETAS}" data "${PRET_DIR}" "${src}" "${obj}"
    DEPENDS "${PRET_DIR}/${src}" ${PRET_ASM_INCLUDES} ${ASM_FILTER_FILES} "${OPERANDS_CHECKED}" ${PRET_PREPROC}
            ${ROM_ASSET_DEPENDS}
    COMMENT "Assembling ${src}")
  if(src STREQUAL "data/event_scripts.s")
    add_custom_command(OUTPUT "${obj}" APPEND DEPENDS "${PRET_DIR}/include/platform/ptbr_labels.inc")
  elseif(src STREQUAL "data/mystery_gift.s")
    add_custom_command(OUTPUT "${obj}" APPEND DEPENDS "${PRET_DIR}/include/platform/ptbr_gift_labels.inc")
  endif()
  list(APPEND PRET_DATA_OBJECTS "${obj}")
endforeach()

file(GLOB PRET_SONG_MIDIS RELATIVE "${PRET_DIR}" "${PRET_DIR}/sound/songs/midi/*.mid")
if(ESMERALDA_ASSETS_FROM_ROM)
  set(obj "${DATA_DIR}/rom_songs.o")
  set(song_inputs ${PRET_SONG_MIDIS})
  list(TRANSFORM song_inputs PREPEND "${PRET_DIR}/")
  add_custom_command(OUTPUT "${obj}"
    COMMAND ${PRET_TOOL_ENV} python3 -I "${CMAKE_SOURCE_DIR}/tools/dist/romsongs.py" build "${PRET_DIR}" "${obj}"
    DEPENDS "${CMAKE_SOURCE_DIR}/tools/dist/romsongs.py" "${CMAKE_SOURCE_DIR}/platform/dist/rom_songs.tsv"
            "${PRET_DIR}/sound/MPlayDef.s" "${PRET_DIR}/sound/songs/midi/midi.cfg" ${song_inputs} ${ASM_FILTER_FILES}
    COMMENT "Checking m4a sequences and assembling empty song storage")
  list(APPEND PRET_DATA_OBJECTS "${obj}")
else()
  # The songs .include MPlayDef.s, which needs the filter too.
  set(MPLAYDEF_DIR "${DATA_DIR}/mplaydef")
  add_custom_command(OUTPUT "${MPLAYDEF_DIR}/MPlayDef.s"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${MPLAYDEF_DIR}"
    COMMAND ${PRET_TOOL_ENV} "${PRETAS}" plain "${PRET_DIR}/sound/MPlayDef.s" "${MPLAYDEF_DIR}/MPlayDef.s"
    DEPENDS "${PRET_DIR}/sound/MPlayDef.s" ${ASM_FILTER_FILES})
  foreach(mid IN LISTS PRET_SONG_MIDIS)
    string(REGEX REPLACE "\\.mid$" ".s" src "${mid}")
    get_filename_component(name "${mid}" NAME_WE)
    set(obj "${DATA_DIR}/songs/${name}.o")
    add_custom_command(OUTPUT "${obj}"
      COMMAND ${PRET_TOOL_ENV} "${PRETAS}" song "${PRET_DIR}" "${src}" "${obj}" "${MPLAYDEF_DIR}"
      DEPENDS "${PRET_DIR}/${mid}" "${MPLAYDEF_DIR}/MPlayDef.s" ${ASM_FILTER_FILES})
    list(APPEND PRET_DATA_OBJECTS "${obj}")
  endforeach()
endif()

# ---------------------------------------------------------------------------
# Platform layer and the executable
# ---------------------------------------------------------------------------
find_package(ZLIB REQUIRED)

file(GLOB PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/*.c" "${CMAKE_SOURCE_DIR}/platform/m4a/*.c")
# The generated save converter (docs/SAVE_LAYOUT.md); its unit test is not linked.
list(APPEND PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/save_layout/save_layout_gen.c")
list(FILTER PLATFORM_SOURCES EXCLUDE REGEX "/(video_sdl|video_none|audio|audio_none)\\.c$")
if(NINTENDO_SWITCH)
  # video.h and audio.h on nx_host.h (cmake/switch.cmake's nx_host target).
  list(APPEND PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/switch/nx_game.c"
    "${CMAKE_SOURCE_DIR}/platform/switch/nx_sound.c" "${CMAKE_SOURCE_DIR}/platform/switch/nx_lines.c"
    "${CMAKE_SOURCE_DIR}/platform/switch/nx_profile.c")
  list(FILTER PLATFORM_SOURCES EXCLUDE REGEX "/platform/line_workers\\.c$")
  list(FILTER PLATFORM_SOURCES EXCLUDE REGEX "/platform/companion_os_host\\.c$")
  list(APPEND PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/switch/companion_os_nx.c")
else()
  find_package(SDL2 CONFIG QUIET)
  if(SDL2_FOUND)
    list(APPEND PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/video_sdl.c" "${CMAKE_SOURCE_DIR}/platform/audio.c")
  else()
    message(STATUS "SDL2 not found: windowless, silent build (--headless only)")
    list(APPEND PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/video_none.c" "${CMAKE_SOURCE_DIR}/platform/audio_none.c")
  endif()
endif()

# The replay driver's table of pret's constant names (tools/replay/gen_names.py).
# map_groups.h is generated by pret_assets, before this target's own steps,
# from map_groups.json.
set(REPLAY_NAMES "${CMAKE_BINARY_DIR}/replay_names.c")
add_custom_command(OUTPUT "${REPLAY_NAMES}"
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/replay/gen_names.py" "${PRET_DIR}" "${REPLAY_NAMES}"
  DEPENDS "${CMAKE_SOURCE_DIR}/tools/replay/gen_names.py" "${PRET_DIR}/data/maps/map_groups.json"
          "${PRET_DIR}/include/constants/flags.h" "${PRET_DIR}/include/constants/vars.h"
          "${PRET_DIR}/include/constants/species.h" "${PRET_DIR}/include/constants/moves.h"
          "${PRET_DIR}/include/constants/pokemon.h"
          "${PRET_DIR}/include/constants/items.h" "${PRET_DIR}/include/constants/battle.h"
          "${PRET_DIR}/include/constants/songs.h"
          "${PRET_DIR}/include/platform/port_settings.h"
  COMMENT "Generating the replay name table")
list(APPEND PLATFORM_SOURCES "${REPLAY_NAMES}")

# The companion app's web bundle (web/companion/*, the port's own HTML, CSS and
# JS), embedded as C arrays so the page and the API always match the NRO.
file(GLOB_RECURSE COMPANION_WEB_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/web/companion/*")
set(COMPANION_WEB "${CMAKE_BINARY_DIR}/companion_web.c")
add_custom_command(OUTPUT "${COMPANION_WEB}"
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/companion/embed.py" "${CMAKE_SOURCE_DIR}/web/companion" "${COMPANION_WEB}"
  DEPENDS "${CMAKE_SOURCE_DIR}/tools/companion/embed.py" ${COMPANION_WEB_FILES}
  COMMENT "Embedding the companion app's web bundle")
list(APPEND PLATFORM_SOURCES "${COMPANION_WEB}")

# The companion app's charmap table: the game's text bytes as UTF-8 strings,
# generated from pret's own charmap.txt so no accent is typed by hand.
set(COMPANION_CHARMAP "${CMAKE_BINARY_DIR}/companion_charmap.h")
add_custom_command(OUTPUT "${COMPANION_CHARMAP}"
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/companion/gen_charmap.py" "${PRET_DIR}/charmap.txt" "${COMPANION_CHARMAP}"
  DEPENDS "${CMAKE_SOURCE_DIR}/tools/companion/gen_charmap.py" "${PRET_DIR}/charmap.txt"
  COMMENT "Generating the companion app's charmap table")
list(APPEND PLATFORM_SOURCES "${COMPANION_CHARMAP}")
set_source_files_properties("${CMAKE_SOURCE_DIR}/platform/companion_text.c" PROPERTIES
  OBJECT_DEPENDS "${COMPANION_CHARMAP}" INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}")

# pret's flash driver and RTC talk to cartridge hardware; platform/flash.c
# and platform/rtc_siirtc.c replace them at link time.
set(PRET_REPLACED_REGEX "/src/(agb_flash|agb_flash_1m|agb_flash_mx|agb_flash_le|siirtc)(\\.c)?\\.o$")
set(PRET_LINKED_OBJECTS "$<FILTER:$<TARGET_OBJECTS:pret_game>,EXCLUDE,${PRET_REPLACED_REGEX}>")

# The replay driver's table of pret's functions and variables, static ones
# included (tools/replay/symbols.py; tools/pretcc gave each a global alias).
set(REPLAY_SYMBOLS "${CMAKE_BINARY_DIR}/replay_symbols.c")
add_custom_command(OUTPUT "${REPLAY_SYMBOLS}"
  COMMAND python3 -I "${CMAKE_SOURCE_DIR}/tools/replay/symbols.py" table "${REPLAY_SYMBOLS}" "${PRET_LINKED_OBJECTS}"
  DEPENDS pret_game "${PRET_LINKED_OBJECTS}" "${CMAKE_SOURCE_DIR}/tools/replay/symbols.py"
  COMMAND_EXPAND_LISTS
  COMMENT "Generating the replay symbol table")
list(APPEND PLATFORM_SOURCES "${REPLAY_SYMBOLS}")

add_executable(esmeralda
  ${PLATFORM_SOURCES}
  "${PRET_LINKED_OBJECTS}"
  ${PRET_DATA_OBJECTS})
add_dependencies(esmeralda pret_assets)
target_include_directories(esmeralda PRIVATE "${CMAKE_SOURCE_DIR}/platform")
# Platform files that read the game's structs include pret's headers.
target_compile_options(esmeralda PRIVATE -iquote "${PRET_DIR}/include")
target_compile_definitions(esmeralda PRIVATE ${GAME_DEFINES})
target_compile_options(esmeralda PRIVATE ${GAME_CHAR_FLAGS} -std=gnu17 -fno-strict-aliasing -fwrapv)
# The platform's loops (the PPU's lines, the sound mix) gain from -O3's
# vectorizing and unrolling; pret's game code keeps the build type's level.
target_compile_options(esmeralda PRIVATE -O3)
target_link_libraries(esmeralda PRIVATE ZLIB::ZLIB)
if(SDL2_FOUND)
  target_link_libraries(esmeralda PRIVATE SDL2::SDL2)
endif()
if(NOT NINTENDO_SWITCH)
  find_package(Threads REQUIRED)
  target_link_libraries(esmeralda PRIVATE Threads::Threads) # companion_os_host.c
endif()
set_target_properties(esmeralda PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

if(NINTENDO_SWITCH)
  # libnx's specs link a PIE NRO (D1: no fixed addresses).
  set(NX_GIT_REV "unknown" CACHE STRING "Source revision shown in boot.log")
  target_compile_definitions(esmeralda PRIVATE "NX_GIT_REV=\"${NX_GIT_REV}\"")
  # hbmenu's version (NACP display version, 15 characters at most); a release
  # sets it from its tag (tools/dist/release.sh).
  set(NX_APP_VERSION "0.1.0" CACHE STRING "Version shown in hbmenu")
  target_link_libraries(esmeralda PRIVATE nx_host)
  # nx_game.c times m4a's SoundMain for frames.csv.
  target_link_options(esmeralda PRIVATE -Wl,--wrap=SoundMain)
  set_target_properties(esmeralda PROPERTIES SUFFIX ".elf")
  # The icon is the official box art (owner's exception to rule 1, for the
  # hbmenu entry and a HOME forwarder; CLAUDE.md).
  nx_generate_nacp(
    OUTPUT "${CMAKE_BINARY_DIR}/esmeraldanx.nacp"
    NAME "Pokémon Emerald NX"
    AUTHOR "esmeralda-nx"
    VERSION "${NX_APP_VERSION}")
  nx_create_nro(esmeralda
    OUTPUT "${CMAKE_BINARY_DIR}/esmeraldanx.nro"
    ICON "${CMAKE_SOURCE_DIR}/platform/switch/icon.jpg"
    NACP "${CMAKE_BINARY_DIR}/esmeraldanx.nacp")
else()
  target_link_options(esmeralda PRIVATE -pie -Wl,-z,noexecstack -rdynamic)
endif()
