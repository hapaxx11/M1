set(CAN_APP_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/can_bus.m1app)

add_library(can_app_objects OBJECT
    src/main_can.c
    src/can.c
    ${CMAKE_SOURCE_DIR}/apps/games/src/game_compat.c
)
target_include_directories(can_app_objects PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/Core/Inc
    ${CMAKE_SOURCE_DIR}/Drivers/STM32H5xx_HAL_Driver/Inc
    ${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32H5xx/Include
    ${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Include
    ${CMAKE_SOURCE_DIR}/apps/games/src
    ${CMAKE_SOURCE_DIR}/apps/meshtastic/include
    ${CMAKE_SOURCE_DIR}/m1_csrc
)
target_compile_definitions(can_app_objects PRIVATE
    USE_HAL_DRIVER
    STM32H573xx
    STM32_THREAD_SAFE_STRATEGY=4
)
target_compile_options(can_app_objects PRIVATE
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

execute_process(
    COMMAND ${CMAKE_C_COMPILER} -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -print-libgcc-file-name
    OUTPUT_VARIABLE CAN_LIBGCC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

add_custom_command(
    OUTPUT ${CAN_APP_OUTPUT}
    COMMAND ${CMAKE_C_COMPILER}
        -mcpu=cortex-m33 -mthumb -mfloat-abi=soft
        -nostdlib -nostartfiles
        -Wl,-Ur -Wl,--gc-sections -Wl,-e,app_main
        -T${CMAKE_CURRENT_SOURCE_DIR}/linker/m1app.ld
        -o ${CAN_APP_OUTPUT}
        $<TARGET_OBJECTS:can_app_objects>
        ${CAN_LIBGCC}
    COMMAND ${CMAKE_SIZE} ${CAN_APP_OUTPUT}
    DEPENDS can_app_objects
        $<TARGET_OBJECTS:can_app_objects>
        ${CMAKE_CURRENT_SOURCE_DIR}/linker/m1app.ld
    COMMENT "Building can_bus.m1app"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_custom_target(can_app ALL DEPENDS ${CAN_APP_OUTPUT})
