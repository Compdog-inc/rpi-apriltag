"use client";

import settingControlsStyles from "../shared/SettingControls.module.css";
import dashboardSettingsStyles from "../dashboard/DashboardSettings.module.css";
import { NumericInput, RangeSetting, SettingRow, Toggle } from "../shared/SettingControls";
import { Panel } from "../shared/Panel";
import { WaitingForState } from "../shared/WorkspaceStatus";
import { StreamSettingsPanel } from "./StreamSettingsPanel";
import type { CameraSettings, DeviceState, Pose3D } from "../../lib/device-protocol";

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
    const ranges = cameraSettings?.controlRanges;
    const backlight = ranges?.backlightCompensation;
    const backlightOptions = backlight
        ? Array.from({ length: Math.min(256, Math.floor((backlight.maximum - backlight.minimum) / backlight.step) + 1) },
            (_, index) => backlight.minimum + index * backlight.step)
        : [0, 1, 2];
    return (
        <Panel title="Camera input">
            {cameraSettings ? (
                <div className={dashboardSettingsStyles.settingsList}>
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
                        min={ranges?.exposure?.minimum ?? -13}
                        max={ranges?.exposure?.maximum ?? 0}
                        step={ranges?.exposure?.step ?? 1}
                        disabled={!cameraEnabled || cameraSettings.autoExposure}
                        onChange={(value) => onCameraChange({ exposure: value })}
                    />
                    <RangeSetting
                        label="Brightness"
                        value={cameraSettings.brightness}
                        min={ranges?.brightness?.minimum ?? -100}
                        max={ranges?.brightness?.maximum ?? 100}
                        step={ranges?.brightness?.step ?? 1}
                        disabled={!cameraEnabled}
                        onChange={(value) => onCameraChange({ brightness: value })}
                    />
                    <RangeSetting
                        label="Camera gain"
                        value={cameraSettings.gain}
                        min={ranges?.gain?.minimum ?? 0}
                        max={ranges?.gain?.maximum ?? 100}
                        step={ranges?.gain?.step ?? 1}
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
                            {backlightOptions.map((value) => <option key={value} value={value}>
                                {value === 0 ? "Off" : value === 1 ? "Low" : value === 2 ? "High" : value}
                            </option>)}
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
                    <StreamSettingsPanel settings={cameraSettings} disabled={!cameraEnabled} onChange={onCameraChange} />
                    <div className={dashboardSettingsStyles.transformSettings}>
                        <div className={dashboardSettingsStyles.transformHeading}>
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
                            <div className={dashboardSettingsStyles.transformRow} key={index}>
                                {row.map(({ key, short, label, value, angle }) => (
                                    <label className={dashboardSettingsStyles.transformField} key={key}>
                                        <span>{short}</span>
                                        <div className={settingControlsStyles.settingControl}>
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
