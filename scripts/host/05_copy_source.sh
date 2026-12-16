#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Copy the source code from the host machine to the image's root filesystem
export GOATVISION_SRC="$ROOTFS/usr/src/goatvision"
mkdir -p "$GOATVISION_SRC"
git -C "$REPO_ROOT" archive HEAD | tar -x -C "$GOATVISION_SRC"

# Update image script permissions
export IMAGE_SETUP_SCRIPT="$GOATVISION_SRC/scripts/image/image_setup.sh"
chmod +x "$IMAGE_SETUP_SCRIPT"
