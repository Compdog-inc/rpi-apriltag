import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

test("connection alert remains visible through retries until the socket opens", () => {
    const slots = [];
    let index = 0;
    let effects = [];
    const sameDeps = (a, b) => a && b && a.length === b.length && a.every((value, i) => value === b[i]);
    const hooks = {
        useRef(initial) {
            const slot = index++;
            return slots[slot] ??= { current: initial };
        },
        useState(initial) {
            const slot = index++;
            if (!(slot in slots)) slots[slot] = initial;
            return [slots[slot], (value) => {
                slots[slot] = typeof value === "function" ? value(slots[slot]) : value;
            }];
        },
        useCallback(callback, deps) {
            const slot = index++;
            if (!slots[slot] || !sameDeps(slots[slot].deps, deps)) slots[slot] = { callback, deps };
            return slots[slot].callback;
        },
        useEffect(effect, deps) {
            const slot = index++;
            if (!slots[slot] || !sameDeps(slots[slot].deps, deps)) {
                slots[slot] = { deps };
                effects.push(effect);
            }
        },
    };
    const timers = new Map();
    let nextTimer = 0;
    let failNextConnection = false;
    const sockets = [];
    class FakeWebSocket {
        static OPEN = 1;
        readyState = 0;
        listeners = {};
        constructor() {
            if (failNextConnection) {
                failNextConnection = false;
                throw new Error("Cannot create socket");
            }
            sockets.push(this);
        }
        addEventListener(type, callback) { this.listeners[type] = callback; }
        send() {}
        close() { this.readyState = 3; }
        emit(type) {
            if (type === "open") this.readyState = FakeWebSocket.OPEN;
            if (type === "close") this.readyState = 3;
            this.listeners[type]();
        }
    }

    const source = fs.readFileSync(new URL("../src/lib/use-device-socket.ts", import.meta.url), "utf8");
    const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
    const exports = {};
    vm.runInNewContext(code, {
        exports,
        require(name) {
            if (name === "react") return hooks;
            if (name === "@msgpack/msgpack") return { encode: () => new Uint8Array(), decode() {} };
            if (name === "./device-protocol") return { makeRequestId: () => "request" };
            throw new Error(`Unexpected dependency: ${name}`);
        },
        window: { location: { href: "http://localhost:5800/dashboard" } },
        WebSocket: FakeWebSocket,
        URL,
        setTimeout(callback, delay) {
            const id = ++nextTimer;
            timers.set(id, { callback, delay });
            return id;
        },
        clearTimeout(id) { timers.delete(id); },
    });
    const render = () => {
        index = 0;
        effects = [];
        const result = exports.useDeviceSocket();
        for (const effect of effects) effect();
        return result;
    };
    const retry = () => {
        const [id, timer] = [...timers.entries()].sort((a, b) => a[1].delay - b[1].delay)[0];
        timers.delete(id);
        timer.callback();
    };
    const alert = "Connection interrupted. Reconnecting…";

    render();
    sockets[0].emit("open");
    assert.equal(render().error, null);
    sockets[0].emit("close");
    assert.equal(render().error, alert);

    retry();
    assert.equal(render().error, alert);
    sockets[1].emit("error");
    sockets[1].emit("close");
    assert.equal(render().error, alert);

    failNextConnection = true;
    retry();
    const failed = render();
    assert.equal(failed.status, "reconnecting");
    assert.equal(failed.error, alert);

    retry();
    assert.equal(render().error, alert);
    sockets[2].emit("open");
    const connected = render();
    assert.equal(connected.status, "connected");
    assert.equal(connected.error, null);
});
