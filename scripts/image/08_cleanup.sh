#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Cleanup after building goatvision
echo "Cleaning up build artifacts and source code"
cd /root
rm -rf /usr/src/goatvision
