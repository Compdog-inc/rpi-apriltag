#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Make sure we are running as root
. ./00_enforce_root.sh

# Setup permissions
echo "Setting up permissions for build scripts..."
chmod +x ./*.sh

echo "Running 01_apt_install.sh"
. ./01_apt_install.sh

echo "Running 02_setup_env.sh"
. ./02_setup_env.sh

echo "Running 03_copy_image.sh"
. ./03_copy_image.sh

echo "Running 04_grow_partition.sh"
. ./04_grow_partition.sh

echo "Running 05_mount_image.sh"
. ./05_mount_image.sh

echo "Running 06_copy_source.sh"
. ./06_copy_source.sh

echo "Running 07_chroot.sh"
. ./07_chroot.sh

echo "Image setup completed successfully!"

echo "Running 08_cleanup.sh"
. ./08_cleanup.sh

echo "Running 09_unmount_image.sh"
. ./09_unmount_image.sh

echo "Running 10_trim_image.sh"
. ./10_trim_image.sh

echo "Running 11_compress_image.sh"
. ./11_compress_image.sh

echo "Build process completed successfully!"
