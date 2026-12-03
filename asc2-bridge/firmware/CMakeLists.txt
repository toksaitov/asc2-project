cmake_minimum_required(VERSION 3.13)

# `boards/` has the board file of the demo board of Tiny Tapeout
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

include(pico_sdk_import.cmake)

# The SDK 2.2 adds 716 bytes of USB buffers to RAM for the reset interface,
# and the image of an RP2040 no longer fits beside the RAM of the chip.
if (PICO_SDK_VERSION_STRING VERSION_LESS "2.3.0")
    message(FATAL_ERROR "The bridge needs the Pico SDK 2.3.0 or later, not ${PICO_SDK_VERSION_STRING}")
endif()

project(bridge C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

# Where the RAM of the chip lives (`mem.h`): `-DBRIDGE_MEM=psram` keeps it in
# the PSRAM of an RP2350 board that has one, `array` in the microcontroller
set(BRIDGE_MEM array CACHE STRING "The back end of mem.h: array or psram")
if (BRIDGE_MEM STREQUAL "array")
    add_executable(bridge bridge.c mem_array.c)
elseif (BRIDGE_MEM STREQUAL "psram")
    if (NOT PICO_PLATFORM MATCHES "^rp2350")
        message(FATAL_ERROR "-DBRIDGE_MEM=psram needs an RP2350 board")
    endif()
    add_executable(bridge bridge.c mem_psram.c)
    target_compile_definitions(bridge PRIVATE BRIDGE_PSRAM)
else()
    message(FATAL_ERROR "Invalid BRIDGE_MEM '${BRIDGE_MEM}': array or psram")
endif()
pico_generate_pio_header(bridge ${CMAKE_CURRENT_LIST_DIR}/rpbus.pio)

# Core 1 runs from RAM and must not call into the flash. The compiler would
# put the table of a `switch` there, and it would turn a loop that copies
# bytes into a call of `memcpy`.
target_compile_options(bridge PRIVATE -Wall -Wextra -Werror -O2
    -fno-jump-tables -fno-tree-loop-distribute-patterns)
target_link_libraries(bridge pico_stdlib pico_multicore pico_unique_id hardware_pwm
    hardware_pio hardware_flash hardware_vreg hardware_sync hardware_i2c)

# The firmware asks for no memory while it runs (no function that hands
# memory out is linked in). The SDK keeps 2 KB of RAM for such requests and
# room for 16 alarms, and the RAM of an RP2040 is full with the RAM of the
# chip, the image of its program, and the code that must run from RAM. The
# firmware sets no alarm of the SDK's; the SDK itself needs one or two.
target_compile_definitions(bridge PRIVATE PICO_HEAP_SIZE=0x20 PICO_TIME_DEFAULT_ALARM_POOL_MAX_TIMERS=4)

# An FPGA between may give the chip 8 MB of RAM (`paired.h`). An RP2350
# with RAM in an array looks for one at every start. An RP2040 looks for
# one only when built with `-DBRIDGE_WINDOW=0x2C000`, the bytes of RAM that
# it keeps; it then holds the chip if no FPGA answers, since its 176 KB are
# less than the 192 KB of a bridge alone.
if ((PICO_PLATFORM MATCHES "^rp2350" AND BRIDGE_MEM STREQUAL "array") OR DEFINED BRIDGE_WINDOW)
    target_compile_definitions(bridge PRIVATE BRIDGE_PAIRED)
endif()
if (DEFINED BRIDGE_WINDOW)
    target_compile_definitions(bridge PRIVATE BRIDGE_WINDOW=${BRIDGE_WINDOW})
endif()

# The sectors of the disk in the flash, if not the 64 of bridge.c: 920
# (3680 KB) on an RP2350 board with 4 MB of flash holds the disk of Linux
if (DEFINED DISK_SECS)
    string(LENGTH "${DISK_SECS}" disk_secs_digits)
    if (NOT DISK_SECS MATCHES "^[1-9][0-9]*$" OR disk_secs_digits GREATER 6)
        message(FATAL_ERROR "Invalid DISK_SECS '${DISK_SECS}': a number of sectors, at most 999999")
    endif()
    target_compile_definitions(bridge PRIVATE DISK_SECS=${DISK_SECS})
endif()

# The address of the chip in the multiplexer of its shuttle
if (PICO_BOARD STREQUAL "tt_demoboard_v3")
    if (NOT DEFINED TT_DESIGN)
        message(FATAL_ERROR "The demo board needs -DTT_DESIGN=N, the address of the chip on its shuttle")
    endif()
    target_compile_definitions(bridge PRIVATE TT_DESIGN=${TT_DESIGN}u)
endif()

# `-DBRIDGE_SAFE_START=1` holds SAFE_N low, and the second revision of the
# chip then takes the safe start (bridge.c); off, bridge.c holds it high
option(BRIDGE_SAFE_START "Hold SAFE_N low: the safe start of the chip" OFF)
if (BRIDGE_SAFE_START)
    target_compile_definitions(bridge PRIVATE BRIDGE_SAFE_START=1)
endif()

# The console is the USB serial port. The UART of the SDK would drive GP0,
# which is the reset of the chip.
pico_enable_stdio_usb(bridge 1)
pico_enable_stdio_uart(bridge 0)

# The firmware must end below the kept image and the disk (fits.ld)
target_link_options(bridge PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/fits.ld")

pico_add_extra_outputs(bridge)
