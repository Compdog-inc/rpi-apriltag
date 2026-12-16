#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Resize the output image to 4GB
echo "Resizing image"
truncate -s 4G "$OUTPUT_IMAGE"
ls -lh "$OUTPUT_IMAGE"

# Resize the root filesystem partition to fill the entire image
echo "Resizing root filesystem partition"
parted "$OUTPUT_IMAGE" --script resizepart 1 100%

fdisk -l "$OUTPUT_IMAGE"

echo "Successfully resized output image"
