---
title: Building and testing
description: Validation commands and safe change workflow.
group: Developer guide
order: 8
---

# Building and testing

## Native targets

```sh
cmake --build build --target goatvision
cmake --build build --target global_settings_test settings_archive_test log_service_test
cmake --build build --target camera_media_settings_test camera_frame_grabber_test
cmake --build build --target pose_estimator_test device_state_test camera_matching_test settings_validation_test
```

## Frontend and interoperability

```sh
pnpm --dir frontend build
node frontend/node_modules/typescript/bin/tsc --noEmit -p frontend/tsconfig.json
node --test frontend/tests/*.test.mjs
```

Build `websocket_protocol_test_server` and `device_controller_test_server` before running integration tests. They launch their own fixtures.

For a full Orange Pi image, use [imgtool](./image-tool). Supply a base image in `build/orangepi-build/images/` first; see [image tool options](./image-tool-options) for cache and packaging flags.

## Change safely

- For protocol changes, update types, validation, native handling and tests together.
- Validate Windows and Orange Pi separately; hardware-specific failures are not interchangeable.
- For pose changes, test delayed samples, single-tag behavior, ambiguity and stop response—not only compilation.

## Focused debugging

For a camera failure, reproduce with one camera first and verify whether capture, retrieval, detection or streaming failed. For a settings issue, test persistence across a fresh process, not only the current UI state. For documentation, verify static export and native static serving of nested routes and RSC payloads.

Tests are organized by subsystem: `CameraFrameGrabberTest` covers capture handoff; `CameraMediaSettingsTest` covers stream bounds and calibration; `DeviceStateTest` covers persistence/state; `PoseEstimatorTest` covers estimation and filtering; frontend protocol tests cover message validation and socket behavior.
