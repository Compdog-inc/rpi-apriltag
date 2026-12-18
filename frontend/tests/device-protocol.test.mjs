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
    robotPose.usedTags = [{ id: 2, discriminator: 1 }, { id: 2, discriminator: 2 }];
    assert.equal(exports.isCameraTelemetry(message), true);
    robotPose.usedTags = [{ id: 2, discriminator: 256 }];
    assert.equal(exports.isCameraTelemetry(message), false);
    robotPose.usedTags = [{ id: 2 }];
    assert.equal(exports.isCameraTelemetry(message), false);
});
