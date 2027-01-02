import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";
import { encode } from "@msgpack/msgpack";
import { gunzipSync, gzipSync, strToU8, unzipSync, zipSync } from "fflate";
import { decodeMulti } from "@msgpack/msgpack";

const source = fs.readFileSync(new URL("../src/features/replays/replayArchive.ts", import.meta.url), "utf8");
const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020 } }).outputText;
const exports = {};
vm.runInNewContext(code, {
    exports, TextDecoder, require: (name) => name === "@msgpack/msgpack" ? { decodeMulti } : name === "fflate" ? { strFromU8: (bytes) => new TextDecoder().decode(bytes), gunzipSync, unzipSync } : {},
});

function chunk(name, bytes) {
    const header = new Uint8Array(8);
    header.set(strToU8(name));
    new DataView(header.buffer).setUint32(4, bytes.length, true);
    return [header, bytes, ...(bytes.length % 2 ? [new Uint8Array(1)] : [])];
}
function join(parts) {
    const out = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
    let offset = 0;
    for (const part of parts) { out.set(part, offset); offset += part.length; }
    return out;
}
function list(name, contents) {
    const data = join([strToU8(name), ...contents]);
    return join(chunk("LIST", data));
}
function avi(frames) {
    const data = join([strToU8("AVI "), list("hdrl", []), list("movi", frames.flatMap((frame) => chunk("00dc", frame)))]);
    return join(chunk("RIFF", data));
}
const jpeg = (value) => Uint8Array.of(0xff, 0xd8, value, 0xff, 0xd9);
const pose = { x: 1, y: 2, z: 3, roll: 0, pitch: 0, yaw: 0 };

test("extracts padded MJPEG chunks from AVI movi without reading index data", () => {
    const first = jpeg(1), second = jpeg(2);
    const frames = exports.extractAviFrames(avi([first, second, Uint8Array.of(1, 2, 3)]));
    assert.equal(frames.length, 2);
    assert.deepEqual([...frames[0]], [...first]);
    assert.deepEqual([...frames[1]], [...second]);
    assert.equal(exports.extractAviFrames(new Uint8Array([1, 2, 3])).length, 0);
});

test("parses ZIP camera state, concatenated MessagePack, gzipped logs and aligns frame indices", () => {
    const states = [
        { frameIndex: 15, time: 100, camera: { id: "cam", name: "Camera", robotToCamera: pose }, targets: [{ id: 3, yaw: 1, pitch: 2, area: 0.3, tag3d: { id: 3, discriminator: 1, pose } }], fieldLayout: { name: "Field", tags: [], tagSizeMeters: 0.1 } },
        { frameIndex: 16, time: 100.5, camera: { id: "cam" }, targets: [], robotPose: { pose, usedTags: [{ id: 3, discriminator: 1 }] } },
    ];
    const archive = zipSync({ "cam.avi": avi([jpeg(1), jpeg(2)]), "cam.msgpackl": join(states.map(encode)), "goatvision.log.gz": gzipSync(strToU8("log line")) });
    const parsed = exports.parseReplayArchive(archive);
    assert.equal(parsed.logs, "log line");
    assert.equal(parsed.cameras.length, 1);
    const camera = parsed.cameras[0];
    assert.equal(camera.name, "Camera");
    assert.equal(exports.replayDuration(camera), 0.5);
    assert.deepEqual([...exports.replayImageAt(camera, 1)], [...jpeg(2)]);
    assert.equal(exports.replayTargets(camera.frames[0])[0].tag3d.discriminator, 1);
    assert.equal(exports.replayTag3d(camera.frames[0])[0].pose.x, 1);
    assert.equal(camera.frames[1].robotPose.usedTags[0].id, 3);
});

test("synchronizes different camera frame rates on a shared timeline", () => {
    const first = { id: "first", name: "First", frames: [{ time: 10 }, { time: 10.5 }, { time: 11 }], images: [jpeg(1), jpeg(2), jpeg(3)] };
    const second = { id: "second", name: "Second", frames: [{ time: 10.25 }, { time: 11 }], images: [jpeg(4), jpeg(5)] };
    const timeline = exports.replayTimeline([first, second]);
    assert.deepEqual([...timeline.values], [10, 10.25, 10.5, 11]);
    assert.equal(timeline.timed, true);
    assert.equal(exports.replayFrameIndexAt(first, timeline, 1), 0);
    assert.equal(exports.replayFrameIndexAt(second, timeline, 0), -1);
    assert.equal(exports.replayFrameIndexAt(second, timeline, 2), 0);
    assert.equal(exports.replayFrameIndexAt(second, timeline, 3), 1);
    assert.deepEqual([...exports.replayImageAt(second, exports.replayFrameIndexAt(second, timeline, 2))], [...jpeg(4)]);
});

test("supports archives without timestamps and stable distinct camera colors", () => {
    const cameras = [{ id: "first", frames: [], images: [jpeg(1), jpeg(2)] }, { id: "second", frames: [], images: [jpeg(3)] }];
    const timeline = exports.replayTimeline(cameras);
    assert.equal(timeline.timed, false);
    assert.deepEqual([...timeline.values], [0, 1]);
    assert.equal(exports.replayFrameIndexAt(cameras[0], timeline, 1), 1);
    assert.equal(exports.replayFrameIndexAt(cameras[1], timeline, 1), -1);
    const colors = exports.replayCameraColors(cameras);
    assert.notEqual(colors.first, colors.second);
    assert.equal(exports.replayCameraColors([...cameras].reverse()).first, colors.first);
});

test("replay UI offers grid and single camera choices and supplies independent raw pose markers", () => {
    const ui = fs.readFileSync(new URL("../src/features/replays/components/ReplaysPage.tsx", import.meta.url), "utf8");
    assert.match(ui, /view === "grid"/);
    assert.match(ui, /setView\("single"\)/);
    assert.match(ui, /aria-label=\{`Show raw pose for \$\{item\.name\}`\}/);
    assert.match(ui, /rawPoseMarkers=\{rawPoseMarkers\}/);
    assert.match(ui, /defaultView="Robot Pose in Field Space"/);
    assert.doesNotMatch(ui, /rawRobotPose=\{/);
});

test("imports local .replay files from bytes without needing the server", async () => {
    const archive = zipSync({ "cam.avi": avi([jpeg(1)]), "cam.msgpackl": encode({ frameIndex: 0, time: 1, camera: { name: "Local camera" } }) });
    let reads = 0;
    const file = { name: "local.replay", arrayBuffer: async () => { reads++; return archive.buffer.slice(archive.byteOffset, archive.byteOffset + archive.byteLength); } };
    const parsed = await exports.importReplayFile(file);
    assert.equal(reads, 1);
    assert.equal(parsed.cameras[0].name, "Local camera");
    assert.equal(parsed.cameras[0].images.length, 1);
    await assert.rejects(exports.importReplayFile({ name: "wrong.zip", arrayBuffer: async () => { throw new Error("must not read"); } }), /Choose a \.replay file/);
    await assert.rejects(exports.importReplayFile({ name: "empty.replay", arrayBuffer: async () => zipSync({}).buffer }), /No camera recordings/);
});

test("replay import is separate from server listing and opens from File bytes", () => {
    const ui = fs.readFileSync(new URL("../src/features/replays/components/ReplaysPage.tsx", import.meta.url), "utf8");
    assert.match(ui, /type="file" accept="\.replay"/);
    assert.match(ui, /aria-label="Import local replay"/);
    assert.match(ui, /const parsed = await importReplayFile\(file\)/);
    assert.match(ui, /openArchive\(parsed, file\.name, true\)/);
    assert.match(ui, /setSelected\(local \? null : name\)/);
    assert.doesNotMatch(ui, /files\.current\.set\(file\.name/);
});

test("replay fullscreen targets the entire grid in both view modes", () => {
    const page = fs.readFileSync(new URL("../src/features/replays/components/ReplaysPage.tsx", import.meta.url), "utf8");
    const css = fs.readFileSync(new URL("../src/features/replays/components/ReplaysPage.module.css", import.meta.url), "utf8");
    assert.match(page, /ref=\{cameraViewRef\} className=\{`[^`]*cameraGrid/);
    assert.match(page, /cameraViewRef\.current\.requestFullscreen/);
    assert.match(page, /document\.exitFullscreen/);
    assert.match(css, /\.cameraGrid:fullscreen\s*\{/);
    assert.match(css, /\.cameraGrid:fullscreen \.preview\s*\{/);
});
