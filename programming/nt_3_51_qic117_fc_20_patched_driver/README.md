# Colorado FC-20 support for the Windows NT 3.51 QIC-117 tape driver

![Summary of the changes](fc20-driver-changes.png)

The tape driver that ships with Windows NT 3.51 (`q117`) doesn't support the Colorado FC-20, a jumperless tape-on-floppy-controller card. The FC-20 never announces itself to the system, so NT can't find it. This is a modified version of one source file from the NT 3.51 DDK `q117` driver that finds and sets up the card itself.

**Status: work in progress.** Earlier builds logged intermittent CRC errors when the driver started. This version is still being tested on real hardware, so treat it as experimental.

## What's in this repo

| File | What it is |
|------|------------|
| `0X15A08.C` | The modified source file (`kdi_GetConfigurationInformation`) |
| `q117.sys` | The compiled driver (add your build here) |
| `fc20-driver-changes.png` | Plain-language summary of the changes |

## Card settings

The driver uses fixed settings. Set up anything else in your machine to avoid them.

| Setting | Value |
|---------|-------|
| I/O address | `0x180` (8 ports) |
| IRQ | `7` |
| DMA channel | `3` |

IRQ 6 and DMA 2 are the motherboard floppy controller's resources, so they're deliberately avoided. Make sure IRQ 7 isn't used by a parallel port and DMA 3 isn't used by a sound card.

To change them, edit `fc20_port`, `fc20_irq` and `fc20_dma` near the top of the FC-20 block in `0X15A08.C`. The FC-20 supports IRQ 3-7 or 9 and DMA 1-3.

## What changed

- The system hardware search (`IoQueryDeviceDescription`) is replaced with a hardcoded FC-20 setup.
- The driver wakes the card's ASIC with the special sequence of port reads, then writes a config byte that sets the base address, IRQ and DMA.
- The wake and program sequence runs on every start, so a restarted driver never inherits a stale card setup.
- The IRQ vector and ISA DMA adapter are requested from the HAL by the driver itself.

## Building it

1. Install the Windows NT 3.51 DDK and open its build environment.
2. Replace `0X15A08.C` in the `q117` source tree (`SRC\STORAGE\TAPE\QIC117\`) with the file from this repo.
3. Rebuild the driver with the DDK `build` tool. I used Visual C++ 2.0.

## Installing it

1. Back up your existing `q117.sys`.
2. Copy the new `q117.sys` to `<windir>\system32\drivers` (for example `C:\WINNT35\system32\drivers`).
3. Make sure the FC-20 is installed at the settings above, then restart and start the tape driver.

## Credits and license

The original driver source is copyright 1993-94 Colorado Memory Systems, Inc., distributed with the Microsoft Windows NT 3.51 DDK. This repo contains one modified file for hobbyist and preservation purposes. I don't claim ownership of the original code, and I haven't checked what redistribution terms apply to it.
