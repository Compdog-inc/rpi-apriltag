"use client";

import dashboardSettingsStyles from "../dashboard/DashboardSettings.module.css";
import { RangeSetting, SettingRow, Toggle } from "../shared/SettingControls";
import { Panel } from "../shared/Panel";
import { WaitingForState } from "../shared/WorkspaceStatus";
import { useState } from "react";
import { CalibrationDialog } from "./CalibrationDialog";
import cameraActions from "./CameraActions.module.css";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";
import { SingleTagPoseAlgorithm } from "@/core/state/slices/camera.slice";

export function DetectionSettingsPanel() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            selectedCamera: state.selectedCamera,
            robotConnection: state.robotConnection,
            isConnected: state.isConnected,
            updateDetectionSettings: state.updateDetectionSettings,
            updateCameraCalibration: state.updateCameraCalibration,
        })),
    );

    const [calibrating, setCalibrating] = useState(false);

    const camera = state.selectedCamera?.active
        ? state.selectedCamera
        : undefined;

    const calibrationIndex = camera?.calibrations?.findIndex(
        (calibration) =>
            calibration.width === camera.cameraSettings.currentMode?.width &&
            calibration.height === camera.cameraSettings.currentMode?.height,
    );

    const calibrated =
        calibrationIndex !== undefined && calibrationIndex !== -1;

    const enabled = camera && state.isConnected();

    return (
        <Panel title="AprilTag detection">
            {camera ? (
                <div className={dashboardSettingsStyles.settingsList}>
                    <SettingRow label="Tag family">
                        <select
                            aria-label="Tag family"
                            value={camera.detectionSettings.tagFamily}
                            disabled={!enabled}
                            onChange={() => {
                                /* not implemented - only one tag family supported for now */
                            }}
                        >
                            <option value="circle21h7">Circle21h7</option>
                        </select>
                    </SettingRow>
                    <RangeSetting
                        label="Decimate"
                        value={camera.detectionSettings.decimate}
                        min={1}
                        max={8}
                        step={0.5}
                        disabled={!enabled}
                        format={(value) => value.toFixed(2)}
                        onChange={(value) =>
                            state.updateDetectionSettings(camera.id, {
                                decimate: value,
                            })
                        }
                    />
                    <RangeSetting
                        label="Blur"
                        value={camera.detectionSettings.blur}
                        min={0}
                        max={5}
                        step={0.1}
                        disabled={!enabled}
                        format={(value) => value.toFixed(1)}
                        onChange={(value) =>
                            state.updateDetectionSettings(camera.id, {
                                blur: value,
                            })
                        }
                    />
                    <RangeSetting
                        label="Threads"
                        value={camera.detectionSettings.threads}
                        min={1}
                        max={16}
                        disabled={!enabled}
                        onChange={(value) =>
                            state.updateDetectionSettings(camera.id, {
                                threads: value,
                            })
                        }
                    />
                    <RangeSetting
                        label="Decision margin"
                        value={camera.detectionSettings.decisionMargin}
                        min={0}
                        max={255}
                        disabled={!enabled}
                        onChange={(value) =>
                            state.updateDetectionSettings(camera.id, {
                                decisionMargin: value,
                            })
                        }
                    />
                    <SettingRow label="Refine edges">
                        <Toggle
                            label="Refine edges"
                            checked={camera.detectionSettings.refineEdges}
                            disabled={!enabled}
                            onChange={(value) =>
                                state.updateDetectionSettings(camera.id, {
                                    refineEdges: value,
                                })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="3D AprilTag mode">
                        <Toggle
                            label="3D AprilTag mode"
                            checked={
                                camera.detectionSettings.enablePoseEstimation
                            }
                            disabled={!enabled || !calibrated}
                            onChange={(value) =>
                                state.updateDetectionSettings(camera.id, {
                                    enablePoseEstimation: value,
                                })
                            }
                        />
                        <button
                            type="button"
                            className={cameraActions.cameraDetailsAction}
                            disabled={
                                !enabled || !camera.cameraSettings.currentMode
                            }
                            onClick={() => setCalibrating(true)}
                        >
                            {calibrated
                                ? "Edit Calibration"
                                : "Add Calibration"}
                        </button>
                    </SettingRow>
                    <SettingRow label="Snap robot pose to floor">
                        <Toggle
                            label="Snap robot pose to floor"
                            checked={
                                camera.detectionSettings.snapRobotPoseToFloor
                            }
                            disabled={
                                !enabled ||
                                !camera.detectionSettings
                                    .enablePoseEstimation ||
                                !calibrated
                            }
                            onChange={(value) =>
                                state.updateDetectionSettings(camera.id, {
                                    snapRobotPoseToFloor: value,
                                })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="Always use single-tag estimation">
                        <Toggle
                            label="Always use single-tag estimation"
                            checked={
                                camera.detectionSettings
                                    .alwaysUseSingleTagPoseEstimation
                            }
                            disabled={
                                !enabled ||
                                !camera.detectionSettings
                                    .enablePoseEstimation ||
                                !calibrated
                            }
                            onChange={(value) =>
                                state.updateDetectionSettings(camera.id, {
                                    alwaysUseSingleTagPoseEstimation: value,
                                })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="Single-tag pose algorithm">
                        <select
                            aria-label="Single-tag pose algorithm"
                            value={
                                camera.detectionSettings.singleTagPoseAlgorithm
                            }
                            disabled={
                                !enabled ||
                                !camera.detectionSettings
                                    .enablePoseEstimation ||
                                !calibrated
                            }
                            onChange={(event) => {
                                state.updateDetectionSettings(camera.id, {
                                    singleTagPoseAlgorithm: Number(
                                        event.currentTarget.value,
                                    ),
                                });
                            }}
                        >
                            <option
                                value={SingleTagPoseAlgorithm.LowestAmbiguity}
                            >
                                Lowest ambiguity
                            </option>
                            <option
                                value={SingleTagPoseAlgorithm.ClosestToFloor}
                            >
                                Closest to floor
                            </option>
                            <option
                                value={SingleTagPoseAlgorithm.ClosestToPose}
                            >
                                Closest to previous pose
                            </option>
                            <option value={SingleTagPoseAlgorithm.AveragePose}>
                                Ambiguity-weighted average
                            </option>
                            <option
                                value={SingleTagPoseAlgorithm.DistanceTrigSolve}
                                disabled={
                                    !state.robotConnection.connected ||
                                    !state.robotConnection.poseRecent
                                }
                            >
                                Distance-heading trig
                            </option>
                        </select>
                    </SettingRow>
                    <SettingRow label="Tag Filter IDs">
                        <input
                            key={
                                camera.detectionSettings.tagFilterIds.join(
                                    ",",
                                ) ?? "waiting"
                            }
                            className={dashboardSettingsStyles.tagFilterInput}
                            type="text"
                            aria-label="AprilTag IDs to detect"
                            defaultValue={
                                camera.detectionSettings.tagFilterIds.join(
                                    ", ",
                                ) ?? ""
                            }
                            placeholder="0, 1, 2"
                            disabled={!enabled}
                            onBlur={(event) => {
                                const input = event.currentTarget;
                                const text = input.value.trim();
                                const ids =
                                    text === ""
                                        ? []
                                        : text
                                              .split(",")
                                              .map((part) => part.trim());
                                if (
                                    ids.some(
                                        (id) =>
                                            !/^\d{1,3}$/.test(id) ||
                                            Number(id) > 255,
                                    )
                                ) {
                                    input.setCustomValidity(
                                        "Enter comma-separated whole numbers from 0 to 255.",
                                    );
                                    input.reportValidity();
                                    return;
                                }
                                input.setCustomValidity("");
                                state.updateDetectionSettings(camera.id, {
                                    tagFilterIds: ids.map(Number),
                                });
                            }}
                        />
                    </SettingRow>
                </div>
            ) : (
                <WaitingForState />
            )}
            {calibrating && calibrationIndex !== undefined && (
                <CalibrationDialog
                    calibration={camera?.calibrations[calibrationIndex]}
                    onSave={async (calibration) => {
                        if (!camera) return false;

                        state.updateCameraCalibration(camera.id, calibration);
                        return true;
                    }}
                    onClose={() => setCalibrating(false)}
                />
            )}
        </Panel>
    );
}
