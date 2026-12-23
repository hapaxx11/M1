execute_process(
    COMMAND ${CMAKE_C_COMPILER} -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -print-libgcc-file-name
    OUTPUT_VARIABLE TOOLS_LIBGCC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

add_library(hex_viewer_app_objects OBJECT
    src/main_hex_viewer.c
    src/app_hex_viewer.c
    src/hex_viewer.c
    ${CMAKE_SOURCE_DIR}/apps/games/src/app_file_browser.c
    ${CMAKE_SOURCE_DIR}/apps/games/src/game_compat.c
)
target_include_directories(hex_viewer_app_objects PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/apps/games/src
    ${CMAKE_SOURCE_DIR}/apps/meshtastic/include
)
target_compile_options(hex_viewer_app_objects PRIVATE
    -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mword-relocations -mlong-calls
    -fno-common -fdata-sections -ffunction-sections -Os -g0 -fno-lto
)

set(HEX_VIEWER_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/hex_viewer.m1app)
add_custom_command(
    OUTPUT ${HEX_VIEWER_OUTPUT}
    COMMAND ${CMAKE_C_COMPILER}
        -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -nostdlib -nostartfiles
        -Wl,-Ur -Wl,--gc-sections -Wl,-e,app_main
        -T${CMAKE_SOURCE_DIR}/apps/games/linker/m1app.ld
        -o ${HEX_VIEWER_OUTPUT}
        $<TARGET_OBJECTS:hex_viewer_app_objects>
        ${TOOLS_LIBGCC}
    COMMAND ${CMAKE_SIZE} ${HEX_VIEWER_OUTPUT}
    DEPENDS hex_viewer_app_objects
        $<TARGET_OBJECTS:hex_viewer_app_objects>
        ${CMAKE_SOURCE_DIR}/apps/games/linker/m1app.ld
    COMMENT "Building hex_viewer.m1app"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_custom_target(tools_apps DEPENDS ${HEX_VIEWER_OUTPUT})
