import assert from "node:assert/strict";
import fs from "node:fs";
import { createRequire } from "node:module";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

const require = createRequire(import.meta.url);
function load(file, mocks = {}) {
    const source = fs.readFileSync(new URL(`../src/${file}`, import.meta.url), "utf8");
    const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
    const exports = {};
    vm.runInNewContext(code, { exports, require: (name) => mocks[name] ?? require(name), URL, Uint8Array, setTimeout, clearTimeout, console });
    return exports;
}
const protocol = load("core/websocket/protocol.ts");
const { ClientMessageType: C, ServerMessageType: S } = protocol;
const id = "12345678";

test("protocol validates request/response correlation and state telemetry independently", () => {
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.SUBSCRIBE_CAMERA, cameraId: "camera", id }).id, id);
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.ACK, id, success: true }).success, true);
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.STATE_UPDATE, id, keepRadioEnabled: true, robotSerialPort: "COM3", availableRobotSerialPorts: ["COM3"] }).robotSerialPort, "COM3");
    const inactive = protocol.CameraSchema.parse({ active: false, id: "camera", name: "Camera", discovered: true, supportedModes: [] });
    assert.equal(inactive.discovered, undefined);
    assert.equal(inactive.supportedModes, undefined);
    const robot = protocol.RobotConnectionSchema.parse({ connected: true, poseRecent: true, externalPoseMode: 0, port: "COM3", serialPorts: ["COM3"] });
    assert.equal(robot.port, undefined);
    assert.equal(robot.serialPorts, undefined);
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.CAMERA_TELEMETRY, id, cameraId: "camera", metrics: { fps: 10, latencyMs: 3 }, targets: [] }).metrics.fps, 10);
    assert.equal(protocol.ClientMessageSchema.safeParse({ type: C.UPDATE_CAMERA_SETTINGS, cameraId: "camera", settings: { exposure: "bad" }, id }).success, false);
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.UPDATE_GLOBAL_SETTINGS, settings: { robotSerialPort: "COM3" }, id }).settings.robotSerialPort, "COM3");
    assert.equal(protocol.ClientMessageType.SET_ROBOT_SERIAL_PORT, undefined);
    assert.equal(protocol.FieldLayoutSchema.parse({ name: "Override 2027", tags: [], tagSizeMeters: 0.018 }).name, "Override 2027");
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.UPDATE_GLOBAL_SETTINGS, settings: { fieldLayout: "Override 2027" }, id }).settings.fieldLayout, "Override 2027");
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.UPDATE_CAMERA_SETTINGS, cameraId: "camera", settings: { contrast: 1.5 }, id }).settings.contrast, 1.5);
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.UPDATE_CAMERA_SETTINGS, cameraId: "camera", settings: { contrast: 7 }, id }).settings.contrast, 7);
    assert.equal(protocol.ClientMessageSchema.safeParse({ type: C.UPDATE_CAMERA_SETTINGS, cameraId: "camera", settings: { contrast: 7.1 }, id }).success, false);
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.LOG_PAGE, id, generation: "", reset: false, lines: [], cursor: 0, end: 0, hasMore: false, totalPages: 0 }).requestId, undefined);
    const profiling = { capture: 10, detection: 4, pose: 1, stream: 2, server: 3, replay: 5, other: 1, websocket: 2, grab: 8, total: 28, frames: 3 };
    assert.equal(protocol.DeviceMetricsSchema.parse({ cpuUsagePercent: null, memoryUsagePercent: null, cpuTemperatureCelsius: null, networkUsageMbps: null, profiling }).profiling.replay, 5);
    assert.equal(protocol.DeviceMetricsSchema.safeParse({ cpuUsagePercent: null, memoryUsagePercent: null, cpuTemperatureCelsius: null, networkUsageMbps: null, profiling: { frames: 1 } }).success, false);
});

test("router preserves selection and updates camera telemetry without replacing state", () => {
    const router = load("core/websocket/messageRouter.ts", { "./protocol": protocol });
    const camera = { id: "camera", name: "Camera", active: true, connected: true, targets: [], currentFramerate: 0 };
    const state = { availableCameras: [camera], selectedCamera: camera };
    const store = { setState: (fn) => fn(state), getState: () => state };
    router.routeMessage({ type: S.CAMERA_TELEMETRY, id, cameraId: "camera", metrics: { fps: 10, latencyMs: 4 }, targets: [{ id: 1, yaw: 0, pitch: 0, area: 2 }] }, store);
    assert.equal(state.availableCameras[0].currentFramerate, 10);
    assert.equal(state.selectedCamera.targets[0].id, 1);
    router.routeMessage({ type: S.STATE_UPDATE, id, keepRadioEnabled: true, availableRobotSerialPorts: ["COM3"] }, store);
    assert.equal(state.keepRadioEnabled, true);
    assert.equal(state.availableRobotSerialPorts[0], "COM3");
    assert.equal(state.availableCameras[0].currentFramerate, 10);
});

test("an automatically selected camera can subscribe without changing selection", async () => {
    const requests = [];
    const slice = load("core/state/slices/camera.slice.ts", { "@/core/websocket/protocol": protocol });
    const camera = { id: "camera", name: "Camera", active: true };
    const state = { availableCameras: [camera], selectedCamera: camera };
    const store = slice.createCameraSlice({ sendAsync: async (request) => { requests.push(request); return { success: true }; } })((fn) => fn(state), () => state);
    assert.equal(await store.setSelectedCamera("camera"), true);
    assert.equal(await store.setSelectedCamera("camera"), true);
    assert.equal(await store.setSelectedCamera(""), true);
    assert.deepEqual(requests.map((request) => [request.type, request.cameraId]), [[C.SUBSCRIBE_CAMERA, "camera"], [C.SUBSCRIBE_CAMERA, "camera"], [C.SUBSCRIBE_CAMERA, ""]]);
    assert.equal(state.selectedCamera, camera);
});

test("successful camera rename updates the list and current selection", async () => {
    const slice = load("core/state/slices/camera.slice.ts", { "@/core/websocket/protocol": protocol });
    const camera = { id: "camera", name: "Camera", active: false };
    const state = { availableCameras: [camera], selectedCamera: camera };
    let success = true;
    const store = slice.createCameraSlice({ sendAsync: async () => ({ success }) })((fn) => fn(state), () => state);
    assert.equal(await store.setCameraDisplayName("camera", "Front"), true);
    assert.equal(state.availableCameras[0].displayName, "Front");
    assert.equal(state.selectedCamera.displayName, "Front");
    success = false;
    assert.equal(await store.setCameraDisplayName("camera", "Wrong"), false);
    assert.equal(state.selectedCamera.displayName, "Front");
});

test("slider sends at most once per 100ms while dragging and flushes release immediately", () => {
    let now = 0;
    let callback;
    let delay;
    const source = fs.readFileSync(new URL("../src/shared/utils/rateLimit.ts", import.meta.url), "utf8");
    const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
    const exports = {};
    vm.runInNewContext(code, { exports, Date, setTimeout: (fn, ms) => { callback = fn; delay = ms; return 1; }, clearTimeout: () => {} });
    const values = [];
    const limiter = new exports.RateLimitedSetting((value) => values.push(value), () => now);
    limiter.change(1);
    limiter.change(2);
    limiter.change(3);
    assert.deepEqual(values, [1]);
    assert.equal(delay, 100);
    now = 100; callback();
    assert.deepEqual(values, [1, 3]);
    limiter.change(4);
    now = 120; limiter.flush();
    assert.deepEqual(values, [1, 3, 4]);
    limiter.flush();
    assert.deepEqual(values, [1, 3, 4]);
});

test("replay protocol supports listing, recording and chunked downloads", () => {
    assert.equal(protocol.ClientMessageSchema.parse({ type: C.RECORD_REPLAY, seconds: 12, id }).seconds, 12);
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.REPLAYS, id, replays: [{ name: "test.replay", size: 10, createdAt: 123 }] }).replays[0].name, "test.replay");
    assert.equal(protocol.ServerMessageSchema.parse({ type: S.REPLAY_DATA, id, name: "test.replay", index: 0, total: 1, data: [1, 2] }).data.length, 2);
});
