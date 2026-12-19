#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Check if output image is already 4GB or more
current_size=$(stat -c%s "$OUTPUT_IMAGE")
if (( current_size >= 4 * 1024 * 1024 * 1024 )); then
    info "Output image is already 4GB or larger. No resizing needed."
else

    # Resize the output image to 4GB
    info "Resizing image"
    truncate -s 4G "$OUTPUT_IMAGE"
    ls -lh "$OUTPUT_IMAGE"

    # Resize the root filesystem partition to fill the entire image
    info "Resizing root filesystem partition"
    parted "$OUTPUT_IMAGE" --script resizepart 1 100%

    run_cmd fdisk -l "$OUTPUT_IMAGE"

    info "Successfully resized output image"
fi
