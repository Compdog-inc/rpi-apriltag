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
});

test("live telemetry updates the selected camera without replacing its settings", () => {
    const camera = { id: "camera", fps: 0, settings: { exposure: -5 } };
    const vision = { settings: { decimate: 2 }, targets: [], robotPose: null };
    const other = { camera: { id: "other" }, vision: {}, metrics: {} };
    const state = {
        camera, vision, cameras: [{ camera, vision, metrics: {} }, other],
    };
    const target = { id: 1 };
    const message = {
        type: "cameraTelemetry", cameraId: "camera",
        metrics: { fps: 29, latencyMs: 2, framesProcessed: 10 },
        vision: { targets: [target], robotPose: null },
    };
    const merged = exports.applyCameraTelemetry(state, message);
    assert.equal(merged.cameras[0].vision.targets[0], target);
    assert.equal(merged.cameras[0].camera.settings.exposure, -5);
    assert.equal(merged.vision.settings.decimate, 2);
    assert.equal(merged.camera.fps, 29);
    assert.equal(merged.cameras[1], other);
    assert.equal(exports.applyCameraTelemetry(state, { ...message, cameraId: "missing" }), state);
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
