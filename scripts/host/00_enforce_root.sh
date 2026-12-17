#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Make sure the script is run as root
if [ "$EUID" -ne 0 ]; then
    echo "Build script must be run as root. Please run with sudo or as root user." >&2
    exit 1
fi
