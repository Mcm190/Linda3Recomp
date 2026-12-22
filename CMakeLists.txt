cmake_minimum_required(VERSION 3.24)
project(Linda3Recomp LANGUAGES C CXX)

set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH "PSXRecomp checkout")
# OpenBIOS is free software; no Sony BIOS is used.
set(PSXRECOMP_BIOS_STEMS "OpenBIOS" CACHE STRING "" FORCE)
set(PSX_NETPLAY OFF CACHE BOOL "" FORCE)
set(PSX_RECOMP_UI OFF CACHE BOOL "" FORCE)  # the launcher and the options menu are this project's own
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

set(menu_fonts "${CMAKE_CURRENT_BINARY_DIR}/menu_fonts.c")
add_custom_command(OUTPUT "${menu_fonts}"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${menu_fonts}" -P "${CMAKE_CURRENT_SOURCE_DIR}/src/menu/fonts.cmake"
    DEPENDS src/menu/fonts.cmake src/menu/fonts/Inter-Regular.ttf src/menu/fonts/Inter-SemiBold.ttf VERBATIM)

option(LINDA3_LAUNCHER "Build the program that is shipped: its game code is built on the player's PC (launcher/)" OFF)
set(game_code GEN_MARKER "generated/SCPS_100.39_dispatch.c" GEN_FULL_GLOB "generated/SCPS_100.39_full_*.c"
    GAME_OVERLAY_STATIC_C "${CMAKE_CURRENT_SOURCE_DIR}/generated/overlays_static.c")  # the fan translation's own code, LINDA/SUBTITLE.DAT
if(LINDA3_LAUNCHER)
    set(game_code GEN_MARKER "src/game_link/game_link.c" GEN_FULL_GLOB "src/game_link/game_link.c" GAME_OVERLAY_STATIC_C "${CMAKE_CURRENT_SOURCE_DIR}/src/game_link/game_link.c")
endif()

psxrecomp_add_game_runtime(psx-runtime
    PRELOADED_MODS_DIR "NONE"
    WINDOW_TITLE "Linda3 Again Recompiled"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 1
    EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/menu/menu.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/menu/canvas.cpp" "${menu_fonts}"
    ${game_code})

if(EXISTS "${PSXRECOMP_ROOT}/lib/recomp-net/include/recomp_net/host_relay.h")
    target_include_directories(psx-runtime PRIVATE "${PSXRECOMP_ROOT}/lib/recomp-net/include")
endif()
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/game.toml" "$<TARGET_FILE_DIR:psx-runtime>/game.toml" VERBATIM)
if(LINDA3_LAUNCHER)
    include(launcher/launcher.cmake)
endif()
