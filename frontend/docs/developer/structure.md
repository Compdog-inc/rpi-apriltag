---
title: Repository structure
description: Where frontend, native code, tests, and build configuration live.
group: Developer guide
order: 1
---

# Repository structure

```text
frontend/src/app/          Next.js App Router
frontend/src/components/   Feature-grouped UI
frontend/src/lib/          WebSocket and protocol helpers
frontend/docs/             Editable documentation Markdown
src/                       Native implementation
include/                   Native public headers
cmake/                     Dependencies and patches
scripts/imgtool.sh         Orange Pi image build/package entry point
scripts/host/              Host-side image pipeline
scripts/image/             Chroot image setup and installation
tests/                     Native tests
frontend/tests/            Frontend and interoperability tests
```

## Native domains

- `control`: controller, discovery, settings, WebSocket, logs, serial and archives.
- `device`: capture, frame handoff and platform-specific implementations.
- `vision` and `apriltag`: detection, calibration, field layout and pose estimation.
- `pipeline`: per-camera workers and shared pose tracking.
- `mjpeg`, `stream`, `radio`, `math`, `aio`: streaming, annotations, radio, geometry and static-file serving.

## Frontend domains

`workspace` owns navigation and the socket; `dashboard`, `camera`, `matching` and `settings` are feature components. `shared` contains controls, panels and icons; `pose` contains the Three.js scene; `logs` contains the viewer and filters.

## Finding the right layer

Start with the behavior you want to change. For a UI-only change, look in `frontend/src/components` and the feature’s module CSS. For a setting that must survive restart, trace `DeviceCommands`, `CameraPreferences` or `GlobalSettings` as well. For a camera or pose issue, follow `CameraPipeline` into `CalibratedCamera` and `RobotPoseTracker`.

`include/` contains native public declarations; `src/` contains implementations. Several classes deliberately split implementation across files—for example, `CameraPipeline.cpp`, `CameraPipelineSession.cpp`, `CameraPipelineProcessing.cpp` and `CameraPipelineSnapshot.cpp`.

## Documentation ownership

Documentation Markdown lives in `frontend/docs`. Each file has frontmatter for title, description, group and order. Images referenced by the guides can be added under `frontend/public/documentation/images`; until then, the UI shows a labeled placeholder. Keep each page focused on one workflow or subsystem.

For image creation, start at [Orange Pi image tool](./image-tool); its [options reference](./image-tool-options) documents base selection, cache behavior and packaging flags.
