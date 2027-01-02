import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

const source = fs.readFileSync(new URL("../src/features/settings/components/ProfilingChart.tsx", import.meta.url), "utf8");
const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS, jsx: ts.JsxEmit.ReactJSX } }).outputText;
const exports = {};
const element = (type, props) => ({ type, props });
vm.runInNewContext(code, { exports, require: (name) => name === "react/jsx-runtime" ? { jsx: element, jsxs: element } : { default: {} } });
const chart = (profiling) => exports.ProfilingChart({ profiling }).props.children;

test("profiling chart shows weighted stage segments and a color-matched legend", () => {
    const profiling = { capture: 10, detection: 4, pose: 1, stream: 2, server: 3, replay: 5, other: 1, websocket: 2, grab: 8, total: 28, frames: 3 };
    const [heading, bar, legend, parallel] = chart(profiling);
    assert.equal(heading.props.children[1].props.children, "3 frames · 28.0 ms / frame");
    assert.equal(bar.props.children.length, 8);
    assert.equal(bar.props.children[0].props.style.width, `${10 / 28 * 100}%`);
    assert.equal(bar.props.children[0].props.style.backgroundColor, legend.props.children[0].props.children[0].props.style.backgroundColor);
    assert.equal(legend.props.children[5].props.children[2].props.children, "5.00 ms");
    assert.equal(parallel.props.children[1].props.children, "8.00 ms");
});

test("profiling chart handles absent metrics and empty intervals without showing misleading bars", () => {
    for (const profiling of [undefined, { capture: 0, detection: 0, pose: 0, stream: 0, server: 0, replay: 0, other: 0, websocket: 0, grab: 0, total: 0, frames: 0 }]) {
        const [heading, bar, legend] = chart(profiling);
        assert.equal(heading.props.children[1].props.children, "No frames this interval");
        assert.equal(bar.props.children, null);
        assert.equal(legend.props.children.length, 8);
    }
});
