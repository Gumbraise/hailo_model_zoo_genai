#!/usr/bin/env bash
#
# Copyright (c) 2019-2026 Hailo Technologies Ltd. All rights reserved.
# Distributed under the MIT license (https://opensource.org/licenses/MIT)
#
# Builds HailoRT v5.1.1 from source and installs it into an isolated prefix, for CI runners
# that don't have the HailoRT SDK preinstalled (the GitHub-hosted Linux CI/release jobs; see
# scripts/setup-hailort-windows.ps1 for the Windows equivalent). This script builds only the
# pieces needed to compile and link hailo-ollama against HailoRT -- libhailort, its headers,
# and the CMake package config that `find_package(HailoRT 5 REQUIRED)` consumes -- with no
# PCIe driver and no examples/tools/tests/bindings, since GitHub-hosted runners have no Hailo
# hardware and will never run inference.
#
# The resulting build is NOT redistributed: hailo-ollama packages built with this script
# declare no hard apt dependency on a Hailo package (none is publicly installable for generic
# Ubuntu), and this script never copies libhailort.so into any package output. Users of those
# packages must install HailoRT 5.1.1 themselves, from Hailo.
#
# Idempotent: re-running with an existing, matching install in $HAILORT_INSTALL_PREFIX is a
# no-op (the CI workflow additionally wraps this script with actions/cache).
#
# Usage: scripts/setup-hailort-linux.sh
# Env in (optional):
#   HAILORT_INSTALL_PREFIX  - install prefix (default: ${RUNNER_TEMP:-/tmp}/hailort-5.1.1)
#   HAILORT_BUILD_DIR       - scratch clone+build dir (default: ${RUNNER_TEMP:-/tmp}/hailort-5.1.1-build)
# Env out (exported, and appended to $GITHUB_ENV when running in GitHub Actions):
#   CMAKE_PREFIX_PATH, LD_LIBRARY_PATH, PKG_CONFIG_PATH (all prefix-scoped, prepended)

set -euo pipefail

readonly HAILORT_REPO="https://github.com/hailo-ai/hailort.git"
readonly HAILORT_TAG="v5.1.1"
# Verified: `git rev-parse v5.1.1` on the official repo resolves to this commit. If the tag
# ever moves (it shouldn't -- tags are supposed to be immutable) or this script is pointed at
# a mismatched checkout, fail loudly rather than silently building the wrong HailoRT.
readonly HAILORT_EXPECTED_COMMIT="1adb3306b57f0bc44166a5ecb1b87c4c116ae0e7"

readonly HAILORT_INSTALL_PREFIX="${HAILORT_INSTALL_PREFIX:-${RUNNER_TEMP:-/tmp}/hailort-5.1.1}"
readonly HAILORT_BUILD_DIR="${HAILORT_BUILD_DIR:-${RUNNER_TEMP:-/tmp}/hailort-5.1.1-build}"

log() {
    echo "[setup-hailort-linux] $*"
}

fail() {
    echo "[setup-hailort-linux] ERROR: $*" >&2
    exit 1
}

# --- Idempotency check -------------------------------------------------------------------
#
# If a previous run (or an actions/cache restore) already produced a matching, complete
# install, skip the clone+build entirely.
already_installed() {
    local config_file
    config_file=$(find "${HAILORT_INSTALL_PREFIX}" -iname 'HailoRTConfig.cmake' 2>/dev/null | head -n1 || true)
    local lib_file
    lib_file=$(find "${HAILORT_INSTALL_PREFIX}" -iname 'libhailort.so*' 2>/dev/null | head -n1 || true)
    [[ -n "${config_file}" && -n "${lib_file}" ]]
}

if already_installed; then
    log "Found existing HailoRT install at ${HAILORT_INSTALL_PREFIX}, skipping build."
else
    log "Cloning HailoRT ${HAILORT_TAG} (shallow, tag-pinned) into ${HAILORT_BUILD_DIR}..."
    rm -rf "${HAILORT_BUILD_DIR}"
    git clone --branch "${HAILORT_TAG}" --depth 1 "${HAILORT_REPO}" "${HAILORT_BUILD_DIR}"

    actual_commit=$(git -C "${HAILORT_BUILD_DIR}" rev-parse HEAD)
    if [[ "${actual_commit}" != "${HAILORT_EXPECTED_COMMIT}" ]]; then
        fail "checked out commit ${actual_commit} does not match expected ${HAILORT_EXPECTED_COMMIT} for tag ${HAILORT_TAG}. Refusing to build a HailoRT checkout that doesn't match the pinned, verified commit."
    fi
    log "Verified commit matches pinned ${HAILORT_TAG} (${actual_commit})."

    # Every option below is verified present in hailort/CMakeLists.txt at this tag (all
    # default OFF already; set explicitly for clarity and to be future-proof against a
    # default changing upstream). Note hailortcli and the driver-free common/hrpc/libhailort
    # subdirectories are NOT gated by any option in this version and always build -- there is
    # nothing to disable there.
    #
    # CMAKE_POLICY_VERSION_MINIMUM=3.5: hailortcli (always built, see above) vendors cli11 via
    # FetchContent, and cli11's own CMakeLists.txt declares a cmake_minimum_required() older
    # than 3.5. CMake >= 4.0 hard-errors on that (older CMake just warns, which is why this
    # hasn't surfaced yet on GitHub-hosted Ubuntu runners -- confirmed as a real failure on
    # windows-latest, which does ship CMake 4.x). Set defensively here too so this script
    # doesn't silently break the day Ubuntu's preinstalled CMake catches up.
    log "Configuring HailoRT (Release, minimal components, isolated prefix)..."
    cmake -S "${HAILORT_BUILD_DIR}" -B "${HAILORT_BUILD_DIR}/build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="${HAILORT_INSTALL_PREFIX}" \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DHAILO_BUILD_EMULATOR=OFF \
        -DHAILO_BUILD_UT=OFF \
        -DHAILO_INTERNAL_BUILD=OFF \
        -DHAILO_BUILD_TOOLS=OFF \
        -DHAILO_BUILD_GSTREAMER=OFF \
        -DHAILO_BUILD_EXAMPLES=OFF \
        -DHAILO_BUILD_DOC=OFF \
        -DHAILO_BUILD_HX18=OFF \
        -DENABLE_PERFETTO=OFF \
        -DHAILO_BUILD_HAILORT_SERVER=OFF \
        -DHAILO_BUILD_GENAI_SERVER=OFF \
        -DHAILO_SUPPORT_PACKAGING=OFF

    log "Building HailoRT (this vendors and builds its own protobuf; expect this to take a while on a cold cache)..."
    cmake --build "${HAILORT_BUILD_DIR}/build" --config Release --parallel "$(nproc)"

    log "Installing HailoRT into ${HAILORT_INSTALL_PREFIX}..."
    # libhailort/src/CMakeLists.txt unconditionally runs `ldconfig` (no sudo) as part of
    # `install(CODE ...)` on Linux, targeting the *system* cache. It has no effect on our
    # isolated prefix (we rely on LD_LIBRARY_PATH below, not ldconfig) and CMake's
    # execute_process() there doesn't check its exit code, so a permission-denied ldconfig
    # here is expected and harmless -- do not treat it as a failure.
    cmake --install "${HAILORT_BUILD_DIR}/build" --config Release
fi

# --- Verify the install is actually usable ------------------------------------------------
config_file=$(find "${HAILORT_INSTALL_PREFIX}" -iname 'HailoRTConfig.cmake' 2>/dev/null | head -n1 || true)
lib_file=$(find "${HAILORT_INSTALL_PREFIX}" -iname 'libhailort.so*' 2>/dev/null | head -n1 || true)
version_file=$(find "${HAILORT_INSTALL_PREFIX}" -iname 'HailoRTConfigVersion.cmake' 2>/dev/null | head -n1 || true)

[[ -n "${config_file}" ]] || fail "no HailoRTConfig.cmake found under ${HAILORT_INSTALL_PREFIX} after install."
[[ -n "${lib_file}" ]] || fail "no libhailort.so* found under ${HAILORT_INSTALL_PREFIX} after install."

detected_version="unknown"
if [[ -n "${version_file}" ]]; then
    detected_version=$(grep -oP '(?<=PACKAGE_VERSION\s)"\K[^"]+' "${version_file}" 2>/dev/null || true)
    [[ -n "${detected_version}" ]] || detected_version="unknown"
fi
log "HailoRT installed. Config: ${config_file}"
log "HailoRT installed. Library: ${lib_file}"
log "HailoRT detected version: ${detected_version}"
[[ "${detected_version}" == 5.1.1* ]] || fail "detected HailoRT version '${detected_version}' does not start with 5.1.1 -- refusing to continue with an unexpected version."

# --- Export environment for the rest of the job --------------------------------------------
lib_dirs="${HAILORT_INSTALL_PREFIX}/lib"
export CMAKE_PREFIX_PATH="${HAILORT_INSTALL_PREFIX}${CMAKE_PREFIX_PATH:+:${CMAKE_PREFIX_PATH}}"
export LD_LIBRARY_PATH="${lib_dirs}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export PKG_CONFIG_PATH="${lib_dirs}/pkgconfig${PKG_CONFIG_PATH:+:${PKG_CONFIG_PATH}}"

if [[ -n "${GITHUB_ENV:-}" ]]; then
    {
        echo "CMAKE_PREFIX_PATH=${CMAKE_PREFIX_PATH}"
        echo "LD_LIBRARY_PATH=${LD_LIBRARY_PATH}"
        echo "PKG_CONFIG_PATH=${PKG_CONFIG_PATH}"
    } >> "${GITHUB_ENV}"
    log "Exported CMAKE_PREFIX_PATH, LD_LIBRARY_PATH, PKG_CONFIG_PATH to \$GITHUB_ENV."
else
    log "Not running in GitHub Actions (\$GITHUB_ENV unset); run the following to use this install in the current shell:"
    log "  export CMAKE_PREFIX_PATH=\"${CMAKE_PREFIX_PATH}\""
    log "  export LD_LIBRARY_PATH=\"${LD_LIBRARY_PATH}\""
    log "  export PKG_CONFIG_PATH=\"${PKG_CONFIG_PATH}\""
fi

log "Done."
