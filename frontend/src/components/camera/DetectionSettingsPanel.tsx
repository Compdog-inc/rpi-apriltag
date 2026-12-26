"use client";

import dashboardSettingsStyles from "../dashboard/DashboardSettings.module.css";
import { RangeSetting, SettingRow, Toggle } from "../shared/SettingControls";
import { Panel } from "../shared/Panel";
import { WaitingForState } from "../shared/WorkspaceStatus";
import { isSingleTagPoseAlgorithm } from "../../lib/device-protocol";
import { useState } from "react";
import { CalibrationDialog } from "./CalibrationDialog";
import cameraActions from "./CameraActions.module.css";
import type { CameraCalibration } from "../../lib/device-protocol";
import type { DetectionSettings, DeviceState } from "../../lib/device-protocol";

export function DetectionSettingsPanel({
    state,
    detectionSettings,
    enabled,
    onDetectionChange,
    onCalibrationSave,
}: {
    state: DeviceState | null;
    detectionSettings: DetectionSettings | null;
    enabled: boolean;
    onDetectionChange: (patch: Partial<DetectionSettings>) => void;
    onCalibrationSave: (calibration: CameraCalibration) => Promise<boolean>;
}) {
    const [calibrating, setCalibrating] = useState(false);
    const calibrated = !!state?.camera.settings.calibration;
    return (
        <Panel title="AprilTag detection">
            {detectionSettings ? (
                <div className={dashboardSettingsStyles.settingsList}>
                    <SettingRow label="Tag family">
                        <select
                            aria-label="Tag family"
                            value={state?.vision.family ?? "Circle21h7"}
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
                        value={detectionSettings.decimate}
                        min={1}
                        max={8}
                        step={0.5}
                        disabled={!enabled}
                        format={(value) => value.toFixed(2)}
                        onChange={(value) =>
                            onDetectionChange({ decimate: value })
                        }
                    />
                    <RangeSetting
                        label="Blur"
                        value={detectionSettings.blur}
                        min={0}
                        max={5}
                        step={0.1}
                        disabled={!enabled}
                        format={(value) => value.toFixed(1)}
                        onChange={(value) => onDetectionChange({ blur: value })}
                    />
                    <RangeSetting
                        label="Threads"
                        value={detectionSettings.threads}
                        min={1}
                        max={16}
                        disabled={!enabled}
                        onChange={(value) =>
                            onDetectionChange({ threads: value })
                        }
                    />
                    <RangeSetting
                        label="Decision margin"
                        value={detectionSettings.decisionMargin}
                        min={0}
                        max={255}
                        disabled={!enabled}
                        onChange={(value) =>
                            onDetectionChange({ decisionMargin: value })
                        }
                    />
                    <SettingRow label="Refine edges">
                        <Toggle
                            label="Refine edges"
                            checked={detectionSettings.refineEdges}
                            disabled={!enabled}
                            onChange={(value) =>
                                onDetectionChange({ refineEdges: value })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="3D AprilTag mode">
                        <Toggle
                            label="3D AprilTag mode"
                            checked={detectionSettings.poseEstimation ?? false}
                            disabled={!enabled || !calibrated}
                            onChange={(value) =>
                                onDetectionChange({ poseEstimation: value })
                            }
                        />
                        <button
                            type="button"
                            className={cameraActions.cameraDetailsAction}
                            disabled={!enabled}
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
                                detectionSettings.snapRobotPoseToFloor ?? false
                            }
                            disabled={
                                !enabled || !detectionSettings.poseEstimation
                            }
                            onChange={(value) =>
                                onDetectionChange({
                                    snapRobotPoseToFloor: value,
                                })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="Always use single-tag estimation">
                        <Toggle
                            label="Always use single-tag estimation"
                            checked={
                                detectionSettings.alwaysUseSingleTagPoseEstimation ??
                                false
                            }
                            disabled={
                                !enabled || !detectionSettings.poseEstimation
                            }
                            onChange={(value) =>
                                onDetectionChange({
                                    alwaysUseSingleTagPoseEstimation: value,
                                })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="Single-tag pose algorithm">
                        <select
                            aria-label="Single-tag pose algorithm"
                            value={
                                detectionSettings.singleTagPoseAlgorithm ??
                                "closestToFloor"
                            }
                            disabled={
                                !enabled || !detectionSettings.poseEstimation
                            }
                            onChange={(event) => {
                                const algorithm = event.currentTarget.value;
                                if (isSingleTagPoseAlgorithm(algorithm)) {
                                    onDetectionChange({
                                        singleTagPoseAlgorithm: algorithm,
                                    });
                                }
                            }}
                        >
                            <option value="lowestAmbiguity">
                                Lowest ambiguity
                            </option>
                            <option value="closestToFloor">
                                Closest to floor
                            </option>
                            <option value="closestToPose">
                                Closest to floor-seeded pose
                            </option>
                            <option value="averagePose">
                                Ambiguity-weighted average
                            </option>
                            <option
                                value="distanceTrigSolve"
                                disabled={
                                    !state?.robot?.connected ||
                                    !state.robot.poseRecent
                                }
                            >
                                Distance + heading
                            </option>
                        </select>
                    </SettingRow>
                    <SettingRow label="Tag Filter IDs">
                        <input
                            key={
                                state?.vision.settings.tagIds.join(",") ??
                                "waiting"
                            }
                            className={dashboardSettingsStyles.tagFilterInput}
                            type="text"
                            aria-label="AprilTag IDs to detect"
                            defaultValue={
                                state?.vision.settings.tagIds.join(", ") ?? ""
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
                                onDetectionChange({ tagIds: ids.map(Number) });
                            }}
                        />
                    </SettingRow>
                </div>
            ) : (
                <WaitingForState />
            )}
            {calibrating && (
                <CalibrationDialog
                    calibration={state?.camera.settings.calibration}
                    onSave={onCalibrationSave}
                    onClose={() => setCalibrating(false)}
                />
            )}
        </Panel>
    );
}
