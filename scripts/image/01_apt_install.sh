#!/bin/bash

# Update and upgrade packages
apt update
apt upgrade -y

# Install packages to build goatvision
apt install -y cmake ninja-build
