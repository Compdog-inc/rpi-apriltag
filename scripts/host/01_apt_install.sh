#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

SKIP_PACKAGE_INSTALL="${SKIP_PACKAGE_INSTALL:-0}"

if [[ "$SKIP_PACKAGE_INSTALL" == "1" ]]; then
    info "SKIP_PACKAGE_INSTALL is set to 1, skipping package update and installation."
else
    info "Installing required packages for building the image..."
    info "Set SKIP_PACKAGE_INSTALL=1 to skip this step."

    # Install required packages for building the image
    run_cmd apt-get update

    run_cmd apt-get install -y \
        git \
        qemu-user-static \
        binfmt-support \
        debootstrap \
        parted \
        fdisk \
        kpartx \
        rsync \
        file \
        util-linux
fi
