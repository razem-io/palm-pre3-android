# Android 8.1 for the Palm/HP Pre 3

LineageOS 15.1 (Android 8.1) running from the internal storage of the HP Pre 3, on a Linux 4.9 kernel and the free Mesa graphics driver. The phone shipped with webOS 2.2.4 and a Linux 2.6.32 kernel.

> **Status: work in progress.** The system runs on one phone every day, but there is no release and no tested one-step installer yet. The tools below are developer tools. Do not use them on a phone whose data you have not backed up.

## What works

| Area | State |
|---|---|
| Boot | Android 8.1 boots from internal storage without a computer. After three unfinished starts the phone falls back to a minimal Android 4.1.2 by itself. |
| Kernel | Android common kernel 4.9.337 with MSM7x30 support ported from Linux 3.16 and the Palm 3.4 drivers. A 3.4.113 kernel stays available as a fallback. |
| Graphics | Mesa 26.3.2 freedreno (Adreno 205) with an own KGSL backend and kernel fences. It draws 60 frames per second, scrolling takes about 11 ms per frame. The proprietary Adreno driver used to need 20 ms. |
| Display, touch, keyboard | All work, including the slider and the keyboard light. |
| Wi-Fi | ath6kl. It connects automatically and shows the signal strength. |
| Sound and microphone | Playback through the speaker. Recording at 44.1 kHz. |
| Sleep | The phone suspends via the modem and wakes up with the power key and with alarms. |
| Battery | Charge level and charging work. |
| Sensors | Accelerometer, compass, light and proximity sensor. The Pre 3 has no gyroscope. |
| Cameras | Rear camera with 5 MP (2592x1944) and autofocus. Front camera with 640x480. Photos only. |
| GPS | The receiver in the modem searches and reports. A position fix outdoors has not been tested yet. |

**Not working yet:**
- Telephony and mobile data
- Bluetooth
- Headphones
- Camera video and flash

**Still open:**
- Battery life over many hours
- Wi-Fi throughput

Root access over USB is still enabled for development.

## Hardware

- **Device:** HP Pre 3, board "rib", tested on a WR (Nova-WR-Mantaray) unit with webOS 2.2.4. Other variants need their own checks first.
- **SoC:** Qualcomm MSM7x30 with a single Scorpion core at 1.4 GHz and an Adreno 205 GPU.
- **Memory:** 512 MB RAM in two banks.
- **Screen:** 480x800.

## Repository layout

| Path | Contents |
|---|---|
| `tools/pre3-backup`, `tools/pre3-audit`, `tools/pre3-rehearse`, `tools/pre3-doctor`, `tools/pre3-match` | Back up the webOS phone and check the backup and the matching webOS Doctor. |
| `tools/rib-kernel34`, `tools/rib34/` | Linux 3.4.113 kernel for the Pre 3. |
| `tools/rib-kernel49`, `tools/rib49/` | Linux 4.9.337 kernel: board file, drivers and patches. Also a QEMU emulator (`emulate.py`) with the memory layout of the Pre 3. |
| `tools/rib81/` | LineageOS 15.1 device tree, build and package scripts. |
| `tools/mesa/` | Mesa KGSL backend (`kgsl.patch`), Android build and GPU test tools. |
| `tools/rib-try34`, `tools/rib-try49` | Start kernels from the bootloader (bootie) out of RAM, install them, and talk to the running system over USB. |
| `PRE3.md` | Detailed developer log in German: measurements, pitfalls and the history of every step. |

Kernel and Android sources are fetched into Docker volumes and into `sources/`. Build output goes to `out/` and backups to `backups/`. All three are excluded from git.

## Building

You need macOS or Linux with Docker, Python 3, Git and libusb, plus about 300 GB of free space for the Android tree. The rough order:

```sh
tools/fetch pre3.lock            # pinned sources
tools/rib-kernel49               # kernel -> out/pre3/k49/
tools/mesa/build-android         # Mesa for Android
tools/rib81/sync                 # LineageOS 15.1 sources (Docker volume rib-a81)
tools/rib81/build systemimage
tools/rib81/pack full            # Android package, about 310 MB
```

Installation currently goes through `tools/rib-try34` from the bootloader, step by step, as described in `PRE3.md`. An English installation guide and a single install script will follow together with the first release. So will scripts to back up and restore webOS.

## Backups and webOS

Back up the phone before you change anything. `tools/pre3-backup` stores the apps, their state, `/boot` and a raw image of the internal storage in `backups/`. These files can contain credentials, personal data and device keys: never publish them. A webOS Doctor can restore the factory system, but not your apps and settings.

## Not included

Some files are not in this repository and never will be:
- the proprietary Adreno driver
- Palm's touchscreen plugin
- the Wi-Fi firmware
- webOS system files
- backups

The build scripts take them from the user's own phone or backup.

## License

GPL-2.0, see `LICENSE`. Patches against other projects keep the license of those projects. For Mesa this is MIT.

## Earlier attempt

The repository started as an experiment for the HP TouchPad (tenderloin). That attempt got no further than a Linux 3.4 kernel build. Its tools (`tools/fetch`, `tools/kernel`, `sources.lock`) are still here.
