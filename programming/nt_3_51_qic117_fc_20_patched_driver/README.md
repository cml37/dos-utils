# Colorado FC-20 support for the Windows NT 3.51 QIC-117 tape driver

![Summary of the changes](fc20-driver-changes-v3.png)

The tape driver that ships with Windows NT 3.51 (`q117`) doesn't work with the Colorado FC-20, a jumperless tape-on-floppy-controller card. Its tape handling also didn't cope with flexible-length QIC-3020 tapes. This repo has the three modified source files that fix these problems, plus the compiled driver.

**Tested on:** Windows NT 3.51, Colorado FC-20 (82078 floppy controller chip), a Colorado QIC-3020 drive (firmware 79) at 1 Mbps. Other drives and cards are untested, so your results may vary.

## What's in this repo

| File | What it is |
|------|------------|
| `0X15A08.C` | Finds and sets up the FC-20 (`kdi_GetConfigurationInformation`) |
| `INIT.C` | Tape format check that accepts the flexible-length QIC-3020 format |
| `IOCTL.C` | Sets the drive's segments per track from the tape's own header |
| `q117.sys` | The compiled driver |
| `fc20-driver-changes-v3.png` | Plain-language summary of the changes |

## Problem 1: NT never finds the card

The FC-20 is jumperless and never announces itself, so NT can't enumerate it. `0X15A08.C` replaces the hardware search with a fixed setup:

- The driver wakes the card's ASIC with the special sequence of port reads, then writes a config byte that sets the base address, IRQ and DMA.
- The wake and program sequence runs on every start, so a restarted driver never inherits a stale card setup.
- The driver gets the IRQ vector and ISA DMA adapter from the HAL itself.

### Card settings

| Setting | Value |
|---------|-------|
| I/O address | `0x180` (8 ports) |
| IRQ | `7` |
| DMA channel | `3` |
| Data rate | 1 Mbps (QIC-3020) |

IRQ 6 and DMA 2 belong to the motherboard floppy controller, so they're deliberately avoided. Make sure nothing else in the machine uses IRQ 7 (for example a parallel port) or DMA 3 (for example a sound card).

To change them, edit `fc20_port`, `fc20_irq` and `fc20_dma` near the top of the FC-20 block in `0X15A08.C`. The FC-20 supports IRQ 3-7 or 9 and DMA 1-3.

## Problem 2: NT rejects the tape

After the card worked, formatting or erasing a tape failed with "Unmapped error value returned from device \Device\Tape0" (a status of `c0000014`, unrecognized media). A debug build and a serial kernel debugger showed why: the drive and the card were fine, and the driver was failing with `ERR_UNKNOWN_FORMAT_CODE`.

The tape header check only accepted two format codes, but the drive reported a flexible-length QIC-3020 tape (`QICFLX_FORMAT`). The fix in `INIT.C` is to accept that code too:

```c
if ((hdr->FormatCode != QIC_FORMAT) &&
    (hdr->FormatCode != QICEST_FORMAT) &&
    (hdr->FormatCode != QICFLX_FORMAT)) {
    return ERROR_ENCODE(ERR_UNKNOWN_FORMAT_CODE, FCT_ID, 1);
}
```

## Problem 3: backups stop at about 12.5 MB

With the first two fixes in place, the tape format worked, but a backup stopped at about 12.5 MB and the tape rewound. That is roughly where the first tape track ends if the driver assumes 422 segments per track (the fixed `SEG_TTRK_3020` value).

For flexible-format tapes the number of segments per track depends on the tape, so it shouldn't be a fixed number. The fix in `IOCTL.C` reads the value from the tape header and tells the drive:

```c
//
// Update segments per track in q117i for flexible-format (QIC-3010/3020) tapes
//
if (header->FormatCode == QICFLX_FORMAT) {
    segsPerTrack = header->VendorUnique.correct_name.TrackSeg;

    if (segsPerTrack == 0 && numTracks > 0) {
        segsPerTrack = ((ULONG)header->LastSegment + 1) / numTracks;
    }

    if (segsPerTrack > 0) {
        setParmsReq.x.ioTapeLength.segments_per_track = segsPerTrack;

        stat = q117DoCmd(&setParmsReq, CMD_SET_TAPE_PARMS, NULL, Context);
        if (stat) {
            return stat;
        }
    }
}
```

If the header's track-segment field is zero, the code falls back to the last segment number divided by the number of tracks.

## Building it

1. Install the Windows NT 3.51 DDK and open its build environment.
2. Replace `0X15A08.C`, `INIT.C` and `IOCTL.C` in the `q117` source tree (`SRC\STORAGE\TAPE\QIC117\`) with the files from this repo.
3. Rebuild with the DDK `build` tool. I used Visual C++ 2.0.

## Installing it

1. Back up your existing `q117.sys`.
2. Copy the new `q117.sys` to `<windir>\system32\drivers` (for example `C:\WINNT35\system32\drivers`).
3. Make sure the FC-20 is installed at the settings above, then restart and start the tape driver.

## Debugging tips

If something goes wrong, a checked (debug) build of the driver prints detailed messages through the kernel debugger:

1. Build the driver in the DDK's checked build environment.
2. Set `kdi_debug_level` to a mask of the `QIC117*` debug flags (for example `0x3E3F` for most of them). It defaults to 0, which prints nothing.
3. Add `/DEBUG /DEBUGPORT=COM1 /BAUDRATE=19200` to a boot entry in `boot.ini` and connect a null-modem cable to a second PC running the kernel debugger.

The log shows the detected drive type, tape type and data rate, and the exact driver error behind any failure.

## Credits and license

The original driver source is copyright 1993-94 Colorado Memory Systems, Inc., distributed with the Microsoft Windows NT 3.51 DDK. This repo contains modified files for hobbyist and preservation purposes. I don't claim ownership of the original code, and I haven't checked what redistribution terms apply to it.
