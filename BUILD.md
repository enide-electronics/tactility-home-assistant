# Building ha-client-mp

This project is an **external Tactility OS app**. It links against the
prebuilt `TactilitySDK` and produces two artifacts in `build/`:

- `HaClient.app.elf` — the loadable ELF Tactility's elf_loader runs.
- `HaClient.app` — the USTAR-tar bundle the device installs from.

The simplest way to build is inside the official `espressif/idf:release-v5.5`
Docker image — no local ESP-IDF install required. The repo ships a
[`Makefile`](./Makefile) that drives the whole pipeline end-to-end.

- [Prerequisites](#prerequisites)
- [One‑shot build (verified working)](#one-shot-build-verified-working)
- [Make targets](#make-targets)
- [Step‑by‑step](#step-by-step)
- [Supported targets](#supported-targets)
- [Where the build artifact lands](#where-the-build-artifact-lands)
- [What the helper script does](#what-the-helper-script-does)
- [Build‑time quirks worth knowing](#build-time-quirks-worth-knowing)
- [Building with a local ESP‑IDF install](#building-with-a-local-esp-idf-install)
- [Cleaning](#cleaning)

## Prerequisites

- **Docker** (Docker Desktop, Rancher Desktop, OrbStack, or any other
  Docker-compatible runtime). Verify with:

  ```bash
  docker version
  ```

- **~3 GB of disk space** for the ESP‑IDF v5.5 image, plus ~6 MB for the
  TactilitySDK release artifact.
- **Internet access** for the first run (to pull the IDF image and the SDK
  zip). Subsequent builds run entirely offline.

> The TactilitySDK and ESP-IDF versions are pinned together. Tactility v0.6.0
> ships an SDK built against ESP-IDF **v5.5**, so we use
> `espressif/idf:release-v5.5` even though
> [v6.0.1](https://github.com/espressif/esp-idf/releases/tag/v6.0.1) is the
> latest upstream ESP-IDF release. Mixing major versions causes ABI/header
> mismatches at link or load time.

## One‑shot build (verified working)

The recommended path is the included Makefile, which downloads the SDK,
runs the IDF container, and packages the `.app` bundle in one step:

```bash
make app                 # ESP32-S3 by default
make app TARGET=esp32    # for plain ESP32
```

A successful run ends with both artifacts in `build/`:

```
==> External Tactility app artifact produced:
-rwxr-xr-x 1 root root 24380 build/HaClient.app.elf
==> Packaging build/HaClient.app for target esp32s3
==> Installable Tactility app bundle:
-rw-r--r-- 1 root root 30720 build/HaClient.app
```

If you'd rather not use Make, the equivalent raw commands are:

```bash
# 1. Stage the TactilitySDK matching your target SoC under .build/
mkdir -p .build
curl -L \
  https://github.com/TactilityProject/Tactility/releases/download/v0.6.0/TactilitySDK-0.6.0-esp32s3.zip \
  -o /tmp/tsdk.zip
unzip -q /tmp/tsdk.zip -d .build/TactilitySDK

# 2. Pull the ESP-IDF v5.5 image (one-time, ~3 GB)
docker pull espressif/idf:release-v5.5

# 3. Build and package inside the container
docker run --rm \
  -v "$PWD":/workspace \
  -w /workspace \
  espressif/idf:release-v5.5 \
  bash /workspace/.build/build-in-docker.sh esp32s3
```

## Make targets

```text
$ make help
  app          Build inside Docker and produce build/HaClient.app (default)
  elf          Alias for `app`; the build script always packages alongside the ELF
  package      Re-create build/HaClient.app from an existing ELF without Docker
  sdk          Stage the TactilitySDK under .build/ if not already present
  clean        Remove the IDF build tree (forces a full rebuild on next run)
  distclean    clean + remove the staged TactilitySDK
  shell        Open an interactive shell inside the build container at the repo root
  help         List the targets above
```

Useful overrides:

| Variable | Default | Purpose |
| --- | --- | --- |
| `TARGET` | `esp32s3` | ESP32 SoC to build for. Must appear in `manifest.properties` `[target] platforms`. |
| `SDK_VERSION` | `0.6.0` | TactilitySDK release tag. The download URL is built from this. |
| `DOCKER_IMAGE` | `espressif/idf:release-v5.5` | ESP-IDF Docker image. Must match the IDF version the SDK was built against. |
| `DOCKER` | `docker` | Container runtime. Set to `podman` etc. if needed. |

The `make package` target is handy when you've already built and only need
to refresh the bundle (for example, after editing `manifest.properties`):
it re-tars `build/HaClient.app` from the existing `build/HaClient.app.elf`
on the host, without going back into Docker.

## Step‑by‑step

### 1. Stage the TactilitySDK

Pick the SDK release matching the SoC you want to target. The current public
release is **v0.6.0**, with prebuilt SDKs for `esp32` and `esp32s3`:

| Target SoC | SDK URL |
| --- | --- |
| `esp32` | <https://github.com/TactilityProject/Tactility/releases/download/v0.6.0/TactilitySDK-0.6.0-esp32.zip> |
| `esp32s3` | <https://github.com/TactilityProject/Tactility/releases/download/v0.6.0/TactilitySDK-0.6.0-esp32s3.zip> |

Extract the zip to `.build/TactilitySDK/`. The directory should end up
containing `TactilitySDK.cmake`, `idf-version.txt`, and a `Libraries/` folder.

### 2. Pull the ESP‑IDF Docker image

```bash
docker pull espressif/idf:release-v5.5
```

Skip this if you've already pulled it once; the helper command above will
reuse the cached image.

### 3. Run the helper script in the container

```bash
docker run --rm \
  -v "$PWD":/workspace \
  -w /workspace \
  espressif/idf:release-v5.5 \
  bash /workspace/.build/build-in-docker.sh esp32s3
```

The script lives at [`.build/build-in-docker.sh`](./.build/build-in-docker.sh)
and is run inside the container. The container is removed automatically when
the build finishes (`--rm`), but the contents of `build/` and `.build/` on
your host persist.

## Supported targets

| Argument | ESP32 SoC | Notes |
| --- | --- | --- |
| `esp32` | ESP32 (Xtensa LX6) | Use `TactilitySDK-0.6.0-esp32.zip`. |
| `esp32s3` | ESP32‑S3 (Xtensa LX7) | Default. Use `TactilitySDK-0.6.0-esp32s3.zip`. |

`esp32c6` and `esp32p4` are listed in `manifest.properties` because the
upstream SDK is intended to support them, but no public SDK release ships for
those targets at v0.6.0 — you would need to build the SDK from source first.

To switch target, point step 1 at the right zip and pass the matching
target name to the script:

```bash
docker run --rm -v "$PWD":/workspace -w /workspace \
  espressif/idf:release-v5.5 \
  bash /workspace/.build/build-in-docker.sh esp32
```

## Where the build artifact lands

| Path | What it is |
| --- | --- |
| `build/HaClient.app.elf` | The loadable Tactility app ELF — ~24 KB stripped, position-independent Xtensa shared object. Loaded by Tactility's elf_loader at runtime. |
| `build/HaClient.app` | The installable bundle: a USTAR tarball containing `manifest.properties` + `elf/<platform>.elf`. This is what the on-device Files app installs from. |
| `build/HaClient.map` | Linker map for the app, useful for size/symbol analysis. |
| `build/` | Full ESP-IDF build tree. Safe to delete; will be regenerated on next run. |
| `.build/TactilitySDK/` | Staged SDK download. Safe to delete; re-extract from the zip. |

See [`UPLOAD.md`](./UPLOAD.md) for how to copy `build/HaClient.app` onto a
device over USB and trigger the install from the on-device Files app.

## What the helper script does

[`.build/build-in-docker.sh`](./.build/build-in-docker.sh):

1. Sources `$IDF_PATH/export.sh` so `idf.py` and the Xtensa toolchain are on
   `PATH`.
2. Sets `TACTILITY_SDK_PATH=/workspace/.build/TactilitySDK` and
   `ESP_IDF_VERSION=5.5` (the latter is required by `TactilitySDK.cmake`).
3. Patches a defect in TactilitySDK 0.6.0's `tt_lvgl.h` — see
   [Build-time quirks](#build-time-quirks-worth-knowing).
4. Runs `idf.py set-target <target>` followed by `idf.py build`.
5. Reports success when `build/HaClient.app.elf` exists, even if the trailing
   firmware-style ELF link step fails (which is expected — see below).
6. Packages the ELF into `build/HaClient.app` (a USTAR tarball containing
   `manifest.properties` + `elf/<platform>.elf`) so the bundle is ready for
   the on-device Files app — see [`UPLOAD.md`](./UPLOAD.md).

## Build‑time quirks worth knowing

- **Trailing `HaClient.elf` linker errors are expected.** `idf.py build` runs
  a final step that tries to link a regular firmware ELF, which references
  internal `tt::*` symbols that exist only in the full Tactility firmware
  tree (not in the public SDK). The script ignores that failure as long as
  `HaClient.app.elf` was produced. Tactility's packaging tools only consume
  the `.app.elf` anyway.
- **`tt_lvgl.h` defect in TactilitySDK 0.6.0.** The released header declares
  the lock parameter as `TickType` (which doesn't exist) instead of
  `TickType_t`, and forgets to include `<freertos/FreeRTOS.h>`. The build
  script patches the staged header on every run via `sed`. The
  master-branch upstream header is already fixed, so this workaround
  becomes unnecessary as soon as a newer SDK release ships.
- **`lv_conf.h` `#pragma message`.** During compilation you'll see a single
  diagnostic note from `lv_conf_internal.h` saying *"Possible failure to
  include lv_conf.h"*. It's a benign GCC `__has_include` quirk inside the
  bundled LVGL headers; the build proceeds correctly.
- **Vendored `TactilityCpp` is pruned.** This repo carries `App.h` and
  `Preferences.h` under `vendor/TactilityCpp/Include/TactilityCpp/`
  (Apache-2.0). `LvglLock.h` and `Uart.h` were intentionally not vendored
  because they `#include <Tactility/Lock.h>` etc. — those internal C++
  headers are not part of the public SDK release. Our code works directly
  against `tt_lvgl_lock` / `tt_lvgl_unlock` instead.

## Building with a local ESP‑IDF install

If you've installed ESP-IDF v5.5.x natively (e.g. via the Espressif
[installer](https://docs.espressif.com/projects/esp-idf/en/v5.5/get-started/index.html))
and have run its `export.sh`, you can run the same flow without Docker:

```bash
# Stage the SDK once
mkdir -p .build
curl -L \
  https://github.com/TactilityProject/Tactility/releases/download/v0.6.0/TactilitySDK-0.6.0-esp32s3.zip \
  -o /tmp/tsdk.zip
unzip -q /tmp/tsdk.zip -d .build/TactilitySDK

# Apply the same tt_lvgl.h workaround the script applies in the container
sed -i.bak 's|TickType timeout|TickType_t timeout|' \
  .build/TactilitySDK/Libraries/TactilityC/Include/tt_lvgl.h
grep -q "freertos/FreeRTOS.h" .build/TactilitySDK/Libraries/TactilityC/Include/tt_lvgl.h \
  || sed -i.bak2 '3a\
#include <freertos/FreeRTOS.h>
' .build/TactilitySDK/Libraries/TactilityC/Include/tt_lvgl.h

# Build
export TACTILITY_SDK_PATH=$PWD/.build/TactilitySDK
export ESP_IDF_VERSION=5.5
idf.py set-target esp32s3
idf.py build || true   # the trailing HaClient.elf link is expected to fail
ls -l build/HaClient.app.elf
```

## Cleaning

```bash
# Wipe the IDF build tree (forces a full rebuild on the next run)
rm -rf build sdkconfig managed_components dependencies.lock

# Wipe the staged SDK as well (forces re-extraction)
rm -rf .build/TactilitySDK
```

The Docker image itself can be removed with
`docker image rm espressif/idf:release-v5.5` to reclaim the ~3 GB.
