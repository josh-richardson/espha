#!/usr/bin/env bash
# Fresh-clone bootstrap for the espha workspace.
#
# Clones pinned upstream repos (ESP-IDF, esp-brookesia, Waveshare BSP),
# applies the local BSP patch, creates a uv-managed Python venv, and
# installs the project-local ESP-IDF toolchain into .espressif-local/.
#
# Usage:
#   ./scripts/bootstrap.sh              # full bootstrap
#   ./scripts/bootstrap.sh --no-tools   # skip idf_tools install (sources only)
#
# After this completes, use `brookesia-waveshare-starter/scripts/idf <cmd>`
# as the entry point (it sources the toolchain env into the local venv).

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

IDF_VERSION="v5.5.4"
IDF_DIR="${ROOT}/esp-idf-${IDF_VERSION}"
BROOKESIA_COMMIT="2cc1458"
WAVESHARE_COMMIT="e14c959"

SKIP_TOOLS=0
if [[ "${1:-}" == "--no-tools" ]]; then
    SKIP_TOOLS=1
fi

log() { printf '\n==> %s\n' "$*"; }

require() {
    command -v "$1" >/dev/null 2>&1 || {
        echo "missing required tool: $1" >&2
        exit 1
    }
}

require git
require uv

# --- ESP-IDF ----------------------------------------------------------------
if [[ ! -d "${IDF_DIR}" ]]; then
    log "Cloning ESP-IDF ${IDF_VERSION}"
    git clone --depth 1 --branch "${IDF_VERSION}" --recursive \
        https://github.com/espressif/esp-idf.git "${IDF_DIR}"
else
    log "ESP-IDF already present at ${IDF_DIR}"
fi

# --- esp-brookesia ----------------------------------------------------------
if [[ ! -d "${ROOT}/esp-brookesia" ]]; then
    log "Cloning esp-brookesia @ ${BROOKESIA_COMMIT}"
    git clone https://github.com/espressif/esp-brookesia.git "${ROOT}/esp-brookesia"
    ( cd "${ROOT}/esp-brookesia" && git checkout "${BROOKESIA_COMMIT}" )
else
    log "esp-brookesia already present"
fi

# --- Waveshare BSP ----------------------------------------------------------
if [[ ! -d "${ROOT}/Waveshare-ESP32-components" ]]; then
    log "Cloning Waveshare-ESP32-components @ ${WAVESHARE_COMMIT}"
    git clone https://github.com/waveshareteam/Waveshare-ESP32-components.git \
        "${ROOT}/Waveshare-ESP32-components"
    ( cd "${ROOT}/Waveshare-ESP32-components" && git checkout "${WAVESHARE_COMMIT}" )

    log "Applying Waveshare BSP SH8601 patch"
    ( cd "${ROOT}/Waveshare-ESP32-components" \
        && git apply "${ROOT}/patches/waveshare-bsp-sh8601.patch" )
else
    log "Waveshare-ESP32-components already present (skipping patch)"
fi

# --- Python venv ------------------------------------------------------------
PROJECT="${ROOT}/brookesia-waveshare-starter"
if [[ ! -d "${PROJECT}/.venv" ]]; then
    log "Creating uv venv for project Python"
    ( cd "${PROJECT}" && uv sync )
else
    log "Project .venv already present"
fi

# --- ESP-IDF toolchain ------------------------------------------------------
if [[ "${SKIP_TOOLS}" -eq 1 ]]; then
    log "Skipping idf_tools install (--no-tools)"
else
    log "Installing ESP-IDF toolchain into .espressif-local/"
    export IDF_PATH="${IDF_DIR}"
    export IDF_TOOLS_PATH="${ROOT}/.espressif-local"
    export IDF_PYTHON_ENV_PATH="${PROJECT}/.venv"

    "${PROJECT}/.venv/bin/python" "${IDF_PATH}/tools/idf_tools.py" \
        --non-interactive install --targets=esp32s3
    "${PROJECT}/.venv/bin/python" "${IDF_PATH}/tools/idf_tools.py" \
        --non-interactive install-python-env

    # idf_tools requires riscv gdb even for esp32s3-only targets; install
    # the rest of the default set so export doesn't choke.
    "${PROJECT}/.venv/bin/python" "${IDF_PATH}/tools/idf_tools.py" \
        --non-interactive install || true
fi

# --- Credentials stub -------------------------------------------------------
CRED="${PROJECT}/main/wifi_credentials.h"
if [[ ! -f "${CRED}" ]]; then
    log "Writing placeholder main/wifi_credentials.h (edit with your SSID/PASS)"
    cat >"${CRED}" <<'EOF'
#pragma once
// Gitignored. Fill in your network; the "Connect" button uses these.
#define WIFI_SSID ""
#define WIFI_PASS ""
EOF
fi

log "Bootstrap complete."
echo
echo "Next:"
echo "  cd brookesia-waveshare-starter"
echo "  ./scripts/idf set-target esp32s3"
echo "  ./scripts/idf build flash monitor"
