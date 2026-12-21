"use client";

/* eslint-disable @next/next/no-img-element -- Live MJPEG streams must bypass Next's image optimizer. */
import { useEffect, useState } from "react";
import type { CameraPipelineState, CameraState, DeviceState } from "../../lib/device-protocol";
import { cameraDisplayName, streamUrl } from "../workspace/workspace-utils";
import { Icon } from "../shared/Icon";
import { Metric } from "../shared/WorkspaceStatus";
import { Panel } from "../shared/Panel";
import styles from "./MatchingPage.module.css";

export interface MatchingPageProps {
    state: DeviceState | null;
    onActivate: (cameraId: string) => Promise<boolean>;
    onDeactivate: (cameraId: string) => Promise<boolean>;
    onSelect: (cameraId: string) => void;
}

export default function MatchingPage({
    state,
    onActivate,
    onDeactivate,
    onSelect,
}: MatchingPageProps) {
    const [pendingCameraId, setPendingCameraId] = useState<string | null>(null);
    const cameras = [...(state?.cameras ?? [])].sort(
        (left, right) => Number(right.camera.active) - Number(left.camera.active),
    );
    const activeCameras = cameras.filter(({ camera }) => camera.active);
    const inactiveCameras = cameras.filter(({ camera }) => !camera.active);

    const runCameraAction = async (
        cameraId: string,
        action: (id: string) => Promise<boolean>,
    ) => {
        setPendingCameraId(cameraId);
        try {
            await action(cameraId);
        } finally {
            setPendingCameraId(null);
        }
    };

    const renderCameraCard = ({ camera, vision, metrics }: CameraPipelineState) => (
        <article className={styles.cameraCard} key={camera.id}>
            <header className={styles.cardHeader}>
                <div className={styles.cardTitleRow}>
                    <h3>{cameraDisplayName(camera)}</h3>
                    {(camera.active || !camera.discovered) && (
                        <span
                            className={`${styles.cameraStatus} ${
                                camera.connected ? styles.statusActive : styles.statusDisconnected
                            }`}
                            role="status"
                        >
                            {camera.connected ? "Active" : "Not connected"}
                        </span>
                    )}
                </div>
                <div className={styles.cardSubtext}>
                    <span className={styles.hardwareName} title={camera.name}>{camera.name}</span>
                    <span className={styles.physicalId} title={camera.physicalId || camera.id}>{camera.physicalId || camera.id}</span>
                </div>
            </header>
            {camera.active ? (
                <>
                    <div className={styles.cardFacts}>
                        <Metric label="Pipeline" value={vision.family} />
                        <Metric
                            label="Connection"
                            value={camera.connected ? "Connected" : "Camera not connected"}
                        />
                        <Metric
                            label="Resolution"
                            value={
                                camera.width && camera.height
                                    ? `${camera.width} × ${camera.height}`
                                    : "—"
                            }
                        />
                        <Metric
                            label="Frames processed"
                            value={`${metrics.framesProcessed.toLocaleString()} (${metrics.fps.toFixed(1)} fps)`}
                        />
                    </div>
                    <div className={styles.cardPreview}>
                        <CameraStream camera={camera} />
                    </div>
                </>
            ) : camera.discovered && camera.modes.length === 0 ? (
                <p className={styles.modeNotice}>No supported capture mode</p>
            ) : null}
            <footer className={styles.cardActions}>
                <button
                    type="button"
                    className={styles.detailsAction}
                    onClick={() => onSelect(camera.id)}
                >
                    Details
                </button>
                <button
                    type="button"
                    className={styles.cameraAction}
                    disabled={
                        pendingCameraId === camera.id ||
                        (!camera.active && (!camera.discovered || camera.modes.length === 0))
                    }
                    onClick={() =>
                        void runCameraAction(
                            camera.id,
                            camera.active ? onDeactivate : onActivate,
                        )
                    }
                >
                    {pendingCameraId === camera.id
                        ? camera.active
                            ? "Deactivating…"
                            : "Activating…"
                        : camera.active
                          ? "Deactivate"
                          : camera.discovered && camera.modes.length === 0
                            ? "No supported mode"
                            : "Activate"}
                </button>
            </footer>
        </article>
    );

    return (
        <div className={styles.matchingGrid}>
            <Panel title="Cameras" className={styles.fullWidth}>
                {cameras.length ? (
                    <div className={styles.cameraList}>
                        {activeCameras.length > 0 && (
                            <div className={styles.cameraGroup}>
                                {activeCameras.map(renderCameraCard)}
                            </div>
                        )}
                        {inactiveCameras.length > 0 && (
                            <div className={styles.cameraGroup}>
                                {inactiveCameras.map(renderCameraCard)}
                            </div>
                        )}
                    </div>
                ) : state ? (
                    <div className={styles.emptyState}>
                        <strong>No cameras discovered</strong>
                        <span>Connect a camera to see it appear here. Discovery updates automatically.</span>
                    </div>
                ) : (
                    <div className={styles.waitingState}>
                        <span className={styles.spinner} />
                        <span>Connect to the device to load live settings.</span>
                    </div>
                )}
            </Panel>
        </div>
    );
}

function CameraStream({ camera }: { camera: CameraState }) {
    const [failedCameraId, setFailedCameraId] = useState<string | null>(null);
    const [retry, setRetry] = useState(0);
    const failed = failedCameraId === camera.id;

    useEffect(() => {
        if (!failed) return;
        const timer = setTimeout(() => {
            setFailedCameraId(null);
            setRetry((current) => current + 1);
        }, 3000);
        return () => clearTimeout(timer);
    }, [camera.id, failed]);

    if (failed) {
        return (
            <div className={styles.previewPlaceholder}>
                <Icon name="camera" size={24} />
                <span>MJPEG stream unavailable</span>
            </div>
        );
    }

    return (
        <img
            src={`${streamUrl(camera.id)}?retry=${retry}`}
            alt={`${cameraDisplayName(camera)} MJPEG stream`}
            onError={() => setFailedCameraId(camera.id)}
        />
    );
}
