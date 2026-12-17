#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Flush filesystem writes
echo "Flushing filesystem writes"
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

echo "Checking whether partition is mounted..."

if findmnt -rn -S "$ROOTFS_PARTITION" >/dev/null; then
    echo "ERROR: Partition is still mounted:" >&2
    findmnt -S "$ROOTFS_PARTITION" >&2
    exit 1
fi

echo "Checking for processes using partition..."

if fuser "$ROOTFS_PARTITION" 2>/dev/null; then
    echo "ERROR: Partition is still being used by another process" >&2
    exit 1
fi

echo "Filesystem is available"

echo "Checking filesystem..."
e2fsck -f "$ROOTFS_PARTITION"

TARGET_BYTES=$((USED_BYTES + PADDING_BYTES))
TARGET_MIB=$(((TARGET_BYTES + 1024*1024 - 1) / (1024*1024)))

echo "Used space: $((USED_BYTES / 1024 / 1024)) MiB"
echo "Target filesystem: ${TARGET_MIB} MiB"

echo "Checking ext4 minimum size..."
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
    echo "ERROR: Target size is below ext4's estimated minimum." >&2
    echo "Minimum filesystem size: $((MIN_BYTES / 1024 / 1024)) MiB" >&2
    if [[ "$FORCE_RESIZE" != 1 ]]; then
        echo "Aborting. Use FORCE_RESIZE=1 to override." >&2
        exit 1
    fi
    echo "Forcing resize anyway" >&2
fi

echo "Shrinking filesystem..."
resize2fs -f "$ROOTFS_PARTITION" "${TARGET_MIB}M"
e2fsck -f "$ROOTFS_PARTITION"

echo "Reading resized filesystem dimensions..."
BLOCK_COUNT=$(dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null |
    awk -F: '/^Block count:/ {gsub(/ /,"",$2); print $2}')
BLOCK_SIZE=$(dumpe2fs -h "$ROOTFS_PARTITION" 2>/dev/null |
    awk -F: '/^Block size:/ {gsub(/ /,"",$2); print $2}')

FS_BYTES=$((BLOCK_COUNT * BLOCK_SIZE))
FS_SECTORS=$(((FS_BYTES + SECTOR_SIZE - 1) / SECTOR_SIZE))

# Detach the loop device
losetup -d "$LOOP_DEVICE"

echo "Calculating new partition and image size..."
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

echo "Resizing partition..."
parted ---pretend-input-tty "$OUTPUT_IMAGE" unit s resizepart 1 "${END}s" <<< "Yes"

echo "Trimming image file..."
truncate -s "$FINAL_BYTES" "$OUTPUT_IMAGE"

echo "Verifying final image..."
export LOOP_DEVICE=$(losetup --find --show --partscan "$OUTPUT_IMAGE")
e2fsck -f "${LOOP_DEVICE}p1"
losetup -d "$LOOP_DEVICE"

echo
echo "Image trimming complete."
echo "Final image size: $((FINAL_BYTES / 1024 / 1024 / 1024)) GiB"
echo "Image: $OUTPUT_IMAGE"
