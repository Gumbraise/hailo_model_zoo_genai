cmake_minimum_required(VERSION 3.20)

option(HAILO_BUILD_UT "Build Unit Tests" OFF)
option(HAILO_OLLAMA_ENABLE_PACKAGING "Configure CPack Debian packaging" OFF)

project(hailo-ollama VERSION 5.1.1)
include(FetchContent)
include(GNUInstallDirs)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)

find_package(OpenSSL REQUIRED)
find_package(HailoRT 5 REQUIRED)

add_subdirectory(src)
add_subdirectory(thirdparty)

if(HAILO_BUILD_UT)
    if(EXISTS "${CMAKE_SOURCE_DIR}/test/CMakeLists.txt")
        add_subdirectory(test)
        enable_testing()
        add_test(NAME project-tests COMMAND $<TARGET_FILE:hailo-ollama-test>)
    else()
        message(WARNING "HAILO_BUILD_UT is ON but no test/CMakeLists.txt exists on this branch yet; nothing to build or run.")
    endif()
endif()

# This version of the project predates `cmake --install` support (added in v5.3.0): there were
# no install() rules at all at the v5.1.1 tag this branch is based on. Added here specifically
# to support Debian packaging (see cmake/packaging.cmake) -- also usable directly for a plain
# `cmake --install` from-source install.
install(TARGETS hailo-ollama
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/models/manifests
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/hailo-ollama/models
)
install(FILES ${PROJECT_SOURCE_DIR}/README.rst ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/LICENSE-3RD-PARTY.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)
# Debian policy expects the license at .../doc/<pkg>/copyright specifically (lintian flags its
# absence); install a second copy under that exact name alongside the files above.
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
    RENAME copyright
)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/systemd/hailo-ollama.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/system
)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/packaging.cmake)