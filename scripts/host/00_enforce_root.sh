#!/bin/bash

# Make sure the script is run as root
if [ "$EUID" -ne 0 ]; then
    echo "Build script must be run as root. Please run with sudo or as root user."
    exit 1
fi
