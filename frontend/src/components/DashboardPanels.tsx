"use client";

import sharedStyles from "../app/page.module.css";
import styles from "./Dashboard.module.css";
import { formatSystemMetric, formatTargetPose, Icon, Metric, NumericInput, Panel, RangeSetting, SettingRow, Toggle, WaitingForState } from "./WorkspaceUI";
import { isSingleTagPoseAlgorithm } from "../lib/device-protocol";
import type { CameraSettings, DetectionSettings, DeviceState, Pose3D } from "../lib/device-protocol";

export function CameraSettingsPanel({ state, cameraSettings, cameraEnabled, onCameraChange, robotToCamera }: {
    state: DeviceState | null;
    cameraSettings: CameraSettings | null;
    cameraEnabled: boolean;
    onCameraChange: (patch: Partial<CameraSettings>) => void;
    robotToCamera: Pose3D;
}) {
    const robotToCameraDegrees = {
        roll: robotToCamera.roll * 180 / Math.PI,
        pitch: robotToCamera.pitch * 180 / Math.PI,
        yaw: robotToCamera.yaw * 180 / Math.PI,
    };
    return (
        <Panel title="Camera input">
            {cameraSettings ? (
                <div className={styles.settingsList}>
                    <SettingRow label="Auto exposure">
                        <Toggle
                            label="Auto exposure"
                            checked={cameraSettings.autoExposure}
                            disabled={!cameraEnabled}
                            onChange={(value) => onCameraChange({ autoExposure: value })}
                        />
                    </SettingRow>
                    <RangeSetting
                        label="Exposure"
                        value={cameraSettings.exposure}
                        min={-13}
                        max={0}
                        disabled={!cameraEnabled || cameraSettings.autoExposure}
                        onChange={(value) => onCameraChange({ exposure: value })}
                    />
                    <RangeSetting
                        label="Brightness"
                        value={cameraSettings.brightness}
                        min={-100}
                        max={100}
                        disabled={!cameraEnabled}
                        onChange={(value) => onCameraChange({ brightness: value })}
                    />
                    <RangeSetting
                        label="Camera gain"
                        value={cameraSettings.gain}
                        min={0}
                        max={100}
                        disabled={!cameraEnabled}
                        onChange={(value) => onCameraChange({ gain: value })}
                    />
                    <SettingRow label="Backlight compensation">
                        <select
                            aria-label="Backlight compensation"
                            value={cameraSettings.backlightCompensation}
                            disabled={!cameraEnabled}
                            onChange={(event) => onCameraChange({ backlightCompensation: Number(event.currentTarget.value) })}
                        >
                            <option value={0}>Off</option>
                            <option value={1}>Low</option>
                            <option value={2}>High</option>
                        </select>
                    </SettingRow>
                    <SettingRow label="Capture mode">
                        <select
                            aria-label="Capture mode"
                            value={cameraSettings.modeIndex}
                            disabled={!cameraEnabled}
                            onChange={(event) => onCameraChange({ modeIndex: Number(event.currentTarget.value) })}
                        >
                            {state?.camera.modes.map((mode, index) => (
                                <option key={`${mode.width}-${mode.height}-${mode.framerate}-${index}`} value={index}>
                                    {mode.width} × {mode.height} / {mode.framerate} fps / {mode.format}
                                </option>
                            ))}
                        </select>
                    </SettingRow>
                    <div className={styles.transformSettings}>
                        <div className={styles.transformHeading}>
                            <strong>Robot to camera</strong>
                        </div>
                        {([
                            [
                                { key: "x", short: "X (m)", label: "X position (m)", value: robotToCamera.x, angle: false },
                                { key: "y", short: "Y (m)", label: "Y position (m)", value: robotToCamera.y, angle: false },
                                { key: "z", short: "Z (m)", label: "Z position (m)", value: robotToCamera.z, angle: false },
                            ],
                            [
                                { key: "yaw", short: "Yaw (deg)", label: "Yaw (°)", value: robotToCameraDegrees.yaw, angle: true },
                                { key: "pitch", short: "Pitch (deg)", label: "Pitch (°)", value: robotToCameraDegrees.pitch, angle: true },
                                { key: "roll", short: "Roll (deg)", label: "Roll (°)", value: robotToCameraDegrees.roll, angle: true },
                            ],
                        ] as const).map((row, index) => (
                            <div className={styles.transformRow} key={index}>
                                {row.map(({ key, short, label, value, angle }) => (
                                    <label className={styles.transformField} key={key}>
                                        <span>{short}</span>
                                        <div className={sharedStyles.settingControl}>
                                            <NumericInput
                                                label={label}
                                                step={angle ? 1 : 0.01}
                                                value={Number.isFinite(value) ? Number(value.toFixed(angle ? 2 : 3)) : 0}
                                                disabled={!cameraEnabled}
                                                onChange={(next) =>
                                                    onCameraChange({
                                                        robotToCamera: {
                                                            ...robotToCamera,
                                                            [key]: angle ? next * Math.PI / 180 : next,
                                                        },
                                                    })
                                                }
                                            />
                                        </div>
                                    </label>
                                ))}
                            </div>
                        ))}
                    </div>
                </div>
            ) : (
                <WaitingForState />
            )}
        </Panel>
    );
}

export function DetectionSettingsPanel({ state, detectionSettings, enabled, onDetectionChange }: {
    state: DeviceState | null;
    detectionSettings: DetectionSettings | null;
    enabled: boolean;
    onDetectionChange: (patch: Partial<DetectionSettings>) => void;
}) {
    return (
        <Panel title="AprilTag detection">
            {detectionSettings ? (
                <div className={styles.settingsList}>
                    <RangeSetting label="Decimate" value={detectionSettings.decimate} min={1} max={8} step={0.25} disabled={!enabled} format={(value) => value.toFixed(2)} onChange={(value) => onDetectionChange({ decimate: value })} />
                    <RangeSetting label="Blur" value={detectionSettings.blur} min={0} max={5} step={0.1} disabled={!enabled} format={(value) => value.toFixed(1)} onChange={(value) => onDetectionChange({ blur: value })} />
                    <RangeSetting label="Threads" value={detectionSettings.threads} min={1} max={16} disabled={!enabled} onChange={(value) => onDetectionChange({ threads: value })} />
                    <RangeSetting label="Decision margin" value={detectionSettings.decisionMargin} min={0} max={255} disabled={!enabled} onChange={(value) => onDetectionChange({ decisionMargin: value })} />
                    <SettingRow label="Refine edges">
                        <Toggle label="Refine edges" checked={detectionSettings.refineEdges} disabled={!enabled} onChange={(value) => onDetectionChange({ refineEdges: value })} />
                    </SettingRow>
                    <SettingRow label="3D AprilTag mode">
                        <Toggle
                            label="3D AprilTag mode"
                            checked={detectionSettings.poseEstimation ?? false}
                            disabled={!enabled}
                            onChange={(value) => onDetectionChange({ poseEstimation: value })}
                        />
                    </SettingRow>
                    <SettingRow label="Snap robot pose to floor" description="Keep the estimated robot level at floor height.">
                        <Toggle
                            label="Snap robot pose to floor"
                            checked={detectionSettings.snapRobotPoseToFloor ?? false}
                            disabled={!enabled || !detectionSettings.poseEstimation}
                            onChange={(value) => onDetectionChange({ snapRobotPoseToFloor: value })}
                        />
                    </SettingRow>
                    <SettingRow
                        label="Always use single-tag estimation"
                        description="Prefer the selected single-tag method even when multiple tags are visible."
                    >
                        <Toggle
                            label="Always use single-tag estimation"
                            checked={detectionSettings.alwaysUseSingleTagPoseEstimation ?? false}
                            disabled={!enabled || !detectionSettings.poseEstimation}
                            onChange={(value) =>
                                onDetectionChange({ alwaysUseSingleTagPoseEstimation: value })
                            }
                        />
                    </SettingRow>
                    <SettingRow label="Single-tag pose algorithm">
                        <select
                            aria-label="Single-tag pose algorithm"
                            value={detectionSettings.singleTagPoseAlgorithm ?? "closestToFloor"}
                            disabled={!enabled || !detectionSettings.poseEstimation}
                            onChange={(event) => {
                                const algorithm = event.currentTarget.value;
                                if (isSingleTagPoseAlgorithm(algorithm)) {
                                    onDetectionChange({ singleTagPoseAlgorithm: algorithm });
                                }
                            }}
                        >
                            <option value="lowestAmbiguity">Lowest ambiguity</option>
                            <option value="closestToFloor">Closest to floor</option>
                            <option value="closestToPose">Closest to floor-seeded pose</option>
                            <option value="averagePose">Ambiguity-weighted average</option>
                            <option value="distanceTrigSolve">Distance + heading</option>
                        </select>
                    </SettingRow>
                    <SettingRow label="Tag IDs" description="Comma-separated · empty means all IDs">
                        <input
                            key={state?.vision.settings.tagIds.join(",") ?? "waiting"}
                            className={styles.tagFilterInput}
                            type="text"
                            aria-label="AprilTag IDs to detect"
                            defaultValue={state?.vision.settings.tagIds.join(", ") ?? ""}
                            placeholder="0, 1, 2"
                            disabled={!enabled}
                            onBlur={(event) => {
                                const input = event.currentTarget;
                                const text = input.value.trim();
                                const ids = text === "" ? [] : text.split(",").map((part) => part.trim());
                                if (ids.some((id) => !/^\d{1,3}$/.test(id) || Number(id) > 255)) {
                                    input.setCustomValidity("Enter comma-separated whole numbers from 0 to 255.");
                                    input.reportValidity();
                                    return;
                                }
                                input.setCustomValidity("");
                                onDetectionChange({ tagIds: ids.map(Number) });
                            }}
                        />
                    </SettingRow>
                    <div className={styles.familyNote}>
                        <span>Tag family</span>
                        <strong>{state?.vision.family ?? "Circle21h7"}</strong>
                    </div>
                </div>
            ) : (
                <WaitingForState />
            )}
        </Panel>
    );
}

export function DetectedTargetsPanel({ state, detectionSettings }: {
    state: DeviceState | null;
    detectionSettings: DetectionSettings | null;
}) {
    return (
        <Panel
            title="Detected targets"
            action={<span className={styles.targetCount}>{state?.vision.targets.length ?? 0} TARGETS</span>}
            className={sharedStyles.targetsPanel}
        >
            {state?.vision.targets.length ? (
                <div className={styles.tableWrap}>
                    <table className={styles.targetTable}>
                        <thead>
                        <tr>
                            <th>Tag ID</th><th>Yaw</th><th>Pitch</th><th>Area</th><th>Confidence</th>
                            {detectionSettings?.poseEstimation && <th>3D pose</th>}
                        </tr>
                        </thead>
                        <tbody>
                            {state.vision.targets.map((target, index) => (
                                <tr key={`${target.id}-${index}`}>
                                    <td>
                                        <span className={styles.tagId}>
                                            {detectionSettings?.poseEstimation
                                                ? `${target.id}:${target.discriminator ?? 0}`
                                                : `#${target.id}`}
                                        </span>
                                    </td>
                                    <td>{target.yaw.toFixed(1)}°</td>
                                    <td>{target.pitch.toFixed(1)}°</td>
                                    <td>{(target.area * 100).toFixed(2)}%</td>
                                    <td>{(target.confidence * 100).toFixed(0)}%</td>
                                    {detectionSettings?.poseEstimation && (
                                        <td className={styles.poseReadout}>{formatTargetPose(target.pose3d)}</td>
                                    )}
                                </tr>
                            ))}
                        </tbody>
                    </table>
                </div>
            ) : (
                <div className={sharedStyles.emptyTargets}>
                    <span className={styles.emptyTargetIcon}><Icon name="target" size={21} /></span>
                    <strong>{state ? "No targets detected" : "Waiting for device data"}</strong>
                </div>
            )}
            {state && (
                <div className={styles.robotPoseSection}>
                    <div className={styles.robotPoseHeading}>
                        <strong>Robot pose</strong>
                    </div>
                    {state.vision.robotPose ? (
                        <div className={styles.robotPoseValues}>
                            <Metric
                                label="Position"
                                value={`X ${state.vision.robotPose.x.toFixed(3)} m · Y ${state.vision.robotPose.y.toFixed(3)} m · Z ${state.vision.robotPose.z.toFixed(3)} m`}
                            />
                            <Metric
                                label="Rotation"
                                value={`Roll ${formatSystemMetric(state.vision.robotPose.roll * 180 / Math.PI, "°")} · Pitch ${formatSystemMetric(state.vision.robotPose.pitch * 180 / Math.PI, "°")} · Yaw ${formatSystemMetric(state.vision.robotPose.yaw * 180 / Math.PI, "°")}`}
                            />
                        </div>
                    ) : (
                        <p className={styles.robotPoseEmpty}>
                            —
                        </p>
                    )}
                </div>
            )}
        </Panel>
    );
}
