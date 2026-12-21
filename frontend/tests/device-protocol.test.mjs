import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

const source = fs.readFileSync(new URL("../src/lib/device-protocol.ts", import.meta.url), "utf8");
const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
const exports = {};
vm.runInNewContext(code, { exports });

test("camera telemetry validates used field tag identities", () => {
    const robotPose = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0, tagCount: 1 };
    const message = {
        type: "cameraTelemetry", cameraId: "camera",
        metrics: { fps: 30, latencyMs: 1, framesProcessed: 1 },
        vision: { targets: [], robotPose },
    };
    assert.equal(exports.isCameraTelemetry(message), true);
    assert.equal(exports.isServerMessage(message), true);
    assert.equal(exports.isServerMessage({ type: "ack", requestId: "1", ok: true }), true);
    assert.equal(exports.isServerMessage({ type: "ack", requestId: "1", ok: false }), false);
    assert.equal(exports.isServerMessage({ type: "error", message: "Bad frame" }), true);
    assert.equal(exports.isServerMessage({ type: "error", message: 123 }), false);
    robotPose.usedTags = [{ id: 2, discriminator: 1 }, { id: 2, discriminator: 2 }];
    assert.equal(exports.isCameraTelemetry(message), true);
    robotPose.usedTags = [{ id: 2, discriminator: 256 }];
    assert.equal(exports.isCameraTelemetry(message), false);
    assert.equal(exports.isServerMessage(message), false);
    robotPose.usedTags = [{ id: 2 }];
    assert.equal(exports.isCameraTelemetry(message), false);
    robotPose.usedTags = [];
    robotPose.sourceCameraId = "other-camera";
    assert.equal(exports.isCameraTelemetry(message), true);
    robotPose.sourceCameraId = 42;
    assert.equal(exports.isCameraTelemetry(message), false);
});

test("live telemetry updates the selected camera without replacing its settings", () => {
    const camera = { id: "camera", fps: 0, settings: { exposure: -5 } };
    const vision = { settings: { decimate: 2 }, targets: [], robotPose: null };
    const other = { camera: { id: "other" }, vision: { rawRobotPose: { x: 9 } }, metrics: {} };
    const state = {
        camera, vision, cameras: [{ camera, vision, metrics: {} }, other],
    };
    const target = { id: 1 };
    const rawRobotPose = { x: 1, y: 2, z: 3, roll: 0.1, pitch: 0.2, yaw: 0.3 };
    const robotPose = { ...rawRobotPose, x: 4 };
    const message = {
        type: "cameraTelemetry", cameraId: "camera",
        metrics: { fps: 29, latencyMs: 2, framesProcessed: 10 },
        vision: { targets: [target], robotPose, rawRobotPose },
    };
    const merged = exports.applyCameraTelemetry(state, message);
    assert.equal(merged.cameras[0].vision.targets[0], target);
    assert.equal(merged.cameras[0].camera.settings.exposure, -5);
    assert.equal(merged.vision.settings.decimate, 2);
    assert.equal(merged.camera.fps, 29);
    assert.equal(merged.vision.robotPose, robotPose);
    assert.equal(merged.vision.rawRobotPose, rawRobotPose);
    assert.equal(merged.cameras[0].vision.rawRobotPose, rawRobotPose);
    assert.equal(merged.cameras[1], other);
    assert.equal(exports.applyCameraTelemetry(state, { ...message, cameraId: "missing" }), state);
    const absent = exports.applyCameraTelemetry(merged, { ...message, vision: { targets: [], robotPose: null } });
    assert.equal(absent.vision.rawRobotPose, null);
    const cleared = exports.applyCameraTelemetry(merged, { ...message, vision: { targets: [], robotPose: null, rawRobotPose: null } });
    assert.equal(cleared.vision.rawRobotPose, null);
    const otherUpdate = exports.applyCameraTelemetry(merged, { ...message, cameraId: "other" });
    assert.equal(otherUpdate.vision, merged.vision);
    assert.equal(otherUpdate.cameras[1].vision.rawRobotPose, rawRobotPose);
});

test("raw robot poses are optional and validated in telemetry and full state", () => {
    const pose = { x: 1, y: -2, z: 3, roll: 0.1, pitch: 0.2, yaw: 0.3, usedTags: [{ id: 2, discriminator: 1 }] };
    const camera = {
        id: "camera", name: "Camera", active: true, discovered: true, connected: true,
        width: 640, height: 480, fps: 30, modes: [],
        settings: { modeIndex: 0, autoExposure: true, exposure: 0, brightness: 0, gain: 0, backlightCompensation: 0 },
    };
    const vision = {
        family: "tag", settings: { tagIds: [], decimate: 1, blur: 0, threads: 1, decisionMargin: 0, refineEdges: true },
        targets: [], robotPose: pose,
    };
    const metrics = { fps: 30, latencyMs: 1, framesProcessed: 1 };
    const state = {
        protocolVersion: 1, device: { name: "device", platform: "platform", version: "1", uptimeSeconds: 1 },
        camera, vision, cameras: [{ camera, vision: { ...vision }, metrics }],
        metrics: { ...metrics, activeCameras: 1, connectedCameras: 1 },
    };
    const telemetry = { type: "cameraTelemetry", cameraId: "camera", metrics, vision: { targets: [], robotPose: pose } };
    assert.equal(exports.isDeviceState(state), true);
    assert.equal(exports.isCameraTelemetry(telemetry), true);
    for (const raw of [null, pose, { ...pose, z: NaN }, { ...pose, usedTags: [{ id: 2 }] }, {}]) {
        vision.rawRobotPose = raw;
        state.cameras[0].vision.rawRobotPose = raw;
        telemetry.vision.rawRobotPose = raw;
        const valid = raw === null || raw === pose;
        assert.equal(exports.isDeviceState(state), valid);
        assert.equal(exports.isServerMessage(telemetry), valid);
    }
    vision.rawRobotPose = pose;
    state.cameras[0].vision.rawRobotPose = {};
    assert.equal(exports.isDeviceState(state), false);
});

test("settings exports retain display and physical identities while accepting legacy exports", () => {
    const camera = {
        device: { id: "logical", name: "Hardware" },
        physicalId: "physical",
        displayName: "Front camera",
        active: true,
        settings: { modeIndex: 0, autoExposure: true, exposure: -9, brightness: 0, gain: 0, backlightCompensation: 0 },
        detection: { tagIds: [], decimate: 1, blur: 0, threads: 4, decisionMargin: 30, refineEdges: true },
    };
    const document = { version: 1, cameras: [camera] };
    assert.equal(exports.isSettingsExport(document), true);
    camera.displayName = 7;
    assert.equal(exports.isSettingsExport(document), false);
    camera.displayName = null;
    assert.equal(exports.isSettingsExport(document), true);
    delete camera.displayName;
    delete camera.physicalId;
    assert.equal(exports.isSettingsExport(document), true);
});

test("camera calibration and stream settings validate without breaking legacy state", () => {
    const calibration = { fx: 500, fy: 501, cx: 320, cy: 240, distortion: [0, 0, 0, 0, 0, 0, 0, 0] };
    assert.equal(exports.isCameraCalibration(calibration), true);
    assert.equal(exports.isCameraCalibration({ ...calibration, fx: 0 }), false);
    assert.equal(exports.isCameraCalibration({ ...calibration, distortion: [0] }), false);
    const camera = {
        device: { id: "camera", name: "Camera" }, active: true,
        settings: { modeIndex: 0, autoExposure: true, exposure: 0, brightness: 0, gain: 0, backlightCompensation: 0,
            calibration, stream: { orientation: 3, resolutionDivisor: 2, fps: 15 },
            controlRanges: { exposure: { minimum: -8, maximum: 2, step: 1 } } },
        detection: { tagIds: [], decimate: 1, blur: 0, threads: 4, decisionMargin: 30, refineEdges: true },
    };
    assert.equal(exports.isSettingsExport({ version: 1, cameras: [camera] }), true);
    camera.settings.stream.orientation = 4;
    assert.equal(exports.isSettingsExport({ version: 1, cameras: [camera] }), false);
    camera.settings.stream.orientation = 3;
    camera.settings.controlRanges.exposure.step = 0;
    assert.equal(exports.isSettingsExport({ version: 1, cameras: [camera] }), false);
});

test("paged and live logs are validated without leaking into camera telemetry", () => {
    const page = { type: "logPage", requestId: "1", generation: "file", reset: false,
        lines: ["latest"], cursor: 0, end: 10, hasMore: false, totalPages: 1 };
    assert.equal(exports.isServerMessage(page), true);
    assert.equal(exports.isServerMessage({ ...page, lines: [3] }), false);
    assert.equal(exports.isServerMessage({ type: "logLive", generation: "file", reset: false, lines: ["new"], cursor: 14 }), true);
    assert.equal(exports.isServerMessage({ type: "logLive", generation: "file", reset: false, lines: [], cursor: "14" }), false);
});

test("live log cursors reject replayed updates without suppressing new identical lines", () => {
    const source = fs.readFileSync(new URL("../src/lib/log-live.ts", import.meta.url), "utf8");
    const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
    const module = { exports: {} };
    vm.runInNewContext(code, { exports: module.exports });
    const cursor = new module.exports.LiveLogCursor();
    cursor.reset("file", 20);
    assert.equal(cursor.accept("file", 30), true);
    assert.equal(cursor.accept("file", 30), false);
    assert.equal(cursor.accept("file", 25), false);
    assert.equal(cursor.accept("file", 40), true);
    assert.equal(cursor.accept("new-file", 10), true);
});
