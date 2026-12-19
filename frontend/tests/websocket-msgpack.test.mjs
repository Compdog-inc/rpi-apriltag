import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync, mkdtempSync, readFileSync, rmdirSync, unlinkSync } from "node:fs";
import { get } from "node:http";
import { createServer } from "node:net";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { decode, encode } from "@msgpack/msgpack";

const root = fileURLToPath(new URL("../../", import.meta.url));
const executable = path.join(root, "build", "bin",
    process.platform === "win32" ? "websocket_protocol_test_server.exe" : "websocket_protocol_test_server");
const controllerExecutable = path.join(root, "build", "bin",
    process.platform === "win32" ? "device_controller_test_server.exe" : "device_controller_test_server");
const delay = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function connect(port, child) {
    for (let attempt = 0; attempt < 100; attempt++) {
        assert.equal(child.exitCode, null, "test server exited before listening");
        const socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
        socket.binaryType = "arraybuffer";
        const opened = await new Promise((resolve) => {
            socket.addEventListener("open", () => resolve(true), { once: true });
            socket.addEventListener("error", () => resolve(false), { once: true });
        });
        if (opened) return socket;
        await delay(50);
    }
    throw new Error("test server did not start");
}

function inbox(socket) {
    const messages = [];
    socket.addEventListener("message", (event) => {
        messages.push(event.data);
    });
    return {
        async next() {
            for (let i = 0; i < 100; i++) {
                if (messages.length) {
                    const data = messages.shift();
                    assert.ok(data instanceof ArrayBuffer, "server sent a non-binary frame");
                    return decode(new Uint8Array(data));
                }
                await delay(50);
            }
            throw new Error("timed out waiting for a WebSocket message");
        },
        get length() { return messages.length; },
    };
}

test("controller commands and imports persist across restarts",
    { skip: typeof WebSocket !== "function" ? "Node.js WebSocket support required"
        : !existsSync(controllerExecutable) && "Build device_controller_test_server first", timeout: 30000 },
    async (t) => {
        const temp = mkdtempSync(path.join(os.tmpdir(), "goatvision-controller-"));
        const config = path.join(temp, "cameras.json");
        let child;
        t.after(async () => {
            if (child && child.exitCode === null) {
                const exited = once(child, "exit");
                child.kill();
                await exited;
            }
            if (existsSync(config)) unlinkSync(config);
            rmdirSync(temp);
        });

        async function start() {
            async function freePort() {
                const listener = createServer();
                await new Promise((resolve) => listener.listen(0, "127.0.0.1", resolve));
                const port = listener.address().port;
                await new Promise((resolve) => listener.close(resolve));
                return port;
            }
            const port = await freePort();
            let streamPort = await freePort();
            while (streamPort === port) streamPort = await freePort();
            child = spawn(controllerExecutable,
                [String(port), config, path.join(root, "tests"), String(streamPort)], { stdio: "ignore" });
            const socket = await connect(port, child);
            const received = inbox(socket);
            async function waitFor(predicate) {
                for (let i = 0; i < 100; i++) {
                    const message = await received.next();
                    if (predicate(message)) return message;
                }
                throw new Error("expected controller message was not received");
            }
            async function request(command) {
                socket.send(encode(command));
                return waitFor((message) => message.requestId === command.requestId);
            }
            async function state(predicate) {
                socket.send(encode({ type: "getState", requestId: "state" }));
                return (await waitFor((message) => message.type === "state" && predicate(message.data))).data;
            }
            async function stop() {
                const exited = once(child, "exit");
                assert.equal((await request({ type: "restartSoftware", requestId: "stop" })).ok, true);
                assert.equal((await exited)[0], 0);
                socket.close();
            }
            async function stream() {
                return new Promise((resolve, reject) => {
                    const request = get(`http://127.0.0.1:${streamPort}/a`, (response) => {
                        if (response.statusCode !== 200) {
                            response.resume();
                            resolve({ status: response.statusCode });
                            return;
                        }
                        let bytes = Buffer.alloc(0);
                        response.on("data", (chunk) => {
                            bytes = Buffer.concat([bytes, chunk]);
                            const start = bytes.indexOf(Buffer.from([0xff, 0xd8]));
                            const end = bytes.indexOf(Buffer.from([0xff, 0xd9]), start + 2);
                            if (start >= 0 && end > start) {
                                resolve({ status: response.statusCode, contentType: response.headers["content-type"] });
                                request.destroy();
                            }
                        });
                    });
                    request.on("error", reject);
                    request.setTimeout(5000, () => request.destroy(new Error("stream timed out")));
                });
            }
            return { request, state, stop, stream };
        }

        let server = await start();
        const initial = await server.state((data) => data.cameras.length === 2);
        assert.deepEqual(initial.cameras.map((entry) => entry.camera.id), ["a", "b"]);
        assert.equal((await server.stream()).status, 404);
        assert.equal((await server.request({
            type: "setDetectionSettings", cameraId: "a", requestId: "inactive", settings: { tagIds: [1] },
        })).type, "error");
        assert.equal((await server.request({
            type: "renameCamera", cameraId: "a", requestId: "rename", name: "Front",
        })).ok, true);
        assert.equal((await server.request({
            type: "activateCamera", cameraId: "a", requestId: "activate",
        })).ok, true);
        const frame = await server.stream();
        assert.equal(frame.status, 200);
        assert.match(frame.contentType, /^multipart\/x-mixed-replace/);
        assert.equal((await server.request({
            type: "setDetectionSettings", cameraId: "a", requestId: "detection",
            settings: { tagIds: [1, 3], poseEstimation: true },
        })).ok, true);
        await server.state((data) => data.cameras[0].camera.active &&
            data.cameras[0].vision.settings.poseEstimation);
        const beforeInvalidImport = readFileSync(config, "utf8");
        assert.equal((await server.request({
            type: "importSettings", requestId: "invalid", settings: { version: 1, cameras: [{}] },
        })).type, "error");
        assert.equal(readFileSync(config, "utf8"), beforeInvalidImport);

        const saved = JSON.parse(beforeInvalidImport);
        saved.cameras[0].active = false;
        saved.cameras[0].displayName = "Imported";
        saved.cameras[0].detection.tagIds = [3, 7];
        assert.equal((await server.request({
            type: "importSettings", requestId: "import", settings: saved,
        })).ok, true);
        await server.state((data) => data.cameras[0].camera.displayName === "Imported" &&
            !data.cameras[0].camera.active);
        assert.equal((await server.stream()).status, 404);
        await server.stop();

        server = await start();
        const restored = await server.state((data) => data.cameras.length === 2 &&
            data.cameras[0].camera.displayName === "Imported");
        assert.equal(restored.cameras[0].camera.active, false);
        assert.deepEqual(restored.cameras[0].vision.settings.tagIds, [3, 7]);
        await server.stop();
    });

test("native WebSocket exchanges MessagePack frames end to end",
    { skip: typeof WebSocket !== "function" ? "Node.js WebSocket support required"
        : !existsSync(executable) && "Build websocket_protocol_test_server first", timeout: 20000 },
    async (t) => {
        const listener = createServer();
        await new Promise((resolve) => listener.listen(0, "127.0.0.1", resolve));
        const port = listener.address().port;
        await new Promise((resolve) => listener.close(resolve));
        const child = spawn(executable, [String(port), path.join(root, "tests")], { stdio: "ignore" });
        t.after(() => { if (child.exitCode === null) child.kill(); });
        const socket = await connect(port, child);
        const received = inbox(socket);
        t.after(() => socket.close());

        const initial = await received.next();
        assert.equal(initial.type, "state");
        assert.equal(initial.data.device.name, "test-device");
        assert.equal(initial.data.device.uptimeSeconds, 42);
        assert.equal(initial.data.protocolVersion, 1);
        assert.equal(initial.data.vision.robotPose.sourceCameraId, "other");
        socket.send(encode({ type: "getState", requestId: "state" }));
        assert.equal((await received.next()).type, "state");
        socket.send(encode({ type: "getLogs", requestId: "logs" }));
        const logs = await received.next();
        assert.equal(logs.type, "logPage");
        assert.equal(logs.requestId, "logs");
        assert.equal(logs.hasMore, false);
        socket.send(encode({ type: "subscribeLogs", requestId: "subscribe-logs" }));
        assert.deepEqual(await received.next(), { type: "ack", requestId: "subscribe-logs", ok: true });
        socket.send(encode({ type: "unsubscribeLogs", requestId: "unsubscribe-logs" }));
        assert.deepEqual(await received.next(), { type: "ack", requestId: "unsubscribe-logs", ok: true });
        socket.send(encode({ type: "subscribeCamera", cameraId: "cam", requestId: "sub" }));
        assert.deepEqual(await received.next(), { type: "ack", requestId: "sub", ok: true });
        const other = await connect(port, child);
        const otherReceived = inbox(other);
        t.after(() => other.close());
        assert.equal((await otherReceived.next()).type, "state");
        other.send(encode({ type: "subscribeCamera", cameraId: "other", requestId: "other-sub" }));
        assert.equal((await otherReceived.next()).requestId, "other-sub");

        const command = {
            type: "setDetectionSettings", cameraId: "cam", requestId: "settings",
            settings: { poseEstimation: true, tagIds: [1, 3], label: "café", decimate: 1.25 },
        };
        socket.send(encode(command));
        assert.deepEqual(await received.next(), { type: "ack", requestId: "settings", ok: true, echo: command });
        assert.equal((await received.next()).type, "state");
        const telemetry = await received.next();
        assert.equal(telemetry.type, "cameraTelemetry");
        assert.equal(telemetry.cameraId, "cam");
        assert.equal(telemetry.metrics.fps, 30);
        assert.equal(telemetry.vision.robotPose.sourceCameraId, "other");
        assert.equal((await otherReceived.next()).requestId, "settings");
        assert.equal((await otherReceived.next()).type, "state");
        await delay(200);
        assert.equal(otherReceived.length, 0, "telemetry leaked to another camera subscriber");
        other.close();

        const rename = { type: "renameCamera", cameraId: "cam", name: "Front café", requestId: "rename" };
        socket.send(encode(rename));
        assert.deepEqual(await received.next(), { type: "ack", requestId: "rename", ok: true, echo: rename });
        const renamedState = await received.next();
        assert.equal(renamedState.data.cameras[0].camera.displayName, "Front café");
        assert.equal(renamedState.data.cameras[1].camera.displayName, undefined);
        socket.send(encode({ type: "renameCamera", cameraId: "cam", requestId: "bad-rename" }));
        assert.match((await received.next()).message, /missing a required/);

        socket.send('{"type":"getState"}');
        assert.match((await received.next()).message, /binary MessagePack/);
        socket.send(new Uint8Array([0xc1]));
        assert.match((await received.next()).message, /Invalid MessagePack/);
        socket.send(encode({ type: "unknown", requestId: "bad" }));
        assert.deepEqual(await received.next(), { type: "error", requestId: "bad", message: "Unknown request type." });
        socket.send(encode({ type: "setDetectionSettings", requestId: 7 }));
        assert.match((await received.next()).message, /missing a required/);
        socket.close();
        await once(socket, "close");
        const reconnected = await connect(port, child);
        const afterReconnect = inbox(reconnected);
        t.after(() => reconnected.close());
        assert.equal((await afterReconnect.next()).type, "state");
        reconnected.send(encode({ type: "subscribeCamera", cameraId: "cam", requestId: "resub" }));
        assert.equal((await afterReconnect.next()).requestId, "resub");
        reconnected.send(encode({ ...command, requestId: "after-reconnect" }));
        assert.equal((await afterReconnect.next()).requestId, "after-reconnect");
        assert.equal((await afterReconnect.next()).type, "state");
        assert.equal((await afterReconnect.next()).type, "cameraTelemetry");
        reconnected.send(encode({ type: "restartSoftware", requestId: "stop" }));
        assert.equal((await afterReconnect.next()).requestId, "stop");
        const [code] = await once(child, "exit");
        assert.equal(code, 0);
    });

test("telemetry stays live while control work blocks",
    { skip: typeof WebSocket !== "function" ? "Node.js WebSocket support required"
        : !existsSync(executable) && "Build websocket_protocol_test_server first", timeout: 10000 },
    async (t) => {
        const listener = createServer();
        await new Promise((resolve) => listener.listen(0, "127.0.0.1", resolve));
        const port = listener.address().port;
        await new Promise((resolve) => listener.close(resolve));
        const child = spawn(executable, [String(port), path.join(root, "tests")], { stdio: "ignore" });
        t.after(() => { if (child.exitCode === null) child.kill(); });
        const socket = await connect(port, child);
        const received = inbox(socket);
        t.after(() => socket.close());
        await received.next();
        socket.send(encode({ type: "subscribeCamera", cameraId: "cam", requestId: "sub" }));
        await received.next();
        const other = await connect(port, child);
        const otherReceived = inbox(other);
        t.after(() => other.close());
        await otherReceived.next();
        other.send(encode({ type: "subscribeCamera", cameraId: "other", requestId: "other-sub" }));
        await otherReceived.next();

        const times = [];
        socket.addEventListener("message", (event) => {
            const message = decode(new Uint8Array(event.data));
            if (message.type === "cameraTelemetry") times.push(performance.now());
        });
        socket.send(encode({
            type: "setCameraSettings", cameraId: "cam", requestId: "cadence",
            settings: { testCadence: true },
        }));
        await received.next();
        await otherReceived.next();
        await delay(1050);
        assert.ok(times.length >= 24, `expected at least 24 updates during blocked control work, got ${times.length}`);
        const intervals = times.slice(1).map((time, i) => time - times[i]);
        assert.ok(Math.max(...intervals) < 250, `telemetry stalled for ${Math.max(...intervals)} ms`);
        assert.equal(otherReceived.length, 0, "telemetry leaked to another camera subscriber");
        socket.send(encode({ type: "restartSoftware", requestId: "stop" }));
        const [code] = await once(child, "exit");
        assert.equal(code, 0);
    });

test("stalled WebSocket loop sends only the latest pending telemetry",
    { skip: typeof WebSocket !== "function" ? "Node.js WebSocket support required"
        : !existsSync(executable) && "Build websocket_protocol_test_server first", timeout: 10000 },
    async (t) => {
        const listener = createServer();
        await new Promise((resolve) => listener.listen(0, "127.0.0.1", resolve));
        const port = listener.address().port;
        await new Promise((resolve) => listener.close(resolve));
        const child = spawn(executable, [String(port), path.join(root, "tests")], { stdio: "ignore" });
        t.after(() => { if (child.exitCode === null) child.kill(); });
        const socket = await connect(port, child);
        const received = inbox(socket);
        t.after(() => socket.close());
        await received.next();
        socket.send(encode({ type: "subscribeCamera", cameraId: "cam", requestId: "sub" }));
        await received.next();
        socket.send(encode({
            type: "setCameraSettings", cameraId: "cam", requestId: "burst",
            settings: { testBurst: true },
        }));
        assert.equal((await received.next()).requestId, "burst");
        const telemetry = await received.next();
        assert.equal(telemetry.type, "cameraTelemetry");
        assert.equal(telemetry.metrics.framesProcessed, 999);
        await delay(200);
        assert.equal(received.length, 0, "stale telemetry was sent after the stalled loop resumed");
        socket.send(encode({ type: "restartSoftware", requestId: "stop" }));
        const [code] = await once(child, "exit");
        assert.equal(code, 0);
    });
