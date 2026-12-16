#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Flush filesystem writes
echo "Flushing filesystem writes"
sync

# Unmount virtual filesystems from chroot environment
echo "Unmounting virtual filesystems from $ROOTFS"

umount "$ROOTFS/run"
umount "$ROOTFS/sys"
umount "$ROOTFS/proc"
umount "$ROOTFS/dev/pts"
umount "$ROOTFS/dev"

echo "Unmounted virtual filesystems"

# Used for later shrinking the image
echo "Measuring image size"
export USED_BYTES=$(df -B1 --output=used "$ROOTFS" | tail -n 1 | tr -d ' ')
echo "Used bytes: $USED_BYTES"

echo "Unmounting root filesystem"
umount "$ROOTFS"
