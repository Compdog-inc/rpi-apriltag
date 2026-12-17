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

blkid "$ROOTFS_PARTITION"

TYPE=$(blkid -o value -s TYPE "$ROOTFS_PARTITION")
if [[ "$TYPE" != "ext4" ]]; then
    echo "Expected ext4, found: $TYPE" >&2
    exit 1
fi

echo "Checking root filesystem"
e2fsck -f "$ROOTFS_PARTITION"

echo "Resizing root filesystem"
resize2fs "$ROOTFS_PARTITION"

echo "Root filesystem resized"
dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null | grep -E 'Block count|Block size'

echo "Mounting root filesystem"
mount "$ROOTFS_PARTITION" "$ROOTFS"

echo "Mounted root filesystem partition $ROOTFS_PARTITION to $ROOTFS"

cat "$ROOTFS/etc/os-release"
cat "$ROOTFS/etc/debian_version"
