#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Create workspace directories and copy base image to output image
mkdir -p "$WORKSPACE"/{images,rootfs,output}

cp --reflink=auto "$BASE_IMAGE" "$OUTPUT_IMAGE"

echo "Output image created: $OUTPUT_IMAGE"

fdisk -l "$OUTPUT_IMAGE"
