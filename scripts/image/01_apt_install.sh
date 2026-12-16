#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Update and upgrade packages
apt update
apt upgrade -y

# Install packages to build goatvision
apt install -y cmake ninja-build
