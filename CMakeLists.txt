cmake_minimum_required(VERSION 3.20)
project(esmeralda-nx C)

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

if(PRET_APPLY_PATCHES)
  execute_process(
    COMMAND "${CMAKE_SOURCE_DIR}/tools/apply_patches.sh" "${PRET_DIR}"
    RESULT_VARIABLE apply_result)
  if(NOT apply_result EQUAL 0)
    message(FATAL_ERROR "tools/apply_patches.sh failed")
  endif()
  file(GLOB patch_files CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/*")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patch_files})
endif()

if(NOT EXISTS "${PRET_DIR}/Makefile")
  message(FATAL_ERROR "PRET_DIR=${PRET_DIR} is not a pret checkout")
endif()

# pret's own rules build its tools, generated headers and every asset the
# sources include (tools/pret_assets.mk). make is incremental, so this is
# cheap when nothing changed.
include(ProcessorCount)
ProcessorCount(NPROC)
add_custom_target(pret_assets
  COMMAND make -f "${CMAKE_SOURCE_DIR}/tools/pret_assets.mk" -j${NPROC} native-assets
  WORKING_DIRECTORY "${PRET_DIR}"
  COMMENT "pret: tools, generated headers and assets"
  USES_TERMINAL)

# ---------------------------------------------------------------------------
# Game code: pret's src/*.c, compiled for the host
# ---------------------------------------------------------------------------
file(GLOB PRET_C_SOURCES "${PRET_DIR}/src/*.c")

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
  C_COMPILER_LAUNCHER "${CMAKE_SOURCE_DIR}/tools/pretcc;${PRET_DIR}")
