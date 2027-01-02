---
title: WebSocket protocol
description: Browser messages, telemetry, and binary transport.
group: Developer guide
order: 6
---

# WebSocket protocol

## Connection and requests

The browser connects to `ws://<device>:5800/ws`. Requests are binary MessagePack objects with `type` and unique `requestId`; text frames are rejected. Camera video is separate MJPEG on port 5801.

```json
{
  "type": "setCameraSettings",
  "requestId": "unique-id",
  "cameraId": "camera-stable-id",
  "settings": { "autoExposure": false, "exposure": -9 }
}
```

## Commands

- `getState` requests a snapshot; `subscribeCamera` selects camera telemetry.
- `activateCamera`, `deactivateCamera`, `renameCamera`, `setCameraSettings`, `setDetectionSettings` affect a camera.
- `setGlobalSettings`, `setRobotSerialPort`, `importSettingsArchive`, `exportSettingsArchive`, `restartSoftware`, `rebootDevice`, `factoryReset` are device-wide.
- `getLogs`, `subscribeLogs`, `unsubscribeLogs` handle history and live updates.

Replies are `ack` or `error`; archive exports return a binary `settingsArchive` message.

## State and telemetry

State contains device, cameras, vision, metrics, field tags and optional global/robot data. Camera telemetry is sent at up to 30 Hz to subscribers and coalesces under backpressure. The browser merges telemetry without replacing settings.

`deviceMetrics.profiling` contains average milliseconds per camera frame for `capture`, `grab`, `detection`, `pose`, `stream`, `server`, `replay`, `websocket`, and `other`, plus `total` and `frames`. It is reset on the one-second state interval and aggregates active cameras. `grab` includes backend frame retrieval and waiting on a parallel thread and is excluded from `total`; `capture` measures pipeline waiting and frame copying. Server work can overlap the pipeline but is included for visibility. No frames yields zero timings.

## Reliability rules

The browser reconnects with capped exponential backoff and jitter. Unsaved changes are not silently queued while disconnected. Commands that are not acknowledged must be reported as unconfirmed; do not present them as successful merely because they were sent.

Settings archives are binary MessagePack fields, not base64 strings or HTTP uploads. The native server generates and reads ZIPs using miniz. Log history is paged newest-first; live updates advance byte cursors and do not repeat already delivered lines.

## Extending the contract

Add a request type to `device-protocol.ts`, runtime validation in `isServerMessage` where needed, native dispatch in `DeviceWebSocket`, and controller handling in `DeviceCommands`. Update the interoperability tests for both valid and invalid shapes; do not rely only on TypeScript types.
