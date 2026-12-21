# Installing Android 8.1 on the HP Pre 3

This guide installs LineageOS 15.1 (Android 8.1) with a Linux 4.9 kernel on an HP Pre 3. It also covers the way back to webOS. It explains every step and what happens on the phone, so you can judge each step before you run it.

> **Read this first.**
> - The install, the restore and the backup have been run on **one** phone, a WR (Nova-WR-Mantaray) Pre 3 with webOS 2.2.4, from a Mac. Other variants and Linux hosts are untested.
> - The scripts refuse any phone whose partition layout differs from the one they know. That protects other variants, but it also means they will not work on those variants yet.
> - You need some comfort with a terminal, Docker and a USB cable. There is no graphical installer.
> - Everything here is at your own risk. Your backup is what lets you go back.

## Contents

1. [What changes on the phone](#1-what-changes-on-the-phone)
2. [How it works](#2-how-it-works)
3. [What you need](#3-what-you-need)
4. [Preparing the computer](#4-preparing-the-computer)
5. [Step 1: back up the phone](#5-step-1-back-up-the-phone)
6. [Step 2: install Android](#6-step-2-install-android)
7. [Going back to webOS](#7-going-back-to-webos)
8. [Installing again](#8-installing-again)
9. [When something goes wrong](#9-when-something-goes-wrong)
10. [Privacy: what must never be shared](#10-privacy-what-must-never-be-shared)
11. [Questions](#11-questions)

## 1. What changes on the phone

| Part of the phone | What happens |
|---|---|
| webOS itself, its apps and settings | **Stay as they are.** The installer does not touch them. |
| The "USB drive" of webOS (the `media` volume, about 5.5 GB) | **Is replaced** by Android: its system, its data and a few bookkeeping blocks. Everything on the USB drive is gone. |
| `/boot` (the small partition with the kernels) | Gets the Android kernel, and the start link points to it. webOS's own kernel stays. |
| Bootloader (bootie), partition table, modem, LVM metadata, device identity | **Never written.** The scripts refuse to, and so does the kernel they use while writing (see below). |

After the install the phone starts Android by itself, without a computer. webOS is still there underneath but does not start any more. `tools/pre3-restore` brings it back from your backup.

## 2. How it works

### The storage of the Pre 3

The internal storage has 15,515,648 sectors of 512 bytes (7.4 GB). The parts that matter here:

| Part | Where | Used by |
|---|---|---|
| bootie | partition 12 | Palm's bootloader. Starts the kernel that `/boot/uImage` points to. Can also take a kernel over USB into RAM. |
| `/boot` | partition 14, ext3, 32 MB | The kernels. |
| LVM | partition 15 | webOS's volumes: root, var, update, log, swap and `media`. |
| `media` | inside the LVM, 5,536 MB | The USB drive under webOS. Android uses it from the installer on. |

Android splits the `media` volume into three parts: a block with a start counter and a mark, then a 5 GB ext3 file system labelled `ribdata`. That file system holds everything of Android in the folder `android81`:

| Path | Contents |
|---|---|
| `android81/system.img` | The Android system (an ext4 image, about 670 MB). The kernel maps its blocks directly as a disk, so it must not have holes. |
| `android81/system.sha` | Checksum of the package it came from. |
| `android81/data`, `android81/cache` | Android's data. Empty after an install. |
| `android81/vendor` | Palm's files and the Wi-Fi calibration of this phone, gathered on your computer (see below). |

### How the phone starts

1. bootie starts the kernel `/boot/uImage`. After the install that is a link to `uImage-rib81`, the Linux 4.9 kernel.
2. A small program inside that kernel finds the data area, checks that the phone's layout is the one it knows, counts the start, maps `system.img`, lays the files from `android81/vendor` over the empty files of the system, and starts Android.
3. When Android has started completely, it resets the counter.
4. **Fallback:** after three starts that did not finish, the kernel sends the phone back to bootie instead of trying again. From there the installer or the restore can run again.

### How the scripts write to the phone

The scripts never write from webOS or Android. Each time they:

1. bring the phone into bootie (from webOS through developer mode, from Android over USB);
2. send a **setup image** to bootie: a Linux 4.9 kernel with a tiny program, started from RAM. Nothing on the phone changes by starting it;
3. ask it for the phone's partition table, bootie and LVM metadata and compare them with your backup. On any difference they stop before writing anything;
4. tell its kernel which area may be written. The kernel refuses every write outside `/boot` and that one area;
5. compare the phone with the target in blocks of 1 MiB and send only blocks that differ. Every written block is read back and compared;
6. compare everything once more and restart the phone.

If anything stops half-way, start the same script again. It goes on from what is on the phone.

### Palm's files

Some files that Android needs on the Pre 3 belong to Palm/HP and may not be published:

- the touchscreen libraries and their configuration,
- the firmware of the graphics core and the Wi-Fi chip,
- the keyboard layout (built from Palm's keymap for the German QWERTZ keyboard),
- Palm's C library and loader, which the touchscreen libraries need.

The published Android package holds empty files at their places (list: `tools/rib81/vendor.list`). The installer takes the real ones from **HP's webOS Doctor for the Pre 3**, which you download yourself, and writes them into `android81/vendor`. The kernel lays them over the empty files at every start.

The **Wi-Fi calibration** is different for every phone. webOS computes it at each start from values stored in the phone. The installer reads it from the running webOS just before it restarts the phone, so start the installer from webOS with developer mode on. Without it, the installer falls back to Palm's generic calibration. Wi-Fi then still works, maybe with a weaker signal. The installer replaces the Wi-Fi address in the calibration with a random private one, so the phone's own address never leaves it.

## 3. What you need

- **An HP Pre 3 (WR, Nova-WR-Mantaray) with webOS 2.2.4**, charged to at least half. Keep it on USB power during the whole process.
- **A USB cable** that carries data.
- **A computer** with macOS (tested) or Linux (untested), with:
  - Python 3.11 or newer,
  - Docker (Docker Desktop on macOS),
  - Git,
  - about 20 GB of free space (backup 7.4 GB, Doctor, work files).
- **HP's webOS Doctor 2.2.4 for the Pre 3**, `webosdoctorp224mantawr.jar`, SHA-1 `e510e6958e9e270adc814d133e7eeee371b7f980`. `tools/pre3-doctor` downloads it from the Internet Archive and checks it.
- **The release files** from the GitHub release: the Android package (`payload`), the installed kernel (`Pre3-49-internal.uImage`) and the setup image (`Pre3-49-setup.uImage`). You can also build them yourself, see `README.md`.

## 4. Preparing the computer

All commands run in the folder of this repository.

### novacom

The scripts talk to webOS and to bootie with HP's `novacom`, rebuilt from the open source code in [webOS-SDK-Redux](https://github.com/webOSArchive/webOS-SDK-Redux).

```sh
tools/fetch sources.lock                       # fetches only the novacom sources from the SDK
(cd sources/sdk/novacom && ./build.sh)         # the client: sources/sdk/novacom/build-novacom/novacom
tools/usb-build                                # macOS: libusb-compat for the daemon (needs Homebrew libusb)
tools/daemon-build                             # the daemon: out/novacomd
```

Start the daemon in its own terminal and leave it running while you work with the phone:

```sh
out/novacomd
```

On Linux the daemon needs root or a udev rule for the USB IDs `0830:8052` (webOS) and `0830:8051` (bootie).

### Docker image

```sh
docker build -t webos-android:kernel - < Dockerfile
docker build -t webos-android:pre3 - < Dockerfile.pre3
```

The installer uses this image to unpack the package and to build the file systems (`mke2fs`, `debugfs`, `e2fsck`). Docker never gets network access in these steps.

### The webOS Doctor

```sh
tools/pre3-doctor                              # -> backups/recovery/webosdoctorp224mantawr.jar
```

### Developer mode in webOS

The scripts need it to reach webOS over USB. On the phone, type `webos20090606` into Just Type, open **Developer Mode**, switch it on and restart the phone. Then check that the computer sees the phone:

```sh
sources/sdk/novacom/build-novacom/novacom -l   # one line ending in "usb mantaray-linux"
```

## 5. Step 1: back up the phone

```sh
tools/pre3-backup
```

This reads, from the running webOS, into a new folder `backups/pre3-YYYYMMDD-HHMMSS`:

| File | Contents |
|---|---|
| `mmcblk0.img` | The whole internal storage, sector by sector (7.4 GB). This is what the restore writes back. |
| `apps.tar`, `state.tar`, `boot.tar` | Apps, their data and settings, `/boot` and the modules, as separate archives for a closer look. |
| `device.txt` | Model, partition table and volumes. |
| `SHA256SUMS` | Checksums. The install and the restore check the backup against them. |

The storage image alone is 7.4 GB over USB, so plan for a good while. The phone keeps running webOS; nothing on it changes.

Keep the backup safe and private, see [section 10](#10-privacy-what-must-never-be-shared). Without it there is no way back to your webOS with your apps and settings. The webOS Doctor only brings back an empty factory webOS.

## 6. Step 2: install Android

Copy anything you still need from the webOS USB drive. Then, with webOS running and developer mode on:

```sh
tools/pre3-install backups/pre3-YYYYMMDD-HHMMSS \
    --package PATH/payload \
    --kernel PATH/Pre3-49-internal.uImage \
    --image PATH/Pre3-49-setup.uImage
```

Without `--package`, `--kernel` and `--image` the installer takes the files of your own build in `out/pre3/`. Without `--doctor` it looks for the Doctor in `backups/recovery/`.

What you will see:

1. `building the data area`: unpacks the package, gathers Palm's files from the Doctor, reads the Wi-Fi calibration from webOS and builds Android's file system on the computer. A few minutes, the first time longer.
2. The installer asks you to type `INSTALL`. Nothing has been written up to here.
3. `restarting into bootie`: the phone restarts into the bootloader, the screen shows the USB symbol.
4. `starting the setup image`, `the phone matches the backup`.
5. `data area: ... MiB to write`, then `/boot: ... MiB to write`, with progress lines. USB writes run at about 2.5 MiB/s, so a first install takes about 20 to 25 minutes.
6. `Android 8.1 is installed`. The phone restarts into Android. The first start takes a few minutes while Android prepares its apps.

Then set up Android: language, Wi-Fi, and so on. The keyboard is the built-in German layout. The orange key gives digits and symbols, orange with A, O, U and S gives ä, ö, ü and ß.

**Good to know:**
- Root access over USB is still on in this build, for development. Anyone with your phone and a cable can read its data.
- Telephony, mobile data, Bluetooth, headphones and camera video do not work yet. See `README.md` for the state of each part.

## 7. Going back to webOS

```sh
tools/pre3-restore backups/pre3-YYYYMMDD-HHMMSS --image PATH/Pre3-49-setup.uImage
```

This writes `/boot` and the `media` volume back exactly as they are in the backup, after the same checks as the installer. It works from Android, from webOS and from bootie. Only blocks that differ are sent. After an Android install that is about 2.2 GB, which takes about 30 to 35 minutes. Then the phone starts webOS as it was when you made the backup.

To see what a restore would do without writing anything:

```sh
tools/pre3-restore backups/pre3-YYYYMMDD-HHMMSS --check
```

It compares the phone with the backup, measures the USB speed, estimates the time, and restarts the phone into what it was running.

Developer mode in webOS is as it was in the backup. If you made the backup before switching it on, it is off again.

## 8. Installing again

`tools/pre3-install` can run again at any time, from Android too. It replaces Android **and all its data** with a fresh install. Only what differs is written, so a second install is quicker.

If you run it from Android, webOS is not running and cannot give the Wi-Fi calibration. The installer then keeps the calibration it gathered the last time on this computer (`out/pre3/install/vendor`). On a new computer pass a saved copy with `--board FILE`, or restore webOS first.

## 9. When something goes wrong

| What you see | What to do |
|---|---|
| A script stops with an error before `Type INSTALL` / `RESTORE` | Nothing was written. Read the message: usually the phone is not visible over USB, developer mode is off, or the backup does not match this phone. |
| A script stops while writing | Start it again. It compares and goes on. If the phone still runs the setup image, the script sends it back to bootie first. |
| `Expected one Pre 3 running webOS`, or the phone is not seen | Is `out/novacomd` running? Is developer mode on? Unplug and plug in the cable. |
| The phone hangs, or does not answer over USB | Restart it into bootie by hand: hold the power button and the ringer switch until it restarts, then hold **volume up** while it starts, until the USB symbol shows. Then run the install or the restore again. |
| Android does not start and the phone ends up in bootie | That is the fallback after three failed starts. Run the install again, or the restore. |
| The phone shows the USB symbol and stays there | It is in bootie and waits for a computer. Run the install or the restore. |
| Nothing else helps | HP's webOS Doctor (`java -jar webosdoctorp224mantawr.jar`) reinstalls webOS from scratch and works from bootie. Your apps and settings are lost then, but `apps.tar` and `state.tar` in your backup still hold them. |

When you report a problem, describe what you saw and paste the script's output. **Remove** the long hex value after `nduid=` first: it identifies your phone. Never attach backups or kernel logs as they are.

## 10. Privacy: what must never be shared

- **Your backup** (`backups/`): it contains your accounts, messages, Wi-Fi passwords, the device identity and the keys of your phone.
- **The webOS Doctor and Palm's files** (`backups/recovery/`, `out/pre3/install/vendor`): they belong to HP and may not be redistributed.
- **Kernel logs and `nduid`**: bootie passes the phone's unique ID (`nduid`) to every kernel, and it appears in the logs.

`backups/` and `out/` are excluded from git. Keep it that way.

## 11. Questions

**Why does the installer need my backup?**
It compares the phone with it before writing anything and refuses a phone that differs. The restore needs it to bring webOS back. Writing a phone without a way back is not what these scripts are for.

**Why does it need the webOS Doctor?**
Because Palm's files may not be published. The Doctor is HP's own package of webOS for this phone, and the installer takes the few files Android needs from it.

**Does the installer download anything?**
No. Only `tools/pre3-doctor` downloads the Doctor, and only when you run it.

**Why not the proprietary Adreno graphics driver?**
The free Mesa driver (freedreno) is faster on this phone, and it can be published.

**Can I keep both webOS and Android?**
Not to choose at start. webOS stays on the phone untouched, but only one of them starts. Switching means a restore or an install.

**Where is the Linux 3.4 kernel?**
Android 8.1 also runs on Linux 3.4.113. The installer installs 4.9. A 3.4 variant may follow as its own release.
