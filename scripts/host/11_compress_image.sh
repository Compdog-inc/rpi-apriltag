#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Verify output image
fdisk -l "$OUTPUT_IMAGE"

echo "Compressing output image"
xz -T0 -z -k "$OUTPUT_IMAGE"

# REMOVE_OUTPUT_IMAGE: If set to 1, will remove the uncompressed output image after compression
REMOVE_OUTPUT_IMAGE="${REMOVE_OUTPUT_IMAGE:-0}"
if [[ "$REMOVE_OUTPUT_IMAGE" == "1" ]]; then
    echo "Removing uncompressed output image..."
    rm -f "$OUTPUT_IMAGE"
else
    echo "Uncompressed output image retained at: $OUTPUT_IMAGE"
    echo "Set REMOVE_OUTPUT_IMAGE=1 to remove the uncompressed output image after compression."
fi
