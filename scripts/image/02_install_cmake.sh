#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Install newer cmake version to build goatvision
CMAKE_VERSION=3.31.6
CMAKE_ARCH=aarch64

# Download install script
CMAKE_INSTALLER="cmake-${CMAKE_VERSION}-linux-${CMAKE_ARCH}.sh"
CMAKE_URL="https://github.com/Kitware/CMake/releases/download/v${CMAKE_VERSION}/${CMAKE_INSTALLER}"

until wget \
    --retry-connrefused \
    --waitretry=1 \
    --connect-timeout=15 \
    --dns-timeout=15 \
    --read-timeout=30 \
    --timeout=15 \
    -t 0 \
    --continue \
    -O "${CMAKE_INSTALLER}" \
    "${CMAKE_URL}"; do

    echo "GitHub download failed or timed out. Retrying in 5 seconds..."
    sleep 5
done

# Make the script executable
chmod +x "${CMAKE_INSTALLER}"

# Run the install script into /usr/local and skip license prompt
./"${CMAKE_INSTALLER}" \
    --prefix=/usr/local \
    --skip-license \
    --exclude-subdir

# Verify installation
/usr/local/bin/cmake --version

# Cleanup
rm "${CMAKE_INSTALLER}"
