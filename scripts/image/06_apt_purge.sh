#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Purge unnecessary packages from the image to reduce size
apt purge -y \
    docker-ce docker-ce-cli containerd.io \
    nfs-common rpcbind rpcsvc-proto \
    openvpn network-manager-openvpn \
    apt-file aptitude aptitude-common \
    command-not-found \
    lirc \
    figlet toilet stress iozone3 f3 \
    iperf3 hping3 fping \
    iotop sysstat hdparm \
    evtest bluetooth bluez bluez-tools alsa-utils autoconf automake bison flex m4 dkms \
    git git-man git-lfs subversion mercurial \
    build-essential gcc g++ cpp clang llvm lld lldb \
    gfortran \
    make cmake ninja-build meson \
    libtool autotools-dev pkg-config \
    binutils binutils-dev nasm yasm \
    gdb gdbserver \
    strace ltrace \
    dpkg-dev fakeroot devscripts \
    patch diffutils gettext gawk \
    swig ccache \
    cppcheck clang-tidy \
    python3-dev python3-venv python3-pip \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    2>/dev/null || true

apt autoremove --purge || true
apt clean  || true
apt autoclean || true

# Remove apt lists to reduce image size
echo "Removing apt lists"
rm -rf /var/lib/apt/lists/*
