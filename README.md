<p align="center">
  <img src="docs/brand/readme-mark.png" width="144" alt="ReFiX1 pixel icon">
</p>

<h1 align="center">ReFiX1</h1>

<p align="center">
  <strong>Native Windows USB imaging and integrity verification.</strong><br>
  Khoding Technologies · South Africa
</p>

<p align="center">
  <a href="https://github.com/khodingtech/ReFiX1/releases/tag/v0.4"><img src="https://img.shields.io/badge/Version-0.4%20preview-629a15?style=flat-square" alt="Version: 0.4 preview"></a>
  <a href="#requirements"><img src="https://img.shields.io/badge/Windows-x64-56a3d9?style=flat-square" alt="Windows: x64"></a>
  <a href="#build-and-verification"><img src="https://img.shields.io/badge/Native-C-7e9a37?style=flat-square" alt="Native: C"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-2ea44f?style=flat-square" alt="License: MIT"></a>
</p>

<p align="center">
  <a href="https://github.com/khodingtech/ReFiX1/actions/workflows/windows.yml"><img src="https://github.com/khodingtech/ReFiX1/actions/workflows/windows.yml/badge.svg?branch=main" alt="Windows x64 CI"></a>
</p>

<p align="center">
  <a href="https://github.com/khodingtech/ReFiX1/releases/tag/v0.4"><strong>Download preview</strong></a> ·
  <a href="#usage">Usage</a> ·
  <a href="#requirements">Requirements</a> ·
  <a href="#windows-ci">Windows CI</a> ·
  <a href="LICENSE">License</a>
</p>

A portable USB imaging utility for Windows x64, written in C with a native Win32 interface.

**Experimental and unsigned. Raw writes, formatting and memory tests erase the selected disk.**
Use a spare USB drive. Windows device access, real WIM splitting and firmware boot
still need validation. [Download v0.4 for Windows x64](https://github.com/khodingtech/ReFiX1/releases/tag/v0.4).

![Pixel Mode layout illustration](layout.png)

## What's new

- Windows installer mode attempts to split oversized install.wim files before USB confirmation.
- Checksums show an ISO9660 volume label and a suggested workflow for recognized labels.
  Treat labels as hints. They cannot establish authenticity, OS version or bootability.
- Transfer phases display average throughput and estimated time remaining for that phase.
  Installer throughput counts both copy and readback. Splitting has no ETA.
- **LOG** opens a timestamped session history between operations. Select text and copy
  with Ctrl+C. The log stays in memory and drops older entries when full.
- Drive checks exclude the physical Windows disk and monitor the target during I/O.
  If a drive is lost, wait for the operation to stop, reconnect, refresh and start over.
  An interrupted write can leave unusable media. Never swap devices during an operation.

## Requirements

Native C utility for Windows 10/11 x64. Uses Windows system DLLs and requires
administrator access. Unsigned experimental build. No Windows hardware or boot
validation has been performed. Use only a spare USB drive with disposable data.
Disconnect other external storage first. Never unplug a drive during a write.

## Usage

1. Run ReFiX1.exe. Choose Browse and select a local, uncompressed disk image
   stored away from the target. Use Checksums without selecting a USB drive.
   Paste an optional publisher hash as plain hexadecimal without spaces.
   Prefer SHA-256 or SHA-512. MD5 and SHA-1 are for legacy comparisons only.
2. Insert a spare USB drive, press Refresh and explicitly select it by letter,
   physical disk number and capacity. Verify all three before confirming Start.
3. Raw mode copies an image including its partition table and boot code, then
   compares the written bytes. An expected hash mismatch stops the write.
   Only use images documented by their publisher as USB-writable. Header
   detection is heuristic and doesn't prove bootability. Standard Windows
   installer ISOs need the dedicated Windows ISO mode below.
4. MBR and GPT quick format create a blank FAT32 partition, ignoring any image.
   The optional two-pass memory test overwrites the whole drive before MBR
   formatting and stops on the first failure. Quick format does not securely
   erase data. Cancellation or errors after writing can leave unusable media.
5. Wait for completion and safely eject. Reconnect to refresh the partition
   layout. Windows may prompt to format Linux media. Decline that prompt.

Only removable USB devices with a reported serial, drive letter, readable
volume, one partition and 512-byte logical sectors are eligible. Disk zero
and the Windows drive are excluded. Formatting supports 128 MiB to 256 GiB.
Multi-partition media created by raw writing may disappear from this list.

## Scope

No generic ISO extraction, Windows installer customization, Windows To Go, persistence,
downloads, added bootloaders, UEFI:NTFS, filesystem formats besides FAT32,
or automatic repair. Raw mode preserves boot support supplied by the image.

## Build and verification

On Linux with Make, a host C compiler and Zig 0.13.0 on PATH, run
`make test` then `make`. In the prepared cloud workspace use
`make ZIG=/workspace/.refix-tools/ziglang/zig`. Tests use disposable regular
files and memory. They cover classification, copy/readback, corruption,
size rejection and MBR/GPT generation. They do not exercise Windows APIs.

Before real use, test on an isolated Windows system. Check a known image hash
and a deliberate mismatch. Verify declining confirmation leaves a test drive
unchanged. On disposable hardware check both formats in Disk Management,
copy and reopen a file after reconnecting, then test a known hybrid image
and boot it on compatible hardware. Stop on any unexpected device selection.

## Pixel Mode

The generated bitmap resources and icon are included for builds. Run
`python3 artwork.py` with Pillow to regenerate them. The optional
`--preview` flag uses DejaVu Sans Mono on Linux to illustrate layout.png.
This illustration approximates Windows controls and fonts. The fixed client
area is 704 by 632 logical pixels. Use a display with enough space for the
title bar and system taskbar. Select image writing mode for checksum tools.

## Windows ISO mode (experimental)

Use a trusted local Windows 10 or 11 x64 installer ISO. Verify its SHA-256
against the publisher. Eject any existing mount of that ISO first. Start
with an empty FAT32 USB. If necessary, back it up and use a separate quick
format operation, which erases the disk. Reconnect and refresh after formatting.

1. Select Windows ISO / x64 UEFI + verify. Select the USB and browse for the ISO.
2. Press Start. Windows mounts the ISO read-only. ReFiX1 checks available space,
   file sizes, setup.exe, EFI/BOOT/BOOTX64.EFI, sources/boot.wim and the first
   installation payload (install.wim, install.esd or install.swm). Presence
   checks cannot validate the contents or completeness of split images.
3. Confirm the file count and target. Files are created without replacement
   and compared with their sources. Cancellation leaves partial files behind.
4. Eject the drive safely and test it on compatible x64 UEFI hardware.

### Large Windows images

For sources/install.wim at or above 4 GiB, ReFiX1 uses the system copy of
wimgapi.dll to request 3,600 MiB parts. The fixed drive containing the Windows
temporary directory needs at least the WIM size plus 512 MiB of free space.
Splitting takes place before the USB write prompt. Cancellation may wait for
the Windows call to return. ReFiX1 checks generated part numbering, set IDs,
sizes and target capacity, then copies and compares the parts. These checks
do not prove that Windows Setup can apply the image. Check LOG for cleanup
warnings after failures. Existing SWM files are copied as supplied.

Other files including install.esd must fit FAT32 individually. If splitting
fails, try trusted media with smaller files or an already split image.

No legacy BIOS boot code is installed. The ISO must provide its own EFI loader.
Windows Virtual Disk API mounting, drive discovery, file creation on USB and
firmware boot require live testing. The host tests cover planning and stream I/O.


## Windows CI

The Windows workflow compiles the GUI and runs both portable suites plus
a Windows-only integration test. The test captures synthetic files with DISM
and asks the Windows imaging API to split the resulting WIM with an 8 MiB
test threshold. It never selects a USB device. The application does not call
DISM. A successful workflow still needs separate hardware and boot testing.

## License

[MIT](LICENSE)

<!-- KHODING-CORPORATE-FOOTER:BEGIN -->
---

<p align="center">
  <a href="https://github.com/khodingtech"><img src="docs/brand/khoding-technologies.webp" width="320" alt="Khoding Technologies official corporate logo"></a>
</p>

<p align="center">
  <strong>Khoding Technologies</strong><br>
  South Africa
</p>

<p align="center">
  <strong>Contact &amp; enquiries</strong><br>
  <a href="mailto:khodingtechnologies@outlook.com">khodingtechnologies@outlook.com</a><br>
  <a href="tel:+27680813261">Call +27 68 081 3261</a> · <a href="https://wa.me/27680813261">WhatsApp</a><br>
  <a href="https://github.com/khodingtech">@khodingtech on GitHub</a><br>
  <a href="https://github.com/khodingtech?tab=repositories">Product portfolio</a> · <a href="LICENSE">MIT License</a>
</p>

<p align="center"><sub>Corporate identity: Khoding Technologies. The project is governed by its linked license; third-party materials retain their respective terms.</sub></p>
<!-- KHODING-CORPORATE-FOOTER:END -->
