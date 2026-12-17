#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Repo root directory
export REPO_ROOT=$(git rev-parse --show-toplevel)
# Workspace directory for building the image
export WORKSPACE="$REPO_ROOT/build/orangepi-build"

export BASE_IMAGE="$WORKSPACE/images/Orangepizero2w_1.0.0_debian_bookworm_server_linux6.1.31.img"
export OUTPUT_IMAGE="$WORKSPACE/output/goatvision-v1.0.0-linuxarm64_orangepizero2w.img"