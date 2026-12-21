---
title: Native startup and control
description: Application lifecycle and controller responsibilities.
group: Developer guide
order: 3
---

# Native startup and control

## Startup

`main.cpp` initializes logging, global settings, radio, MJPEG, WebSocket and the controller. It polls discovery and publishes state. `DeviceController::start` restores active pipelines; `stop` tears them down.

## Controller methods

- `discoverCameras` reconciles physical inventory with saved identities.
- `processCommands` dispatches camera, global, maintenance and archive commands.
- `snapshot` builds current state.
- `ensurePipeline` creates active camera workers; `applyImportedPreferences` updates existing pipelines.
- `persist` saves camera preferences; `resetSettings` removes camera/robot settings and restores global defaults.

## Persistence and services

`CameraPreferences` provides `settingsPath`, JSON conversion, `readDocument`, `load`, `save` and `makeCameraSettings`. `DeviceSettingsImport` validates imports. `SettingsArchive` packs and unpacks ZIP files with miniz. `GlobalSettings` persists radio override; `RobotLink` persists the selected serial port.

`DeviceWebSocket` runs uWebSockets and routes binary commands. `publish` sends state, `respond` sends replies, and `pollLogs` emits live log updates. `RealtimeTelemetryPublisher` coalesces pending updates. `AsyncFileStreamer` and `AsyncFileReader` serve static Next.js exports; `Middleware` sets content types.

## Command flow

The WebSocket validates shape and queues accepted commands. `DeviceController::processCommands` applies them, persists settings when appropriate, and publishes state. `setCameraSettings` and `setDetectionSettings` validate controls against hardware ranges and calibration requirements. Keep errors explicit: a failed save must not be reported as a successful setting change.

## Lifecycle and safety

`RadioManager` reads global override state and GPIO state; it disables radio on shutdown. `ShutdownSignal` handles process shutdown requests. `Logger::init` configures sinks and `Logger::get` returns named loggers. `LogService::page` returns bounded history; `live` advances a byte cursor and never emits an unfinished line.

`RobotLink` manages serial connection and clock synchronization. `SerialPort` abstracts platform I/O; `SettingsArchive` handles ZIP packing and unpacking. Changes here should preserve reconnect behavior and not silently discard invalid data.
