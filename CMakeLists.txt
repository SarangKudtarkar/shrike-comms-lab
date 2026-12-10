cmake_minimum_required(VERSION 3.13)

# Needs PICO_SDK_PATH (scripts/build.sh --fetch-sdk can fetch the SDK).
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(shrike_comms_lab C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(shrike_comms_lab
    firmware/main.c
    firmware/hal_rp2040.c
    firmware/cmd.c
    firmware/proto.c
    firmware/crc16.c
    firmware/ringbuf.c
    firmware/can_sim.c
)
target_include_directories(shrike_comms_lab PRIVATE firmware)
target_compile_options(shrike_comms_lab PRIVATE -Wall -Wextra)
target_link_libraries(shrike_comms_lab
    pico_stdlib hardware_uart hardware_spi hardware_i2c hardware_adc hardware_irq)

pico_enable_stdio_usb(shrike_comms_lab 1)
pico_enable_stdio_uart(shrike_comms_lab 0)
pico_add_extra_outputs(shrike_comms_lab)
