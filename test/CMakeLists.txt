# Unit tests for the HTTP/DTO layer only (oatpp + our DTOs/error handler).
# Deliberately does NOT link hailo-ollama-lib / HailoRT: these tests cover request-body
# compatibility (the "tools" field crash) and must be runnable without Hailo hardware or an
# installed model. googletest is fetched by thirdparty/googletest (see thirdparty/CMakeLists.txt),
# guarded by the same HAILO_BUILD_UT option that enables this directory.
add_executable(hailo-ollama-test
    dto_tools_test.cpp
    error_handler_test.cpp
    error_handler_integration_test.cpp
    ${PROJECT_SOURCE_DIR}/src/library/controller/error_handler.cpp
)

set_target_properties(hailo-ollama-test PROPERTIES
    CXX_STANDARD ${CMAKE_CXX_STANDARD}
    CXX_EXTENSIONS OFF
    CXX_STANDARD_REQUIRED ON
)

target_include_directories(hailo-ollama-test
    PRIVATE ${PROJECT_SOURCE_DIR}/src/library
)

target_link_libraries(hailo-ollama-test
    PRIVATE oatpp
    PRIVATE gtest_main
)
