#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Setup environment variables

# Repo root directory
export REPO_ROOT=$(git rev-parse --show-toplevel)
echo "Repo root directory: $REPO_ROOT"

# Workspace directory for building the image
export WORKSPACE="$REPO_ROOT/build/orangepi-build"
echo "Workspace directory: $WORKSPACE"

# Base image path
export BASE_IMAGE="$WORKSPACE/images/Orangepizero2w_1.0.0_debian_bookworm_server_linux6.1.31.img"
echo "Base image path: $BASE_IMAGE"

# Output image path
export OUTPUT_IMAGE="$WORKSPACE/output/goatvision-v1.0.0-linuxarm64_orangepizero2w.img"
echo "Output image path: $OUTPUT_IMAGE"

# Root filesystem mount point
export ROOTFS="$WORKSPACE/rootfs"
echo "Root filesystem mount point: $ROOTFS"
