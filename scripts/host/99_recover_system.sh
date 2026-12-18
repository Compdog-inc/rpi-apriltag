#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Detect loop device associated with the root filesystem
LOOP_DEVICE=$(losetup --list --noheadings --output NAME,BACK-FILE | grep "$OUTPUT_IMAGE" | awk '{print $1}')
ROOTFS_PARTITION="${LOOP_DEVICE}p1"

# Unmount all potential mount points
echo "Unmounting virtual filesystems from $ROOTFS"

umount "$ROOTFS/run" || true
umount "$ROOTFS/sys" || true
umount "$ROOTFS/proc" || true
umount "$ROOTFS/dev/pts" || true
umount "$ROOTFS/dev" || true

echo "Unmounted virtual filesystems"
echo "Unmounting root filesystem"
umount "$ROOTFS" || true

sync
udevadm settle

# Unmount loop device if it was found
if [[ -n "$LOOP_DEVICE" ]]; then
    echo "Unmounting loop device $LOOP_DEVICE"
    losetup -d "$LOOP_DEVICE" || true
else
    echo "No loop device found for $ROOTFS_PARTITION"
fi

echo "System state recovered"
