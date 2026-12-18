# Goat Vision frontend

The Next.js app is exported as static files. Build it before installing the native application:

```powershell
pnpm --dir frontend build
cmake --install build
```

The export includes `public/field.jpg` as `web/field.jpg`. Its 1024 × 1024 image represents the 3.566414 m square field between pixels (18, 18) and (1006, 1006); the image margins extend beyond the field. CMake installation requires the export to exist. The Orange Pi image build creates the export on the host, so the host needs pnpm and the frontend dependencies installed.

The native process serves those files on port `5800`, hosts the MessagePack WebSocket at `/ws` on the same port, and provides the MJPEG stream on port `5801`. In development, run `pnpm --dir frontend dev`; the page connects to the WebSocket on port `5800`.

The App Router exposes the dashboard, camera inventory, settings, matching, and documentation as separate routes. A shared workspace layout owns the persistent WebSocket connection and navigation.

## Device protocol

The browser uses binary MessagePack WebSocket messages for device state, live inventory, settings, camera activation, and acknowledgements; text frames are rejected. The examples below show decoded message shapes. Settings import and export files remain JSON. There are no HTTP API calls. The 3D viewer loads the field image as a static asset over HTTP. An MJPEG `<img>` is created only for an activated camera and requests:

```text
http://<device>:5801/<camera-id>
```

The server sends state snapshots in this shape:

```json
{ "type": "state", "data": { "protocolVersion": 1 } }
```

The complete state includes every discovered or previously activated camera, capture modes and controls, per-camera detector configuration, target observations, and frame metrics. Device discovery refreshes once per second. Activated cameras remain in the inventory when unplugged, reconnect automatically when rediscovered, and continue streaming a server-generated `CAMERA NOT CONNECTED` frame while offline.

While the dashboard is open, the subscribed camera's telemetry is sent at up to 30 Hz independently of discovery. Under backpressure, intermediate telemetry is dropped in favor of current updates rather than replayed later.

Robot pose telemetry includes `usedTags` as an array of `{id, discriminator}` field-tag identities; the field viewer draws sight lines only to those tags.

Clients may request a snapshot with `{"type":"getState","requestId":"..."}`. Activate or deactivate a pipeline with `activateCamera` or `deactivateCamera`; camera and detector settings use `setCameraSettings` and `setDetectionSettings`, and each command includes `cameraId`. Settings commands accept a partial `settings` object. Every command requires a unique `requestId` and returns either `{"type":"ack","requestId":"...","ok":true}` or an `error` message with the same request ID.

Camera activation and settings are persisted in the platform user's configuration directory and active cameras are restored on process restart. The client reconnects with capped exponential backoff and jitter. Changes made while disconnected are not queued or presented as applied.

The per-camera `snapRobotPoseToFloor` detector setting defaults to false. When enabled, the server reports robot poses at zero height, roll, and pitch while retaining field X, Y, and yaw.

To run the binary WebSocket interoperability test, build the `websocket_protocol_test_server` CMake target, then run `node --test tests/websocket-msgpack.test.mjs` from the frontend directory.
