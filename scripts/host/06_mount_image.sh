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

read -r fs_blocks fs_bsize < <(
    dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null | awk -F: '
        /^Block count:/ { gsub(/[[:space:]]/, "", $2); blocks = $2 }
        /^Block size:/  { gsub(/[[:space:]]/, "", $2); bsize  = $2 }
        END { if (blocks != "" && bsize != "") print blocks, bsize }
    '
)

if [[ -z "${fs_blocks:-}" || -z "${fs_bsize:-}" ]]; then
    echo "Failed to read ext4 block metadata from $ROOTFS_PARTITION" >&2
    exit 1
fi

dev_bytes=$(blockdev --getsize64 "$ROOTFS_PARTITION")
dev_blocks=$((dev_bytes / fs_bsize))

run_resize2fs() {
    local rc=0

    if [[ "${QUIET:-0}" == "1" ]]; then
        resize2fs "$@" >/dev/null 2> >(
            awk '!/^resize2fs / { print > "/dev/stderr" }'
        ) || rc=$?
    else
        resize2fs "$@" || rc=$?
    fi

    return "$rc"
}

if (( fs_blocks < dev_blocks )); then
    info "Resizing root filesystem (from $fs_blocks to $dev_blocks blocks)"
    run_resize2fs -f "$ROOTFS_PARTITION"
    info "Root filesystem resized"
else
    info "Root filesystem already resized"
fi

if [ "${QUIET}" != "1" ]; then
    dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null | grep -E 'Block count|Block size'
fi

info "Mounting root filesystem"
mount "$ROOTFS_PARTITION" "$ROOTFS"

info "Mounted root filesystem partition $ROOTFS_PARTITION to $ROOTFS"

run_cmd cat "$ROOTFS/etc/os-release"
run_cmd cat "$ROOTFS/etc/debian_version"
