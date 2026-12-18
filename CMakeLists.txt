cmake_minimum_required(VERSION 3.28)
project(goatvision LANGUAGES ASM C CXX)

set(PLATFORM "" CACHE STRING "Platform implementation to compile")

set_property(CACHE PLATFORM PROPERTY STRINGS
    orangepi_zero_2w
    windows
)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_compile_definitions(
    $<$<CONFIG:Debug>:DEBUG>
    $<$<CONFIG:Debug>:_DEBUG>
)

if(WINDOWS)
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP")
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/**/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/**/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

# Exclude platform implementations from the default sources
list(FILTER SOURCES EXCLUDE REGEX
    "/src/device/platform/"
)

# Include exactly one platform implementation when selected
if(PLATFORM)
    message(STATUS "Building for platform: ${PLATFORM}")

    set(PLATFORM_SOURCE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/device/platform/platform_${PLATFORM}.cpp"
    )

    if(NOT EXISTS "${PLATFORM_SOURCE}")
        message(FATAL_ERROR
            "Platform '${PLATFORM}' does not exist: ${PLATFORM_SOURCE}"
        )
    endif()

    list(APPEND SOURCES "${PLATFORM_SOURCE}")
else()
    message(FATAL_ERROR
        "No platform implementation selected. Please set the 'PLATFORM' CMake variable."
    )
endif()

include(cmake/fetch_external_dependencies.cmake)

add_executable(goatvision ${SOURCES})

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version" GOATVISION_VERSION)
string(STRIP "${GOATVISION_VERSION}" GOATVISION_VERSION)
target_compile_definitions(goatvision PRIVATE GOATVISION_VERSION="${GOATVISION_VERSION}")

target_link_libraries(goatvision PRIVATE
    apriltag
    fmt::fmt
    spdlog::spdlog
    uWebSockets
    nlohmann_json::nlohmann_json
    Eigen3::Eigen
    ${OPENCV_MODULES_BUILD}
)

if(WIN32)
    target_link_libraries(goatvision PRIVATE ws2_32 ole32 oleaut32 iphlpapi advapi32)
endif()

target_include_directories(goatvision PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

if(PLATFORM STREQUAL "orangepi_zero_2w")
    set(WIRINGOP_DIR "/usr/src/wiringOP")

    if(NOT EXISTS "${WIRINGOP_DIR}")
        message(FATAL_ERROR
            "wiringOP source directory not found: ${WIRINGOP_DIR}"
        )
    endif()

    message(STATUS "Using wiringOP: ${WIRINGOP_DIR}")

    target_include_directories(goatvision PRIVATE
        "${WIRINGOP_DIR}"
        "${WIRINGOP_DIR}/wiringPi"
        "${WIRINGOP_DIR}/devLib"
    )

    target_link_libraries(goatvision PRIVATE
        wiringPi
    )
endif()

target_compile_options(goatvision
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wno-psabi
)

set_target_properties(goatvision PROPERTIES
    INSTALL_RPATH "$ORIGIN/../lib"
    BUILD_RPATH_USE_ORIGIN ON
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS goatvision
        RUNTIME_DEPENDENCIES
            PRE_EXCLUDE_REGEXES
                "linux-vdso.*"
                "ld-linux.*"
            POST_EXCLUDE_REGEXES
                ".*/libc\\.so.*"
                ".*/libm\\.so.*"
                ".*/libpthread\\.so.*"
                ".*/libdl\\.so.*"
                ".*/librt\\.so.*"
                ".*/libutil\\.so.*"
                ".*/libresolv\\.so.*"
                ".*/libgcc_s\\.so.*"
                ".*/libstdc\\+\\+\\.so.*"

        RUNTIME DESTINATION bin
        LIBRARY DESTINATION lib
    )
else()
    install(TARGETS goatvision
        RUNTIME DESTINATION bin
    )
endif()
# Install the static Next.js export as the device web root.
install(DIRECTORY
    "${CMAKE_CURRENT_SOURCE_DIR}/frontend/out/"
    DESTINATION web
    OPTIONAL
)
    
if(UNIX AND NOT APPLE)

    # Create /usr/bin/goatvision symlink.
    install(CODE [[
        set(link "$ENV{DESTDIR}/usr/bin/goatvision")

        file(MAKE_DIRECTORY "$ENV{DESTDIR}/usr/bin")
        file(REMOVE "${link}")

        file(CREATE_LINK
            "/opt/goatvision/bin/goatvision"
            "${link}"
            SYMBOLIC
        )
    ]])

endif()