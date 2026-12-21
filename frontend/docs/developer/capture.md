---
title: Capture and platform classes
description: Camera threads, platform APIs, and frame processing.
group: Developer guide
order: 4
---

# Capture and platform classes

## Camera and frame handoff

`Camera` wraps `cv::VideoCapture`, settings and image buffers. `start` launches a per-camera grab thread; `stop` joins or safely detaches a stuck backend. `getNewFrame` waits for a new sequence or retrieves an unconsumed frame immediately. `retrieve` reads from OpenCV; `getGrayFrame` and `getBgrFrame` expose processing-ready images.

`CameraFrameGrabber::run` publishes timestamps and sequences. `getNewFrame` coordinates retrieval; `stop` signals shutdown. The grab thread never calls retrieve.

## Platform implementations

`platform::getAvailableCameras` discovers hardware; `createVideoCapture` opens it; `applyCameraSettings` updates controls; `applyAutoExposure` reapplies exposure after the first frame.

Windows uses DirectShow, camera control enumeration and COM ports. Orange Pi uses V4L2, stable `/dev/v4l` links, GPIO radio switching and Linux telemetry. V4L2 requests at least two buffers to avoid UVC starvation.

## Pipeline and streaming

`CameraPipeline` owns a `jthread` and desired settings. `runCameraSession` handles capture and processing; `processFrame` estimates pose; `makeSnapshot` builds telemetry.

`CalibratedCamera` owns the AprilTag detector, tag filters, calibration and `waitForUpdate`. It returns `CameraDetectionUpdate`. `StreamFrameProcessor` applies orientation, resolution and FPS to the final annotated frame. `MJPEGWriter` registers cameras and emits a disconnected placeholder.

## Frame ownership

The grab thread owns `cv::VideoCapture::grab`. The processing thread owns `retrieve`, conversion and detection. `CameraFrameGrabber` coordinates sequence handoff and gives a waiting consumer a short opportunity to retrieve before the next grab. Do not move retrieval into the grab thread or hold a mutex across detection.

`Camera::setSettings` stops the current grabber before reopening or changing capture settings. A stuck backend is detached only after a bounded shutdown wait. Orange Pi uses V4L2 buffer counts starting at two and reapplies auto exposure after the first frame.

## Calibration and stream settings

`CameraCalibration` validates matrix and distortion fields. `CalibratedCamera::setCalibration` applies the saved resolution reference and scales intrinsics for capture resolution changes. `StreamSettings` validates orientation, divisor and frame rate; `StreamFrameProcessor::process` transforms only the final image, not detector input.
