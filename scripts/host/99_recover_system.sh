#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Detect loop device associated with the root filesystem
LOOP_DEVICE=$(losetup --list --noheadings --output NAME,BACK-FILE | grep "$OUTPUT_IMAGE" | awk '{print $1}')
ROOTFS_PARTITION="${LOOP_DEVICE}p1"

# Unmount all potential mount points
info "Unmounting virtual filesystems from $ROOTFS"

umount "$ROOTFS/run" 2>/dev/null || true
umount "$ROOTFS/sys" 2>/dev/null || true
umount "$ROOTFS/proc" 2>/dev/null || true
umount "$ROOTFS/dev/pts" 2>/dev/null || true
umount "$ROOTFS/dev" 2>/dev/null || true

info "Unmounted virtual filesystems"
info "Unmounting root filesystem"
umount "$ROOTFS" 2>/dev/null || true

sync
udevadm settle

# Unmount loop device if it was found
if [[ -n "$LOOP_DEVICE" ]]; then
    info "Unmounting loop device $LOOP_DEVICE"
    losetup -d "$LOOP_DEVICE" 2>/dev/null || true
else
    info "No loop device found for $ROOTFS_PARTITION"
fi

info "System state recovered"
