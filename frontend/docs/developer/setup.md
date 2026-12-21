---
title: Setup and access
description: Build, launch, and connect on Windows or Orange Pi Zero 2W.
group: Developer guide
order: 0
---

# Setup and access

## Requirements

- CMake 3.28+, a C++23 compiler, Node.js and pnpm.
- The native build fetches OpenCV, Eigen, AprilTag, spdlog, fmt, uWebSockets, nlohmann/json and miniz.
- Build the frontend before installing: the native process serves its exported `web` directory.

```sh
pnpm --dir frontend build
cmake -S . -B build -DPLATFORM=windows
cmake --build build --target goatvision
cmake --install build
```

## Windows

Use `PLATFORM=windows`. Cameras are discovered through DirectShow and robot ports through Windows COM enumeration. Run the installed executable alongside its sibling `web` directory. Open `http://127.0.0.1:5800/dashboard` locally. Device reboot is not supported on Windows.

## Orange Pi Zero 2W

Use `PLATFORM=orangepi_zero_2w` and provide wiringOP under `/usr/src/wiringOP`; the build links `wiringPi`. USB cameras use V4L2 and stable `/dev/v4l` links when available. Serial ports are discovered under `/dev`. Radio uses `wlan0` and GPIO 25 in wiringOP numbering; the switch is active when the pin reads LOW.

For a flashable Orange Pi image, use [the imgtool image-building guide](./image-tool). You must provide a base image first in `build/orangepi-build/images/`; the tool does not download it. Get it from the [Orange Pi Zero 2W official support page](http://www.orangepi.org/html/hardWare/computerAndMicrocontrollers/service-and-support/Orange-Pi-Zero-2W.html) or the [official Orange Pi Google Drive image folder](https://drive.google.com/drive/folders/1wW6y2XFpMrFkv1IKqw5lZ2Ly-DssASDd).

From the repository root, run:

```sh
sudo scripts/imgtool.sh build
sudo scripts/imgtool.sh package
```

The first `build` creates the reusable cache image and can take around an hour and a half. For subsequent native changes run `sudo scripts/imgtool.sh build`; if frontend sources changed, run `sudo scripts/imgtool.sh build -f`. Use `package` when you need a flashable `.img.xz`. The tool requires root/sudo and a Debian or Ubuntu host with `apt`.

## URLs

```text
http://<device>:5800/dashboard
ws://<device>:5800/ws
http://<device>:5801/<camera-id>
```

The UI and binary control WebSocket share port 5800. MJPEG uses port 5801. For frontend development run `pnpm --dir frontend dev`; it still connects to the native WebSocket on port 5800.

## Before you launch

On Windows, keep the executable and its sibling `web` directory together; the native process checks for that directory at startup. On Orange Pi, provide wiringOP before configuring the native build. If a build reports missing dependencies, check the selected platform and compiler first, then rerun the build rather than changing platform-specific source files.

![Installed GoatVision directory showing the executable and sibling web folder](./images/install-layout.png)

## Confirm access

Open Dashboard after launch. If the page loads but shows a disconnected control channel, verify that the native process is running and that port 5800 is reachable. If the dashboard connects but no camera appears, continue to [Camera matching](../matching): the camera inventory is separate from the web connection.

On Orange Pi, Wi-Fi is useful while the robot is in development, but the radio override is a safety setting, not a requirement for camera operation. If you disable it and the GPIO switch is off, an active Wi-Fi connection may close. Use a wired connection or the physical switch before making changes that would otherwise leave you unable to reconnect.
