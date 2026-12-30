---
title: Troubleshooting
description: Diagnose camera, radio, serial, and UI issues.
group: Using GoatVision
order: 4
---

# Troubleshooting

## No camera appears

- Check USB power and data, reconnect the camera, and inspect Camera matching.
- On Orange Pi, verify V4L2 device visibility and permissions. On Windows, verify DirectShow can enumerate the camera.
- Inspect logs if discovery is empty; inactive cameras are not streamed.

## Stream or detection problems

- Activate the camera and verify its capture mode. Try a lower resolution or frame rate if processing is slow.
- Check focus, lighting, exposure, decision margin and tag IDs.
- For 3D, verify calibration and robot-to-camera mounting.
- An activated disconnected camera shows a server-generated placeholder.

## Radio and serial

If Wi-Fi disconnects after disabling Keep radio enabled, use the physical switch or a wired connection to reconnect. Serial requires 115200 baud, 8N1 and no flow control. Check the selected port and clock synchronization. Distance-heading trig requires recent robot feedback.

## A useful diagnostic order

1. Confirm the web connection and device state.
2. Confirm the camera is discovered and activated.
3. Confirm the preview changes when you move the camera.
4. Confirm targets appear before enabling 3D.
5. Confirm calibration and mounting before investigating filter behavior.

This order separates transport, capture, detection and localization. Changing all four at once makes it harder to know which change helped.

![Troubleshooting example showing a connected camera, a disconnected camera and log controls](./images/troubleshooting.png)

## Collecting useful evidence

If an issue persists, record the platform, camera model, capture mode, whether it happens immediately or after a delay, and the last relevant log lines. For pose issues, include whether it happens with one or multiple tags and whether robot feedback is connected. For a camera that only fails after a period of time, note whether the preview stops, the device disconnects, or detections simply disappear.
