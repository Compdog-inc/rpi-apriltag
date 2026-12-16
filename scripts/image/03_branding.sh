#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Update branding to include goatvision

# Disable MOTD tips and updates
sed -i 's/^MOTD_DISABLE=""/MOTD_DISABLE="header tips updates"/' /etc/default/orangepi-motd

# Print goatvision version when logging in via SSH or console
sed -i '/^$/i goatvision 1.0.0' /etc/issue
grep -qxF 'goatvision 1.0.0' /etc/issue.net || sed -i '$a\goatvision 1.0.0' /etc/issue.net
