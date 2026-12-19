"use client";

/* eslint-disable @next/next/no-img-element -- Live MJPEG streams must bypass Next's image optimizer. */
import Link from "next/link";
import { useEffect, useRef, useState } from "react";
import sharedStyles from "../app/page.module.css";
import styles from "./Dashboard.module.css";
import PoseViewer3D from "./PoseViewer3D";
import { cameraDisplayName, Icon, identityTransform, Panel } from "./WorkspaceUI";
import { CameraSettingsPanel, DetectionSettingsPanel, DetectedTargetsPanel } from "./DashboardPanels";
import RenameCameraDialog from "./RenameCameraDialog";
import type { CameraSettings, CameraState, DetectionSettings, DeviceState } from "../lib/device-protocol";

export default function Dashboard({
    state,
    selectableCameras,
    selectedCameraId,
    onSelectCamera,
    onRenameCamera,
    renameError,
    cameraSettings,
    detectionSettings,
    connected,
    stream,
    streamFailed,
    onStreamError,
    onStreamLoad,
    onCameraChange,
    onDetectionChange,
}: {
    state: DeviceState | null;
    selectableCameras: CameraState[];
    selectedCameraId: string | null;
    onSelectCamera: (cameraId: string) => void;
    onRenameCamera: (cameraId: string, name: string) => Promise<boolean>;
    renameError: string | null;
    cameraSettings: CameraSettings | null;
    detectionSettings: DetectionSettings | null;
    connected: boolean;
    stream: string | null;
    streamFailed: boolean;
    onStreamError: () => void;
    onStreamLoad: () => void;
    onCameraChange: (patch: Partial<CameraSettings>) => void;
    onDetectionChange: (patch: Partial<DetectionSettings>) => void;
}) {
    const enabled = connected && !!state?.camera.active;
    const cameraEnabled = enabled;
    const previewRef = useRef<HTMLDivElement>(null);
    const [isFullscreen, setIsFullscreen] = useState(false);
    const [fullscreenError, setFullscreenError] = useState<string | null>(null);
    const [renamingCamera, setRenamingCamera] = useState<CameraState | null>(null);
    const robotToCamera = cameraSettings?.robotToCamera ?? identityTransform;

    useEffect(() => {
        const syncFullscreen = () => {
            setIsFullscreen(document.fullscreenElement === previewRef.current);
        };
        document.addEventListener("fullscreenchange", syncFullscreen);
        return () => document.removeEventListener("fullscreenchange", syncFullscreen);
    }, []);

    const toggleFullscreen = async () => {
        setFullscreenError(null);
        try {
            if (document.fullscreenElement === previewRef.current) {
                await document.exitFullscreen();
            } else if (previewRef.current) {
                await previewRef.current.requestFullscreen();
            }
        } catch {
            setFullscreenError("Fullscreen is unavailable or permission was denied.");
        }
    };

    return (
        <>
            <div className={styles.dashboardTop}>
                <Panel
                    title={
                        <span className={styles.cameraHeaderTitle}>
                            {selectableCameras.length > 1 ? (
                                <span className={styles.cameraSelectorWrap}>
                                    <span className={styles.cameraSelectorSizer} aria-hidden="true">
                                        {state?.camera ? cameraDisplayName(state.camera) : "Camera"}
                                    </span>
                                    <select
                                        className={styles.cameraSelector}
                                        aria-label="Select camera pipeline"
                                        value={selectedCameraId ?? ""}
                                        onChange={(event) => onSelectCamera(event.currentTarget.value)}
                                    >
                                        {selectableCameras.map((camera) => (
                                            <option key={camera.id} value={camera.id}>{cameraDisplayName(camera)}</option>
                                        ))}
                                    </select>
                                </span>
                            ) : (
                                <span className={styles.cameraName}>
                                    {state?.camera ? cameraDisplayName(state.camera) : "Camera"}
                                </span>
                            )}
                            {selectedCameraId && state?.camera && (
                                <button
                                    type="button"
                                    className={styles.renameButton}
                                    onClick={() => setRenamingCamera(state?.camera ?? null)}
                                    disabled={!connected}
                                    aria-label="Rename camera"
                                >
                                    Rename
                                </button>
                            )}
                        </span>
                    }
                    className={sharedStyles.previewPanel}
                    action={
                        <div className={styles.streamMetrics}>
                            <span><strong>{state?.metrics.fps.toFixed(1) ?? "—"}</strong> fps</span>
                            <span><strong>{state?.metrics.latencyMs.toFixed(1) ?? "—"}</strong> ms</span>
                            <span><strong>{state?.metrics.framesProcessed.toLocaleString() ?? "—"}</strong> frames</span>
                        </div>
                    }
                >
                    <div className={styles.preview} ref={previewRef}>
                        {stream && !streamFailed ? (
                            <img
                                src={stream}
                                alt={`${state?.camera ? cameraDisplayName(state.camera) : "Camera"} processed video stream`}
                                onError={onStreamError}
                                onLoad={onStreamLoad}
                            />
                        ) : (
                            <div className={styles.previewPlaceholder}>
                                <span className={styles.previewIcon}><Icon name="camera" size={26} /></span>
                                <strong>{streamFailed ? "Stream unavailable" : state?.camera.active ? "Waiting for stream" : "Activate this camera to view its stream."}</strong>
                                {streamFailed && <span>The stream will reconnect when it is available.</span>}
                            </div>
                        )}
                        <span className={`${styles.liveLabel} ${styles.previewStatus} ${state?.camera.active && state.camera.connected ? "" : styles.liveLabelOffline}`}>
                            <i /> {!state?.camera.active ? "INACTIVE" : state.camera.connected ? "LIVE" : "DISCONNECTED"}
                        </span>
                        <div className={styles.previewOverlay}>
                            <span>{state ? `${state.camera.width} × ${state.camera.height}` : "—"}</span>
                        </div>
                        <button
                            className={styles.fullscreenButton}
                            type="button"
                            onClick={toggleFullscreen}
                            disabled={!stream || streamFailed}
                            aria-label={isFullscreen ? "Exit full screen" : "View stream full screen"}
                            title={isFullscreen ? "Exit full screen" : "View full screen"}
                        >
                            <Icon name={isFullscreen ? "collapse" : "expand"} size={16} />
                        </button>
                        {fullscreenError && (
                            <span className={styles.fullscreenError} role="status">
                                {fullscreenError}
                            </span>
                        )}
                    </div>
                </Panel>

                <div className={`${sharedStyles.panel} ${styles.poseViewerPanel}`}>
                    <PoseViewer3D
                        enabled={detectionSettings?.poseEstimation ?? false}
                        targets={state?.vision.targets ?? []}
                        robotPose={state?.vision.robotPose ?? null}
                        robotToCamera={robotToCamera}
                        fieldTags={state?.fieldTags ?? []}
                        tagSizeMeters={state?.tagSizeMeters ?? 0.018}
                        onEnable={() => onDetectionChange({ poseEstimation: true })}
                        enableDisabled={!cameraEnabled}
                    />
                </div>
            </div>

            {!cameraEnabled && (
                <div className={styles.dashboardControlHint}>
                    Activate this camera in <Link href="/matching">Camera matching</Link> before changing pipeline settings.
                </div>
            )}

            <div className={sharedStyles.dashboardBottom}>
                <CameraSettingsPanel state={state} cameraSettings={cameraSettings} cameraEnabled={cameraEnabled} onCameraChange={onCameraChange} robotToCamera={robotToCamera} />

                <DetectionSettingsPanel state={state} detectionSettings={detectionSettings} enabled={enabled} onDetectionChange={onDetectionChange} />

                <DetectedTargetsPanel state={state} detectionSettings={detectionSettings} />
            </div>
            {renamingCamera && (
                <RenameCameraDialog
                    camera={renamingCamera}
                    onRename={onRenameCamera}
                    serverError={renameError}
                    onClose={() => setRenamingCamera(null)}
                />
            )}
        </>
    );
}

