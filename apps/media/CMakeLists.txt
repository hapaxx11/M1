execute_process(
    COMMAND ${CMAKE_C_COMPILER} -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -print-libgcc-file-name
    OUTPUT_VARIABLE MEDIA_LIBGCC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

add_library(music_player_app_objects OBJECT
    src/main_music_player.c
    src/music_player.c
    src/music_parser.c
    src/midi_parser.c
    src/midi_voice.c
    src/midi_clock.c
    ${CMAKE_SOURCE_DIR}/apps/games/src/app_file_browser.c
    ${CMAKE_SOURCE_DIR}/apps/games/src/game_compat.c
)
target_include_directories(music_player_app_objects PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/apps/games/src
    ${CMAKE_SOURCE_DIR}/apps/meshtastic/include
)
target_compile_options(music_player_app_objects PRIVATE
    -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mword-relocations -mlong-calls
    -fno-common -fdata-sections -ffunction-sections -Os -g0 -fno-lto
)

set(MUSIC_PLAYER_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/music_player.m1app)
add_custom_command(
    OUTPUT ${MUSIC_PLAYER_OUTPUT}
    COMMAND ${CMAKE_C_COMPILER}
        -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -nostdlib -nostartfiles
        -Wl,-Ur -Wl,--gc-sections -Wl,-e,app_main
        -T${CMAKE_SOURCE_DIR}/apps/games/linker/m1app.ld
        -o ${MUSIC_PLAYER_OUTPUT}
        $<TARGET_OBJECTS:music_player_app_objects>
        ${MEDIA_LIBGCC}
    COMMAND ${CMAKE_SIZE} ${MUSIC_PLAYER_OUTPUT}
    DEPENDS music_player_app_objects
        $<TARGET_OBJECTS:music_player_app_objects>
        ${CMAKE_SOURCE_DIR}/apps/games/linker/m1app.ld
    COMMENT "Building music_player.m1app"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_custom_target(media_apps DEPENDS ${MUSIC_PLAYER_OUTPUT})
