#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

echo "[build_image] Trimming output image"

# Flush filesystem writes
info "Flushing filesystem writes"
sync

PADDING_BYTES=$((256 * 1024 * 1024))  # 256 MiB
SECTOR_SIZE=512
ALIGN_SECTORS=8192  # 4 MiB alignment

FORCE_RESIZE=1 # force resizing

TYPE=$(blkid -o value -s TYPE "$ROOTFS_PARTITION")
if [[ "$TYPE" != "ext4" ]]; then
    echo "Expected ext4, found: $TYPE" >&2
    exit 1
fi

info "Checking whether partition is mounted..."

if findmnt -rn -S "$ROOTFS_PARTITION" >/dev/null; then
    echo "ERROR: Partition is still mounted:" >&2
    findmnt -S "$ROOTFS_PARTITION" >&2
    exit 1
fi

info "Checking for processes using partition..."

if fuser "$ROOTFS_PARTITION" 2>/dev/null; then
    echo "ERROR: Partition is still being used by another process" >&2
    exit 1
fi

info "Filesystem is available"

info "Checking filesystem..."
run_cmd e2fsck -pf "$ROOTFS_PARTITION"

TARGET_BYTES=$((USED_BYTES + PADDING_BYTES))
TARGET_MIB=$(((TARGET_BYTES + 1024*1024 - 1) / (1024*1024)))

info "Used space: $((USED_BYTES / 1024 / 1024)) MiB"
info "Target filesystem: ${TARGET_MIB} MiB"

info "Checking ext4 minimum size..."
MIN_BLOCKS=$(resize2fs -P "$ROOTFS_PARTITION" 2>&1 |
    awk '/Estimated minimum size/ {print $NF}')
BLOCK_SIZE=$(dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null |
    awk -F: '/^Block size:/ {gsub(/ /,"",$2); print $2}')

if [[ -z "$MIN_BLOCKS" || -z "$BLOCK_SIZE" ]]; then
    echo "Could not determine filesystem minimum size." >&2
    exit 1
fi

MIN_BYTES=$((MIN_BLOCKS * BLOCK_SIZE))

if (( TARGET_BYTES < MIN_BYTES )); then
    if [[ "$FORCE_RESIZE" != 1 ]]; then
        echo "ERROR: Target size is below ext4's estimated minimum." >&2
        echo "Minimum filesystem size: $((MIN_BYTES / 1024 / 1024)) MiB" >&2
        echo "Aborting. Use FORCE_RESIZE=1 to override." >&2
        exit 1
    fi

    info "Warning: Forcing resize even though target size is below ext4's estimated minimum."
    info "Minimum filesystem size: $((MIN_BYTES / 1024 / 1024)) MiB"
fi

info "Shrinking filesystem..."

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

run_resize2fs -f "$ROOTFS_PARTITION" "${TARGET_MIB}M"
run_cmd e2fsck -pf "$ROOTFS_PARTITION"

info "Reading resized filesystem dimensions..."
BLOCK_COUNT=$(dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null |
    awk -F: '/^Block count:/ {gsub(/ /,"",$2); print $2}')
BLOCK_SIZE=$(dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null |
    awk -F: '/^Block size:/ {gsub(/ /,"",$2); print $2}')

FS_BYTES=$((BLOCK_COUNT * BLOCK_SIZE))
FS_SECTORS=$(((FS_BYTES + SECTOR_SIZE - 1) / SECTOR_SIZE))

# Detach the loop device
losetup -d "$LOOP_DEVICE"

info "Calculating new partition and image size..."
START=$(parted -m "$OUTPUT_IMAGE" unit s print |
    awk -F: '$1=="1" {gsub(/s/,"",$2); print $2}')

if [[ -z "$START" ]]; then
    echo "Could not determine partition start." >&2
    exit 1
fi

NEEDED_SECTORS=$((FS_SECTORS + 2048))
PARTITION_SECTORS=$(((NEEDED_SECTORS + ALIGN_SECTORS - 1) / ALIGN_SECTORS * ALIGN_SECTORS))
END=$((START + PARTITION_SECTORS - 1))
FINAL_BYTES=$(((END + 1) * SECTOR_SIZE))

info "Resizing partition..."

run_parted_resize() {
    local end_sector="$1"
    if [[ "$QUIET" == "1" ]]; then
        parted ---pretend-input-tty "$OUTPUT_IMAGE" unit s resizepart 1 "${end_sector}s" \
            2> >(grep -vF 'Warning: Shrinking a partition can cause data loss, are you sure you want to continue?' >&2) \
            > /dev/null <<< "Yes"
    else
        parted ---pretend-input-tty "$OUTPUT_IMAGE" unit s resizepart 1 "${end_sector}s" > /dev/null <<< "Yes"
    fi
}

run_parted_resize "$END"

info "Trimming image file..."
truncate -s "$FINAL_BYTES" "$OUTPUT_IMAGE"

info "Verifying final image..."
export LOOP_DEVICE=$(losetup --find --show --partscan "$OUTPUT_IMAGE")
run_cmd e2fsck -pf "${LOOP_DEVICE}p1"
losetup -d "$LOOP_DEVICE"

info "Image trimming complete."
info "Final image size: $((FINAL_BYTES / 1024 / 1024 / 1024)) GiB"
info "Image: $OUTPUT_IMAGE"
