#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

export LOOP_DEVICE=$(losetup \
    --find \
    --show \
    --partscan \
    "$OUTPUT_IMAGE")

info "Loop device: $LOOP_DEVICE"
run_cmd lsblk "$LOOP_DEVICE"

export ROOTFS_PARTITION="${LOOP_DEVICE}p1"

run_cmd blkid "$ROOTFS_PARTITION"

TYPE=$(blkid -o value -s TYPE "$ROOTFS_PARTITION")
if [[ "$TYPE" != "ext4" ]]; then
    echo "Expected ext4, found: $TYPE" >&2
    exit 1
fi

info "Checking root filesystem"
run_cmd e2fsck -pf "$ROOTFS_PARTITION"

info "Resizing root filesystem"
run_cmd resize2fs "$ROOTFS_PARTITION"

info "Root filesystem resized"
if [ "${QUIET}" != "1" ]; then
    dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null | grep -E 'Block count|Block size'
fi

info "Mounting root filesystem"
mount "$ROOTFS_PARTITION" "$ROOTFS"

info "Mounted root filesystem partition $ROOTFS_PARTITION to $ROOTFS"

run_cmd cat "$ROOTFS/etc/os-release"
run_cmd cat "$ROOTFS/etc/debian_version"
