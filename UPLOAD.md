# Uploading HA Client to a Tactility device over USB

This document describes how to take the artifact produced by
[`BUILD.md`](./BUILD.md) — `build/HaClient.app.elf` — and install it on a
Tactility OS device that is connected to your computer over USB.

> **Important up front.** Tactility OS does *not* expose a serial command-line
> protocol for installing user apps. Apps are installed by placing a `.app`
> bundle (a USTAR tar archive) onto the device's filesystem and then opening
> it with the on-device **Files** app. The "USB" part of this process is
> simply how the file gets onto the device — Tactility ships a built-in **USB
> Mass Storage** mode for exactly this. If your device has no USB MSC support
> and no SD card slot, the only over-the-wire option is the Wi-Fi-based
> [`tactility.py install`](https://github.com/TactilityProject/TactilityApps/blob/master/tactility.py)
> tool, which is *not* covered here.

- [Quick reference](#quick-reference)
- [What "uploading" actually means](#what-uploading-actually-means)
- [Step 1 — Get a `.app` bundle](#step-1--get-a-app-bundle)
  - [Option A: build it (default — `make app` does this for you)](#option-a-build-it-default--make-app-does-this-for-you)
  - [Option B: re-package an existing ELF](#option-b-re-package-an-existing-elf)
- [Step 2 — Get the `.app` onto the device over USB](#step-2--get-the-app-onto-the-device-over-usb)
  - [Method A: USB Mass Storage mode (built into Tactility)](#method-a-usb-mass-storage-mode-built-into-tactility)
  - [Method B: SD card via a USB card reader](#method-b-sd-card-via-a-usb-card-reader)
- [Step 3 — Install on the device](#step-3--install-on-the-device)
- [Step 4 — Verify](#step-4--verify)
- [Updating an already-installed copy](#updating-an-already-installed-copy)
- [Uninstalling](#uninstalling)
- [Troubleshooting](#troubleshooting)
- [Appendix — Where Tactility puts installed apps](#appendix--where-tactility-puts-installed-apps)

## Quick reference

For an ESP32-S3 build:

```bash
# 1. Build (also produces build/HaClient.app — see BUILD.md)
make app

# 2. On the device: open the "USB" settings app and tap
#    "Reboot as USB storage (SD)" or "Reboot as USB storage (Flash)".
#    The device reboots and appears as a removable drive on your computer.

# 3. Copy the .app onto the mounted drive
cp build/HaClient.app /Volumes/TACTILITY/   # macOS example
# or just drag-and-drop in Finder / Explorer

# 4. Eject the drive and reboot the device back into Tactility
#    (power-cycle, or wait for the device to reset itself).

# 5. On the device: open the "Files" app, navigate to HaClient.app,
#    tap it, and confirm "Install?".
```

You should now see **HA Client** appear in the launcher.

## What "uploading" actually means

A Tactility *external app* is distributed as a **`.app` file**, which is just
a USTAR tar archive containing:

```
manifest.properties
elf/<platform>.elf        # e.g. elf/esp32s3.elf — a copy of HaClient.app.elf
[assets/...]              # optional, not used by this project
```

When the on-device **Files** app opens a `.app`, it asks for confirmation,
extracts the tarball into the device's app directory, validates the manifest,
and registers the app so it shows up in the launcher (see
[Appendix](#appendix--where-tactility-puts-installed-apps)).

## Step 1 — Get a `.app` bundle

The build pipeline in [`BUILD.md`](./BUILD.md) produces both files for you:
the loadable ELF *and* the `.app` bundle, ready to copy onto a device.

### Option A: build it (default — `make app` does this for you)

```bash
make app                # ESP32-S3 by default
make app TARGET=esp32   # other SoCs supported by the SDK
```

After this finishes you'll have:

| Path | What it is |
| --- | --- |
| `build/HaClient.app.elf` | The loadable ELF (~24 KB). |
| `build/HaClient.app` | The USTAR tar bundle the device installs from. |

Tactility's on-device extractor uses `minitar`, which only understands USTAR
format with the layout `manifest.properties` at root and `elf/<platform>.elf`
under `elf/`. The build script (`.build/build-in-docker.sh`) takes care of
that layout for you.

### Option B: re-package an existing ELF

If you've already built the ELF and only want to refresh the bundle —
typically after editing `manifest.properties`, or to bundle ELFs for several
SoCs into one `.app` — use:

```bash
make package            # rebuilds build/HaClient.app from build/HaClient.app.elf
make package TARGET=esp32   # tag the inner ELF as elf/esp32.elf instead
```

This runs `tar` directly on the host (no Docker round-trip) and produces an
archive byte-identical to what the in-container build emits.

To bundle ELFs for several SoCs in a single `.app` (one file that installs
on more than one Tactility device family), build for each target first,
then assemble the bundle by hand:

```bash
make app TARGET=esp32s3
mv build/HaClient.app.elf build/HaClient.app.elf.s3
make app TARGET=esp32
mv build/HaClient.app.elf build/HaClient.app.elf.32

rm -rf build/package-intermediate
mkdir -p build/package-intermediate/elf
cp manifest.properties build/package-intermediate/manifest.properties
cp build/HaClient.app.elf.s3 build/package-intermediate/elf/esp32s3.elf
cp build/HaClient.app.elf.32 build/package-intermediate/elf/esp32.elf
# List entries explicitly. Tarring `.` produces `./manifest.properties` etc.,
# and Tactility's installer fails to write through `./` on LittleFS (EINVAL).
( cd build/package-intermediate && tar --format=ustar -cf ../HaClient.app manifest.properties elf )
```

## Step 2 — Get the `.app` onto the device over USB

### Method A: USB Mass Storage mode (built into Tactility)

This is the canonical USB workflow. The device acts as a removable USB drive
while it is in this mode; you copy files onto it like any thumb drive.

1. **Connect** the device to your computer with the same USB cable you'd use
   to charge or flash it. (No drivers required on macOS/Linux. Windows uses
   its built-in USB-MSC class driver.)
2. On the device, open the **Settings** category in the launcher and launch
   the **USB** app.
3. Tap one of:
   - **Reboot as USB storage (SD)** — exposes the SD card. Use this if your
     device has an SD slot with a card inserted; this is the recommended
     destination because it's the same place Tactility prefers to install
     apps to.
   - **Reboot as USB storage (Flash)** — exposes the device's internal
     `/data` partition. Use this if there is no SD card.

   If neither button is shown, the device's hardware/driver does not
   support USB MSC and you'll need [Method B](#method-b-sd-card-via-a-usb-card-reader)
   or the Wi-Fi-based `tactility.py install` workflow instead.

4. The device reboots and your computer mounts a new removable drive (named
   something like `TACTILITY` or with a vendor-specific label, depending on
   firmware version).
5. **Copy `build/HaClient.app` onto the drive.** You can drop it in the root
   of the drive or in any subdirectory you can later reach from the on-device
   **Files** app — Tactility doesn't care where the `.app` file lives at
   install time, only that you can navigate to it.
6. **Eject the drive** from your operating system before disconnecting:
   - macOS: drag the drive to the Trash, or `diskutil eject /Volumes/TACTILITY`
   - Linux: `udisksctl unmount -b /dev/sdX1` (or just `eject`)
   - Windows: "Safely Remove Hardware" in the system tray
7. **Reboot the device back into Tactility.** Power-cycle it (toggle the
   power button or yank-and-reinsert the USB cable, depending on the device).
   On the next boot it'll come up in the normal Tactility launcher.

### Method B: SD card via a USB card reader

If your device has an SD slot, the simplest fully-offline path is:

1. Power the device off and remove the SD card.
2. Insert the card into a USB SD-card reader on your computer.
3. Copy `build/HaClient.app` onto the card (root, or any folder the device's
   Files app can reach).
4. Eject the card from your operating system.
5. Reinsert the card into the device and power it on.

This bypasses USB MSC entirely and is useful if Method A doesn't work on your
device or if the device is bricked / can't reach the launcher.

## Step 3 — Install on the device

Once the `.app` file is somewhere reachable on the device's storage:

1. Open the **Files** app from the launcher.
2. Navigate to the location where you dropped `HaClient.app`. If you used
   USB MSC with the SD card option, the file is under `/sdcard/...`. If you
   used the Flash option, it's under `/data/...`.
3. Tap the `HaClient.app` entry. Tactility recognises the `.app` extension
   and presents a confirmation dialog: **"Do you want to install
   `HaClient.app`?"**.
4. Choose **Yes**.

Internally, Tactility:

- Untars the bundle into `<root>/app/<temp>/`.
- Reads `manifest.properties` to learn the app's `id` (`one.tactility.haclient`).
- Renames the directory to `<root>/app/one.tactility.haclient/`.
- Adds the manifest to the in-memory app registry, which makes the app
  immediately appear in the launcher (no reboot required).

`<root>` is `/sdcard` if an SD card is mounted, otherwise `/data` —
see the [Appendix](#appendix--where-tactility-puts-installed-apps) for
details.

## Step 4 — Verify

- Return to the launcher. **HA Client** should now be visible alongside the
  built-in apps. Launch it.
- The first run will show empty configuration; tap the gear / settings icon
  in the toolbar, enter your Home Assistant URL and long-lived access token,
  and save. The app will then start polling the entities listed in
  `sensors.yaml` (see the [README](./README.md) for the YAML format).

If the app crashes or fails to start:

- Check the serial console (USB CDC at 115200 baud, exposed by Tactility for
  logging). Tactility logs every install step under tag `App` and every
  loader error under tag `elf_loader`. A common cause is an ELF built
  against a different ESP-IDF major version than the running firmware — see
  [`BUILD.md` § ESP-IDF version note](./BUILD.md#prerequisites).

## Updating an already-installed copy

Re-installing simply overwrites the previous installation: Tactility
deletes the existing `<root>/app/one.tactility.haclient/` directory and
extracts the new bundle in its place. There is no need to uninstall first.

If the new version was built with the same `[app] id` as the old one
(this project keeps `id=one.tactility.haclient` stable across versions),
your saved Home Assistant URL/token in `Preferences` are preserved across
updates because they live under `<root>/user/app/one.tactility.haclient/`,
which the install path doesn't touch.

## Uninstalling

From the launcher: long-press the **HA Client** tile (the exact gesture
varies slightly between Tactility releases — on v0.6 it's a long-press in
the launcher, on later builds there's an "Apps" settings screen) and choose
**Uninstall**.

Equivalently, in the Files app you can delete
`<root>/app/one.tactility.haclient/` directly.

## Troubleshooting

**The "USB" app doesn't have any "Reboot as USB storage" buttons.**
The device's HAL doesn't expose either `canRebootIntoMassStorageSdmmc()` or
`canRebootIntoMassStorageFlash()`. Two reasons this can happen: (1) the
device variant has no USB-OTG-capable USB port, or (2) the firmware was
built without TinyUSB support. Use [Method B](#method-b-sd-card-via-a-usb-card-reader)
in that case.

**The drive shows up but I can't write to it / I get a "read-only" error.**
USB MSC mode bind-mounts the same partition Tactility itself uses, so on
some hosts macOS in particular will mount it read-only the first time. Try
unmounting and remounting, or use Disk Utility / `diskutil mount`. If the
underlying filesystem is FAT and was last mounted unsafely, run `fsck` on
the device's storage from the device side (power-cycle clears most issues).

**Files app says "Opening files of this type is not supported".**
The file extension on the device isn't exactly `.app`. Some hosts append a
hidden extension when you copy files (e.g. macOS may add `.dms` to unknown
archives), and some Windows configurations hide extensions. Re-name the
file to exactly `HaClient.app` on the device (or before copying) and try
again.

**Install fails with "Manifest not found".**
The `.app` archive was created with the wrong layout. The tarball must
contain `manifest.properties` and `elf/<platform>.elf` *at the root*, not
nested inside a top-level directory. If you used `make app` or `make
package`, this layout is enforced for you; if you assembled the bundle by
hand, re-run the `tar` step from *inside* `build/package-intermediate/`
so the archive entries are relative.

**Install logs `Failed to write data to /data/app/HaClient.app/./manifest.properties: Invalid argument`.**
The tarball has entries prefixed with `./` (e.g. `./manifest.properties`
instead of `manifest.properties`). Tactility's installer concatenates the
entry path onto the destination directory without normalising path
components, so the resulting path contains `/./` and LittleFS rejects it
with `EINVAL`. This happens when `tar` is invoked with `.` as the source
path (`tar -cf foo.tar .`). The fix is to list the top-level entries
explicitly: `tar -cf foo.tar manifest.properties elf`. Both `make app` and
`make package` already do this, so just rebuild the bundle if you hit it.
Verify with `tar -tvf build/HaClient.app` — entries should look like
`manifest.properties` and `elf/<platform>.elf`, with no leading `./`.

**Install succeeds but the app crashes immediately on launch.**
Almost always an ESP-IDF / SDK version mismatch. The ELF inside the `.app`
must be built against the same ESP-IDF major version (currently v5.5) as
the firmware running on the device. See
[`BUILD.md`](./BUILD.md#prerequisites). You can check the firmware version
by opening **Settings → About** on the device and comparing it against the
TactilitySDK release used at build time.

**The app appears but the launcher shows it greyed out.**
The device's SoC isn't listed in `manifest.properties` `[target] platforms`,
or the bundled `elf/<platform>.elf` doesn't match the device. Confirm the
device's SoC (e.g. `esp32s3` for the LilyGO T-Deck) and rebuild and
re-package for that platform.

## Appendix — Where Tactility puts installed apps

From `Tactility/Source/Paths.cpp`:

```
SystemRoot     = /sdcard          (if an SD card filesystem is mounted)
                 /data            (otherwise — internal flash partition)

App install dir = <SystemRoot>/app
App user dir    = <SystemRoot>/user/app/<appId>
```

So after a successful install, this project lives at:

| Path | Contents |
| --- | --- |
| `<SystemRoot>/app/one.tactility.haclient/manifest.properties` | A copy of `manifest.properties` from the `.app` tarball. |
| `<SystemRoot>/app/one.tactility.haclient/elf/<platform>.elf` | The loadable ELF that Tactility's elf_loader maps and runs. |
| `<SystemRoot>/user/app/one.tactility.haclient/` | Per-app persistent state — this is where Tactility's `Preferences` API stores the Home Assistant URL and token. |

You can confirm a successful install with the **Files** app on the device,
or by mounting the storage again via USB MSC and inspecting it from the
host computer.
