#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

info() {
    if [[ "$QUIET" == "1" ]]; then
        return
    fi
    echo "[image_setup] $1"
}

run_cmd() {
  if [ "${QUIET}" == "1" ]; then
    "$@" >/dev/null
  else
    "$@"
  fi
}

# If BUILD_FROM_CACHE is set to 1, skip building libraries
BUILD_FROM_CACHE="${BUILD_FROM_CACHE:-0}"

if [[ "$BUILD_FROM_CACHE" == "1" ]]; then
    info "BUILD_FROM_CACHE is set to 1, skipping building wiringOP."
else
    info "Building wiringOP library..."
    info "Set BUILD_FROM_CACHE=1 to skip this step."

    # Build wiringOP library (already installed in the base image)
    cd /usr/src/wiringOP
    run_cmd ./build
fi

# Build goatvision (pre-populated from host)
cd /usr/src/goatvision

info "Building goatvision..."

SKIP_CMAKE_CONFIGURE="${SKIP_CMAKE_CONFIGURE:-0}"
if [[ "$SKIP_CMAKE_CONFIGURE" == "1" ]]; then
    info "SKIP_CMAKE_CONFIGURE is set to 1, skipping CMake configure step."
else
    info "Running CMake configure step..."
    /usr/local/bin/cmake -S . -B build \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/opt/goatvision \
        -DPLATFORM=orangepi_zero_2w
fi

/usr/local/bin/cmake --build build -j$(nproc)

# If BUILD_ONLY is set to 1, skip the install step
BUILD_ONLY="${BUILD_ONLY:-0}"

if [[ "$BUILD_ONLY" == "1" ]]; then
    info "BUILD_ONLY is set to 1, skipping install step."
else
    info "Installing goatvision to /opt/goatvision..."
    info "Set BUILD_ONLY=1 to skip this step."

    # Install to /opt/goatvision
    run_cmd /usr/local/bin/cmake --install build
fi
