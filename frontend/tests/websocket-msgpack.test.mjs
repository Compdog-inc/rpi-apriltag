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
const executable = path.join(root, "build", "bin", process.platform === "win32" ? "websocket_protocol_test_server.exe" : "websocket_protocol_test_server");
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const id = (n) => String(n).padStart(8, "0");
async function freePort() {
    const server = createServer();
    await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
    const port = server.address().port;
    await new Promise((resolve) => server.close(resolve));
    return port;
}
async function connect(port, child) {
    for (let i = 0; i < 100; i++) {
        assert.equal(child.exitCode, null);
        const socket = new WebSocket(`ws://127.0.0.1:${port}/ws`);
        socket.binaryType = "arraybuffer";
        const opened = await new Promise((resolve) => {
            socket.addEventListener("open", () => resolve(true), { once: true });
            socket.addEventListener("error", () => resolve(false), { once: true });
        });
        if (opened) return socket;
        await wait(50);
    }
    throw new Error("server did not start");
}
function inbox(socket) {
    const messages = [];
    socket.addEventListener("message", (event) => messages.push(decode(new Uint8Array(event.data))));
    return async (predicate) => {
        for (let i = 0; i < 100; i++) {
            const index = messages.findIndex(predicate);
            if (index >= 0) return messages.splice(index, 1)[0];
            await wait(25);
        }
        throw new Error("expected message not received");
    };
}

test("native MessagePack protocol acknowledges requests and separates telemetry", { skip: typeof WebSocket !== "function" || !existsSync(executable), timeout: 15000 }, async (t) => {
    const port = await freePort();
    const child = spawn(executable, [String(port), path.join(root, "tests")], { stdio: "ignore" });
    t.after(() => { if (child.exitCode === null) child.kill(); });
    const socket = await connect(port, child);
    t.after(() => socket.close());
    const next = inbox(socket);
    assert.equal((await next((m) => m.type === 2)).type, 2);
    socket.send(encode({ type: 0, id: id(1) }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(1))).success, true);
    socket.send(encode({ type: 1, id: id(2), cameraId: "cam" }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(2))).success, true);
    socket.send(encode({ type: 6, id: id(7), cameraId: "cam", settings: { testCadence: true } }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(7))).success, true);
    const telemetry = await next((m) => m.type === 4 && m.cameraId === "cam");
    assert.equal(telemetry.metrics.fps, 30);
    assert.ok((await next((m) => m.type === 4 && m.cameraId === "cam" && m.metrics.framesProcessed > telemetry.metrics.framesProcessed)).metrics.framesProcessed > telemetry.metrics.framesProcessed);
    socket.send(encode({ type: 3, id: id(3) }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(3))).success, true);
    socket.send(encode({ type: 4, id: id(4) }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(4))).success, true);
    socket.send(encode({ type: 2, id: id(5) }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(5))).success, true);
    assert.equal((await next((m) => m.type === 5 && m.id === id(5))).type, 5);
    for (let i = 10; i < 40; i++) {
        socket.send(encode({ type: 12, id: id(i), cameraId: "cam", name: `Camera ${i}` }));
    }
    for (let i = 10; i < 40; i++) {
        assert.equal((await next((m) => m.type === 0 && m.id === id(i))).success, true);
    }
    socket.send(encode({ type: 13, id: id(6) }));
    assert.equal((await next((m) => m.type === 0 && m.id === id(6))).success, true);
    assert.equal((await once(child, "exit"))[0], 0);
});
