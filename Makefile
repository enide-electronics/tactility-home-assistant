# Makefile for ha-client-mp
#
# Convenience targets that wrap the Docker-based build documented in BUILD.md
# and the .app packaging step documented in UPLOAD.md, so the whole pipeline
# (download SDK -> build ELF -> package .app) is one command.
#
# Defaults can be overridden on the command line, e.g.
#   make app TARGET=esp32
#   make app DOCKER=podman

# ---- Configuration ----------------------------------------------------------

# ESP32 SoC to build for. Must match an entry in manifest.properties [target].
TARGET       ?= esp32s3

# TactilitySDK release to download. Pinned to the version this repo was
# verified against; bump only when the project itself bumps its SDK pin.
SDK_VERSION  ?= 0.6.0
SDK_URL      ?= https://github.com/TactilityProject/Tactility/releases/download/v$(SDK_VERSION)/TactilitySDK-$(SDK_VERSION)-$(TARGET).zip

# ESP-IDF Docker image. Must match the IDF version the staged TactilitySDK
# was built against (see CMakeLists.txt header comment).
DOCKER_IMAGE ?= espressif/idf:release-v5.5

# Container runtime. Override to `podman` etc. if not using Docker.
DOCKER       ?= docker

# Output paths.
BUILD_DIR    := build
ELF          := $(BUILD_DIR)/HaClient.app.elf
APP          := $(BUILD_DIR)/HaClient.app

# Working directories.
SDK_DIR      := .build/TactilitySDK
SDK_ZIP      := .build/TactilitySDK-$(SDK_VERSION)-$(TARGET).zip
BUILD_SCRIPT := .build/build-in-docker.sh

# ---- Public targets ---------------------------------------------------------

.PHONY: all app elf package repack sdk clean distclean help shell

# Default: produce the installable .app bundle.
all: app

## app — Build inside Docker and produce build/HaClient.app (default)
app: $(APP)

## elf — Alias for `app`; the build script always packages alongside the ELF
elf: $(APP)

## package — Re-create build/HaClient.app from an existing ELF without Docker
package: repack

## sdk — Stage the TactilitySDK under .build/ if not already present
sdk: $(SDK_DIR)

## clean — Remove the IDF build tree (forces a full rebuild on next run)
clean:
	rm -rf $(BUILD_DIR) sdkconfig managed_components dependencies.lock

## distclean — clean + remove the staged TactilitySDK
distclean: clean
	rm -rf .build

## shell — Open an interactive shell inside the build container at the repo root
shell: $(SDK_DIR)
	$(DOCKER) run --rm -it \
		-v "$(CURDIR):/workspace" \
		-w /workspace \
		$(DOCKER_IMAGE) \
		bash

## help — List the targets above
help:
	@awk 'BEGIN{FS=" — "} /^## / {sub(/^## /, ""); printf "  %-12s %s\n", $$1, $$2}' $(MAKEFILE_LIST)

# ---- Implementation ---------------------------------------------------------

# Stage the TactilitySDK release zip if needed. We only fetch when the target
# directory is missing so re-running `make` after a successful build is cheap.
$(SDK_DIR):
	@mkdir -p .build
	@echo "==> Downloading TactilitySDK $(SDK_VERSION) for $(TARGET)"
	curl -L --fail $(SDK_URL) -o $(SDK_ZIP)
	@mkdir -p $(SDK_DIR)
	unzip -q -o $(SDK_ZIP) -d $(SDK_DIR)
	@touch $(SDK_DIR)

# The Docker build always runs the full sequence: idf.py build + packaging.
# Producing the ELF and producing the .app are the same command, so we model
# $(APP) as the canonical artifact and let $(ELF) ride along as a side-effect.
$(APP): $(SDK_DIR) $(BUILD_SCRIPT) $(wildcard main/Source/*) $(wildcard main/CMakeLists.txt) CMakeLists.txt manifest.properties
	@echo "==> Building HaClient ($(TARGET)) inside $(DOCKER_IMAGE)"
	$(DOCKER) run --rm \
		-v "$(CURDIR):/workspace" \
		-w /workspace \
		$(DOCKER_IMAGE) \
		bash $(BUILD_SCRIPT) $(TARGET)

# Re-create the .app bundle from an already-built ELF without invoking Docker.
# Requires `tar` on the host. Mirrors the packaging section of UPLOAD.md and
# the inline packaging step of build-in-docker.sh, so the on-disk format is
# identical regardless of which path was used.
repack:
	@if [ ! -f "$(ELF)" ]; then \
		echo "==> $(ELF) not found. Run 'make app' first." >&2; \
		exit 1; \
	fi
	@echo "==> Repackaging $(APP) for target $(TARGET)"
	@rm -rf $(BUILD_DIR)/package-intermediate
	@mkdir -p $(BUILD_DIR)/package-intermediate/elf
	@cp manifest.properties $(BUILD_DIR)/package-intermediate/manifest.properties
	@cp $(ELF) $(BUILD_DIR)/package-intermediate/elf/$(TARGET).elf
	@# Listing entries explicitly avoids the `./` prefix that breaks
	@# Tactility's installer on LittleFS. See .build/build-in-docker.sh.
	@( cd $(BUILD_DIR)/package-intermediate && tar --format=ustar -cf ../HaClient.app manifest.properties elf )
	@rm -rf $(BUILD_DIR)/package-intermediate
	@ls -la $(APP)
