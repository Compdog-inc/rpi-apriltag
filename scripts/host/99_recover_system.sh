#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Detect loop device associated with the root filesystem
LOOP_DEVICE=$(losetup --list --noheadings --output NAME,BACK-FILE | grep "$OUTPUT_IMAGE" | awk '{print $1}')
ROOTFS_PARTITION="${LOOP_DEVICE}p1"

# Unmount all potential mount points
info "Unmounting virtual filesystems from $ROOTFS"

umount "$ROOTFS/run" || true
umount "$ROOTFS/sys" || true
umount "$ROOTFS/proc" || true
umount "$ROOTFS/dev/pts" || true
umount "$ROOTFS/dev" || true

info "Unmounted virtual filesystems"
info "Unmounting root filesystem"
umount "$ROOTFS" || true

sync
udevadm settle

# Unmount loop device if it was found
if [[ -n "$LOOP_DEVICE" ]]; then
    info "Unmounting loop device $LOOP_DEVICE"
    losetup -d "$LOOP_DEVICE" || true
else
    info "No loop device found for $ROOTFS_PARTITION"
fi

info "System state recovered"
