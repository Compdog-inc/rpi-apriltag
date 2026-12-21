---
title: Documentation
description: Set up GoatVision, operate cameras, and learn how to extend the codebase.
group: Start here
order: 0
---

# GoatVision documentation

GoatVision is a vision coprocessor for camera monitoring and AprilTag-based robot localization. The browser controls the device; the native process discovers cameras, processes frames, and optionally exchanges pose data with a robot.

## Choose a starting point

- [Install GoatVision on Orange Pi](./setup) — flash a microSD card and get started without building.
- [Setup and access](./developer/setup) — developer build, launch, and connection instructions.
- [First camera walkthrough](./quickstart) — activate a camera and verify detection.
- [Dashboard and camera controls](./dashboard) — tune capture, streaming, and detection.
- [Developer guide](./developer/structure) — understand the repository and where to make changes.
- [Orange Pi image tool](./developer/image-tool) — provide a base image and build or package a flashable image.

## What runs where

The native process owns capture and processing. The browser owns navigation, controls, and visualization. Camera streams are separate from the WebSocket control channel.

## Competition safety

Keep radio enabled defaults to **on** and overrides the GPIO kill switch. Turn it off before competition: wireless communication other than the official radio is prohibited. See [Settings and maintenance](./settings).

## A practical first visit

If this is a new installation, start with [Install GoatVision on Orange Pi](./setup), then follow [First camera walkthrough](./quickstart). You do not need to enable 3D localization to view a camera: activate it first, confirm that its image is useful, and only then add calibration and mounting information. This keeps capture problems separate from pose problems.

![GoatVision workspace overview with the sidebar, camera preview and settings navigation highlighted](./images/workspace-overview.png)

## Finding your way around

The sidebar stays available across pages. **Dashboard** is where you work with one selected camera; **Camera matching** is where you discover and activate physical cameras; **Settings** holds device-wide controls and maintenance. Documentation is separate from the live device connection, so you can keep this guide open while working through a setup.
