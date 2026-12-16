#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

cd /usr/src/goatvision/scripts/image

# Setup permissions
echo "Setting up permissions for image setup scripts..."
chmod +x ./*.sh

echo "Running 01_apt_install.sh"
./01_apt_install.sh

echo "Running 02_build.sh"
./02_build.sh

echo "Running 03_branding.sh"
./03_branding.sh

echo "Running 04_systemd_disable.sh"
./04_systemd_disable.sh

echo "Running 05_apt_purge.sh"
./05_apt_purge.sh

echo "Running 06_systemd_service.sh"
./06_systemd_service.sh

echo "Running 07_cleanup.sh"
./07_cleanup.sh

# Do i need to disable uart0 output?? double check

echo "Image setup complete!"
