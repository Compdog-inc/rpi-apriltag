#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Detect loop device associated with the root filesystem
LOOP_DEVICE=$(
    losetup --list --noheadings --output NAME,BACK-FILE 2>/dev/null \
        | awk -v img="${OUTPUT_IMAGE:-}" '$2 == img { print $1; exit }'
)
ROOTFS_PARTITION="${LOOP_DEVICE:+${LOOP_DEVICE}p1}"

# Unmount all potential mount points
info "Unmounting virtual filesystems from $ROOTFS"

for sub in run sys proc dev/pts dev; do
    if mountpoint -q "$ROOTFS/$sub" 2>/dev/null; then
        umount "$ROOTFS/$sub" 2>/dev/null || umount -lf "$ROOTFS/$sub" 2>/dev/null || true
    fi
done

info "Unmounted virtual filesystems"
info "Unmounting root filesystem"
if mountpoint -q "$ROOTFS" 2>/dev/null; then
    umount "$ROOTFS" 2>/dev/null || umount -lf "$ROOTFS" 2>/dev/null || true
fi

sync
udevadm settle 2>/dev/null || true

# Unmount loop device if it was found
if [[ -n "$LOOP_DEVICE" ]]; then
    info "Unmounting loop device $LOOP_DEVICE"
    losetup -d "$LOOP_DEVICE" 2>/dev/null || true
else
    info "No loop device found for $ROOTFS_PARTITION"
fi

info "System state recovered"
