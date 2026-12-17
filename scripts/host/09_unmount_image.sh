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

sync
udevadm settle

echo "Verifying root filesystem is unmounted..."

if findmnt -rn -S "$ROOTFS_PARTITION" >/dev/null; then
    echo "ERROR: $ROOTFS_PARTITION is still mounted:" >&2
    findmnt -S "$ROOTFS_PARTITION" >&2
    echo "Please continue later with 'sudo SKIP_IMAGE_COPY=1 SKIP_IMAGE_SETUP=1 ./build_image.sh'" >&2
    exit 1
fi

echo "Root filesystem successfully unmounted"
