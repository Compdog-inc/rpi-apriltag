#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

info() {
    if [[ "$QUIET" == "1" ]]; then
        return
    fi
    echo "[image_setup] $1"
}

# Cleanup after building goatvision
info "Cleaning up build artifacts and source code"
cd /root
rm -rf /usr/src/goatvision
