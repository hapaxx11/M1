set(GAME_APP_NAMES
    2048
    coin_flip
    dice
    flappy
    pong
    queens
    rps
    snake
    tetris
    trex
)

execute_process(
    COMMAND ${CMAKE_C_COMPILER} -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -print-libgcc-file-name
    OUTPUT_VARIABLE GAME_LIBGCC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

set(GAME_APP_OUTPUTS)
foreach(GAME_NAME IN LISTS GAME_APP_NAMES)
    set(GAME_OBJECTS game_${GAME_NAME}_objects)
    add_library(${GAME_OBJECTS} OBJECT
        src/main_${GAME_NAME}.c
        src/game_${GAME_NAME}.c
        src/game_compat.c
    )
    if(GAME_NAME STREQUAL "queens")
        target_sources(${GAME_OBJECTS} PRIVATE src/queens_logic.c)
    endif()
    target_include_directories(${GAME_OBJECTS} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/apps/meshtastic/include
    )
    target_compile_options(${GAME_OBJECTS} PRIVATE
        -mcpu=cortex-m33
        -mthumb
        -mfloat-abi=soft
        -mword-relocations
        -mlong-calls
        -fno-common
        -fdata-sections
        -ffunction-sections
        -Os
        -g0
        -fno-lto
    )

    set(GAME_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${GAME_NAME}.m1app)
    add_custom_command(
        OUTPUT ${GAME_OUTPUT}
        COMMAND ${CMAKE_C_COMPILER}
            -mcpu=cortex-m33 -mthumb -mfloat-abi=soft
            -nostdlib -nostartfiles
            -Wl,-Ur -Wl,--gc-sections -Wl,-e,app_main
            -T${CMAKE_CURRENT_SOURCE_DIR}/linker/m1app.ld
            -o ${GAME_OUTPUT}
            $<TARGET_OBJECTS:${GAME_OBJECTS}>
            ${GAME_LIBGCC}
        COMMAND ${CMAKE_SIZE} ${GAME_OUTPUT}
        DEPENDS ${GAME_OBJECTS}
            $<TARGET_OBJECTS:${GAME_OBJECTS}>
            ${CMAKE_CURRENT_SOURCE_DIR}/linker/m1app.ld
        COMMENT "Building ${GAME_NAME}.m1app"
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
    add_custom_target(game_${GAME_NAME}_app DEPENDS ${GAME_OUTPUT})
    list(APPEND GAME_APP_OUTPUTS ${GAME_OUTPUT})
endforeach()

add_custom_target(games_apps DEPENDS ${GAME_APP_OUTPUTS})
