#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

export LOOP_DEVICE=$(losetup \
    --find \
    --show \
    --partscan \
    "$OUTPUT_IMAGE")

echo "$LOOP_DEVICE"
lsblk "$LOOP_DEVICE"

export ROOTFS_PARTITION="${LOOP_DEVICE}p1"

mount "$ROOTFS_PARTITION" "$ROOTFS"

echo "Mounted root filesystem partition $ROOTFS_PARTITION to $ROOTFS"

cat "$ROOTFS/etc/os-release"
cat "$ROOTFS/etc/debian_version"
