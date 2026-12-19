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


    # Install NVM if not already installed
    export NVM_DIR="${NVM_DIR:-$HOME/.nvm}"

    if [[ ! -s "$NVM_DIR/nvm.sh" ]]; then
        info "Installing NVM..."

        run_cmd bash -c \
            'curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.42.0/install.sh | bash'
    else
        info "NVM is already installed. Skipping."
    fi

    # Load NVM into the current shell
    if [[ -s "$NVM_DIR/nvm.sh" ]]; then
        source "$NVM_DIR/nvm.sh"
    else
        echo "NVM installation failed: nvm.sh not found." >&2
        exit 1
    fi

    # Install Node.js 26 if not already installed
    if ! nvm ls 26 | grep -qE 'v26\.'; then
        info "Installing Node.js 26..."
        run_cmd nvm install 26
    else
        info "Node.js 26 is already installed. Skipping."
    fi

    # Activate Node.js 26
    run_cmd nvm use 26

    # Install Corepack if not already installed
    if ! command -v corepack >/dev/null 2>&1; then
        info "Installing Corepack..."
        run_cmd npm install -g corepack
    else
        info "Corepack is already installed. Skipping."
    fi

    # Enable pnpm through Corepack
    if ! command -v pnpm >/dev/null 2>&1; then
        info "Enabling pnpm..."
        run_cmd corepack enable pnpm
    else
        info "pnpm is already available. Skipping enable."
    fi

    # Verify installations
    info "Node.js version: $(node -v)"
    info "npm version: $(npm -v)"
    info "Corepack version: $(corepack --version)"
    info "pnpm version: $(pnpm -v)"
fi
