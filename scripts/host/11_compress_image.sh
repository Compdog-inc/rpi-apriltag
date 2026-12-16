#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Verify output image
fdisk -l "$OUTPUT_IMAGE"

echo "Compressing output image"
xz -T0 -z -k "$OUTPUT_IMAGE"
