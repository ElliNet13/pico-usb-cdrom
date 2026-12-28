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
Startup retries failed mounts and I/O at 4 MHz and 400 kHz after 12.5 MHz.
SD INIT FAIL means the card did not initialize. NO FAT VOLUME means FatFs
could not recognize a supported filesystem. MOUNT ERR and OPEN ERR show
the FatFs result code (1 indicates disk I/O failure). NO DISC.ISO means
the file is missing. BAD ISO SIZE means the image length is invalid.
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

## USB status and BOOTSEL

The composite USB device exposes the DVD drive and a CDC serial port.
On Windows, run these commands from PowerShell in the repository.

~~~powershell
.\pico-control.ps1
.\pico-control.ps1 -Bootsel
~~~

The first command reads the status printed when DTR is asserted at 115200 baud.
The second checks that the device identifies itself as PICO DVD and sets
the port to 1200 baud, which invokes the Pico SDK USB boot callback.
Eject any mounted media before rebooting. Any program that sets this port
to 1200 baud can also trigger BOOTSEL. The physical button still works if
USB is unresponsive.

After SD INIT FAIL, the firmware retries the SD handshake without reading
or writing sectors and reports the SPI replies in hexadecimal. C0 and C8
are CMD0 and CMD8. A41 is ACMD41, where 01 means idle and 00 means ready.
OCR includes the CMD58 response followed by four register bytes. The voltage
range bits indicate supported voltages, not measured supply voltage.
