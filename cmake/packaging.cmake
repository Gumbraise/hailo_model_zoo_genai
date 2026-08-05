# Copyright (c) 2019-2026 Hailo Technologies Ltd. All rights reserved.
# Distributed under the MIT license (https://opensource.org/licenses/MIT)
#
# CPack Debian packaging configuration. This file is included from the root CMakeLists.txt,
# but it immediately returns unless -DHAILO_OLLAMA_ENABLE_PACKAGING=ON is set, so normal
# development configures are unaffected by the packaging settings below.
#
# Driven by three CI-supplied cache variables (all have fallbacks so a manual
# `cmake -DHAILO_OLLAMA_ENABLE_PACKAGING=ON` still produces a sensible package):
#   HAILO_OLLAMA_PACKAGE_VERSION - e.g. "5.4.0"                 (falls back to PROJECT_VERSION)
#   HAILO_OLLAMA_DEB_ARCH        - "amd64" or "arm64"           (falls back to dpkg's own arch)
#   HAILO_OLLAMA_DEB_DISTRO      - e.g. "ubuntu22.04", "rpi-trixie" (falls back to "unknown")
#
# HailoRT is intentionally NOT declared as a hard Depends here for every target: on the
# Raspberry Pi OS package, h10-hailort is genuinely apt-installed on the build runner, so
# CPACK_DEBIAN_PACKAGE_SHLIBDEPS resolves it correctly via dpkg's own database (and the
# release workflow additionally verifies and, if needed, pins it explicitly via
# CPACK_DEBIAN_PACKAGE_DEPENDS *before* including this file for that job). On the 3
# GitHub-hosted Ubuntu jobs, HailoRT is compiled from source into a prefix dpkg has never
# heard of, so shlibdeps correctly finds nothing to depend on for it -- see the long
# description below, which documents the runtime requirement instead of fabricating a
# dependency on a package that isn't publicly installable for generic Ubuntu.

if(NOT HAILO_OLLAMA_ENABLE_PACKAGING)
    return()
endif()

if(NOT DEFINED HAILO_OLLAMA_PACKAGE_VERSION OR HAILO_OLLAMA_PACKAGE_VERSION STREQUAL "")
    set(HAILO_OLLAMA_PACKAGE_VERSION "${PROJECT_VERSION}")
endif()

if(NOT DEFINED HAILO_OLLAMA_DEB_ARCH OR HAILO_OLLAMA_DEB_ARCH STREQUAL "")
    find_program(DPKG_EXECUTABLE dpkg)
    if(DPKG_EXECUTABLE)
        execute_process(
            COMMAND "${DPKG_EXECUTABLE}" --print-architecture
            OUTPUT_VARIABLE HAILO_OLLAMA_DEB_ARCH
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    else()
        set(HAILO_OLLAMA_DEB_ARCH "amd64")
    endif()
endif()

if(NOT DEFINED HAILO_OLLAMA_DEB_DISTRO OR HAILO_OLLAMA_DEB_DISTRO STREQUAL "")
    set(HAILO_OLLAMA_DEB_DISTRO "unknown")
endif()

set(CPACK_PACKAGE_NAME "hailo-ollama")
set(CPACK_PACKAGE_VERSION "${HAILO_OLLAMA_PACKAGE_VERSION}")
set(CPACK_PACKAGE_VENDOR "Hailo Technologies Ltd.")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Ollama-compatible API server for Hailo AI accelerators")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/hailo-ai/hailo_model_zoo_genai")
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
# FHS-compliant paths (/usr/bin, /usr/lib/systemd/..., /usr/share/...) regardless of
# CMAKE_INSTALL_PREFIX used at configure time.
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")

set(CPACK_GENERATOR "DEB")
set(CPACK_DEBIAN_PACKAGE_NAME "hailo-ollama")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${HAILO_OLLAMA_DEB_ARCH}")
set(CPACK_DEBIAN_FILE_NAME
    "hailo-ollama_${HAILO_OLLAMA_PACKAGE_VERSION}-1+${HAILO_OLLAMA_DEB_DISTRO}_${HAILO_OLLAMA_DEB_ARCH}.deb"
)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SECTION "net")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
# TODO(release owner): confirm this is the maintainer contact you want published in every
# .deb's control file before the first real release -- picked from the project's own domain
# (hailo.ai, per README.rst/LICENSE) since no maintainer email is listed anywhere in-repo.
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Hailo Technologies Ltd. <support@hailo.ai>")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${PROJECT_SOURCE_DIR}/packaging/debian/postinst;${PROJECT_SOURCE_DIR}/packaging/debian/postrm"
)

# Debian control file long-description format: summary line, blank continuation lines are a
# lone ".", every other line indented by one space.
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
"Ollama-compatible API server for Hailo AI accelerators
 hailo-ollama implements a subset of the Ollama HTTP API on top of HailoRT, letting
 Ollama-compatible clients (e.g. LiteLLM, Open WebUI) run LLMs on Hailo-10H hardware.
 .
 This package does not bundle the HailoRT runtime. Install HailoRT 5.1.1 separately,
 obtained from Hailo (https://hailo.ai/developer-zone/), before starting this service."
)

include(CPack)
