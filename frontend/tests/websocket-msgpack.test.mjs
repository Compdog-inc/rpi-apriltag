import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync } from "node:fs";
import { createServer } from "node:net";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { decode, encode } from "@msgpack/msgpack";

const root = fileURLToPath(new URL("../../", import.meta.url));
const executable = path.join(root, "build", "bin",
    process.platform === "win32" ? "websocket_protocol_test_server.exe" : "websocket_protocol_test_server");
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
        socket.send(encode({ type: "getState", requestId: "state" }));
        assert.equal((await received.next()).type, "state");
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
