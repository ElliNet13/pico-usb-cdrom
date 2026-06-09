# USB CD-ROM Emulation for TinyUSB

This project implements a read-only USB CD-ROM device using TinyUSB.

## Features

-   Read-only storage
-   Emulates a CD-ROM drive
-   Uses 2048-byte sectors
-   Stores an ISO image in firmware
-   Supports basic CD-ROM SCSI commands
-   Write operations are disabled

## How It Works

The ISO image is stored in the `data[]` array in `bootdisk.h`.

The host reads data through TinyUSB MSC callbacks, making the device
appear as a standard CD-ROM.
