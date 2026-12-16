#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Build wiringOP library (already installed in the base image)
cd /usr/src/wiringOP
./build

# Build goatvision (pre-populated from host)
cd /usr/src/goatvision

/usr/local/bin/cmake -S . -B build \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/opt/goatvision \
    -DPLATFORM=orangepi_zero_2w

/usr/local/bin/cmake --build build -j$(nproc)

# Install to /opt/goatvision
/usr/local/bin/cmake --install build
