add_subdirectory(eventpp)
add_subdirectory(json)
add_subdirectory(libguarded)
add_subdirectory(minja)
add_subdirectory(oatpp)

# Only fetched when unit tests are requested, so a normal production build never needs
# network access for a test-only dependency.
if(HAILO_BUILD_UT)
    add_subdirectory(googletest)
endif()
