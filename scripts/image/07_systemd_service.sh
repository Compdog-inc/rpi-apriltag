#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Copy goatvision systemd service file to systemd directory
echo "Copying goatvision systemd service file to /etc/systemd/system/"
cp -f /usr/src/goatvision/scripts/image/goatvision.service /etc/systemd/system/goatvision.service

# Reload systemd and enable the goatvision service to start on boot
systemctl daemon-reload
systemctl enable goatvision.service
