#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

info() {
    if [[ "$QUIET" == "1" ]]; then
        return
    fi
    echo "[image_setup] $1"
}

run_cmd() {
  if [ "${QUIET}" == "1" ]; then
    "$@" >/dev/null
  else
    "$@"
  fi
}

# Copy goatvision systemd service file to systemd directory
info "Copying goatvision systemd service file to /etc/systemd/system/"
cp -f /usr/src/goatvision/scripts/image/goatvision.service /etc/systemd/system/goatvision.service

# Reload systemd and enable the goatvision service to start on boot
run_cmd systemctl daemon-reload
run_cmd systemctl enable goatvision.service
