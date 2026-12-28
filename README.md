# Pico 2 USB DVD-ROM emulator

This adaptation of [pico-usb-cdrom](https://github.com/artyomsoft/pico-usb-cdrom)
presents one read-only data ISO over native USB. The host sees an optical
drive. It cannot browse or write to the underlying card.

## Wiring

Disconnect power first. Use a microSD adapter with 3.3 V supply and logic.

| microSD | Pico 2 | Physical pin |
| --- | --- | --- |
| MISO / DO | GP8 | 11 |
| CS | GP9 | 12 |
| GND | GND | 13 |
| CLK | GP10 | 14 |
| MOSI / DI | GP11 | 15 |
| 3V3 | 3V3 OUT | 36 |

SPI1 is capped at 12.5 MHz. The ST7789V uses SPI0 in 320 by 240 landscape orientation.

| LCD | Pico 2 | Physical pin |
| --- | --- | --- |
| DC | GP16 | 21 |
| CS | GP17 | 22 |
| CLK | GP18 | 24 |
| DIN / MOSI | GP19 | 25 |
| BL control | GP20 | 26 |
| RST | GP21 | 27 |

The screen shows the expected filename, image size, USB state and read activity.
CHECK SD CARD means the filesystem could not mount or SPI setup failed.
CHECK DISC.ISO means the file could not be opened or has an invalid length.
READ ERROR indicates a failed or incomplete file read during use.

## First run

1. Place a data image named `disc.iso` in the root of a FAT32 or exFAT card.
   Use exFAT for files of 4 GiB or larger. The image must be nonempty
   and contain whole 2048-byte sectors. The firmware checks length only.
2. Insert the card while powered off. Back up any firmware you need to keep.
3. Hold BOOTSEL while connecting the Pico 2 over USB. Release it and copy
   `build/pico_usb_cdrom.uf2` onto the RP2350 boot drive. This replaces the
   installed firmware and the board reboots.
4. A steady onboard LED means the file opened at startup. A flashing LED
   means the card or file could not be opened or the length was invalid.
   Expect an empty drive in that case. Check the wiring, card and filename,
   then reconnect power.
5. Compare a large file on the virtual disc with the same file in the
   original image. Check both hashes. Eject before disconnecting.

Software eject and load change the logical media state. Power down before
swapping cards. This version supports one image per boot. Optical command
support is limited. BIOS/UEFI boot and physical USB compatibility need
testing on the target machine.

## Build

Use Pico SDK 2.2.0 with PICO_SDK_PATH set, Arm GNU 14.2, CMake, Ninja
and picotool. Keep the bundled TinyUSB tree for optical device inquiry.

~~~sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2
cmake --build build
~~~

## Host tests

These tests simulate the file and USB interfaces. They cover missing and
misaligned images, DVD profile, capacity, TOC, 64-bit offsets, bounds,
short reads, write protection and eject/load.

~~~sh
gcc -std=c11 -Wall -Itests/mock -Ilib/pico_fatfs/fatfs -Ilib/pico_fatfs/fatfs/conf tests/disc.c -o disc-test
./disc-test
~~~
