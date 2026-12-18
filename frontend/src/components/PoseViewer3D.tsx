"use client";

import { useEffect, useId, useRef, useState } from "react";
// Three 0.187 does not bundle TypeScript declarations; the host need not install @types/three.
// eslint-disable-next-line @typescript-eslint/ban-ts-comment
// @ts-ignore -- optional external declarations
import * as THREE from "three";
// eslint-disable-next-line @typescript-eslint/ban-ts-comment
// @ts-ignore -- optional external declarations
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import {
    CIRCLE21H7_BORDER,
    CIRCLE21H7_COUNT,
    CIRCLE21H7_PIXELS,
    makeCircle21h7Atlas,
} from "./circle21h7";
import styles from "./PoseViewer3D.module.css";

export type PoseTransform = {
    x: number;
    y: number;
    z: number;
    roll: number;
    pitch: number;
    yaw: number;
};

export type PoseViewer3DProps = {
    enabled: boolean;
    targets: { id: number; discriminator?: number; pose3d?: PoseTransform | null }[];
    robotPose: (PoseTransform & { usedTags?: { id: number; discriminator: number }[] }) | null;
    robotToCamera: PoseTransform;
    fieldTags: { id: number; discriminator: number; pose: PoseTransform }[];
    tagSizeMeters: number;
};

const views = [
    "Target Pose in Robot Space",
    "Robot Pose in Target Space",
    "Robot Pose in Field Space",
    "Target Pose in Camera Space",
    "Camera Pose in Target Space",
    "Top-Down Target Pose in Camera Space",
    "Top-Down Camera Pose in Target Space",
] as const;
type View = typeof views[number];
type Target = PoseViewer3DProps["targets"][number] & { pose3d: PoseTransform };

const isPose = (pose: PoseTransform | null | undefined): pose is PoseTransform =>
    !!pose && [pose.x, pose.y, pose.z, pose.roll, pose.pitch, pose.yaw].every(Number.isFinite);
const validId = (id: number) => Number.isInteger(id) && id >= 0 && id < CIRCLE21H7_COUNT;

// NWU (forward, left, up) maps to Three (right, up, backward) as (x, z, -y).
// The native Euler convention is Rz(yaw) * Ry(pitch) * Rx(roll).
function poseMatrix(pose: PoseTransform) {
    const basis = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), -Math.PI / 2);
    const rotation = new THREE.Quaternion().setFromEuler(
        new THREE.Euler(pose.roll, pose.pitch, pose.yaw, "ZYX"),
    );
    rotation.premultiply(basis).multiply(basis.clone().invert());
    return new THREE.Matrix4().compose(
        new THREE.Vector3(pose.x, pose.z, -pose.y),
        rotation,
        new THREE.Vector3(1, 1, 1),
    );
}

function setMatrix(object: InstanceType<typeof THREE.Object3D>, matrix: InstanceType<typeof THREE.Matrix4>) {
    object.matrixAutoUpdate = false;
    object.matrix.copy(matrix);
}

function disposeTree(root: InstanceType<typeof THREE.Object3D>) {
    root.traverse((object: {
        geometry?: { dispose: () => void };
        material?: { dispose: () => void } | { dispose: () => void }[];
    }) => {
        object.geometry?.dispose();
        const materials = Array.isArray(object.material) ? object.material : [object.material];
        materials.forEach((material) => material?.dispose());
    });
}

function makeCameraModel() {
    const group = new THREE.Group();
    const bodyThickness = 0.01017;
    const lensLength = 0.01;
    const body = new THREE.Mesh(
        new THREE.BoxGeometry(bodyThickness, 0.038715, 0.038715),
        new THREE.MeshStandardMaterial({ color: 0x303030, roughness: 0.5 }),
    );
    group.add(body);
    const lensGeometry = new THREE.CylinderGeometry(0.0065, 0.0065, lensLength, 20);
    lensGeometry.groups[2].materialIndex = 0;
    const lens = new THREE.Mesh(
        lensGeometry,
        [
            new THREE.MeshStandardMaterial({ color: 0x242424, metalness: 0.3, roughness: 0.5 }),
            new THREE.MeshStandardMaterial({ color: 0x168fd1, metalness: 0.3, roughness: 0.2 }),
        ],
    );
    lens.rotation.z = -Math.PI / 2;
    lens.position.x = (bodyThickness + lensLength) / 2;
    group.add(lens);
    return group;
}

function makeRobot(robotToCamera: PoseTransform) {
    const robot = new THREE.Group();
    const size = 0.4064;
    const railWidth = 0.035;
    const wheelRadius = 0.06779 / 2;
    const wheelThickness = 0.013;
    const wheelSpacing = size / 2 - railWidth - wheelRadius - 0.015;
    for (const side of [-1, 1]) {
        const endRail = new THREE.Mesh(
            new THREE.BoxGeometry(railWidth, 0.065, size),
            new THREE.MeshStandardMaterial({ color: 0x2563eb, roughness: 0.6, metalness: 0.15 }),
        );
        endRail.position.set(side * (size - railWidth) / 2, 0.0325, 0);
        robot.add(endRail);
        const sideRail = new THREE.Mesh(
            new THREE.BoxGeometry(size - 2 * railWidth, 0.065, railWidth),
            new THREE.MeshStandardMaterial({ color: 0x2563eb, roughness: 0.6, metalness: 0.15 }),
        );
        sideRail.position.set(0, 0.0325, side * (size - railWidth) / 2);
        robot.add(sideRail);
        for (const position of [-1, 0, 1]) {
            const wheel = new THREE.Mesh(
                new THREE.CylinderGeometry(wheelRadius, wheelRadius, wheelThickness, 24),
                new THREE.MeshStandardMaterial({ color: 0x18202d, roughness: 0.85 }),
            );
            wheel.rotation.x = Math.PI / 2;
            wheel.position.set(position * wheelSpacing, wheelRadius,
                side * (size / 2 - railWidth - wheelThickness / 2));
            robot.add(wheel);
        }
    }
    const front = new THREE.Mesh(
        new THREE.BoxGeometry(0.012, 0.025, 0.24),
        new THREE.MeshStandardMaterial({ color: 0x67e8f9 }),
    );
    front.position.set(0.204, 0.067, 0);
    robot.add(front);
    const camera = makeCameraModel();
    setMatrix(camera, poseMatrix(robotToCamera));
    robot.add(camera);
    return robot;
}

function makeTag(id: number, tagSizeMeters: number, atlas: InstanceType<typeof THREE.Texture>) {
    // The reported physical size is width_at_border; the atlas includes a 2-pixel margin.
    const size = tagSizeMeters * CIRCLE21H7_PIXELS / CIRCLE21H7_BORDER;
    const thickness = tagSizeMeters / CIRCLE21H7_BORDER;
    const geometry = new THREE.BoxGeometry(size, size, thickness);
    geometry.translate(0, 0, -thickness / 2);
    geometry.groups.forEach((group: { materialIndex: number }) => {
        group.materialIndex = group.materialIndex === 4 ? 1 : 0;
    });
    const uv = geometry.attributes.uv;
    for (let i = 0; i < uv.count; i++) {
        uv.setX(i, (id + uv.getX(i)) / CIRCLE21H7_COUNT);
    }
    const tag = new THREE.Mesh(geometry, [
        new THREE.MeshBasicMaterial({ color: 0xffffff }),
        new THREE.MeshBasicMaterial({ map: atlas, toneMapped: false }),
    ]);
    // Tag +X is its outward normal, +Y points image-right, and +Z points up.
    tag.rotation.y = Math.PI / 2;
    const frame = new THREE.Group();
    frame.add(tag);
    return frame;
}

function makeGrid(size: number, divisions: number) {
    const grid = new THREE.GridHelper(size, divisions, 0x4d718d, 0x293d53);
    const position = grid.geometry.getAttribute("position");
    const color = grid.geometry.getAttribute("color");
    const positions: number[] = [];
    const colors: number[] = [];
    const centerTolerance = size * 1e-6;
    for (let i = 0; i < position.count; i += 2) {
        if ((Math.abs(position.getX(i)) < centerTolerance && Math.abs(position.getX(i + 1)) < centerTolerance) ||
            (Math.abs(position.getZ(i)) < centerTolerance && Math.abs(position.getZ(i + 1)) < centerTolerance)) continue;
        for (const vertex of [i, i + 1]) {
            positions.push(position.getX(vertex), position.getY(vertex), position.getZ(vertex));
            colors.push(color.getX(vertex), color.getY(vertex), color.getZ(vertex));
        }
    }
    grid.geometry.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
    grid.geometry.setAttribute("color", new THREE.Float32BufferAttribute(colors, 3));
    return grid;
}

function addGround(
    group: InstanceType<typeof THREE.Group>,
    field: boolean,
    topDown: boolean,
    fieldTexture: InstanceType<typeof THREE.Texture>,
) {
    const size = field ? 3.566414 : 4;
    const axisLength = 0.3;
    if (field) {
        const pixelsPerMeter = (1006 - 18) / size;
        const imageSize = 1024 / pixelsPerMeter;
        const ground = new THREE.Mesh(
            new THREE.PlaneGeometry(imageSize, imageSize),
            new THREE.MeshStandardMaterial({
                color: 0xffffff, roughness: 1, side: THREE.DoubleSide, map: fieldTexture,
            }),
        );
        ground.rotation.x = -Math.PI / 2;
        ground.position.y = -0.003;
        group.add(ground);
    }
    const grid = makeGrid(size, field ? 12 : 8);
    grid.position.y = -0.001;
    group.add(grid);
    if (!field && !topDown) {
        const verticalX = makeGrid(size, 8);
        verticalX.rotation.x = Math.PI / 2;
        group.add(verticalX);
        const verticalZ = makeGrid(size, 8);
        verticalZ.rotation.z = Math.PI / 2;
        group.add(verticalZ);
    }
    const halfSize = size / 2;
    const centerPoints = [
        new THREE.Vector3(-halfSize, -0.001, 0), new THREE.Vector3(0, -0.001, 0),
        new THREE.Vector3(axisLength, -0.001, 0), new THREE.Vector3(halfSize, -0.001, 0),
        new THREE.Vector3(0, -0.001, -halfSize), new THREE.Vector3(0, -0.001, -axisLength),
        new THREE.Vector3(0, -0.001, 0), new THREE.Vector3(0, -0.001, halfSize),
    ];
    if (!field && !topDown) {
        centerPoints.push(
            new THREE.Vector3(0, -halfSize, 0), new THREE.Vector3(0, 0, 0),
            new THREE.Vector3(0, axisLength, 0), new THREE.Vector3(0, halfSize, 0),
        );
    }
    const centerLines = new THREE.LineSegments(
        new THREE.BufferGeometry().setFromPoints(centerPoints),
        new THREE.LineBasicMaterial({ color: 0x4d718d }),
    );
    centerLines.name = "grid-center-lines";
    group.add(centerLines);
    const axes = new THREE.AxesHelper(axisLength);
    axes.rotation.x = -Math.PI / 2;
    group.add(axes);
}

function usedFieldTags(props: PoseViewer3DProps) {
    return props.fieldTags.filter((tag) => props.robotPose?.usedTags?.some((used) =>
        used.id === tag.id && used.discriminator === tag.discriminator,
    ));
}

type SceneState = {
    renderer: InstanceType<typeof THREE.WebGLRenderer>;
    scene: InstanceType<typeof THREE.Scene>;
    camera: InstanceType<typeof THREE.PerspectiveCamera>;
    controls: InstanceType<typeof OrbitControls>;
    content: InstanceType<typeof THREE.Group>;
    atlas: InstanceType<typeof THREE.Texture>;
    fieldTexture: InstanceType<typeof THREE.Texture>;
    view: View | null;
};

function updateScene(state: SceneState, props: PoseViewer3DProps, view: View) {
    state.scene.remove(state.content);
    disposeTree(state.content);
    const content = new THREE.Group();
    state.content = content;
    state.scene.add(content);

    const field = view === "Robot Pose in Field Space";
    const topDown = view.startsWith("Top-Down");
    const inverse = view.includes("Pose in Target Space");
    const robotSpace = view === "Target Pose in Robot Space";
    const cameraSpace = view === "Target Pose in Camera Space";
    const robotInTarget = view === "Robot Pose in Target Space";
    const detections = props.targets.filter((target): target is Target => isPose(target.pose3d));
    const tagSize = Number.isFinite(props.tagSizeMeters) && props.tagSizeMeters > 0
        ? props.tagSizeMeters : 0;
    const cameraTransform = isPose(props.robotToCamera) ? poseMatrix(props.robotToCamera) : null;

    addGround(content, field, topDown, state.fieldTexture);
    const addTag = (id: number, matrix: InstanceType<typeof THREE.Matrix4>) => {
        if (!tagSize || !validId(id)) return;
        const tag = makeTag(id, tagSize, state.atlas);
        setMatrix(tag, matrix);
        content.add(tag);
    };

    if (field) {
        props.fieldTags.forEach((tag) => {
            if (isPose(tag.pose)) addTag(tag.id, poseMatrix(tag.pose));
        });
        if (isPose(props.robotPose) && cameraTransform) {
            const robotTransform = poseMatrix(props.robotPose);
            const robot = makeRobot(props.robotToCamera);
            setMatrix(robot, robotTransform);
            content.add(robot);
            const pole = new THREE.Mesh(
                new THREE.CylinderGeometry(0.012, 0.012, 0.4, 16),
                new THREE.MeshStandardMaterial({ color: 0x67e8f9, roughness: 0.5 }),
            );
            pole.position.set(props.robotPose.x, 0.2, -props.robotPose.y);
            content.add(pole);
            const cameraPosition = new THREE.Vector3().setFromMatrixPosition(
                robotTransform.clone().multiply(cameraTransform),
            );
            usedFieldTags(props).forEach((tag) => {
                if (!isPose(tag.pose)) return;
                const tagPosition = new THREE.Vector3().setFromMatrixPosition(poseMatrix(tag.pose));
                const geometry = new THREE.BufferGeometry().setFromPoints([cameraPosition, tagPosition]);
                content.add(new THREE.Line(geometry, new THREE.LineBasicMaterial({ color: 0x67e8f9 })));
            });
        }
    } else if (inverse) {
        // Each detection defines a different target frame; the first valid pose is the anchor.
        const target = detections[0];
        if (target) {
            addTag(target.id, new THREE.Matrix4());
            const cameraInTarget = poseMatrix(target.pose3d).invert();
            if (robotInTarget && cameraTransform) {
                const robot = makeRobot(props.robotToCamera);
                setMatrix(robot, cameraInTarget.clone().multiply(cameraTransform.clone().invert()));
                content.add(robot);
            } else if (!robotInTarget) {
                const camera = makeCameraModel();
                setMatrix(camera, cameraInTarget);
                content.add(camera);
            }
        }
    } else {
        if (robotSpace && cameraTransform) {
            content.add(makeRobot(props.robotToCamera));
        } else if (!robotSpace) {
            content.add(makeCameraModel());
        }
        detections.forEach((target) => {
            if (robotSpace && !cameraTransform) return;
            const transform = poseMatrix(target.pose3d);
            addTag(target.id, robotSpace ? cameraTransform!.clone().multiply(transform) : transform);
        });
    }

    if (state.view !== view) {
        state.view = view;
        state.controls.target.set(0, 0, 0);
        state.controls.enableRotate = !topDown;
        if (topDown) {
            state.camera.up.set(0, 0, -1);
            state.camera.position.set(0, 2.5, 0);
        } else if (robotSpace || cameraSpace) {
            state.camera.up.set(0, 1, 0);
            if (robotSpace) state.camera.position.set(-0.925, 0.95, 0.7);
            else state.camera.position.set(-0.85, 1.1, 1.2);
            state.controls.target.set(0.35, 0.1, 0);
        } else {
            state.camera.up.set(0, 1, 0);
            state.camera.position.set(field ? 2 : 1.2, field ? 1.9 : 1, field ? 2 : 1.2);
        }
        state.controls.update();
    }
}

export default function PoseViewer3D(props: PoseViewer3DProps) {
    const [view, setView] = useState<View>(views[0]);
    const mountRef = useRef<HTMLDivElement>(null);
    const errorRef = useRef<HTMLDivElement>(null);
    const sceneRef = useRef<SceneState | null>(null);
    const selectId = useId();
    const hintId = useId();

    useEffect(() => {
        if (!props.enabled || !mountRef.current) return;
        const mount = mountRef.current;
        const errorElement = errorRef.current;
        let renderer: InstanceType<typeof THREE.WebGLRenderer> | undefined;
        let atlas: InstanceType<typeof THREE.Texture> | undefined;
        let fieldTexture: InstanceType<typeof THREE.Texture> | undefined;
        let controls: InstanceType<typeof OrbitControls> | undefined;
        let frame = 0;
        let observer: ResizeObserver | undefined;
        let disposed = false;
        try {
            renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false });
            renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
            renderer.setClearColor(0x0b1220);
            renderer.domElement.tabIndex = 0;
            renderer.domElement.setAttribute("aria-label", "3D pose visualization. Drag to orbit and scroll to zoom.");
            renderer.domElement.setAttribute("aria-describedby", hintId);
            mount.appendChild(renderer.domElement);
            const scene = new THREE.Scene();
            const camera = new THREE.PerspectiveCamera(45, 1, 0.01, 1000);
            camera.position.set(2.4, 2, 2.4);
            controls = new OrbitControls(camera, renderer.domElement);
            controls.enableDamping = true;
            controls.enablePan = true;
            controls.listenToKeyEvents(renderer.domElement);
            scene.add(new THREE.HemisphereLight(0xdbeafe, 0x293548, 2));
            const light = new THREE.DirectionalLight(0xffffff, 2);
            light.position.set(3, 5, 2);
            scene.add(light);
            atlas = new THREE.CanvasTexture(makeCircle21h7Atlas());
            atlas.magFilter = THREE.NearestFilter;
            atlas.minFilter = THREE.NearestFilter;
            atlas.generateMipmaps = false;
            atlas.colorSpace = THREE.SRGBColorSpace;
            fieldTexture = new THREE.TextureLoader().load(
                "/field.jpg",
                (texture: InstanceType<typeof THREE.Texture>) => {
                    if (disposed) texture.dispose();
                },
                undefined,
                () => {
                    if (!disposed && errorElement) {
                        errorElement.textContent = "Could not load the field image.";
                    }
                },
            );
            fieldTexture.colorSpace = THREE.SRGBColorSpace;
            const content = new THREE.Group();
            scene.add(content);
            const state: SceneState = {
                renderer, scene, camera, controls, content, atlas, fieldTexture, view: null,
            };
            sceneRef.current = state;
            const resize = () => {
                const width = Math.max(1, mount.clientWidth);
                const height = Math.max(1, mount.clientHeight);
                camera.aspect = width / height;
                camera.updateProjectionMatrix();
                renderer!.setSize(width, height, false);
            };
            observer = new ResizeObserver(resize);
            observer.observe(mount);
            resize();
            const render = () => {
                controls!.update();
                renderer!.render(scene, camera);
                frame = requestAnimationFrame(render);
            };
            render();
        } catch {
            if (errorElement) errorElement.textContent = "3D visualization is unavailable in this browser.";
        }
        return () => {
            disposed = true;
            cancelAnimationFrame(frame);
            observer?.disconnect();
            controls?.dispose();
            if (sceneRef.current) disposeTree(sceneRef.current.content);
            sceneRef.current = null;
            atlas?.dispose();
            fieldTexture?.dispose();
            renderer?.dispose();
            renderer?.domElement.remove();
            if (errorElement) errorElement.textContent = "";
        };
    }, [props.enabled, hintId]);

    useEffect(() => {
        if (props.enabled && sceneRef.current) updateScene(sceneRef.current, props, view);
    }, [props, view]);

    const hasPose = props.targets.some((target) => isPose(target.pose3d));
    const inverse = view.includes("Pose in Target Space");
    const status = view === "Robot Pose in Field Space"
        ? (isPose(props.robotPose) ? "Field frame · X toward blue, Y left, Z up" : "Waiting for a robot pose")
        : (!hasPose ? "Waiting for a target pose" : inverse ? "Showing the first target with a pose" : "Showing all targets with poses");

    if (!props.enabled) {
        return <div className={styles.placeholder} role="status">3D mode required to view pose visualization.</div>;
    }
    return (
        <section className={styles.viewer} aria-label="3D pose viewer">
            <div className={styles.toolbar}>
                <label htmlFor={selectId}>View</label>
                <select id={selectId} value={view} onChange={(event) => setView(event.target.value as View)}>
                    {views.map((option) => <option key={option} value={option}>{option}</option>)}
                </select>
            </div>
            <div className={styles.canvasWrap}>
                <div ref={mountRef} className={styles.canvas} />
                <div ref={errorRef} className={styles.error} role="status" />
                <div className={styles.status}>{status}</div>
            </div>
            <p className={styles.hint} id={hintId}>
                {view.startsWith("Top-Down") ? "Top-down view" : "Drag to orbit"} · Scroll to zoom · Focus canvas and use arrow keys to pan
            </p>
        </section>
    );
}
