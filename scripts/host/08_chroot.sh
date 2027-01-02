#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Copy qemu-aarch64-static binary to the image's root filesystem
cp /usr/bin/qemu-aarch64-static \
    "$ROOTFS/usr/bin/"

# Register qemu-aarch64 with binfmt_misc for cross-architecture execution
# Check if binfmt_misc is already registered for qemu-aarch64
if [ ! -f /proc/sys/fs/binfmt_misc/qemu-aarch64 ]; then
    info "Registering qemu-aarch64 with binfmt_misc"
    sh -c 'echo ":qemu-aarch64:M:0:\x7fELF\x02\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\xb7\x00:\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff:/usr/bin/qemu-aarch64-static:F" > /proc/sys/fs/binfmt_misc/register'
else
    info "qemu-aarch64 is already registered with binfmt_misc"
fi

run_cmd cat /proc/sys/fs/binfmt_misc/qemu-aarch64

# Mount virtual filesystems for chroot environment
info "Mounting virtual filesystems to $ROOTFS"

mount --bind /dev "$ROOTFS/dev"
mount --bind /dev/pts "$ROOTFS/dev/pts"
mount -t proc proc "$ROOTFS/proc"
mount -t sysfs sysfs "$ROOTFS/sys"
mount --bind /run "$ROOTFS/run"

info "Mounted virtual filesystems"

SKIP_IMAGE_SETUP="${SKIP_IMAGE_SETUP:-0}"

if [[ "$SKIP_IMAGE_SETUP" == "1" ]]; then
    info "Skipping image setup script inside chroot environment"
else

    # Run the image setup script inside the chroot environment
    info "Running image setup script inside chroot environment"
    info "Set SKIP_IMAGE_SETUP=1 to skip image setup"
    chroot "$ROOTFS" "/usr/src/goatvision/scripts/image/image_setup.sh"

    info "Image setup script completed"
fi
