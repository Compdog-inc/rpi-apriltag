"use client";

import { useEffect, useId, useRef, useState } from "react";
import * as THREE from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import { makeCircle21h7Atlas } from "./circle21h7";
import {
    disposeTree,
    updateScene,
    views,
    type SceneState,
    type View,
} from "./PoseViewer3DScene";
import styles from "./PoseViewer3D.module.css";
import placeholderStyles from "./PoseViewer3DPlaceholder.module.css";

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
    targets: {
        id: number;
        discriminator?: number;
        pose3d?: PoseTransform | null;
    }[];
    robotPose:
        | (PoseTransform & {
              usedTags?: { id: number; discriminator: number }[];
          })
        | null;
    rawRobotPose?: PoseTransform | null;
    robotToCamera: PoseTransform;
    sightLineCamera?: PoseTransform | null;
    fieldTags: { id: number; discriminator: number; pose: PoseTransform }[];
    tagSizeMeters: number;
    onEnable?: () => void;
    enableDisabled?: boolean;
};

export default function PoseViewer3D(props: PoseViewer3DProps) {
    const [view, setView] = useState<View>(views[0]);
    const mountRef = useRef<HTMLDivElement>(null);
    const errorRef = useRef<HTMLDivElement>(null);
    const sceneRef = useRef<SceneState | null>(null);
    const selectId = useId();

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
            renderer = new THREE.WebGLRenderer({
                antialias: true,
                alpha: false,
            });
            renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
            renderer.setClearColor(0x101010);
            renderer.domElement.tabIndex = 0;
            renderer.domElement.setAttribute(
                "aria-label",
                "3D pose visualization. Drag to orbit, scroll to zoom, and use arrow keys to pan.",
            );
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
                        errorElement.textContent =
                            "Could not load the field image.";
                    }
                },
            );
            fieldTexture.colorSpace = THREE.SRGBColorSpace;
            const content = new THREE.Group();
            scene.add(content);
            const state: SceneState = {
                renderer,
                scene,
                camera,
                controls,
                content,
                atlas,
                fieldTexture,
                view: null,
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
            if (errorElement)
                errorElement.textContent =
                    "3D visualization is unavailable in this browser.";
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
    }, [props.enabled]);

    useEffect(() => {
        if (props.enabled && sceneRef.current)
            updateScene(sceneRef.current, props, view);
    }, [props, view]);

    if (!props.enabled) {
        return (
            <div className={placeholderStyles.placeholder}>
                <div className={placeholderStyles.content}>
                    <span role="status">
                        3D mode required to view pose visualization.
                    </span>
                    <button
                        type="button"
                        onClick={props.onEnable}
                        disabled={props.enableDisabled || !props.onEnable}
                    >
                        Enable 3D mode
                    </button>
                </div>
            </div>
        );
    }
    return (
        <section className={styles.viewer} aria-label="3D pose viewer">
            <div className={styles.toolbar}>
                <label htmlFor={selectId}>View</label>
                <select
                    id={selectId}
                    value={view}
                    onChange={(event) => setView(event.target.value as View)}
                >
                    {views.map((option) => (
                        <option key={option} value={option}>
                            {option}
                        </option>
                    ))}
                </select>
            </div>
            <div className={styles.canvasWrap}>
                <div ref={mountRef} className={styles.canvas} />
                <div ref={errorRef} className={styles.error} role="status" />
            </div>
        </section>
    );
}
