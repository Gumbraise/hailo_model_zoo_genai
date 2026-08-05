#!/usr/bin/env bash
#
# Copyright (c) 2019-2026 Hailo Technologies Ltd. All rights reserved.
# Distributed under the MIT license (https://opensource.org/licenses/MIT)
#
# Hard gate for the Raspberry Pi OS release job: verifies that the freshly-built hailo-ollama
# binary actually resolves libhailort to the real h10-hailort apt package on this runner (not
# the generic `hailort` package, which conflicts with the Hailo-10H stack, and not some
# unmanaged/unpackaged .so), and computes the Debian dependency line to use if
# CPACK_DEBIAN_PACKAGE_SHLIBDEPS's own auto-detection didn't already capture it.
#
# This script is Raspberry Pi OS-specific: it assumes h10-hailort is genuinely apt-installed on
# the runner, which is true for the self-hosted Pi runner and NOT true for the 3 GitHub-hosted
# Ubuntu jobs (those build HailoRT from source into an unmanaged prefix -- see
# scripts/setup-hailort-linux.sh -- and deliberately do not run this script).
#
# Usage: scripts/verify-hailo-dependency.sh [path-to-hailo-ollama-binary]
# Env in (optional):
#   HAILO_OLLAMA_BUILD_INFO_FILE - where to append the computed dependency info (default: BUILD_INFO.txt)
# Exits non-zero (with a clear message) if:
#   - libhailort is not found in `ldd` output for the binary
#   - the resolved library file doesn't exist
#   - dpkg-query can't find any package owning that library path
#   - that package is not exactly `h10-hailort`
#   - the installed h10-hailort version is not in the 5.1.x line

set -euo pipefail

readonly BINARY="${1:-./build-release/src/apps/server/hailo-ollama}"
readonly BUILD_INFO_FILE="${HAILO_OLLAMA_BUILD_INFO_FILE:-BUILD_INFO.txt}"

log() {
    echo "[verify-hailo-dependency] $*"
}

fail() {
    echo "[verify-hailo-dependency] ERROR: $*" >&2
    exit 1
}

[[ -f "${BINARY}" ]] || fail "binary not found: ${BINARY}"

log "Resolving libhailort via ldd on: ${BINARY}"
hailort_line="$(ldd "${BINARY}" | awk '/libhailort/ { print; exit }')"
HAILORT_LIBRARY="$(awk '{ print $3 }' <<<"${hailort_line}")"
log "HailoRT library: ${HAILORT_LIBRARY:-<none found>}"

[[ -n "${hailort_line}" ]] \
    || fail "libhailort not found in 'ldd ${BINARY}' output -- binary is not linked against HailoRT."
[[ "${HAILORT_LIBRARY}" != "not" ]] \
    || fail "libhailort is present in 'ldd ${BINARY}' output but was not resolved (\"not found\"). Ensure h10-hailort is installed and the dynamic linker can locate it."
[[ -f "${HAILORT_LIBRARY}" ]] \
    || fail "resolved HailoRT library path does not exist on disk: ${HAILORT_LIBRARY}"

log "Querying dpkg for the package owning ${HAILORT_LIBRARY}..."
owning_line="$(dpkg-query -S "${HAILORT_LIBRARY}" 2>&1)" \
    || fail "dpkg-query -S found no package owning ${HAILORT_LIBRARY} -- HailoRT on this runner was not apt-installed, cannot verify."
log "  ${owning_line}"
owning_package="${owning_line%%:*}"

[[ "${owning_package}" == "h10-hailort" ]] \
    || fail "libhailort is owned by package '${owning_package}', expected exactly 'h10-hailort'. Refusing to depend on the wrong HailoRT package (e.g. the generic 'hailort' package conflicts with the Hailo-10H stack)."
log "Confirmed libhailort is owned by h10-hailort."

log "Installed Hailo package versions on this runner:"
dpkg-query -W -f='${binary:Package}\t${Version}\t${Architecture}\n' \
    h10-hailort h10-hailort-pcie-driver hailo-h10-all 2>/dev/null || true

h10_hailort_version="$(dpkg-query -W -f='${Version}' h10-hailort 2>/dev/null || true)"
[[ -n "${h10_hailort_version}" ]] || fail "h10-hailort is not installed according to dpkg-query."
case "${h10_hailort_version}" in
    5.1.*) ;;
    *) fail "h10-hailort version '${h10_hailort_version}' is not in the expected 5.1.x line." ;;
esac
log "h10-hailort version: ${h10_hailort_version}"

log "Checking whether h10-hailort-pcie-driver is already pulled in transitively by h10-hailort..."
h10_hailort_depends="$(apt-cache depends h10-hailort 2>/dev/null || true)"
echo "${h10_hailort_depends}"

pcie_driver_transitive=false
if echo "${h10_hailort_depends}" | grep -q "h10-hailort-pcie-driver"; then
    pcie_driver_transitive=true
    log "h10-hailort-pcie-driver is already a transitive dependency of h10-hailort."
fi

log "Checking hailo-h10-all (informational -- must never become a hard Depends of hailo-ollama):"
apt-cache depends hailo-h10-all 2>/dev/null || log "hailo-h10-all not available in apt-cache on this runner."

# Base dependency: only added as an explicit pin if CPACK_DEBIAN_PACKAGE_SHLIBDEPS's own
# auto-detection (which should normally already capture h10-hailort correctly on this runner)
# didn't end up with it -- the calling workflow step decides whether to use this at all.
deb_depends_line="h10-hailort (>= 5.1.1), h10-hailort (<< 5.2)"

if [[ "${pcie_driver_transitive}" == false ]] && dpkg-query -W h10-hailort-pcie-driver >/dev/null 2>&1; then
    log "h10-hailort-pcie-driver is installed and NOT transitively pulled by h10-hailort; recommending it explicitly (not a hard Depends -- see packaging notes)."
    deb_depends_line="${deb_depends_line}, h10-hailort-pcie-driver (>= 5.1.1)"
fi

log "Computed HailoRT dependency line: ${deb_depends_line}"
{
    echo "HailoRT library: ${HAILORT_LIBRARY}"
    echo "HailoRT owning package: ${owning_package}"
    echo "HailoRT version: ${h10_hailort_version}"
    echo "Computed Debian dependency line: ${deb_depends_line}"
} >> "${BUILD_INFO_FILE}"
log "Wrote dependency info to ${BUILD_INFO_FILE}"

if [[ -n "${GITHUB_ENV:-}" ]]; then
    echo "HAILO_OLLAMA_DEB_DEPENDS=${deb_depends_line}" >> "${GITHUB_ENV}"
fi

log "Verification passed."
