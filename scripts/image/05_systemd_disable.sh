#!/bin/bash

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

# Disable unnecessary services to reduce boot time and resource usage
systemctl disable --now \
 bluetooth.service \
 containerd.service \
 openvpn.service \
 lircd.service \
 lircd.socket \
 lm-sensors.service \
 smartmontools.service \
 sysstat.service \
 vnstat.service \
 haveged.service \
 unattended-upgrades.service \
 rpcbind.service \
 rpcbind.socket \
 e2scrub_reap.service \
 bootsplash-hide-when-booted.service \
 bootsplash-show-on-shutdown.service

systemctl disable --now chrony.service

systemctl disable --now docker.socket docker.service

systemctl set-default multi-user.target

systemctl disable --now \
 apt-daily.timer \
 apt-daily-upgrade.timer \
 man-db.timer

systemctl disable --now NetworkManager-wait-online.service 2>/dev/null || true
systemctl disable --now systemd-networkd-wait-online.service 2>/dev/null || true
