#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

run_cmd() {
  if [ "${QUIET}" == "1" ]; then
    "$@" >/dev/null
  else
    "$@"
  fi
}

# Update and upgrade packages
run_cmd apt-get update

# Purge large packages to speed up upgrade
run_cmd apt-get purge -y \
    docker-ce docker-ce-cli containerd.io

export DEBIAN_FRONTEND=noninteractive
run_cmd apt-get -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold" upgrade -y

# Install packages to build goatvision
run_cmd apt-get install -y \
    cmake \
    ninja-build \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-tools \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    libv4l-dev \
    pkg-config
