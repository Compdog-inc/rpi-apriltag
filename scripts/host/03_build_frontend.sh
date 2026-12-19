#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

SKIP_PACKAGE_INSTALL="${SKIP_PACKAGE_INSTALL:-0}"

if [[ "$SKIP_PACKAGE_INSTALL" == "1" ]]; then
    info "SKIP_PACKAGE_INSTALL is set to 1, skipping frontend package installation."
else
    info "Installing required packages for building the frontend..."
    info "Set SKIP_PACKAGE_INSTALL=1 to skip this step."

    if [[ -f "$REPO_ROOT/frontend/package.json" ]]; then
        info "Installing npm packages using pnpm..."

        if [[ -f "$REPO_ROOT/frontend/pnpm-lock.yaml" ]]; then
            run_cmd pnpm --dir "$REPO_ROOT/frontend" install --frozen-lockfile
        else
            run_cmd pnpm --dir "$REPO_ROOT/frontend" install
        fi

        info "Next.js dependencies installed successfully."
    else
        info "No package.json found in $REPO_ROOT/frontend. Skipping pnpm install."
    fi
fi

SKIP_FRONTEND_BUILD="${SKIP_FRONTEND_BUILD:-0}"

# Never skip frontend build if the out directory doesn't exist
if [[ ! -d "$REPO_ROOT/frontend/out" ]]; then
    SKIP_FRONTEND_BUILD=0
fi

if [[ "$SKIP_FRONTEND_BUILD" == "1" ]]; then
    info "Skipping frontend build step"
else
    info "Building frontend static export..."
    pnpm --dir "$REPO_ROOT/frontend" build
fi
