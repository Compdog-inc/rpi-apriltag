---
title: First camera walkthrough
description: Activate a camera and verify detection and optional 3D localization.
group: Start here
order: 2
---

# First camera walkthrough

## 1. Activate a camera

Open [Camera matching](./matching). Connected cameras are discovered automatically. Select **Activate** on the camera you want to use; inactive cameras do not stream.

![Camera matching card with the Activate button highlighted](./images/quickstart-activate.png)

## 2. Configure capture

Open [Dashboard](./dashboard) and select the camera. Set capture mode, exposure and detection controls. **Details** on a matching card opens that camera directly.

![Dashboard camera selector and capture controls highlighted](./images/quickstart-capture.png)

## 3. Verify detection

Present a Circle21h7 tag. Detected targets shows IDs and available 3D data. If nothing appears, check focus, exposure, tag IDs and decision margin.

![A visible AprilTag and its detected target entry highlighted](./images/quickstart-detection.png)

## 4. Enable 3D if needed

Add calibration, set the robot-to-camera transform, and enable 3D AprilTag mode. Verify the pose against a known tag before relying on it. See [Calibration and 3D detection](./calibration).

![Calibration dialog and enabled 3D mode with a pose marker visible](./images/quickstart-3d.png)

## What a good first test looks like

Use one camera and one clearly visible tag at first. Keep it in focus, avoid strong glare, and give the detector several seconds to settle. The goal is to separate three questions: can the camera capture, can the detector see the tag, and can the calibrated pose agree with the physical setup? Answer them in that order.

![A single AprilTag centered in a clear camera preview with detected-target information visible](./images/first-tag.png)

## If something is wrong

If there is no preview, check activation and capture mode before touching detector settings. If the preview is clear but no target appears, check tag family and ID filtering. If targets appear but 3D is disabled, add calibration first. If 3D is enabled but the pose is wrong, check the robot-to-camera transform and field tag identity rather than immediately changing filters.

Once the first camera works, activate another camera and repeat the check independently. This makes it easier to identify whether an issue belongs to one camera or to the shared robot pose.
