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

# Disable unnecessary services to reduce boot time and resource usage
run_cmd systemctl disable --now \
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
 bootsplash-show-on-shutdown.service \
 chrony.service \
 docker.socket docker.service \
 apt-daily.timer \
 apt-daily-upgrade.timer \
 man-db.timer \
 2>/dev/null \
 || true

# Set default target to multi-user.target (non-graphical)
run_cmd systemctl set-default multi-user.target

# Disable wait online services
run_cmd systemctl disable --now NetworkManager-wait-online.service 2>/dev/null || true
run_cmd systemctl disable --now systemd-networkd-wait-online.service 2>/dev/null || true
