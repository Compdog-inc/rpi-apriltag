#!/bin/bash

#
# build_image.sh - Complete build pipeline for goatvision image.
#
#   Required environment variables:
#       BASE_IMAGE - Path to the base image file (e.g., Orangepizero2w_1.0.0_debian_bookworm_server_linux6.1.31.img).
#       OUTPUT_IMAGE - Path to the output image file (e.g., goatvision-v1.0.0-linuxarm64_orangepizero2w.img).
#
#   Optional environment configuration variables:
#       SKIP_PACKAGE_INSTALL - If set to 1, will skip package installation step.
#       SKIP_FRONTEND_BUILD - If set to 1, will skip frontend build step,
#                               note that if the frontend output directory does not exist,
#                               this will be ignored and the frontend will be built.
#       SKIP_IMAGE_COPY - If set to 1, will skip copying the base image to the output image.
#                           Use when the output image already exists and you want to
#                           continue using it.
#       SKIP_IMAGE_SETUP - If set to 1, will skip the image setup script.
#                           Use when output image is already setup and you want to just
#                           trim or compress it.
#       SKIP_IMAGE_TRIM - If set to 1, will skip trimming the image.
#       SKIP_IMAGE_COMPRESS - If set to 1, will skip compressing the image.
#       REMOVE_OUTPUT_IMAGE - If set to 1, will remove the uncompressed output image after compression.
#       QUIET - If set to 1, will suppress output from the script except for errors and build output (also passed to image setup script).
#
#   Optional environment configuration variables passed to image setup script:
#       BUILD_ONLY - If set to 1, will not install or cleanup the image after building goatvision.
#       BUILD_FROM_CACHE - If set to 1, will skip setting up the image or building libraries.
#       SKIP_CMAKE_CONFIGURE - If set to 1, will skip the CMake configure step and only build goatvision.
#
#       Example:
#
#           First, create a build cache image that is set up but not installed or cleaned
#               BUILD_ONLY=1
#
#           Then, whenever you change goatvision source code, you can rebuild it without having to set up the image again
#               BUILD_ONLY=1 BUILD_FROM_CACHE=1 SKIP_CMAKE_CONFIGURE=1
#               Setting them to 1 will skip both image setup and image install/cleanup, essentially just running cmake build.
#
#           Finally, to build and then finalize this image
#               BUILD_FROM_CACHE=1 SKIP_CMAKE_CONFIGURE=1
#               This will skip image setup but will build and finalize the image still.
#
#           To speed up iteration, you can keep a build cache image and copy it before doing a install + cleanup build
#
#       Note that if making a build cache image, you should skip trimming and compressing the image, as those steps will make it harder to reuse the image for future builds.
#       Additionally, when building from cache, do not skip image setup, as that script is what builds the code.
#           It is also recommended to keep image copy enabled so that you can keep the build cache image intact for future builds.
#           You may also want to skip package installation if you are using a build cache image, as the packages should already be installed.
#
#   Instead of calling this script directly, it is recommended to use the imgtool.sh script in the scripts directory.
#

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

export QUIET="${QUIET:-0}"

info() {
    if [[ "$QUIET" == "1" ]]; then
        return
    fi
    echo "[build_image] $1"
}

run_cmd() {
  if [ "${QUIET}" == "1" ]; then
    "$@" >/dev/null
  else
    "$@"
  fi
}

# Make sure we are running as root
. ./00_enforce_root.sh

# Setup permissions
info "Setting up permissions for build scripts..."
chmod +x ./*.sh

info "Running 01_apt_install.sh"
. ./01_apt_install.sh

info "Running 02_setup_env.sh"
. ./02_setup_env.sh

info "Running 03_build_frontend.sh"
. ./03_build_frontend.sh

# Lockfile to detect incomplete builds and prevent concurrent builds
LOCKFILE="$WORKSPACE/build_image.lock"
if [[ -f "$LOCKFILE" ]]; then
    echo "ERROR: Lockfile already exists, possible incomplete build" >&2
    echo "Attempting to fix system state" >&2
    . ./99_recover_system.sh
    echo "Fixed system state, continuing build..." >&2
fi
touch "$LOCKFILE"

info "Running 04_copy_image.sh"
. ./04_copy_image.sh

info "Running 05_grow_partition.sh"
. ./05_grow_partition.sh

info "Running 06_mount_image.sh"
. ./06_mount_image.sh

info "Running 07_copy_source.sh"
. ./07_copy_source.sh

info "Running 08_chroot.sh"
. ./08_chroot.sh

info "Image setup completed successfully!"

info "Running 09_cleanup.sh"
. ./09_cleanup.sh

info "Running 10_unmount_image.sh"
. ./10_unmount_image.sh

# SKIP_IMAGE_TRIM: If set to 1, will skip trimming the image
SKIP_IMAGE_TRIM="${SKIP_IMAGE_TRIM:-0}"

if [[ "$SKIP_IMAGE_TRIM" == "1" ]]; then
    info "Skipping image trim step"

    info "Unmounting loop device..."
    losetup -d "$LOOP_DEVICE"
else
    info "Trimming image..."
    info "Set SKIP_IMAGE_TRIM=1 to skip this step."

    info "Running 11_trim_image.sh"
    . ./11_trim_image.sh
fi

# SKIP_IMAGE_COMPRESS: If set to 1, will skip compressing the image
SKIP_IMAGE_COMPRESS="${SKIP_IMAGE_COMPRESS:-0}"

if [[ "$SKIP_IMAGE_COMPRESS" == "1" ]]; then
    info "Skipping image compress step"
else
    info "Compressing image..."
    info "Set SKIP_IMAGE_COMPRESS=1 to skip this step."

    info "Running 12_compress_image.sh"
    . ./12_compress_image.sh
fi

# Delete lockfile
rm -f "$LOCKFILE"

info "Build process completed successfully!"
