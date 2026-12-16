#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Update and upgrade packages
apt update

# Purge large packages to speed up upgrade
apt purge -y \
    docker-ce docker-ce-cli containerd.io

DEBIAN_FRONTEND=noninteractive
apt -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold" upgrade -y

# Install packages to build goatvision
apt install -y cmake ninja-build
