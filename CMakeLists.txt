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

find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format)
file(GLOB_RECURSE FORMAT_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cxx"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.hxx"
)
if(CLANG_FORMAT_EXECUTABLE)
    add_custom_target(format
        COMMAND "${CLANG_FORMAT_EXECUTABLE}" -i ${FORMAT_SOURCES}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Formatting include/, src/, and tests/ with clang-format"
        VERBATIM
    )
endif()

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

    list(APPEND SOURCES "${PLATFORM_SOURCE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/device/platform/platform_${PLATFORM}_telemetry.cpp")
else()
    message(FATAL_ERROR
        "No platform implementation selected. Please set the 'PLATFORM' CMake variable."
    )
endif()

include(cmake/fetch_external_dependencies.cmake)

add_executable(goatvision ${SOURCES})

set(GEOMETRY_SOURCES ${SOURCES})
list(FILTER GEOMETRY_SOURCES INCLUDE REGEX "/src/math/geometry/.*\\.cpp$")
add_executable(pose_transform_test EXCLUDE_FROM_ALL tests/PoseTransformTest.cpp ${GEOMETRY_SOURCES})
target_include_directories(pose_transform_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(pose_transform_test PRIVATE Eigen3::Eigen)
add_executable(settings_validation_test EXCLUDE_FROM_ALL tests/SettingsValidationTest.cpp)
target_include_directories(settings_validation_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(settings_validation_test PRIVATE nlohmann_json::nlohmann_json)
add_executable(global_settings_test EXCLUDE_FROM_ALL tests/GlobalSettingsTest.cpp src/control/GlobalSettings.cpp src/control/SerialPort.cpp)
target_include_directories(global_settings_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(global_settings_test PRIVATE nlohmann_json::nlohmann_json spdlog::spdlog)
target_compile_options(global_settings_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(settings_archive_test EXCLUDE_FROM_ALL tests/SettingsArchiveTest.cpp src/control/SettingsArchive.cpp)
target_include_directories(settings_archive_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(settings_archive_test PRIVATE goatvision_miniz nlohmann_json::nlohmann_json)
target_compile_options(settings_archive_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(replay_recorder_test EXCLUDE_FROM_ALL tests/ReplayRecorderTest.cpp src/control/ReplayRecorder.cpp)
target_include_directories(replay_recorder_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(replay_recorder_test PRIVATE goatvision_miniz nlohmann_json::nlohmann_json ${OPENCV_MODULES_BUILD})
target_compile_options(replay_recorder_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(log_service_test EXCLUDE_FROM_ALL tests/LogServiceTest.cpp src/control/LogService.cpp)
target_include_directories(log_service_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(log_service_test PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(log_service_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(camera_media_settings_test EXCLUDE_FROM_ALL tests/CameraMediaSettingsTest.cpp
    src/vision/CameraCalibration.cpp src/vision/StreamSettings.cpp)
target_include_directories(camera_media_settings_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(camera_media_settings_test PRIVATE nlohmann_json::nlohmann_json spdlog::spdlog ${OPENCV_MODULES_BUILD})
target_compile_options(camera_media_settings_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(camera_frame_grabber_test EXCLUDE_FROM_ALL tests/CameraFrameGrabberTest.cpp src/device/CameraFrameGrabber.cpp)
target_include_directories(camera_frame_grabber_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_options(camera_frame_grabber_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(camera_matching_test EXCLUDE_FROM_ALL tests/CameraMatchingTest.cpp)
target_include_directories(camera_matching_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(camera_matching_test PRIVATE nlohmann_json::nlohmann_json)
add_executable(device_state_test EXCLUDE_FROM_ALL
    tests/DeviceStateTest.cpp
    src/control/CameraPreferences.cpp
    src/control/DeviceState.cpp
    src/vision/CameraCalibration.cpp
    src/vision/StreamSettings.cpp
    src/apriltag/ApriltagFieldLayout.cpp
    ${GEOMETRY_SOURCES}
)
target_include_directories(device_state_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(device_state_test PRIVATE GOATVISION_VERSION="test")
target_link_libraries(device_state_test PRIVATE Eigen3::Eigen apriltag spdlog::spdlog
    nlohmann_json::nlohmann_json ${OPENCV_MODULES_BUILD})
target_compile_options(device_state_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
target_compile_options(camera_matching_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
target_compile_options(settings_validation_test PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
)
add_executable(pose_estimator_test EXCLUDE_FROM_ALL
    tests/PoseEstimatorTest.cpp
    src/apriltag/ApriltagPoseEstimate.cpp
    src/apriltag/ApriltagPoseEstimator.cpp
    src/apriltag/ApriltagTagPoseEstimator.cpp
    src/apriltag/ApriltagFieldLayout.cpp
    src/pipeline/MinimumCostAssignment.cpp
    src/pipeline/AdaptivePoseAxis.cpp
    src/pipeline/PoseCandidates.cpp
    src/pipeline/PoseKalmanFilter.cpp
    src/pipeline/PoseMath.cpp
    src/pipeline/PoseMeasurementNoise.cpp
    src/pipeline/PoseObservationMatcher.cpp
    src/pipeline/RobotPoseTracker.cpp
    src/control/RobotLink.cpp
    src/control/SerialPort.cpp
    src/control/GlobalSettings.cpp
    src/device/CameraFrameGrabber.cpp
    ${GEOMETRY_SOURCES}
)
target_include_directories(pose_estimator_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(pose_estimator_test PRIVATE Eigen3::Eigen apriltag spdlog::spdlog nlohmann_json::nlohmann_json ${OPENCV_MODULES_BUILD})

add_executable(websocket_protocol_test_server EXCLUDE_FROM_ALL
    tests/WebSocketProtocolTestServer.cpp src/control/DeviceWebSocket.cpp
    src/control/RealtimeTelemetryPublisher.cpp src/control/LogService.cpp)
target_include_directories(websocket_protocol_test_server PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(websocket_protocol_test_server PRIVATE GOATVISION_WEBSOCKET_TESTING)
target_link_libraries(websocket_protocol_test_server PRIVATE uWebSockets nlohmann_json::nlohmann_json spdlog::spdlog nanoid::nanoid)
if(WIN32)
    target_link_libraries(websocket_protocol_test_server PRIVATE ws2_32)
endif()

set(CONTROLLER_TEST_SOURCES ${SOURCES})
list(FILTER CONTROLLER_TEST_SOURCES EXCLUDE REGEX
    "/src/(main\\.cpp|logger\\.cpp|radio/|device/platform/)")
add_executable(device_controller_test_server EXCLUDE_FROM_ALL
    tests/DeviceControllerTestServer.cpp ${CONTROLLER_TEST_SOURCES})
target_include_directories(device_controller_test_server PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(device_controller_test_server PRIVATE GOATVISION_VERSION="test")
target_link_libraries(device_controller_test_server PRIVATE apriltag fmt::fmt spdlog::spdlog nanoid::nanoid
    uWebSockets nlohmann_json::nlohmann_json Eigen3::Eigen goatvision_miniz ${OPENCV_MODULES_BUILD})
if(WIN32)
    target_link_libraries(device_controller_test_server PRIVATE ws2_32)
endif()

# Opt-in integration test: requires free ports 5800 and 5801.
add_executable(shutdown_process_test EXCLUDE_FROM_ALL tests/ShutdownProcessTest.cpp)
if(WIN32)
    target_link_libraries(shutdown_process_test PRIVATE ws2_32)
else()
    add_executable(shutdown_signal_test EXCLUDE_FROM_ALL tests/ShutdownSignalTest.cpp)
    target_include_directories(shutdown_signal_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version" GOATVISION_VERSION)
string(STRIP "${GOATVISION_VERSION}" GOATVISION_VERSION)
target_compile_definitions(goatvision PRIVATE GOATVISION_VERSION="${GOATVISION_VERSION}")

target_link_libraries(goatvision PRIVATE
    goatvision_miniz
    apriltag
    fmt::fmt
    spdlog::spdlog
    uWebSockets
    nlohmann_json::nlohmann_json
    Eigen3::Eigen
    nanoid::nanoid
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