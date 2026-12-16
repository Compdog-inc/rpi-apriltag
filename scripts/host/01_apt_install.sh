#!/bin/bash

# Install required packages for building the image
apt update

apt install -y \
    git \
    qemu-user-static \
    binfmt-support \
    debootstrap \
    parted \
    fdisk \
    kpartx \
    rsync \
    file \
    util-linux
