#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Create workspace directories and copy base image to output image
mkdir -p "$WORKSPACE"/{images,rootfs,output}

SKIP_IMAGE_COPY="${SKIP_IMAGE_COPY:-0}"

if [[ "$SKIP_IMAGE_COPY" == "1" ]]; then
    info "Skipping image copy step"
else
    info "Copying base image to output image"
    info "Set SKIP_IMAGE_COPY=1 to skip this step"
    cp --reflink=auto "$BASE_IMAGE" "$OUTPUT_IMAGE"
    info "Output image created: $OUTPUT_IMAGE"
fi

run_cmd fdisk -l "$OUTPUT_IMAGE"
