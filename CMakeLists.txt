# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_BOARD pico2 CACHE STRING "Target board")

cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(pico_usb_cdrom C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(PICO_TINYUSB_PATH "${CMAKE_CURRENT_LIST_DIR}/lib/tinyusb/")

pico_sdk_init()
add_subdirectory(lib/pico_fatfs)

add_executable(pico_usb_cdrom
	main.c
    msc_disk.c
    display.c
    upload.c
    ${PICO_SDK_PATH}/src/rp2_common/pico_stdio_usb/reset_interface.c
    usb_descriptors.c
)

# Fast seeks keep prefix trimming linear when a host wrote indexing files first.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/lib/pico_fatfs/fatfs/conf/ffconf.h" fat_config)
string(REGEX REPLACE "#define FF_USE_FASTSEEK[ \t]+0" "#define FF_USE_FASTSEEK 1" fat_config "${fat_config}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ffconf.h" CONTENT "@fat_config@" @ONLY)
target_include_directories(pico_usb_cdrom PUBLIC
        ${CMAKE_CURRENT_BINARY_DIR}
        ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(pico_usb_cdrom
	pico_stdlib
	tinyusb_device
    hardware_spi
    hardware_watchdog
	pico_fatfs
    )

target_compile_definitions(pico_usb_cdrom PRIVATE
    PICO_STACK_SIZE=0x1000
    PICO_STDIO_USB_ENABLE_RESET_VIA_BAUD_RATE=1
    PICO_STDIO_USB_RESET_MAGIC_BAUD_RATE=1200
    PICO_STDIO_USB_RESET_BOOTSEL_INTERFACE_DISABLE_MASK=0
    PICO_STDIO_USB_ENABLE_RESET_VIA_VENDOR_INTERFACE=0
)
pico_add_extra_outputs(pico_usb_cdrom)
