# The Switch host library (platform/switch) as the `nx_host` target.
#
# Include this from a project configured with devkitA64's toolchain file
# (/opt/devkitpro/cmake/Switch.cmake; tools/dk.sh runs it in the pinned
# image), then link `nx_host` and call nx_create_nro on the executable.
# The game build and platform/switch/skeleton both use it.
#
# SDL2 comes from the switch portlibs. libEGL.a carries nouveau's C++ code
# generator, so the final link needs CXX enabled in the including project.

set(NX_HOST_DIR "${CMAKE_CURRENT_LIST_DIR}/../platform/switch")
set(NX_PORTLIBS "${DEVKITPRO}/portlibs/switch")

add_library(nx_host STATIC
  ${NX_HOST_DIR}/nx_host.c
  ${NX_HOST_DIR}/nx_audio.c
  ${NX_HOST_DIR}/nx_log.c
  ${NX_HOST_DIR}/nx_crash.c
)
target_include_directories(nx_host
  PUBLIC ${NX_HOST_DIR}
  PRIVATE ${NX_PORTLIBS}/include ${NX_PORTLIBS}/include/SDL2)
target_compile_options(nx_host PRIVATE -Wall -Wextra -Werror -fno-omit-frame-pointer)
target_link_directories(nx_host PUBLIC ${NX_PORTLIBS}/lib)
# Order matters for static archives: SDL2 needs EGL/GLES, which need
# glapi/drm_nouveau; libnx and libm come from the platform module.
target_link_libraries(nx_host PUBLIC SDL2 EGL GLESv2 glapi drm_nouveau stdc++)
