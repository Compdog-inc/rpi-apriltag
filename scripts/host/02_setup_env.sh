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

# Ensure base image is defined and exists
if [[ -z "${BASE_IMAGE:-}" ]]; then
    echo "BASE_IMAGE environment variable is not set. Please set it to the path of the base image." >&2
    exit 1
fi

if [[ ! -f "$BASE_IMAGE" ]]; then
    echo "Base image file does not exist: $BASE_IMAGE" >&2
    exit 1
fi

echo "Base image path: $BASE_IMAGE"

# Ensure output image path is defined
if [[ -z "${OUTPUT_IMAGE:-}" ]]; then
    echo "OUTPUT_IMAGE environment variable is not set. Please set it to the desired output image path." >&2
    exit 1
fi

echo "Output image path: $OUTPUT_IMAGE"

# Root filesystem mount point
export ROOTFS="$WORKSPACE/rootfs"
echo "Root filesystem mount point: $ROOTFS"
