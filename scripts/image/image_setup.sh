#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

cd /usr/src/goatvision/scripts/image

# Setup permissions
echo "Setting up permissions for image setup scripts..."
chmod +x ./*.sh

echo "Running 01_apt_install.sh"
./01_apt_install.sh

echo "Running 02_install_cmake.sh"
./02_install_cmake.sh

echo "Running 03_build.sh"
./03_build.sh

echo "Running 04_branding.sh"
./04_branding.sh

echo "Running 05_systemd_disable.sh"
./05_systemd_disable.sh

echo "Running 06_apt_purge.sh"
./06_apt_purge.sh

echo "Running 07_systemd_service.sh"
./07_systemd_service.sh

echo "Running 08_cleanup.sh"
./08_cleanup.sh

# Do i need to disable uart0 output?? double check

echo "Image setup complete!"
