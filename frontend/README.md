# Goat Vision frontend

The Next.js app is exported as static files. Build it before installing the native application:

```powershell
pnpm --dir frontend build
cmake --install build
```

The export includes `public/field.jpg` as `web/field.jpg`. Its 1024 × 1024 image represents the 3.566414 m square field between pixels (18, 18) and (1006, 1006); the image margins extend beyond the field. CMake installation requires the export to exist. The Orange Pi image build creates the export on the host, so the host needs pnpm and the frontend dependencies installed.

To build a flashable Orange Pi Zero 2W image, first provide a base `.img` in `build/orangepi-build/images/`, then run `sudo scripts/imgtool.sh build` to create the cache (around an hour and a half initially) and `sudo scripts/imgtool.sh package` to produce the image. Run `sudo scripts/imgtool.sh build -f` when frontend sources change. The tool requires root/sudo and Debian/Ubuntu with `apt`. Base images are available from the [Orange Pi Zero 2W official support page](http://www.orangepi.org/html/hardWare/computerAndMicrocontrollers/service-and-support/Orange-Pi-Zero-2W.html) and the [official Orange Pi Google Drive image folder](https://drive.google.com/drive/folders/1wW6y2XFpMrFkv1IKqw5lZ2Ly-DssASDd). See the image-tool documentation for cache and packaging options.

The native process serves those files on port `5800`, hosts the MessagePack WebSocket at `/ws` on the same port, and provides the MJPEG stream on port `5801`. In development, run `pnpm --dir frontend dev`; the page connects to the WebSocket on port `5800`.

The App Router exposes the dashboard, camera inventory, settings, matching, and documentation as separate routes. A shared workspace layout owns the persistent WebSocket connection and navigation.

Documentation is authored as Markdown under `frontend/docs`, grouped by frontmatter. Next.js statically generates `/documentation` and nested documentation routes; `react-markdown` renders the content and `remark-gfm` enables tables and standard GitHub-flavored Markdown.

Settings includes paged log history and a live log subscription over the same WebSocket; it does not use HTTP for logs or downloads. `getLogs` returns 100 lines per page, latest first, with byte cursors and an anchored end offset. `subscribeLogs` starts at the supplied cursor and `unsubscribeLogs` ends live updates. The viewer filters and searches locally; downloads assemble the complete current log file from the same pages. Factory reset removes camera and robot serial settings but retains logs.

Settings import/export uses a ZIP archive generated and read on the device with miniz, transferred as binary MessagePack over the WebSocket. It contains `cameras.json`, `robot.json`, and `global.json`; omitted files are preserved on import. `global.json` defaults `keepRadioEnabled` to true, overriding the GPIO kill switch. Factory reset restores that default.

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

Each camera continuously grabs frames on its own thread so slower AprilTag processing does not build a backlog in the capture backend. The processing thread retrieves the latest grabbed frame when it is ready and waits up to 1.5 seconds for a new frame before treating the camera as stalled.

While the dashboard is open, the subscribed camera's telemetry is sent at up to 30 Hz independently of discovery. Under backpressure, intermediate telemetry is dropped in favor of current updates rather than replayed later.

Robot pose telemetry uses `vision.robotPose` for the filtered current pose and `vision.rawRobotPose` for the raw estimate (either may be null). In the field viewer, the robot and tall cyan marker show the filtered pose; the shorter, thicker orange marker shows the raw pose. Both markers remain vertical on the floor. The filtered pose's `usedTags` array contains `{id, discriminator}` field-tag identities, and its `sourceCameraId` identifies the camera that supplied those observations. The viewer draws sight lines from that camera to the used tags.

All cameras contribute to one robot pose tracker. Startup chooses a best-effort match from visible tags; repeated IDs and symmetric layouts can make the correct initial position impossible to determine from vision alone. The lower-error tag pose is used unless its ambiguity is at least 0.8 and a prior tracked pose is available. The filter blends quiet and maneuvering motion models and uses recent pose variation, corner reprojection residuals, projection geometry, and the separation between ambiguous single-tag solutions to assess measurements. Correction standard deviations are bounded to 0.0005–0.05 m and 0.05–5 degrees for responsiveness; temporal variation can exceed these bounds when assessing motion-model confidence. These estimates can understate actual uncertainty and assume correct camera intrinsics, distortion, mounting, and tag layout.

3D AprilTag mode starts disabled for each camera until a calibration is saved. The dashboard calibration dialog accepts `fx`, `fy`, `cx`, `cy` and eight OpenCV distortion coefficients (`k1`, `k2`, `p1`, `p2`, `k3`, `k4`, `k5`, `k6`). The selected capture mode's resolution is saved as the calibration reference; the intrinsics scale when capture resolution changes. Stream orientation, resolution and frame rate are independent per-camera settings. Stream resolution is halved repeatedly, including the first option below 320 × 240 if needed, and never goes below a source already at or below that size. Frame rate options are 15, 30, 60 and the current capture mode's advertised rate, never exceeding it. Stream processing is applied to the final annotated frame without altering detection or the capture mode. Camera control ranges are discovered on connection and saved for offline use.

Clients may request a snapshot with `{"type":"getState","requestId":"..."}`. Activate or deactivate a pipeline with `activateCamera` or `deactivateCamera`; camera and detector settings use `setCameraSettings` and `setDetectionSettings`, and each command includes `cameraId`. Settings commands accept a partial `settings` object. Every command requires a unique `requestId` and returns either `{"type":"ack","requestId":"...","ok":true}` or an `error` message with the same request ID.

Camera activation and settings are persisted in the platform user's configuration directory and active cameras are restored on process restart. The client reconnects with capped exponential backoff and jitter. Changes made while disconnected are not queued or presented as applied.

The per-camera `snapRobotPoseToFloor` detector setting defaults to false. When enabled, the server reports the filtered robot pose at zero height, roll, and pitch while retaining field X, Y, and yaw. The raw pose remains unsnapped in telemetry.

To run the binary WebSocket interoperability test, build the `websocket_protocol_test_server` CMake target, then run `node --test tests/websocket-msgpack.test.mjs` from the frontend directory.
