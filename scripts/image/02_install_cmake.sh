#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Install newer cmake version to build goatvision
CMAKE_VERSION=3.31.6
CMAKE_ARCH=aarch64

wget "https://github.com/Kitware/CMake/releases/download/v${CMAKE_VERSION}/cmake-${CMAKE_VERSION}-linux-${CMAKE_ARCH}.sh"

chmod +x "cmake-${CMAKE_VERSION}-linux-${CMAKE_ARCH}.sh"

./"cmake-${CMAKE_VERSION}-linux-${CMAKE_ARCH}.sh" \
    --prefix=/usr/local \
    --skip-license \
    --exclude-subdir

/usr/local/bin/cmake --version
