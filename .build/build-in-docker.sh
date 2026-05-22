#!/usr/bin/env bash
# Helper to build the HA Client app inside the espressif/idf:release-v5.5
# container with the vendored TactilitySDK staged at /workspace/.build/TactilitySDK.
#
# Usage: bash .build/build-in-docker.sh [target]
# Default target: esp32s3
set -euo pipefail

TARGET="${1:-esp32s3}"

. "$IDF_PATH/export.sh" >/dev/null

export TACTILITY_SDK_PATH=/workspace/.build/TactilitySDK
# TactilitySDK.cmake checks this is set to the SDK's idf-version.txt value.
export ESP_IDF_VERSION=5.5

# Workaround for a defect in TactilitySDK 0.6.0 release:
# Libraries/TactilityC/Include/tt_lvgl.h declares the lock parameter as
# `TickType` (which doesn't exist) instead of `TickType_t`, and forgets to
# include <freertos/FreeRTOS.h>. The master-branch header has both fixed.
TT_LVGL_HEADER="$TACTILITY_SDK_PATH/Libraries/TactilityC/Include/tt_lvgl.h"
if [ -f "$TT_LVGL_HEADER" ]; then
    if grep -q "TickType timeout" "$TT_LVGL_HEADER"; then
        sed -i 's|TickType timeout|TickType_t timeout|' "$TT_LVGL_HEADER"
    fi
    if ! grep -q "freertos/FreeRTOS.h" "$TT_LVGL_HEADER"; then
        sed -i '3a #include <freertos/FreeRTOS.h>' "$TT_LVGL_HEADER"
    fi
fi

cd /workspace
rm -rf build sdkconfig managed_components dependencies.lock

idf.py set-target "$TARGET"

# We only care about the `.app.elf` artifact for an external Tactility app.
# `idf.py build` also tries to produce a regular firmware ELF (HaClient.elf)
# that would link the SDK as a normal static library; that step fails because
# libTactilityC.a references internal Tactility symbols that only exist in
# the full firmware build. The Tactility packaging tooling (tactility.py)
# only consumes the `.app.elf`, so we treat its presence as success.
set +e
idf.py build
build_status=$?
set -e

ARTIFACT="build/HaClient.app.elf"

if [ ! -f "$ARTIFACT" ]; then
    echo "==> Build failed: $ARTIFACT was not produced." >&2
    exit "$build_status"
fi

echo
echo "==> External Tactility app artifact produced:"
ls -la "$ARTIFACT"
if [ "$build_status" -ne 0 ]; then
    echo "==> idf.py build returned $build_status, but only because the"
    echo "    optional firmware-style HaClient.elf cannot link against the"
    echo "    public SDK. The .app.elf needed by Tactility was built."
fi

# Package the ELF into a Tactility .app bundle (USTAR tarball) so it can be
# dropped onto a device's filesystem and installed via the on-device Files
# app. The layout is documented in UPLOAD.md; in short:
#   manifest.properties
#   elf/<platform>.elf
APP_FILE="build/HaClient.app"
PACKAGE_DIR="build/package-intermediate"
echo
echo "==> Packaging $APP_FILE for target $TARGET"
rm -rf "$PACKAGE_DIR"
mkdir -p "$PACKAGE_DIR/elf"
cp manifest.properties "$PACKAGE_DIR/manifest.properties"
cp "$ARTIFACT" "$PACKAGE_DIR/elf/${TARGET}.elf"
# List the top-level entries explicitly instead of `.`. Tarring `.` produces
# entries like `./manifest.properties`, and Tactility's installer concatenates
# the entry path onto the destination directory without normalising, so the
# resulting `/data/app/HaClient.app/./manifest.properties` write fails on
# LittleFS with EINVAL ("Invalid argument") because LittleFS treats `.` as a
# literal (non-existent) directory component. tactility.py itself avoids this
# by using Python's tarfile with arcname="".
( cd "$PACKAGE_DIR" && tar --format=ustar -cf "../HaClient.app" manifest.properties elf )
rm -rf "$PACKAGE_DIR"

echo "==> Installable Tactility app bundle:"
ls -la "$APP_FILE"

exit 0
