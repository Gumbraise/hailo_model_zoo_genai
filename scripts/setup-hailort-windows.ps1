<#
.SYNOPSIS
    Builds HailoRT v5.1.1 from source and installs it into an isolated prefix, for CI runners
    that don't have the HailoRT SDK preinstalled (the windows-latest release/CI job).

.DESCRIPTION
    PowerShell mirror of scripts/setup-hailort-linux.sh -- same pinned tag/commit, same
    HAILO_BUILD_* options (all OFF, none of them are platform-conditional in
    hailort/CMakeLists.txt), same idempotency behavior. This script builds only the pieces
    needed to compile and link hailo-ollama against HailoRT -- libhailort, its headers, and the
    CMake package config that `find_package(HailoRT 5 REQUIRED)` consumes -- with no PCIe
    driver and no examples/tools/tests/bindings, since GitHub-hosted Windows runners have no
    Hailo hardware and will never run inference.

    The resulting build is NOT redistributed as-is: this script never copies libhailort.dll into
    any hailo-ollama package output itself. The release workflow separately copies the DLL from
    this script's install prefix into the hailo-ollama.exe staging directory, since Windows
    resolves DLLs from the executable's own directory by default (unlike Linux's
    LD_LIBRARY_PATH-based resolution).

    Idempotent: re-running with an existing, matching install in $HailortInstallPrefix is a
    no-op (the CI workflow additionally wraps this script with actions/cache).

.PARAMETER HailortInstallPrefix
    Install prefix. Default: $env:RUNNER_TEMP\hailort-5.1.1 (or $env:TEMP\hailort-5.1.1 outside
    GitHub Actions).

.PARAMETER HailortBuildDir
    Scratch clone+build dir. Default: $env:RUNNER_TEMP\hailort-5.1.1-build (or
    $env:TEMP\hailort-5.1.1-build outside GitHub Actions).

.NOTES
    Env out (exported to the current process, and appended to $env:GITHUB_ENV when running in
    GitHub Actions): CMAKE_PREFIX_PATH, PATH (both prefix-scoped, prepended).
#>

[CmdletBinding()]
param(
    [string]$HailortInstallPrefix = $(if ($env:RUNNER_TEMP) { Join-Path $env:RUNNER_TEMP "hailort-5.1.1" } else { Join-Path $env:TEMP "hailort-5.1.1" }),
    [string]$HailortBuildDir = $(if ($env:RUNNER_TEMP) { Join-Path $env:RUNNER_TEMP "hailort-5.1.1-build" } else { Join-Path $env:TEMP "hailort-5.1.1-build" })
)

$ErrorActionPreference = "Stop"

$HailortRepo = "https://github.com/hailo-ai/hailort.git"
$HailortTag = "v5.1.1"
# Verified: `git rev-parse v5.1.1` on the official repo resolves to this commit. If the tag ever
# moves (it shouldn't -- tags are supposed to be immutable) or this script is pointed at a
# mismatched checkout, fail loudly rather than silently building the wrong HailoRT.
$HailortExpectedCommit = "1adb3306b57f0bc44166a5ecb1b87c4c116ae0e7"

function Log([string]$Message) {
    Write-Host "[setup-hailort-windows] $Message"
}

function Fail([string]$Message) {
    Write-Error "[setup-hailort-windows] ERROR: $Message"
    exit 1
}

# --- Idempotency check -------------------------------------------------------------------
#
# If a previous run (or an actions/cache restore) already produced a matching, complete
# install, skip the clone+build entirely.
function Test-AlreadyInstalled {
    if (-not (Test-Path $HailortInstallPrefix)) {
        return $false
    }
    $configFile = Get-ChildItem -Path $HailortInstallPrefix -Filter "HailoRTConfig.cmake" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    $dllFile = Get-ChildItem -Path $HailortInstallPrefix -Filter "libhailort.dll" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    return ($null -ne $configFile) -and ($null -ne $dllFile)
}

if (Test-AlreadyInstalled) {
    Log "Found existing HailoRT install at $HailortInstallPrefix, skipping build."
} else {
    Log "Cloning HailoRT $HailortTag (shallow, tag-pinned) into $HailortBuildDir..."
    if (Test-Path $HailortBuildDir) {
        Remove-Item -Recurse -Force $HailortBuildDir
    }
    git clone --branch $HailortTag --depth 1 $HailortRepo $HailortBuildDir
    if ($LASTEXITCODE -ne 0) {
        Fail "git clone failed with exit code $LASTEXITCODE."
    }

    $actualCommit = (git -C $HailortBuildDir rev-parse HEAD).Trim()
    if ($actualCommit -ne $HailortExpectedCommit) {
        Fail "checked out commit $actualCommit does not match expected $HailortExpectedCommit for tag $HailortTag. Refusing to build a HailoRT checkout that doesn't match the pinned, verified commit."
    }
    Log "Verified commit matches pinned $HailortTag ($actualCommit)."

    # Every option below is verified present in hailort/CMakeLists.txt at this tag (all default
    # OFF already; set explicitly for clarity and to be future-proof against a default changing
    # upstream), and none is gated behind a platform check -- the same option set as
    # scripts/setup-hailort-linux.sh. Relies on windows-latest's preinstalled Visual
    # Studio/MSVC as the default CMake generator; no explicit -G needed.
    #
    # CMAKE_POLICY_VERSION_MINIMUM=3.5: windows-latest ships CMake 4.x, which hard-errors (rather
    # than just warning, as older CMake does) on any cmake_minimum_required() below 3.5. HailoRT
    # vendors cli11 via FetchContent (hailort/cmake/external/cli11.cmake, pulled in by
    # hailort/hailortcli/CMakeLists.txt -- hailortcli is not gated by any HAILO_BUILD_* option in
    # this version, so this always triggers), and cli11's own CMakeLists.txt declares a
    # cmake_minimum_required older than that. This flag tells CMake to evaluate such
    # cmake_minimum_required() calls as policy version 3.5 instead of refusing to configure --
    # exactly what CMake's own error message suggests.
    #
    # That value is quoted below ("-DCMAKE_POLICY_VERSION_MINIMUM=3.5", not a bare
    # -DCMAKE_POLICY_VERSION_MINIMUM=3.5 token): PowerShell's native-command argument passing
    # splits an unquoted argument ending in a bare decimal number into two separate argv
    # entries ("...=3" and ".5"), which silently truncated the value to "3" and made CMake
    # reject it outright ("Invalid CMAKE_POLICY_VERSION_MINIMUM value \"3\""). Confirmed via a
    # real CI failure with this flag unquoted; every other -D flag above/below is unaffected
    # because none of their values end in a bare "N.N" number.
    Log "Configuring HailoRT (Release, minimal components, isolated prefix)..."
    cmake -S $HailortBuildDir -B "$HailortBuildDir\build" `
        -DCMAKE_BUILD_TYPE=Release `
        -DCMAKE_INSTALL_PREFIX="$HailortInstallPrefix" `
        "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
        -DHAILO_BUILD_EMULATOR=OFF `
        -DHAILO_BUILD_UT=OFF `
        -DHAILO_INTERNAL_BUILD=OFF `
        -DHAILO_BUILD_TOOLS=OFF `
        -DHAILO_BUILD_GSTREAMER=OFF `
        -DHAILO_BUILD_EXAMPLES=OFF `
        -DHAILO_BUILD_DOC=OFF `
        -DHAILO_BUILD_HX18=OFF `
        -DENABLE_PERFETTO=OFF `
        -DHAILO_BUILD_HAILORT_SERVER=OFF `
        -DHAILO_BUILD_GENAI_SERVER=OFF `
        -DHAILO_SUPPORT_PACKAGING=OFF
    if ($LASTEXITCODE -ne 0) {
        Fail "cmake configure failed with exit code $LASTEXITCODE."
    }

    Log "Building HailoRT (this vendors and builds its own protobuf; expect this to take a while on a cold cache)..."
    cmake --build "$HailortBuildDir\build" --config Release --parallel
    if ($LASTEXITCODE -ne 0) {
        Fail "cmake build failed with exit code $LASTEXITCODE."
    }

    Log "Installing HailoRT into $HailortInstallPrefix..."
    cmake --install "$HailortBuildDir\build" --config Release
    if ($LASTEXITCODE -ne 0) {
        Fail "cmake install failed with exit code $LASTEXITCODE."
    }
}

# --- Verify the install is actually usable ------------------------------------------------
# Windows installs the DLL via RUNTIME DESTINATION (CMAKE_INSTALL_BINDIR), i.e. libhailort.dll
# lands in <prefix>\bin\, not <prefix>\lib\ -- verified against hailort/libhailort/src/CMakeLists.txt.
$configFile = Get-ChildItem -Path $HailortInstallPrefix -Filter "HailoRTConfig.cmake" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
$dllFile = Get-ChildItem -Path $HailortInstallPrefix -Filter "libhailort.dll" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
$versionFile = Get-ChildItem -Path $HailortInstallPrefix -Filter "HailoRTConfigVersion.cmake" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1

if ($null -eq $configFile) {
    Fail "no HailoRTConfig.cmake found under $HailortInstallPrefix after install."
}
if ($null -eq $dllFile) {
    Fail "no libhailort.dll found under $HailortInstallPrefix after install."
}

$detectedVersion = "unknown"
if ($null -ne $versionFile) {
    $match = Select-String -Path $versionFile.FullName -Pattern 'PACKAGE_VERSION\s+"([^"]+)"' | Select-Object -First 1
    if ($match) {
        $detectedVersion = $match.Matches[0].Groups[1].Value
    }
}
Log "HailoRT installed. Config: $($configFile.FullName)"
Log "HailoRT installed. Library: $($dllFile.FullName)"
Log "HailoRT detected version: $detectedVersion"
if (-not $detectedVersion.StartsWith("5.1.1")) {
    Fail "detected HailoRT version '$detectedVersion' does not start with 5.1.1 -- refusing to continue with an unexpected version."
}

# --- Export environment for the rest of the job --------------------------------------------
$binDir = Join-Path $HailortInstallPrefix "bin"
$newCmakePrefixPath = if ($env:CMAKE_PREFIX_PATH) { "$HailortInstallPrefix;$env:CMAKE_PREFIX_PATH" } else { $HailortInstallPrefix }
$newPath = "$binDir;$env:PATH"

$env:CMAKE_PREFIX_PATH = $newCmakePrefixPath
$env:PATH = $newPath

if ($env:GITHUB_ENV) {
    Add-Content -Path $env:GITHUB_ENV -Value "CMAKE_PREFIX_PATH=$newCmakePrefixPath"
    Add-Content -Path $env:GITHUB_ENV -Value "PATH=$newPath"
    Log "Exported CMAKE_PREFIX_PATH, PATH to `$env:GITHUB_ENV."
} else {
    Log "Not running in GitHub Actions (`$env:GITHUB_ENV unset); run the following to use this install in the current shell:"
    Log "  `$env:CMAKE_PREFIX_PATH = `"$newCmakePrefixPath`""
    Log "  `$env:PATH = `"$newPath`""
}

Log "Done."
