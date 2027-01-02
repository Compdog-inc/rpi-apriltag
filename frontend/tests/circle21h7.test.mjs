import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";
import ts from "typescript";

test("atlas preserves tag pixels while adding a white two-pixel margin", () => {
    let canvas;
    const document = {
        createElement() {
            const pixels = new Map();
            const context = {
                fillStyle: "",
                fillRect(x, y, width, height) {
                    for (let py = y; py < y + height; py++) {
                        for (let px = x; px < x + width; px++) {
                            pixels.set(`${px},${py}`, this.fillStyle);
                        }
                    }
                },
            };
            canvas = { width: 0, height: 0, getContext: () => context, pixels };
            return canvas;
        },
    };
    const file = fileURLToPath(new URL("../src/features/dashboard/components/pose/circle21h7.ts", import.meta.url));
    const code = ts.transpileModule(fs.readFileSync(file, "utf8"), {
        compilerOptions: { module: ts.ModuleKind.CommonJS },
    }).outputText;
    const exports = {};
    vm.runInNewContext(code, { exports, document });
    exports.makeCircle21h7Atlas();

    const pixel = (id, x, y) => canvas.pixels.get(`${id * 13 + x},${y}`);
    assert.equal(canvas.width, 38 * 13);
    assert.equal(canvas.height, 13);
    for (let id = 0; id < 38; id++) {
        for (let i = 0; i < 13; i++) {
            for (let edge = 0; edge < 2; edge++) {
                assert.equal(pixel(id, i, edge), "#fff");
                assert.equal(pixel(id, i, 12 - edge), "#fff");
                assert.equal(pixel(id, edge, i), "#fff");
                assert.equal(pixel(id, 12 - edge, i), "#fff");
            }
        }
        // The unused corners of the original 9x9 tag are white too.
        assert.equal(pixel(id, 2, 2), "#fff");
        assert.equal(pixel(id, 10, 10), "#fff");
        // The black square surrounds a white ring and the inner 3x3 data.
        for (let i = 3; i <= 9; i++) {
            assert.equal(pixel(id, i, 3), "#000");
            assert.equal(pixel(id, i, 9), "#000");
            assert.equal(pixel(id, 3, i), "#000");
            assert.equal(pixel(id, 9, i), "#000");
        }
        for (let i = 4; i <= 8; i++) {
            assert.equal(pixel(id, i, 4), "#fff");
            assert.equal(pixel(id, i, 8), "#fff");
            assert.equal(pixel(id, 4, i), "#fff");
            assert.equal(pixel(id, 8, i), "#fff");
        }
    }
    // ID 0 starts with bits 1, 0, 1, including outer data pixels.
    assert.equal(pixel(0, 5, 2), "#fff");
    assert.equal(pixel(0, 6, 2), "#000");
    assert.equal(pixel(0, 7, 2), "#fff");
    assert.equal(pixel(0, 5, 5), "#000");
});
