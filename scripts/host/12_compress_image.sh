#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Verify output image
run_cmd fdisk -l "$OUTPUT_IMAGE"

echo "[build_image] Compressing output image"
xz -T0 -z -k -f "$OUTPUT_IMAGE"

# REMOVE_OUTPUT_IMAGE: If set to 1, will remove the uncompressed output image after compression
REMOVE_OUTPUT_IMAGE="${REMOVE_OUTPUT_IMAGE:-0}"
if [[ "$REMOVE_OUTPUT_IMAGE" == "1" ]]; then
    info "Removing uncompressed output image..."
    rm -f "$OUTPUT_IMAGE"
else
    info "Uncompressed output image retained at: $OUTPUT_IMAGE"
    info "Set REMOVE_OUTPUT_IMAGE=1 to remove the uncompressed output image after compression."
fi
