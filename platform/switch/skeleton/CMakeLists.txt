# esmeralda-nx-skeleton.nro: the Switch host without the game. A test pattern,
# a test tone and the frame log through platform/switch/nx_host.h, so the host
# can be measured in Ryujinx before the game links against it.
#
#   tools/build-nx-skeleton.sh   (runs this in the pinned devkitA64 image)
cmake_minimum_required(VERSION 3.21)
project(esmeralda-nx-skeleton C CXX)
set(CMAKE_C_STANDARD 11)

include(${CMAKE_CURRENT_LIST_DIR}/../../../cmake/switch.cmake)

set(NX_GIT_REV "unknown" CACHE STRING "Source revision shown in boot.log")

add_executable(esmeralda-nx-skeleton main.c)
target_compile_options(esmeralda-nx-skeleton PRIVATE -Wall -Wextra -Werror -fno-omit-frame-pointer)
target_compile_definitions(esmeralda-nx-skeleton PRIVATE "NX_GIT_REV=\"${NX_GIT_REV}\"")
target_link_libraries(esmeralda-nx-skeleton PRIVATE nx_host m)

nx_generate_nacp(
  OUTPUT "${CMAKE_BINARY_DIR}/esmeralda-nx-skeleton.nacp"
  NAME "esmeralda-nx skeleton"
  AUTHOR "esmeralda-nx"
  VERSION "0.0.1-skel"
)
nx_create_nro(esmeralda-nx-skeleton
  OUTPUT "${CMAKE_BINARY_DIR}/esmeralda-nx-skeleton.nro"
  NACP "${CMAKE_BINARY_DIR}/esmeralda-nx-skeleton.nacp"
)
