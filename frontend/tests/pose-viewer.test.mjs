import assert from "node:assert/strict";
import fs from "node:fs";
import { createRequire } from "node:module";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";
import * as THREE from "three";

const require = createRequire(import.meta.url);
const source = fs.readFileSync(new URL("../src/features/dashboard/components/pose/PoseViewer3DScene.ts", import.meta.url), "utf8");
const code = ts.transpileModule(`${source}\nexports.testUpdateScene = (state, props, view) => updateScene(state, view, (props.targets || []).filter(t => t.pose3d).map(t => ({id:t.id, discriminator:t.discriminator ?? 0, pose:t.pose3d})), { name: "Override 2027", tags: props.fieldTags || [], tagSizeMeters: props.tagSizeMeters }, props.robotToCamera, props.robotPose ? {pose:props.robotPose,usedTags:props.robotPose.usedTags || []}:null, props.rawRobotPose, props.sightLineCamera); exports.testMakeCameraModel = makeCameraModel;`, {
    compilerOptions: { module: ts.ModuleKind.CommonJS, jsx: ts.JsxEmit.ReactJSX },
}).outputText;
const exports = {};
vm.runInNewContext(code, {
    exports,
    require: (name) => {
        if (name === "three") return THREE;
        if (name === "./PoseViewer3D.module.css") return {};
        if (name === "three/addons/controls/OrbitControls.js") return {};
        if (name === "./circle21h7") {
            return { CIRCLE21H7_BORDER: 5, CIRCLE21H7_COUNT: 38, CIRCLE21H7_PIXELS: 13 };
        }
        return require(name);
    },
});

test("3D canvas cannot feed its intrinsic height back into the dashboard grid", () => {
    const viewer = fs.readFileSync(new URL("../src/features/dashboard/components/pose/PoseViewer3D.module.css", import.meta.url), "utf8");
    const layout = fs.readFileSync(new URL("../src/features/dashboard/components/dashboard/DashboardLayout.module.css", import.meta.url), "utf8");
    assert.match(viewer, /\.canvas\s*\{\s*position:\s*absolute;\s*inset:\s*0;/);
    assert.match(viewer, /\.canvasWrap\s*\{[^}]*flex:\s*1 1 0;[^}]*overflow:\s*hidden;/);
    assert.match(layout, /\.poseViewerPanel\s*\{[^}]*min-height:\s*0;/);
});

test("camera model uses the requested body and forward lens dimensions", () => {
    const camera = exports.testMakeCameraModel();
    const body = camera.children.find((part) => part.geometry.type === "BoxGeometry");
    const lens = camera.children.find((part) => part.geometry.type === "CylinderGeometry");
    assert.ok(body && lens);
    assert.equal(body.geometry.parameters.width, 0.01017);
    assert.equal(body.geometry.parameters.height, 0.038715);
    assert.equal(body.geometry.parameters.depth, 0.038715);
    assert.equal(lens.geometry.parameters.radiusTop, 0.0065);
    assert.equal(lens.geometry.parameters.radiusBottom, 0.0065);
    assert.equal(lens.geometry.parameters.height, 0.01);
    assert.equal(lens.rotation.z, -Math.PI / 2);
    assert.ok(Math.abs(lens.position.x - (0.01017 + 0.01) / 2) < 1e-12);
    assert.equal(body.material.color.r, body.material.color.g);
    assert.equal(body.material.color.g, body.material.color.b);
    camera.updateMatrixWorld(true);
    const front = new THREE.Raycaster(
        new THREE.Vector3(1, 0, 0), new THREE.Vector3(-1, 0, 0),
    ).intersectObject(lens)[0];
    const side = new THREE.Raycaster(
        new THREE.Vector3(lens.position.x, 1, 0), new THREE.Vector3(0, -1, 0),
    ).intersectObject(lens)[0];
    const rear = new THREE.Raycaster(
        new THREE.Vector3(-1, 0, 0), new THREE.Vector3(1, 0, 0),
    ).intersectObject(lens)[0];
    const glass = lens.material[front.face.materialIndex].color;
    const housing = lens.material[side.face.materialIndex].color;
    assert.ok(glass.b > glass.r && glass.b > glass.g);
    assert.equal(housing.r, housing.g);
    assert.equal(housing.g, housing.b);
    assert.equal(lens.material[rear.face.materialIndex], lens.material[side.face.materialIndex]);
});

test("view modes use the correct grids and field ground", () => {
    const origin = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };
    const props = {
        enabled: true, targets: [{ id: 0, pose3d: origin }], robotPose: origin,
        robotToCamera: origin, fieldTags: [], tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    const views = [
        "Target Pose in Robot Space", "Robot Pose in Target Space",
        "Robot Pose in Field Space", "Target Pose in Camera Space",
        "Camera Pose in Target Space", "Top-Down Target Pose in Camera Space",
        "Top-Down Camera Pose in Target Space",
    ];
    for (const view of views) {
        exports.testUpdateScene(state, props, view);
        const field = view === "Robot Pose in Field Space";
        const topDown = view.startsWith("Top-Down");
        const grids = state.content.children.filter((child) => child instanceof THREE.GridHelper);
        const ground = state.content.children.filter((child) => child.material?.map === state.fieldTexture);
        assert.equal(grids.length, field || topDown ? 1 : 3, view);
        for (const grid of grids) {
            const position = grid.geometry.getAttribute("position");
            const color = grid.geometry.getAttribute("color");
            assert.equal(position.count, (field ? 12 : 8) * 4, view);
            assert.equal(color.count, position.count, view);
            for (let i = 0; i < position.count; i += 2) {
                assert.ok(!(Math.abs(position.getX(i)) < 1e-6 && Math.abs(position.getX(i + 1)) < 1e-6), view);
                assert.ok(!(Math.abs(position.getZ(i)) < 1e-6 && Math.abs(position.getZ(i + 1)) < 1e-6), view);
            }
        }
        const centerLines = state.content.getObjectByName("grid-center-lines");
        assert.ok(centerLines, view);
        const halfSize = (field ? 3.566414 : 4) / 2;
        const expectedCenterPoints = [
            [-halfSize, -0.001, 0], [0, -0.001, 0],
            [0.3, -0.001, 0], [halfSize, -0.001, 0],
            [0, -0.001, -halfSize], [0, -0.001, -0.3],
            [0, -0.001, 0], [0, -0.001, halfSize],
        ];
        if (!field && !topDown) {
            expectedCenterPoints.push(
                [0, -halfSize, 0], [0, 0, 0],
                [0, 0.3, 0], [0, halfSize, 0],
            );
        }
        const centerPosition = centerLines.geometry.getAttribute("position");
        assert.equal(centerPosition.count, expectedCenterPoints.length, view);
        expectedCenterPoints.forEach((point, index) => {
            const actual = new THREE.Vector3().fromBufferAttribute(centerPosition, index);
            assert.ok(actual.distanceTo(new THREE.Vector3(...point)) < 1e-6, view);
        });
        assert.equal(ground.length, field ? 1 : 0, view);
        if (field) {
            const { width, height } = ground[0].geometry.parameters;
            const worldAtPixel = (pixel, imageDimension, worldDimension) =>
                (pixel / imageDimension - 0.5) * worldDimension;
            for (const dimension of [width, height]) {
                assert.ok(Math.abs(worldAtPixel(18, 1024, dimension) + 3.566414 / 2) < 1e-12);
                assert.ok(Math.abs(worldAtPixel(1006, 1024, dimension) - 3.566414 / 2) < 1e-12);
            }
            assert.equal(ground[0].position.x, 0);
            assert.equal(ground[0].position.z, 0);
        }
        const axes = state.content.children.find((child) => child instanceof THREE.AxesHelper);
        assert.ok(axes, view);
        const x = new THREE.Vector3(1, 0, 0).applyEuler(axes.rotation);
        const y = new THREE.Vector3(0, 1, 0).applyEuler(axes.rotation);
        const z = new THREE.Vector3(0, 0, 1).applyEuler(axes.rotation);
        assert.ok(x.distanceTo(new THREE.Vector3(1, 0, 0)) < 1e-12, view);
        assert.ok(y.distanceTo(new THREE.Vector3(0, 0, -1)) < 1e-12, view);
        assert.ok(z.distanceTo(new THREE.Vector3(0, 1, 0)) < 1e-12, view);
        if (view === "Target Pose in Robot Space" || view === "Target Pose in Camera Space") {
            assert.ok(state.camera.position.x < 0 && state.camera.position.y > 0);
            assert.notEqual(state.camera.position.z, 0);
            assert.ok(state.controls.target.x > 0);
        }
        const oldDistance = topDown ? 5 : field
            ? Math.hypot(4, 3.8, 4)
            : view === "Target Pose in Robot Space"
              ? Math.hypot(-2.55, 1.7, 1.4)
              : Math.hypot(2.4, 2, 2.4);
        const distance = state.camera.position.distanceTo(state.controls.target);
        assert.ok(Math.abs(distance - oldDistance / 2) < 1e-12, view);
        const robot = state.content.children.find((child) =>
            child.children.some((part) => part.geometry?.parameters?.height === 0.065),
        );
        if (robot) {
            const frame = robot.children.filter((part) => part.geometry?.parameters?.height === 0.065);
            assert.equal(frame.length, 4, view);
            const wheels = robot.children.filter((part) => part.geometry?.type === "CylinderGeometry");
            assert.equal(wheels.length, 6, view);
            for (const wheel of wheels) {
                assert.equal(wheel.geometry.parameters.radiusTop, 0.06779 / 2, view);
                assert.equal(wheel.geometry.parameters.height, 0.013, view);
                assert.equal(wheel.rotation.x, Math.PI / 2, view);
                assert.equal(wheel.position.y, 0.06779 / 2, view);
                assert.ok(Math.abs(wheel.position.z) + 0.013 / 2 <= 0.4064 / 2 - 0.035 + 1e-12, view);
                assert.ok(Math.abs(wheel.position.x) + 0.06779 / 2 < 0.4064 / 2 - 0.035, view);
            }
            const wheelXs = wheels.filter((wheel) => wheel.position.z > 0).map((wheel) => wheel.position.x).sort((a, b) => a - b);
            assert.equal(wheelXs.length, 3, view);
            assert.ok(Math.abs(wheelXs[0] + wheelXs[2]) < 1e-12 && wheelXs[1] === 0, view);
            robot.updateMatrixWorld(true);
            const centerRay = new THREE.Raycaster(
                new THREE.Vector3(0, 1, 0), new THREE.Vector3(0, -1, 0),
            );
            assert.equal(centerRay.intersectObjects(frame).length, 0, view);
            const poles = state.content.children.filter((part) => part.geometry?.type === "CylinderGeometry");
            assert.equal(poles.length, field ? 1 : 0, view);
            if (field) {
                assert.equal(poles[0].geometry.parameters.height, 0.4);
                assert.ok(poles[0].position.distanceTo(new THREE.Vector3(0, 0.2, 0)) < 1e-12);
            }
        } else {
            assert.ok(!field && view !== "Target Pose in Robot Space" && view !== "Robot Pose in Target Space", view);
        }
        if (!field) {
            const tag = state.content.children.flatMap((child) => child.children)
                .find((child) => Array.isArray(child.material) &&
                    child.material.some((material) => material.map === state.atlas));
            assert.ok(tag, view);
            assert.equal(tag.parent.children.length, 1, view);
            assert.equal(tag.geometry.type, "BoxGeometry", view);
            assert.equal(tag.geometry.parameters.width, 0.018 * 13 / 5, view);
            assert.ok(tag.geometry.parameters.depth > 0, view);
            tag.parent.updateMatrixWorld(true);
            const front = new THREE.Raycaster(
                new THREE.Vector3(1, 0, 0), new THREE.Vector3(-1, 0, 0),
            ).intersectObjects(tag.parent.children);
            const back = new THREE.Raycaster(
                new THREE.Vector3(-1, 0, 0), new THREE.Vector3(1, 0, 0),
            ).intersectObjects(tag.parent.children);
            assert.equal(front[0]?.object, tag, view);
            assert.equal(back[0]?.object, tag, view);
            const frontMaterial = tag.material[front[0].face.materialIndex];
            const backMaterial = tag.material[back[0].face.materialIndex];
            assert.equal(frontMaterial.map, state.atlas, view);
            assert.equal(backMaterial.map, null, view);
            assert.equal(backMaterial.color.getHex(), 0xffffff, view);
        }
    }
});

test("field pole stays vertical at floor level under a tilted robot", () => {
    const robotPose = { x: 1.2, y: -0.7, z: 0.6, roll: 0.4, pitch: -0.3, yaw: 0.8 };
    const props = {
        enabled: true, targets: [], robotPose,
        robotToCamera: { x: 0.2, y: 0.1, z: 0.3, roll: 0, pitch: 0, yaw: 0.5 },
        fieldTags: [], tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    const pole = state.content.children.find((part) => part.geometry?.type === "CylinderGeometry");
    assert.ok(pole);
    state.scene.updateMatrixWorld(true);
    const bottom = new THREE.Vector3(0, -0.2, 0).applyMatrix4(pole.matrixWorld);
    const top = new THREE.Vector3(0, 0.2, 0).applyMatrix4(pole.matrixWorld);
    assert.ok(bottom.distanceTo(new THREE.Vector3(1.2, 0, 0.7)) < 1e-12);
    assert.ok(top.distanceTo(new THREE.Vector3(1.2, 0.4, 0.7)) < 1e-12);
});

test("replay field renders separate color-coded raw camera markers", () => {
    const origin = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };
    const state = { scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(), fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(), controls: { target: new THREE.Vector3(), update() {} } };
    const source = fs.readFileSync(new URL("../src/features/dashboard/components/pose/PoseViewer3DScene.ts", import.meta.url), "utf8");
    const compiled = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
    const sceneModule = {};
    vm.runInNewContext(compiled, { exports: sceneModule, require: (name) => name === "three" ? THREE : name === "./circle21h7" ? { CIRCLE21H7_BORDER: 5, CIRCLE21H7_COUNT: 38, CIRCLE21H7_PIXELS: 13 } : require(name) });
    sceneModule.updateScene(state, "Robot Pose in Field Space", [], { name: "Override 2027", tags: [], tagSizeMeters: 0.018 }, origin, null, null, undefined, [
        { id: "a", pose: { ...origin, x: 1 }, color: "#ff0000" },
        { id: "b", pose: { ...origin, y: 2 }, color: "#00ff00" },
    ]);
    const a = state.content.getObjectByName("raw-camera-a"), b = state.content.getObjectByName("raw-camera-b");
    assert.equal(a.material.color.getHexString(), "ff0000");
    assert.equal(b.material.color.getHexString(), "00ff00");
    assert.equal(a.position.x, 1);
    assert.equal(b.position.z, -2);
});

test("field renders raw and filtered poses independently with floor-snapped markers", () => {
    const robotPose = { x: 1.2, y: -0.7, z: 0.6, roll: 0.4, pitch: -0.3, yaw: 0.8 };
    const rawRobotPose = { x: -0.4, y: 0.9, z: -2, roll: -0.7, pitch: 0.4, yaw: 1 };
    const props = {
        enabled: true, targets: [], robotPose, rawRobotPose,
        robotToCamera: { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 },
        fieldTags: [], tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    const poles = () => state.content.children.filter((part) => part.geometry?.type === "CylinderGeometry");
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    const [raw, filtered] = poles();
    assert.equal(poles().length, 2);
    assert.ok(raw.geometry.parameters.height < filtered.geometry.parameters.height);
    assert.ok(raw.geometry.parameters.radiusTop > filtered.geometry.parameters.radiusTop);
    assert.notEqual(raw.material.color.getHex(), filtered.material.color.getHex());
    state.scene.updateMatrixWorld(true);
    for (const [pole, pose] of [[raw, rawRobotPose], [filtered, robotPose]]) {
        const height = pole.geometry.parameters.height;
        const bottom = new THREE.Vector3(0, -height / 2, 0).applyMatrix4(pole.matrixWorld);
        const top = new THREE.Vector3(0, height / 2, 0).applyMatrix4(pole.matrixWorld);
        assert.ok(bottom.distanceTo(new THREE.Vector3(pose.x, 0, -pose.y)) < 1e-12);
        assert.ok(top.distanceTo(new THREE.Vector3(pose.x, height, -pose.y)) < 1e-12);
    }
    const robot = state.content.children.find((child) =>
        child.children.some((part) => part.geometry?.parameters?.height === 0.065));
    assert.ok(new THREE.Vector3().setFromMatrixPosition(robot.matrixWorld)
        .distanceTo(new THREE.Vector3(robotPose.x, robotPose.z, -robotPose.y)) < 1e-12);

    props.robotPose = null;
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(poles().length, 1);
    assert.equal(poles()[0].geometry.parameters.height, raw.geometry.parameters.height);
    props.rawRobotPose = null;
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(poles().length, 0);
    props.robotPose = robotPose;
    props.rawRobotPose = { ...rawRobotPose, x: NaN };
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(poles().length, 1);
    props.rawRobotPose = rawRobotPose;
    props.robotToCamera = { ...props.robotToCamera, x: NaN };
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(poles().length, 1);
    assert.equal(poles()[0].geometry.parameters.height, raw.geometry.parameters.height);
    exports.testUpdateScene(state, props, "Target Pose in Camera Space");
    assert.equal(poles().length, 0);
});

test("field camera uses robot and mounting rotations once and anchors sight lines", () => {
    const props = {
        enabled: true,
        targets: [{ id: 2, discriminator: 1 }],
        robotPose: { x: 1, y: 2, z: 0.5, roll: 0, pitch: 0, yaw: Math.PI / 2, usedTags: [{ id: 2, discriminator: 1 }] },
        robotToCamera: { x: 0.2, y: 0.1, z: 0.3, roll: 0, pitch: 0, yaw: Math.PI / 2 },
        fieldTags: [{ id: 2, discriminator: 1, pose: { x: 0, y: 0, z: 1, roll: 0, pitch: 0, yaw: 0 } }],
        tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    state.scene.updateMatrixWorld(true);
    const robot = state.content.children.find((child) =>
        child.children.some((part) => part.geometry?.parameters?.height === 0.065));
    const camera = robot.children.find((child) =>
        child.children.some((part) => part.geometry?.parameters?.width === 0.01017));
    const position = new THREE.Vector3().setFromMatrixPosition(camera.matrixWorld);
    const forward = new THREE.Vector3(1, 0, 0).transformDirection(camera.matrixWorld);
    assert.ok(position.distanceTo(new THREE.Vector3(0.9, 0.8, -2.2)) < 1e-12);
    assert.ok(forward.distanceTo(new THREE.Vector3(-1, 0, 0)) < 1e-12);
    const line = state.content.children.find((child) => child.type === "Line");
    const start = new THREE.Vector3().fromBufferAttribute(line.geometry.attributes.position, 0);
    assert.ok(start.distanceTo(position) < 1e-6);
});

test("field sight lines use the pose source camera without moving the selected camera model", () => {
    const origin = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };
    const props = {
        enabled: true, targets: [],
        robotPose: { ...origin, usedTags: [{ id: 1, discriminator: 0 }] },
        robotToCamera: { ...origin, x: 1 },
        sightLineCamera: { ...origin, x: 2 },
        fieldTags: [{ id: 1, discriminator: 0, pose: { ...origin, x: 3 } }],
        tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    const robot = state.content.children.find((child) =>
        child.children.some((part) => part.geometry?.parameters?.height === 0.065));
    const camera = robot.children.find((child) =>
        child.children.some((part) => part.geometry?.parameters?.width === 0.01017));
    state.scene.updateMatrixWorld(true);
    assert.ok(new THREE.Vector3().setFromMatrixPosition(camera.matrixWorld)
        .distanceTo(new THREE.Vector3(1, 0, 0)) < 1e-12);
    const line = state.content.children.find((child) => child.type === "Line");
    assert.equal(line.geometry.attributes.position.getX(0), 2);

    props.sightLineCamera = null;
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(state.content.children.filter((child) => child.type === "Line").length, 0);
});

test("field sight lines include only the exact tags used for the estimate", () => {
    const origin = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };
    const props = {
        enabled: true,
        targets: [{ id: 2, discriminator: 1 }, { id: 2, discriminator: 2 }, { id: 3, discriminator: 1 }],
        robotPose: { ...origin, usedTags: [] },
        robotToCamera: origin,
        fieldTags: [
            { id: 2, discriminator: 1, pose: { ...origin, x: 1 } },
            { id: 2, discriminator: 2, pose: { ...origin, x: 2 } },
            { id: 3, discriminator: 1, pose: { ...origin, x: 3 } },
        ],
        tagSizeMeters: 0.018,
    };
    const state = {
        scene: new THREE.Scene(), content: new THREE.Group(), atlas: new THREE.Texture(),
        fieldTexture: new THREE.Texture(), view: null, camera: new THREE.PerspectiveCamera(),
        controls: { target: new THREE.Vector3(), update() {} },
    };
    const cases = [
        { used: [], endpoints: [] },
        { used: [{ id: 2, discriminator: 2 }], endpoints: [2] },
        { used: [{ id: 2, discriminator: 1 }, { id: 3, discriminator: 1 }], endpoints: [1, 3] },
        { used: [{ id: 2, discriminator: 0 }], endpoints: [] },
    ];
    for (const { used, endpoints } of cases) {
        props.robotPose.usedTags = used;
        exports.testUpdateScene(state, props, "Robot Pose in Field Space");
        const lines = state.content.children.filter((child) => child.type === "Line");
        assert.deepEqual(lines.map((line) => line.geometry.attributes.position.getX(1)), endpoints);
    }
    delete props.robotPose.usedTags;
    exports.testUpdateScene(state, props, "Robot Pose in Field Space");
    assert.equal(state.content.children.filter((child) => child.type === "Line").length, 0);
});
