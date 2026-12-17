#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Create workspace directories and copy base image to output image
mkdir -p "$WORKSPACE"/{images,rootfs,output}

SKIP_IMAGE_COPY="${SKIP_IMAGE_COPY:-0}"

if [[ "$SKIP_IMAGE_COPY" == "1" ]]; then
    echo "Skipping image copy step"
else
    echo "Copying base image to output image"
    echo "Set SKIP_IMAGE_COPY=1 to skip this step"
    cp --reflink=auto "$BASE_IMAGE" "$OUTPUT_IMAGE"
    echo "Output image created: $OUTPUT_IMAGE"
fi

fdisk -l "$OUTPUT_IMAGE"
