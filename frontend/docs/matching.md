---
title: Camera matching
description: Discover, activate, and identify physical cameras.
group: Using GoatVision
order: 1
---

# Camera matching

## Discovery and activation

Discovery refreshes automatically. Cards show the friendly name, physical hardware name and physical ID. Activate starts that camera’s pipeline; inactive cameras do not stream.

## Multiple cameras

Several cameras can run in parallel. They share a robot-pose tracker, but capture, calibration and stream settings are per camera.

## Disconnects and identity

Activated cameras remain in inventory when unplugged. Their stream shows a server-generated **CAMERA NOT CONNECTED** frame. Reconnects use physical identity, not the friendly name; duplicate names are allowed.

**Details** opens the camera on Dashboard. **Deactivate** stops its pipeline.

## Choosing between similar cameras

Use the physical hardware name and ID when two cameras share a friendly name. Rename is useful for roles such as Front or Rear, but it does not change hardware identity. When a camera is disconnected, its saved role and settings remain available so you can reconnect it without starting over.

![Two camera cards with duplicate friendly names and separate physical IDs highlighted](./images/camera-identity.png)

## A safe activation sequence

Activate one camera, confirm its preview, then activate the next. If a camera shows no supported capture mode, check whether the device is fully connected and whether its driver exposes a supported format. If a previously active camera is unplugged, its card remains visible; reconnecting it should restore its saved role and settings.
