"use client";

import { useState } from "react";
import { useRouter } from "next/navigation";
import type { CameraState } from "@/core/state/slices/camera.slice";
import { ConnectionStatus } from "@/core/state/slices/connection.slice";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";
import { cameraDisplayName } from "@/shared/utils/workspace";
import { Metric, WaitingForState } from "@/shared/components/WorkspaceStatus";
import { Panel } from "@/shared/components/Panel";
import styles from "./MatchingPage.module.css";
import CameraStream from "@/shared/components/CameraStream";

export default function MatchingPage() {
    const router = useRouter();
    const {
        cameras,
        connected,
        activateCamera,
        deactivateCamera,
        setSelectedCamera,
    } = useWorkspaceStore(
        useShallow((state) => ({
            cameras: state.availableCameras,
            connected: state.connectionStatus === ConnectionStatus.Connected,
            activateCamera: state.activateCamera,
            deactivateCamera: state.deactivateCamera,
            setSelectedCamera: state.setSelectedCamera,
        })),
    );
    const [pendingCameraId, setPendingCameraId] = useState<string | null>(null);
    const [actionError, setActionError] = useState<string | null>(null);
    const sortedCameras = [...cameras].sort(
        (left, right) => Number(right.active) - Number(left.active),
    );
    const activeCameras = sortedCameras.filter((camera) => camera.active);
    const inactiveCameras = sortedCameras.filter((camera) => !camera.active);

    const runCameraAction = async (
        cameraId: string,
        action: (id: string) => Promise<boolean>,
    ) => {
        setPendingCameraId(cameraId);
        setActionError(null);
        try {
            if (!(await action(cameraId)))
                setActionError(
                    "The camera could not be activated or deactivated.",
                );
        } finally {
            setPendingCameraId(null);
        }
    };

    const renderCameraCard = (camera: CameraState) => (
        <article className={styles.cameraCard} key={camera.id}>
            <header className={styles.cardHeader}>
                <div className={styles.cardTitleRow}>
                    <h3>{cameraDisplayName(camera)}</h3>
                    {camera.active && (
                        <span
                            className={`${styles.cameraStatus} ${
                                camera.active && camera.connected
                                    ? styles.statusActive
                                    : styles.statusDisconnected
                            }`}
                            role="status"
                        >
                            {camera.active && camera.connected
                                ? "Active"
                                : "Not connected"}
                        </span>
                    )}
                </div>
                <div className={styles.cardSubtext}>
                    <span className={styles.hardwareName} title={camera.name}>
                        {camera.name}
                    </span>
                    <span
                        className={styles.physicalId}
                        title={camera.physicalId || camera.id}
                    >
                        {camera.physicalId || camera.id}
                    </span>
                </div>
            </header>
            {camera.active ? (
                <>
                    <div className={styles.cardFacts}>
                        <Metric
                            label="Connection"
                            value={
                                camera.active && camera.connected
                                    ? "Connected"
                                    : "Camera not connected"
                            }
                        />
                        <Metric
                            label="Resolution"
                            value={
                                camera.currentWidth && camera.currentHeight
                                    ? `${camera.currentWidth} × ${camera.currentHeight}`
                                    : "—"
                            }
                        />
                        <Metric
                            label="Latency"
                            value={`${(camera.currentLatency ?? 0).toFixed(1)} ms / ${(camera.currentFramerate ?? 0).toFixed(1)} fps`}
                        />
                    </div>
                    <div className={styles.cardPreview}>
                        <CameraStream
                            camera={camera}
                            backendConnected={connected}
                            embed
                        />
                    </div>
                </>
            ) : null}
            <footer className={styles.cardActions}>
                <button
                    type="button"
                    className={styles.detailsAction}
                    onClick={() => {
                        void setSelectedCamera(camera.id);
                        router.push(
                            `/dashboard?camera=${encodeURIComponent(camera.id)}`,
                        );
                    }}
                >
                    Details
                </button>
                <button
                    type="button"
                    className={styles.cameraAction}
                    disabled={pendingCameraId === camera.id}
                    onClick={() =>
                        void runCameraAction(
                            camera.id,
                            camera.active ? deactivateCamera : activateCamera,
                        )
                    }
                >
                    {pendingCameraId === camera.id
                        ? camera.active
                            ? "Deactivating…"
                            : "Activating…"
                        : camera.active
                          ? "Deactivate"
                          : "Activate"}
                </button>
            </footer>
        </article>
    );

    return (
        <div className={styles.matchingGrid}>
            <Panel title="Cameras" className={styles.fullWidth}>
                {actionError && <p role="alert">{actionError}</p>}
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
                ) : connected ? (
                    <div className={styles.emptyState}>
                        <strong>No cameras discovered</strong>
                        <span>Connect a camera to see it appear here.</span>
                    </div>
                ) : (
                    <WaitingForState />
                )}
            </Panel>
        </div>
    );
}
