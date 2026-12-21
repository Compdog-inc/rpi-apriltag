import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

const source = fs.readFileSync(new URL("../src/components/pose/PoseViewer3D.tsx", import.meta.url), "utf8");
const code = ts.transpileModule(source, {
    compilerOptions: { module: ts.ModuleKind.CommonJS, jsx: ts.JsxEmit.ReactJSX },
}).outputText;
const exports = {};
const element = (type, props) => ({ type, props });
vm.runInNewContext(code, {
    exports,
    require(name) {
        if (name === "react") return {
            useEffect() {}, useId: () => "view", useRef: () => ({ current: null }),
            useState: (initial) => [initial, () => {}],
        };
        if (name === "react/jsx-runtime") return { jsx: element, jsxs: element };
        if (name === "./PoseViewer3DScene") return { views: ["Target Pose in Robot Space"] };
        if (name.endsWith(".css")) return { default: {} };
        return {};
    },
});

const props = {
    enabled: false, targets: [], robotPose: null,
    robotToCamera: { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 },
    fieldTags: [], tagSizeMeters: 0.018,
};

test("disabled viewer explains the requirement and invokes enable callback", () => {
    let calls = 0;
    const viewer = exports.default({ ...props, onEnable: () => { calls++; } });
    const [message, button] = viewer.props.children.props.children;
    assert.equal(message.props.children, "3D mode required to view pose visualization.");
    assert.equal(button.props.children, "Enable 3D mode");
    assert.equal(button.props.type, "button");
    assert.equal(button.props.disabled, false);
    button.props.onClick();
    assert.equal(calls, 1);
});

test("enable button is disabled when requested or no callback is available", () => {
    for (const extra of [{ enableDisabled: true, onEnable() {} }, {}]) {
        const viewer = exports.default({ ...props, ...extra });
        const button = viewer.props.children.props.children[1];
        assert.equal(button.props.disabled, true);
    }
});
