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

echo "Running 04_mount_image.sh"
. ./04_mount_image.sh

echo "Running 05_copy_source.sh"
. ./05_copy_source.sh

echo "Running 06_chroot.sh"
. ./06_chroot.sh

echo "Build process completed successfully!"
