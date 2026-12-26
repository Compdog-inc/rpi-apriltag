"use client";

/* eslint-disable @next/next/no-img-element -- Live MJPEG streams must bypass Next's image optimizer. */
import Link from "next/link";
import { useEffect, useRef, useState } from "react";
import panelStyles from "../shared/Panel.module.css";
import dashboardLayoutStyles from "./DashboardLayout.module.css";
import cameraHeaderStyles from "../camera/CameraHeader.module.css";
import cameraPreviewStyles from "../camera/CameraPreview.module.css";
import PoseViewer3D from "../pose/PoseViewer3D";
import { cameraDisplayName, identityTransform } from "../workspace/workspace-utils";
import { Icon } from "../shared/Icon";
import { Panel } from "../shared/Panel";
import { CameraSettingsPanel } from "../camera/CameraSettingsPanel";
import { DetectionSettingsPanel } from "../camera/DetectionSettingsPanel";
import { DetectedTargetsPanel } from "./DetectedTargetsPanel";
import RenameCameraDialog from "../camera/RenameCameraDialog";
import type { CameraCalibration, CameraSettings, CameraState, DetectionSettings, DeviceState } from "../../lib/device-protocol";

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
    onCalibrationSave,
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
    onCalibrationSave: (calibration: CameraCalibration) => Promise<boolean>;
}) {
    const enabled = connected && !!state?.camera.active;
    const cameraEnabled = enabled;
    const previewRef = useRef<HTMLDivElement>(null);
    const [isFullscreen, setIsFullscreen] = useState(false);
    const [fullscreenError, setFullscreenError] = useState<string | null>(null);
    const [renamingCamera, setRenamingCamera] = useState<CameraState | null>(null);
    const robotToCamera = cameraSettings?.robotToCamera ?? identityTransform;
    const sourceCameraId = state?.vision.robotPose?.sourceCameraId;
    const sightLineCamera = sourceCameraId
        ? state?.cameras.find((pipeline) => pipeline.camera.id === sourceCameraId)?.camera.settings.robotToCamera ?? null
        : robotToCamera;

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
            <div className={dashboardLayoutStyles.dashboardTop}>
                <Panel
                    title={
                        <span className={cameraHeaderStyles.cameraHeaderTitle}>
                            {selectableCameras.length > 1 ? (
                                <span className={cameraHeaderStyles.cameraSelectorWrap}>
                                    <span className={cameraHeaderStyles.cameraSelectorSizer} aria-hidden="true">
                                        {state?.camera ? cameraDisplayName(state.camera) : "Camera"}
                                    </span>
                                    <select
                                        className={cameraHeaderStyles.cameraSelector}
                                        aria-label="Select camera"
                                        value={selectedCameraId ?? ""}
                                        onChange={(event) => onSelectCamera(event.currentTarget.value)}
                                    >
                                        {selectableCameras.map((camera) => (
                                            <option key={camera.id} value={camera.id}>{cameraDisplayName(camera)}</option>
                                        ))}
                                    </select>
                                </span>
                            ) : (
                                <span className={cameraHeaderStyles.cameraName}>
                                    {state?.camera ? cameraDisplayName(state.camera) : "Camera"}
                                </span>
                            )}
                            {selectedCameraId && state?.camera && (
                                <button
                                    type="button"
                                    className={cameraHeaderStyles.renameButton}
                                    onClick={() => setRenamingCamera(state?.camera ?? null)}
                                    disabled={!connected}
                                    aria-label="Rename camera"
                                >
                                    Rename
                                </button>
                            )}
                        </span>
                    }
                    className={panelStyles.previewPanel}
                    action={
                        <div className={cameraHeaderStyles.streamMetrics}>
                            <span><strong>{state?.metrics.fps.toFixed(1) ?? "—"}</strong> fps</span>
                            <span><strong>{state?.metrics.latencyMs.toFixed(1) ?? "—"}</strong> ms</span>
                            <span><strong>{state?.metrics.framesProcessed.toLocaleString() ?? "—"}</strong> frames</span>
                        </div>
                    }
                >
                    <div className={cameraPreviewStyles.preview} ref={previewRef}>
                        {stream && !streamFailed ? (
                            <img
                                src={stream}
                                alt={`${state?.camera ? cameraDisplayName(state.camera) : "Camera"} processed video stream`}
                                onError={onStreamError}
                                onLoad={onStreamLoad}
                            />
                        ) : (
                            <div className={cameraPreviewStyles.previewPlaceholder}>
                                <span className={cameraPreviewStyles.previewIcon}><Icon name="camera" size={26} /></span>
                                <strong>{streamFailed ? "Stream unavailable" : state?.camera.active ? "Waiting for stream" : "Activate this camera to view its stream."}</strong>
                                {streamFailed && <span>The stream will reconnect when it is available.</span>}
                            </div>
                        )}
                        <span className={`${cameraPreviewStyles.liveLabel} ${cameraPreviewStyles.previewStatus} ${state?.camera.active && state.camera.connected && connected ? "" : cameraPreviewStyles.liveLabelOffline}`}>
                            <i /> {!connected ? "OFFLINE" : !state?.camera.active ? "INACTIVE" : state.camera.connected ? "LIVE" : "DISCONNECTED"}
                        </span>
                        <div className={cameraPreviewStyles.previewOverlay}>
                            <span>{state ? `${state.camera.width} × ${state.camera.height}` : "—"}</span>
                        </div>
                        <button
                            className={cameraPreviewStyles.fullscreenButton}
                            type="button"
                            onClick={toggleFullscreen}
                            disabled={!stream || streamFailed}
                            aria-label={isFullscreen ? "Exit full screen" : "View stream full screen"}
                            title={isFullscreen ? "Exit full screen" : "View full screen"}
                        >
                            <Icon name={isFullscreen ? "collapse" : "expand"} size={16} />
                        </button>
                        {fullscreenError && (
                            <span className={cameraPreviewStyles.fullscreenError} role="status">
                                {fullscreenError}
                            </span>
                        )}
                    </div>
                </Panel>

                <div className={`${panelStyles.panel} ${dashboardLayoutStyles.poseViewerPanel}`}>
                    <PoseViewer3D
                        enabled={detectionSettings?.poseEstimation ?? false}
                        targets={state?.vision.targets ?? []}
                        robotPose={state?.vision.robotPose ?? null}
                        rawRobotPose={state?.vision.rawRobotPose ?? null}
                        robotToCamera={robotToCamera}
                        sightLineCamera={sightLineCamera}
                        fieldTags={state?.fieldTags ?? []}
                        tagSizeMeters={state?.tagSizeMeters ?? 0.018}
                        onEnable={() => onDetectionChange({ poseEstimation: true })}
                        enableDisabled={!cameraEnabled || !cameraSettings?.calibration}
                    />
                </div>
            </div>

            {!cameraEnabled && (
                <div className={dashboardLayoutStyles.dashboardControlHint}>
                    Activate this camera in <Link href="/matching">Camera matching</Link> before changing pipeline settings.
                </div>
            )}

            <div className={panelStyles.dashboardBottom}>
                <CameraSettingsPanel state={state} cameraSettings={cameraSettings} cameraEnabled={cameraEnabled} onCameraChange={onCameraChange} robotToCamera={robotToCamera} />

                <DetectionSettingsPanel state={state} detectionSettings={detectionSettings} enabled={enabled} onDetectionChange={onDetectionChange} onCalibrationSave={onCalibrationSave} />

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

