#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Cleanup temporary files in the root filesystem
echo "Cleaning up temporary files"
find "$ROOTFS/tmp" \
    -mindepth 1 -maxdepth 1 \
    -exec rm -rf -- {} +

find "$ROOTFS/var/tmp" \
    -mindepth 1 -maxdepth 1 \
    -exec rm -rf -- {} +

# Remove qemu-aarch64-static binary from the root filesystem
rm -f "$ROOTFS/usr/bin/qemu-aarch64-static"

# Truncate log files to reduce image size
find "$ROOTFS/var/log" \
    -type f \
    -exec truncate -s 0 {} +

# Reset machine-id to ensure a unique ID is generated on first boot
truncate -s 0 "$ROOTFS/etc/machine-id"
