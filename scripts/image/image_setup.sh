#!/bin/bash

#
# image_setup.sh - Image-specific setup and build script for goatvision
#
#   Optional environment configuration variables:
#       BUILD_ONLY - If set to 1, will not install or cleanup the image after building goatvision
#       BUILD_FROM_CACHE - If set to 1, will skip setting up the image or building libraries
#       SKIP_CMAKE_CONFIGURE - If set to 1, will skip the CMake configure step and only build goatvision
#       QUIET - If set to 1, will suppress output from the script except for errors and build output
#
#   Example:
#
#       First, create a build cache image that is set up but not installed or cleaned
#           BUILD_ONLY=1
#
#       Then, whenever you change goatvision source code, you can rebuild it without having to set up the image again
#           BUILD_ONLY=1 BUILD_FROM_CACHE=1 SKIP_CMAKE_CONFIGURE=1
#           Setting them to 1 will skip both image setup and image install/cleanup, essentially just running cmake build.
#
#       Finally, to build and then finalize this image
#           BUILD_FROM_CACHE=1 SKIP_CMAKE_CONFIGURE=1
#           This will skip image setup but will build and finalize the image still.
#
#       To speed up iteration, you can keep a build cache image and copy it before doing a install + cleanup build
#
#   Note:
#       This script should only be run inside the image's chroot environment, and not on the host machine.
#

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# BUILD_ONLY: If set to 1, will not install or cleanup the image after building goatvision
export BUILD_ONLY="${BUILD_ONLY:-0}"
# BUILD_FROM_CACHE: If set to 1, will skip setting up the image or building libraries
export BUILD_FROM_CACHE="${BUILD_FROM_CACHE:-0}"
# SKIP_CMAKE_CONFIGURE: If set to 1, will skip the CMake configure step and only build goatvision
export SKIP_CMAKE_CONFIGURE="${SKIP_CMAKE_CONFIGURE:-0}"
# QUIET: If set to 1, will suppress output from the script except for errors and build output
export QUIET="${QUIET:-0}"

info() {
    if [[ "$QUIET" == "1" ]]; then
        return
    fi
    echo "[image_setup] $1"
}

cd /usr/src/goatvision/scripts/image

# Setup permissions
info "Setting up permissions for image setup scripts..."
chmod +x ./*.sh

# Initial image and build toolchain setup
if [[ "$BUILD_FROM_CACHE" == "1" ]]; then
    info "BUILD_FROM_CACHE is set to 1, skipping image setup"
else
    info "Setting up image..."
    info "Set BUILD_FROM_CACHE=1 to skip this step."

    info "Running 01_apt_install.sh"
    ./01_apt_install.sh

    info "Running 02_install_cmake.sh"
    ./02_install_cmake.sh
fi

# Build goatvision and wiringOP libraries
info "Running 03_build.sh"
./03_build.sh

# Configure image and setup goatvision service
if [[ "$BUILD_FROM_CACHE" == "1" ]]; then
    info "BUILD_FROM_CACHE is set to 1, skipping image configuration"
else
    info "Configuring image..."
    info "Set BUILD_FROM_CACHE=1 to skip this step."

    info "Running 04_branding.sh"
    ./04_branding.sh

    info "Running 05_systemd_disable.sh"
    ./05_systemd_disable.sh

    # Do i need to disable uart0 output?? double check
fi

# Cleanup build artifacts and source code
if [[ "$BUILD_ONLY" == "1" ]]; then
    info "BUILD_ONLY is set to 1, skipping image install setup."
else
    info "Finalizing install..."
    info "Set BUILD_ONLY=1 to skip."

    info "Running 06_apt_purge.sh"
    ./06_apt_purge.sh

    info "Running 07_systemd_service.sh"
    ./07_systemd_service.sh

    info "Running 08_cleanup.sh"
    ./08_cleanup.sh
fi

info "Image setup complete!"
