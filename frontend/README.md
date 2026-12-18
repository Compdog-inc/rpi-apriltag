# Goat Vision frontend

The Next.js app is exported as static files. Build it before installing the native application:

```powershell
pnpm --dir frontend build
cmake --install build
```

The native process serves those files on port `5800`, hosts the JSON WebSocket at `/ws` on the same port, and provides the MJPEG stream on port `5801`. In development, run `pnpm --dir frontend dev`; the page connects to the WebSocket on port `5800`.

The App Router exposes the dashboard, camera inventory, settings, matching, and documentation as separate routes. A shared workspace layout owns the persistent WebSocket connection and navigation.

## Device protocol

The browser uses WebSocket messages for device state, live inventory, settings, camera activation, and acknowledgements. There are no HTTP API calls. An MJPEG `<img>` is created only for an activated camera and is the only separate runtime connection; it requests:

```text
http://<device>:5801/<camera-id>
```

The server sends state snapshots in this shape:

```json
{ "type": "state", "data": { "protocolVersion": 1 } }
```

The complete state includes every discovered or previously activated camera, capture modes and controls, per-camera detector configuration, target observations, and frame metrics. Device discovery refreshes once per second. Activated cameras remain in the inventory when unplugged, reconnect automatically when rediscovered, and continue streaming a server-generated `CAMERA NOT CONNECTED` frame while offline.

Clients may request a snapshot with `{"type":"getState","requestId":"..."}`. Activate or deactivate a pipeline with `activateCamera` or `deactivateCamera`; camera and detector settings use `setCameraSettings` and `setDetectionSettings`, and each command includes `cameraId`. Settings commands accept a partial `settings` object. Every command requires a unique `requestId` and returns either `{"type":"ack","requestId":"...","ok":true}` or an `error` message with the same request ID.

Camera activation and settings are persisted in the platform user's configuration directory and active cameras are restored on process restart. The client reconnects with capped exponential backoff and jitter. Changes made while disconnected are not queued or presented as applied.
