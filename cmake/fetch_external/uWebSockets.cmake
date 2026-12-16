cmake_minimum_required(VERSION 3.29)

include(FetchContent)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)

FetchContent_Declare(
    libuv
    GIT_REPOSITORY https://github.com/libuv/libuv.git
    GIT_TAG v1.53.0
    GIT_SHALLOW 1
)

set(LIBUV_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(LIBUV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LIBUV_BUILD_BENCH OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(libuv)

FetchContent_Declare(
    uSockets
    GIT_REPOSITORY https://github.com/uNetworking/uSockets
    GIT_TAG v0.8.8
    GIT_SHALLOW 1
    GIT_SUBMODULES ""
  )
FetchContent_MakeAvailable(uSockets)
file(GLOB_RECURSE USOCKETS_SOURCES ${usockets_SOURCE_DIR}/src/*.c ${usockets_SOURCE_DIR}/src/eventing/*.c ${usockets_SOURCE_DIR}/src/crypto/*.c ${usockets_SOURCE_DIR}/src/io_uring/*.c)
add_library(uSockets STATIC ${USOCKETS_SOURCES})
target_include_directories(uSockets PUBLIC ${usockets_SOURCE_DIR}/src)

target_link_libraries(uSockets PRIVATE uv_a)

if(WIN32)
    target_link_libraries(uSockets PRIVATE ws2_32)
endif()

target_compile_definitions(uSockets PRIVATE LIBUS_NO_SSL LIBUS_USE_LIBUV)

FetchContent_Declare(
    uWebSockets
    GIT_REPOSITORY https://github.com/uNetworking/uWebSockets
    GIT_TAG        v20.81.0
    GIT_SHALLOW 1
    GIT_SUBMODULES ""
)

FetchContent_MakeAvailable(uWebSockets)
find_package(ZLIB REQUIRED)
add_library(uWebSockets INTERFACE)

target_include_directories(uWebSockets INTERFACE ${uwebsockets_SOURCE_DIR}/src/)
target_link_libraries(uWebSockets INTERFACE uSockets ${ZLIB_LIBRARIES})
target_compile_options(uWebSockets INTERFACE -Wno-deprecated-declarations)