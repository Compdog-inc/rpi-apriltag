---
title: Dashboard and camera controls
description: Preview, select, rename, and tune a camera.
group: Using GoatVision
order: 0
---

# Dashboard and camera controls

## Live preview

The preview contains the processed stream and fullscreen control. It preserves the entire frame, including portrait video. The live badge describes camera activity; FPS, latency and frames processed appear beside the camera name.

Duplicate camera names remain separate selectable entries. Rename changes only the display name, not physical identity.

## Capture controls

- Capture mode sets resolution, format and advertised frame rate.
- Exposure, brightness, gain and backlight compensation use discovered hardware ranges when available. Ranges are saved for offline use.
- Auto exposure is reapplied after the first frame. Manual exposure is disabled while auto exposure is enabled.
- Contrast is a software control below camera gain. Its neutral value is 1.0; lower values move pixels toward middle gray (0 produces a flat mid-gray frame), and higher values increase the difference from middle gray. It adjusts the frame before detection and is also visible in the processed stream.

## Stream controls

Orientation supports normal, 90° clockwise, 180°, and 90° counterclockwise. Resolution is halved to the first option at or below 320 × 240; 1280 × 720 therefore includes 320 × 180. FPS offers 15, 30, 60 and the capture mode rate, never exceeding it. Stream processing happens after annotations.

## Targets and field view

Detected targets shows IDs and available 3D data. The field view shows raw and filtered pose when available: the taller marker is filtered and the shorter marker is raw. No pose is displayed when no tag is visible.

## Tuning without losing context

Start from a stable capture mode, then adjust one control at a time. If the image is dark or motion-blurred, start with exposure; if it is noisy or clipped, check gain and lighting before increasing detector sensitivity. The preview is the final processed image, so stream orientation and resolution should not be used to diagnose detector input.

![Dashboard preview and camera controls with capture, stream and detection sections labeled](./images/dashboard-controls.png)

## Reading the field view

The raw marker helps you see what the current vision estimate is doing; the filtered marker is the shared tracked result. Compare them when a camera is stationary before changing filter settings. If the raw pose is stable but filtered pose is not, investigate external feedback or temporal matching rather than immediately changing camera calibration.

When several cameras are active, remember that the selected camera controls belong to that camera, while the field pose is shared across the robot. The source camera shown with a pose is the camera that contributed that observation.
