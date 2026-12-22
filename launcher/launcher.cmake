# With LINDA3_LAUNCHER on, psx-runtime becomes Linda3Recomp, the program that is shipped: no game code in it, and builder/ beside it with
# what the game is built with on the player's PC (launcher/builder.cpp).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" LINDA3_VERSION LIMIT_COUNT 1)
set(LINDA3_VERSION_SUFFIX "" CACHE STRING "Added to the version, for example -dev.1a2b3c4")
set(LINDA3_ZIG "" CACHE FILEPATH "The zig program that is shipped (tools/fetch_zig.sh)")
set(LINDA3_ZIG_LIB "${CMAKE_CURRENT_SOURCE_DIR}/build/zig/lib" CACHE PATH "Its lib folder: the compiler's own headers")

linda3_embed(launcher_art.c linda3_art_sky=launcher/art/sky.png linda3_art_far=launcher/art/far.png linda3_art_near=launcher/art/near.png linda3_art_herd=launcher/art/herd.png)
target_sources(psx-runtime PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.c" launcher/launcher.cpp launcher/builder.cpp launcher/disc.cpp launcher/module_code.cpp launcher/window.cpp)
target_include_directories(psx-runtime PRIVATE launcher src/game_link src/menu)
target_compile_definitions(psx-runtime PRIVATE PSX_TITLE_LAUNCHER "LINDA3_VERSION=\"${LINDA3_VERSION}${LINDA3_VERSION_SUFFIX}\"")
set(app "${CMAKE_BINARY_DIR}/app")
set_target_properties(psx-runtime PROPERTIES OUTPUT_NAME Linda3Recomp)

# The game library takes these names from the program.
file(STRINGS src/game_link/host_names.txt host_names REGEX "^(function|data) ")
set(list_linux "{\n")
set(list_windows "EXPORTS\n")
foreach(line IN LISTS host_names)
    string(REGEX REPLACE "^[a-z]+ " "" name "${line}")
    string(APPEND list_linux "  ${name};\n")
    string(APPEND list_windows "  ${name}")
    if(line MATCHES "^data ")
        string(APPEND list_windows " DATA")
    endif()
    string(APPEND list_windows "\n")
endforeach()
if(WIN32)
    foreach(name memcpy memmove memset memcmp)
        string(APPEND list_windows "  ${name}\n")
    endforeach()
    target_link_libraries(psx-runtime PRIVATE ole32 uuid shell32)
    target_link_options(psx-runtime PRIVATE "${CMAKE_BINARY_DIR}/host.def" "-Wl,--out-implib,${CMAKE_BINARY_DIR}/host.lib")
    file(WRITE "${CMAKE_BINARY_DIR}/host.def" "${list_windows}")
else()
    file(WRITE "${CMAKE_BINARY_DIR}/host.list" "${list_linux}};\n")
    target_link_options(psx-runtime PRIVATE "-Wl,--dynamic-list=${CMAKE_BINARY_DIR}/host.list")
    target_link_libraries(psx-runtime PRIVATE ${CMAKE_DL_LIBS})
endif()

# The settings that the game's code must be compiled with, too: the numbers. (The texts name files and titles, which it does not use.)
get_target_property(defines psx-runtime COMPILE_DEFINITIONS)
list(FILTER defines INCLUDE REGEX "^(PSX|DEFAULT)[A-Z0-9_]*=[0-9]+$")
list(SORT defines)
list(JOIN defines "\n" defines)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/defines.txt" CONTENT "${defines}\n")

# PSXRecomp's translator, built for the player's system.
add_subdirectory("${PSXRECOMP_ROOT}/recompiler" recompiler EXCLUDE_FROM_ALL)

set(headers cpu_state debug_server execution_counts headroom_counters interrupts pgxp_deprecation pgxp_hooks pgxp_operation psx_block_edge psx_board_config psx_cyc
    psx_cycles psx_diagnostics_policy psx_direct_memory psx_icache psx_load_delay psx_memory psx_native_span psx_observation_view psx_runtime psx_static_calls)
list(TRANSFORM headers PREPEND "${PSXRECOMP_ROOT}/runtime/include/")
list(TRANSFORM headers APPEND ".h")
set(source "${CMAKE_CURRENT_SOURCE_DIR}")
file(GLOB compiler_headers "${LINDA3_ZIG_LIB}/include/stdint.h" "${LINDA3_ZIG_LIB}/include/stddef.h" "${LINDA3_ZIG_LIB}/include/__stddef_*.h")
if(LINDA3_ZIG)
    set(copy_zig COMMAND ${CMAKE_COMMAND} -E copy_if_different "${LINDA3_ZIG}" "${app}/builder")
endif()
# The licences: licenses/, and PSXRecomp's own with those of all that is in it.
set(copy_licenses COMMAND ${CMAKE_COMMAND} -E copy_directory "${source}/licenses" "${PSXRECOMP_ROOT}/runtime/licenses" "${app}/licenses")
foreach(file IN ITEMS LICENSE PERMISSIONS.md)
    list(APPEND copy_licenses COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PSXRECOMP_ROOT}/${file}" "${app}/licenses/psxrecomp-${file}")
endforeach()
foreach(name IN ITEMS fmt rabbitizer ELFIO toml11)
    file(GLOB file "${PSXRECOMP_ROOT}/recompiler/lib/${name}/LICENSE*")
    list(APPEND copy_licenses COMMAND ${CMAKE_COMMAND} -E copy_if_different "${file}" "${app}/licenses/${name}-LICENSE.txt")
endforeach()
file(GLOB cores "${PSXRECOMP_ROOT}/external/shared-cores/*/LICENSE" "${PSXRECOMP_ROOT}/lib/retcomm-rbengine/LICENSE")
foreach(file IN LISTS cores)
    get_filename_component(core "${file}" DIRECTORY)
    get_filename_component(name "${core}" NAME)
    list(APPEND copy_licenses COMMAND ${CMAKE_COMMAND} -E copy_if_different "${file}" "${app}/licenses/${name}-LICENSE.txt")
    foreach(more IN ITEMS LICENSES licenses)
        if(IS_DIRECTORY "${core}/${more}")
            list(APPEND copy_licenses COMMAND ${CMAKE_COMMAND} -E copy_directory "${core}/${more}" "${app}/licenses/${name}")
        endif()
    endforeach()
endforeach()

add_custom_target(linda3_app ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${app}/builder/runtime" "${app}/builder/compiler" "${app}/builder/module" "${app}/bios" "${app}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:psx-runtime> "${app}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:psxrecomp-game> "${app}/builder"
    ${copy_zig}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${headers} "${app}/builder/runtime"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${compiler_headers} "${app}/builder/compiler"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${source}/src/game_link/include" "${app}/builder/game_link/include"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different src/game_link/game_link.h src/game_link/game_table.c "${app}/builder/game_link"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different src/game_link/host_names.txt seeds/functions.txt "${CMAKE_BINARY_DIR}/defines.txt" "${PSXRECOMP_ROOT}/bios/OpenBIOS.toml" "${app}/builder"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${source}/aot/module" "${app}/builder/module"
    COMMAND ${CMAKE_COMMAND} -DIN=game.toml "-DOUT=${app}" -P launcher/game_toml.cmake
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PSXRECOMP_ROOT}/bios/openbios.bin" "${PSXRECOMP_ROOT}/bios/OpenBIOS.LICENSE" "${app}/bios"
    ${copy_licenses}
    WORKING_DIRECTORY "${source}" VERBATIM)
if(WIN32)
    add_custom_command(TARGET linda3_app POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/host.lib" "${app}/builder")
endif()
add_dependencies(linda3_app psx-runtime psxrecomp-game)
