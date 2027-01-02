"use client";

import Link from "next/link";
import { useEffect, useRef, useState } from "react";
import panelStyles from "@/shared/components/Panel.module.css";
import dashboardLayoutStyles from "./DashboardLayout.module.css";
import cameraHeaderStyles from "../camera/CameraHeader.module.css";
import PoseViewer3D from "../pose/PoseViewer3D";
import { cameraDisplayName } from "@/shared/utils/workspace";
import { Panel } from "@/shared/components/Panel";
import { CameraSettingsPanel } from "../camera/CameraSettingsPanel";
import { DetectionSettingsPanel } from "../camera/DetectionSettingsPanel";
import { DetectedTargetsPanel } from "./DetectedTargetsPanel";
import RenameCameraDialog from "../camera/RenameCameraDialog";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";
import { useRouter, useSearchParams } from "next/navigation";
import type { CameraState } from "@/core/state/slices/camera.slice";
import CameraStream from "@/shared/components/CameraStream";

export default function Dashboard() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            availableCameras: state.availableCameras,
            selectedCamera: state.selectedCamera,
            connected: state.isConnected(),
            setSelectedCamera: state.setSelectedCamera,
        })),
    );

    const router = useRouter();
    const searchParams = useSearchParams();
    const requestedCamera = searchParams.get("camera");
    const { availableCameras, selectedCamera, connected, setSelectedCamera } =
        state;
    const selectedCameraId = selectedCamera?.id;
    const requestedId = availableCameras.find(
        (camera) => camera.id === requestedCamera && camera.active,
    )?.id;
    const fallbackId = availableCameras.find((camera) => camera.active)?.id;
    const cameraId =
        requestedId ??
        (selectedCamera?.active ? selectedCameraId : undefined) ??
        fallbackId;
    const subscribedCamera = useRef<string | null>(null);
    useEffect(() => {
        if (!connected) {
            subscribedCamera.current = null;
            return;
        }
        if (!cameraId || subscribedCamera.current === cameraId) return;
        subscribedCamera.current = cameraId;
        void setSelectedCamera(cameraId);
    }, [cameraId, connected, setSelectedCamera]);

    useEffect(
        () => () => {
            if (subscribedCamera.current) {
                subscribedCamera.current = null;
                void setSelectedCamera("");
            }
        },
        [setSelectedCamera],
    );

    const [renamingCamera, setRenamingCamera] = useState<CameraState | null>(
        null,
    );
    const selectableCameras = state.availableCameras.filter(
        (camera) => camera.active || camera.id === state.selectedCamera?.id,
    );

    return (
        <>
            <div className={dashboardLayoutStyles.dashboardTop}>
                <Panel
                    title={
                        <span className={cameraHeaderStyles.cameraHeaderTitle}>
                            {selectableCameras.length > 1 ? (
                                <span
                                    className={
                                        cameraHeaderStyles.cameraSelectorWrap
                                    }
                                >
                                    <span
                                        className={
                                            cameraHeaderStyles.cameraSelectorSizer
                                        }
                                        aria-hidden="true"
                                    >
                                        {state.selectedCamera
                                            ? cameraDisplayName(
                                                  state.selectedCamera,
                                              )
                                            : "Camera"}
                                    </span>
                                    <select
                                        className={
                                            cameraHeaderStyles.cameraSelector
                                        }
                                        aria-label="Select camera"
                                        value={state.selectedCamera?.id ?? ""}
                                        onChange={(event) => {
                                            const camera =
                                                state.availableCameras.find(
                                                    (c) =>
                                                        c.id ===
                                                        event.currentTarget
                                                            .value,
                                                ) ?? null;
                                            if (camera) {
                                                router.push(
                                                    `/dashboard?camera=${encodeURIComponent(camera.id)}`,
                                                );
                                            }
                                        }}
                                    >
                                        {selectableCameras.map((camera) => (
                                            <option
                                                key={camera.id}
                                                value={camera.id}
                                            >
                                                {cameraDisplayName(camera)}
                                            </option>
                                        ))}
                                    </select>
                                </span>
                            ) : (
                                <span className={cameraHeaderStyles.cameraName}>
                                    {state.selectedCamera
                                        ? cameraDisplayName(
                                              state.selectedCamera,
                                          )
                                        : "Camera"}
                                </span>
                            )}
                            {state.selectedCamera && (
                                <button
                                    type="button"
                                    className={cameraHeaderStyles.renameButton}
                                    onClick={() =>
                                        setRenamingCamera(state.selectedCamera!)
                                    }
                                    disabled={
                                        !state.connected ||
                                        !state.selectedCamera?.active
                                    }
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
                            <span>
                                <strong>
                                    {state.selectedCamera?.active
                                        ? (state.selectedCamera.currentFramerate?.toFixed(
                                              1,
                                          ) ?? "—")
                                        : "—"}
                                </strong>{" "}
                                fps
                            </span>
                            <span>
                                <strong>
                                    {state.selectedCamera?.active
                                        ? (state.selectedCamera.currentLatency?.toFixed(
                                              1,
                                          ) ?? "—")
                                        : "—"}
                                </strong>{" "}
                                ms
                            </span>
                        </div>
                    }
                >
                    <CameraStream
                        camera={state.selectedCamera}
                        backendConnected={state.connected}
                    />
                </Panel>

                <div
                    className={`${panelStyles.panel} ${dashboardLayoutStyles.poseViewerPanel}`}
                >
                    <PoseViewer3D />
                </div>
            </div>

            {(!state.connected || !state.selectedCamera?.active) && (
                <div className={dashboardLayoutStyles.dashboardControlHint}>
                    Activate this camera in{" "}
                    <Link href="/matching">Camera matching</Link> before
                    changing pipeline settings.
                </div>
            )}

            <div className={panelStyles.dashboardBottom}>
                <CameraSettingsPanel />
                <DetectionSettingsPanel />
                <DetectedTargetsPanel />
            </div>
            {renamingCamera && (
                <RenameCameraDialog
                    camera={renamingCamera}
                    onClose={() => setRenamingCamera(null)}
                />
            )}
        </>
    );
}
