# Android 8.1 for the Palm/HP Pre 3

LineageOS 15.1 (Android 8.1) running from the internal storage of the HP Pre 3, on a Linux 4.9 kernel and the free Mesa graphics driver. The phone shipped with webOS 2.2.4 and a Linux 2.6.32 kernel.

> **Status: work in progress.** The system runs on one phone every day. Install, backup and restore scripts exist and have been tested on that one phone; see [INSTALL.md](INSTALL.md). Do not use them on a phone whose data you have not backed up.

## Screenshots

Taken on the phone itself. The status bar shows fixed demo values (12:00, Wi-Fi, full battery).

| Home screen | Apps | Phone status | Kernel |
|---|---|---|---|
| <img src="docs/screens/home.png" width="200" alt="Android 8.1 home screen on the Pre 3"> | <img src="docs/screens/apps.png" width="200" alt="App drawer"> | <img src="docs/screens/about.png" width="200" alt="Settings: model Pre 3, Android 8.1.0, LineageOS 15.1"> | <img src="docs/screens/kernel.png" width="200" alt="Settings: kernel 4.9.337-rib"> |

| Browser | Scrolling a web page | Scrolling settings | Calculator |
|---|---|---|---|
| <img src="docs/screens/browser.png" width="200" alt="Browser showing the Wikipedia article about the HP Pre 3"> | <img src="docs/screens/browser-scroll.gif" width="200" alt="Scrolling the Wikipedia article in the browser"> | <img src="docs/screens/settings-scroll.gif" width="200" alt="Scrolling through Settings"> | <img src="docs/screens/calculator.gif" width="200" alt="Opening the calculator from the app drawer and computing 12×3"> |

The recordings have 10 to 15 frames per second at half resolution, so they look less smooth than the phone itself. The browser scrolls more slowly than the rest of the system. They were made with [tools/rib-fbrec.c](tools/rib-fbrec.c), which reads the screen directly because the port has no video encoder for Android's `screenrecord`.

## What works

| Area | State |
|---|---|
| Boot | Android 8.1 boots from internal storage without a computer. After three unfinished starts the phone goes back to the bootloader, from where the installer or the restore can run again. |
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

To install, follow [INSTALL.md](INSTALL.md): `tools/pre3-backup`, then `tools/pre3-install`, and `tools/pre3-restore` to go back to webOS. During development `tools/rib-try34` starts and updates the system step by step, as described in `PRE3.md`.

## Backups and webOS

Back up the phone before you change anything. `tools/pre3-backup` stores the apps, their state, `/boot` and a raw image of the internal storage in `backups/`. These files can contain credentials, personal data and device keys: never publish them. `tools/pre3-restore` writes webOS back from that backup, with your apps and settings. A webOS Doctor can restore the factory system, but not your apps and settings.

## Not included

Some files are not in this repository and never will be:
- the proprietary Adreno driver
- Palm's touchscreen plugin
- the Wi-Fi firmware
- webOS system files
- backups

The Android package holds empty files in their places. The installer takes the real ones from HP's webOS Doctor, which each user downloads, and the Wi-Fi calibration from the user's own phone (`tools/pre3vendor.py`, `tools/rib81/vendor.list`).

## License

GPL-2.0, see `LICENSE`. Patches against other projects keep the license of those projects. For Mesa this is MIT.

## Earlier attempt

The repository started as an experiment for the HP TouchPad (tenderloin). That attempt got no further than a Linux 3.4 kernel build. Its tools (`tools/fetch`, `tools/kernel`, `sources.lock`) are still here.
