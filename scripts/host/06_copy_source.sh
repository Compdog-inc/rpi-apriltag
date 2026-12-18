#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Copy the source code from the host machine to the image's root filesystem
export GOATVISION_SRC="$ROOTFS/usr/src/goatvision"
mkdir -p "$GOATVISION_SRC"

info "Building the frontend static export on the host..."
run_cmd pnpm --dir "$REPO_ROOT/frontend" build

rsync -a --delete \
  --exclude='.git/' \
  --filter=':- .gitignore' \
  "$REPO_ROOT/" "$GOATVISION_SRC/"

# The static export is normally ignored by rsync, but is required for installation.
mkdir -p "$GOATVISION_SRC/frontend/out"
rsync -a --delete "$REPO_ROOT/frontend/out/" "$GOATVISION_SRC/frontend/out/"

# Update image script permissions
export IMAGE_SETUP_SCRIPT="$GOATVISION_SRC/scripts/image/image_setup.sh"
chmod +x "$IMAGE_SETUP_SCRIPT"
