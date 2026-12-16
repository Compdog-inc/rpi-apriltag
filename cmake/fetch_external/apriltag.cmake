cmake_minimum_required(VERSION 3.28)

include(FetchContent)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)

add_compile_definitions(
    $<$<CONFIG:Debug>:DEBUG>
    $<$<CONFIG:Debug>:_DEBUG>
    M_PI=3.14159265358979323846
    M_2_PI=0.636619772367581343076
)

set(APRILTAG_PATCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cmake/apriltag_patches")
set(APRILTAG_PATCH_FILES
    "${APRILTAG_PATCH_DIR}/0001-apriltag_pose.c-Set-NULL-when-second-solution-could-.patch"
    "${APRILTAG_PATCH_DIR}/0002-Avoid-unused-variable-warnings-in-release-builds.patch"
    "${APRILTAG_PATCH_DIR}/0003-Make-orthogonal_iteration-exit-early-upon-convergenc.patch"
    "${APRILTAG_PATCH_DIR}/0004-Fix-signed-left-shift-warning.patch"
    "${APRILTAG_PATCH_DIR}/0005-Avoid-incompatible-pointer-warning.patch"
    "${APRILTAG_PATCH_DIR}/0006-Remove-calls-to-postscript_image.patch"
    "${APRILTAG_PATCH_DIR}/0007-Fix-clang-16-warnings.patch"
    "${APRILTAG_PATCH_DIR}/0008-Fix-posix-compilation.patch"
)

string(JOIN "|" APRILTAG_PATCH_LIST_ARG ${APRILTAG_PATCH_FILES})

FetchContent_Declare(
    apriltag
    GIT_REPOSITORY https://github.com/AprilRobotics/apriltag.git
    GIT_TAG        v3.4.5
    GIT_SHALLOW 1
    PATCH_COMMAND  "${CMAKE_COMMAND}"
                   "-DPATCH_FILES=${APRILTAG_PATCH_LIST_ARG}"
                   -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/apply_patches.cmake"
)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_PYTHON_WRAPPER  OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING  OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(apriltag)

if(UNIX AND NOT APPLE)
    target_compile_definitions(apriltag PRIVATE
        _DEFAULT_SOURCE
        _POSIX_C_SOURCE=200809L
    )
endif()

target_compile_options(apriltag PRIVATE
    -Wno-pedantic
)

remove_definitions(
    _WIN32
)
