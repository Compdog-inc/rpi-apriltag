---
title: Settings and maintenance
description: Global settings, radio safety, logs, and backups.
group: Using GoatVision
order: 3
---

# Settings and maintenance

## Device information

Settings shows version, platform, hardware, IP, uptime and disk usage. CPU, memory, temperature and network metrics retain a 60-second history. Unavailable sensors are displayed as unavailable.

The Device Metrics panel also shows pipeline timing averaged per frame across active cameras since the last one-second state update. The stacked chart breaks down camera waiting and frame copying, detection, pose/tracking, stream processing, MJPEG server work, replay recording, WebSocket work, and other pipeline overhead. Hardware frame grabbing is shown separately because it runs in parallel and includes the backend wait for a fresh frame; server work also overlaps the camera pipeline but is included in the displayed total for visibility. The frame count indicates when no new camera frames were processed.

## Radio and competition

Keep radio enabled defaults to **on** and overrides the GPIO kill switch. Turn it off before competition: wireless communication other than the official radio is prohibited. The global alert offers **Turn off** and **More details**. When disabled, the GPIO switch controls radio normally.

## Logs and backups

View Logs opens a live, paged viewer with search and level filters. Download Logs downloads the current file; both show page progress.

Import and Export Settings exchange a ZIP containing `cameras.json` and `global.json`; the robot serial port is stored with global settings. Missing files preserve existing settings. Factory Reset removes camera and robot serial settings and restores global defaults, including Keep radio enabled; it does not delete logs.

## Robot serial connection

Select a discovered Linux device or Windows COM port. The UI shows connection, robot time, recent pose availability and external pose mode. The selected port remains saved when unplugged.

## Field layout

The Field layout dropdown selects the field used for tag positions and robot pose. The available option is currently **Override 2027**. The selected name is saved in global settings.

## Radio safety in practice

Keep radio enabled is useful for development because it lets you view the robot camera without using the kill switch. It is not a competition-safe default: disable it before competition and verify that the physical switch behaves as expected. If disabling the override disconnects your current Wi-Fi session, reconnect through the switch or a wired connection rather than assuming the setting failed.

The Orange Pi implementation uses GPIO 37 (wiringOP pin 25), configured as an input with an internal pull-up. The switch is active when the pin reads LOW. Verify the physical header mapping against your board revision before wiring it; do not assume the wiringOP number is the same as the physical header pin number.

![Orange Pi Zero 2W kill-switch wiring diagram showing GPIO 37 / wiringOP pin 25, ground and the switch contacts](./images/radio-kill-switch-pins.png)

![Settings page showing radio override, serial port, logs and backup actions](./images/settings-maintenance.png)

## Backups and recovery

Export a ZIP before major changes. It contains the known settings files, including camera settings, robot serial settings and global settings. Import is additive for missing files: if an archive omits a file, the current setting for it is preserved. Factory Reset is different: it intentionally restores defaults, so export first if you might need to recover.

## Logs

Open View Logs to inspect the newest lines immediately; older pages continue loading for search. Search and level filters are local to the viewer. Download Logs produces the current log file from the same paged history. Live updates continue while the popup is open and stop when it closes.
