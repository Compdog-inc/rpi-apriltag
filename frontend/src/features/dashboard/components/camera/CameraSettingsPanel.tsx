"use client";

import settingControlsStyles from "@/shared/components/SettingControls.module.css";
import dashboardSettingsStyles from "../dashboard/DashboardSettings.module.css";
import {
    NumericInput,
    RangeSetting,
    SettingRow,
    Toggle,
} from "@/shared/components/SettingControls";
import { Panel } from "@/shared/components/Panel";
import { WaitingForState } from "@/shared/components/WorkspaceStatus";
import { StreamSettingsPanel } from "./StreamSettingsPanel";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";

export function CameraSettingsPanel() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            selectedCamera: state.selectedCamera,
            connected: state.isConnected(),
            updateCameraSettings: state.updateCameraSettings,
            setRobotToCamera: state.setRobotToCamera,
        })),
    );

    const ranges = state.selectedCamera?.active
        ? state.selectedCamera.controlRanges
        : undefined;
    const cameraSettings = state.selectedCamera?.active
        ? state.selectedCamera.cameraSettings
        : undefined;
    const currentMode = cameraSettings?.currentMode;
    const currentModeIndex = currentMode
        ? cameraSettings?.supportedModes.findIndex(
              (mode) =>
                  mode.width === currentMode.width &&
                  mode.height === currentMode.height &&
                  mode.framerate === currentMode.framerate &&
                  mode.format === currentMode.format,
          ) ?? -1
        : -1;

    const backlightOptions = ranges?.backlightCompensation
        ? Array.from(
              {
                  length: Math.min(
                      256,
                      Math.floor(
                          (ranges?.backlightCompensation.maximum -
                              ranges?.backlightCompensation.minimum) /
                              ranges?.backlightCompensation.step,
                      ) + 1,
                  ),
              },
              (_, index) =>
                  ranges?.backlightCompensation
                      ? ranges?.backlightCompensation.minimum +
                        index * ranges?.backlightCompensation.step
                      : 0,
          )
        : [0, 1, 2];

    return (
        <Panel title="Camera input">
            {state.selectedCamera?.active &&
            state.selectedCamera.cameraSettings ? (
                <div className={dashboardSettingsStyles.settingsList}>
                    <SettingRow label="Auto exposure">
                        <Toggle
                            label="Auto exposure"
                            checked={
                                state.selectedCamera.cameraSettings.autoExposure
                            }
                            disabled={
                                !state.connected ||
                                !state.selectedCamera.active
                            }
                            onChange={(value) =>
                                state.selectedCamera?.active &&
                                state.updateCameraSettings(
                                    state.selectedCamera.id,
                                    {
                                        autoExposure: value,
                                    },
                                )
                            }
                        />
                    </SettingRow>
                    <RangeSetting
                        label="Exposure"
                        value={state.selectedCamera.cameraSettings.exposure}
                        min={ranges?.exposure?.minimum ?? -13}
                        max={ranges?.exposure?.maximum ?? 0}
                        step={ranges?.exposure?.step ?? 1}
                        disabled={
                            !state.connected ||
                            !state.selectedCamera.active ||
                            state.selectedCamera.cameraSettings.autoExposure
                        }
                        onChange={(value) =>
                            state.selectedCamera?.active &&
                            state.updateCameraSettings(
                                state.selectedCamera.id,
                                { exposure: value },
                            )
                        }
                    />
                    <RangeSetting
                        label="Brightness"
                        value={state.selectedCamera.cameraSettings.brightness}
                        min={ranges?.brightness?.minimum ?? -100}
                        max={ranges?.brightness?.maximum ?? 100}
                        step={ranges?.brightness?.step ?? 1}
                        disabled={
                            !state.connected || !state.selectedCamera.active
                        }
                        onChange={(value) =>
                            state.selectedCamera?.active &&
                            state.updateCameraSettings(
                                state.selectedCamera.id,
                                { brightness: value },
                            )
                        }
                    />
                    <RangeSetting
                        label="Camera gain"
                        value={state.selectedCamera.cameraSettings.gain}
                        min={ranges?.gain?.minimum ?? 0}
                        max={ranges?.gain?.maximum ?? 100}
                        step={ranges?.gain?.step ?? 1}
                        disabled={
                            !state.connected || !state.selectedCamera.active
                        }
                        onChange={(value) =>
                            state.selectedCamera?.active &&
                            state.updateCameraSettings(
                                state.selectedCamera.id,
                                { gain: value },
                            )
                        }
                    />
                    <RangeSetting
                        label="Contrast"
                        value={state.selectedCamera.cameraSettings.contrast}
                        min={0}
                        max={7}
                        step={0.1}
                        disabled={!state.connected || !state.selectedCamera.active}
                        format={(value) => value.toFixed(1)}
                        onChange={(value) => state.selectedCamera?.active &&
                            state.updateCameraSettings(state.selectedCamera.id, { contrast: value })}
                    />
                    <SettingRow label="Backlight compensation">
                        <select
                            aria-label="Backlight compensation"
                            value={
                                state.selectedCamera.cameraSettings
                                    .backlightCompensation
                            }
                            disabled={
                                !state.connected ||
                                !state.selectedCamera.active
                            }
                            onChange={(event) =>
                                state.selectedCamera?.active &&
                                state.updateCameraSettings(
                                    state.selectedCamera.id,
                                    {
                                        backlightCompensation: Number(
                                            event.currentTarget.value,
                                        ),
                                    },
                                )
                            }
                        >
                            {backlightOptions.map((value) => (
                                <option key={value} value={value}>
                                    {value === 0
                                        ? "Off"
                                        : value === 1
                                          ? "Low"
                                          : value === 2
                                            ? "High"
                                            : value}
                                </option>
                            ))}
                        </select>
                    </SettingRow>
                    <SettingRow label="Capture mode">
                        <select
                            aria-label="Capture mode"
                            value={Math.max(0, currentModeIndex)}
                            disabled={
                                !state.connected ||
                                !state.selectedCamera.active
                            }
                            onChange={(event) =>
                                state.selectedCamera?.active &&
                                state.updateCameraSettings(
                                    state.selectedCamera.id,
                                    {
                                        currentMode:
                                            state.selectedCamera.cameraSettings
                                                .supportedModes[
                                                Number(
                                                    event.currentTarget.value,
                                                )
                                            ],
                                    },
                                )
                            }
                        >
                            {state.selectedCamera.cameraSettings.supportedModes.map(
                                (mode, index) => (
                                    <option
                                        key={`${mode.width}-${mode.height}-${mode.framerate}-${index}`}
                                        value={index}
                                    >
                                        {mode.width} × {mode.height} /{" "}
                                        {mode.framerate} fps / {mode.format}
                                    </option>
                                ),
                            )}
                        </select>
                    </SettingRow>
                    <StreamSettingsPanel />
                    <div>
                        <div
                            className={dashboardSettingsStyles.transformHeading}
                        >
                            <strong>Robot to camera</strong>
                        </div>
                        {(
                            [
                                [
                                    {
                                        key: "x",
                                        short: "X (m)",
                                        label: "X position (m)",
                                        value: state.selectedCamera
                                            .robotToCamera.x,
                                        angle: false,
                                    },
                                    {
                                        key: "y",
                                        short: "Y (m)",
                                        label: "Y position (m)",
                                        value: state.selectedCamera
                                            .robotToCamera.y,
                                        angle: false,
                                    },
                                    {
                                        key: "z",
                                        short: "Z (m)",
                                        label: "Z position (m)",
                                        value: state.selectedCamera
                                            .robotToCamera.z,
                                        angle: false,
                                    },
                                ],
                                [
                                    {
                                        key: "yaw",
                                        short: "Yaw (deg)",
                                        label: "Yaw (°)",
                                        value:
                                            state.selectedCamera.robotToCamera
                                                .yaw *
                                            (180 / Math.PI),
                                        angle: true,
                                    },
                                    {
                                        key: "pitch",
                                        short: "Pitch (deg)",
                                        label: "Pitch (°)",
                                        value:
                                            state.selectedCamera.robotToCamera
                                                .pitch *
                                            (180 / Math.PI),
                                        angle: true,
                                    },
                                    {
                                        key: "roll",
                                        short: "Roll (deg)",
                                        label: "Roll (°)",
                                        value:
                                            state.selectedCamera.robotToCamera
                                                .roll *
                                            (180 / Math.PI),
                                        angle: true,
                                    },
                                ],
                            ] as const
                        ).map((row, index) => (
                            <div
                                className={dashboardSettingsStyles.transformRow}
                                key={index}
                            >
                                {row.map(
                                    ({ key, short, label, value, angle }) => (
                                        <label
                                            className={
                                                dashboardSettingsStyles.transformField
                                            }
                                            key={key}
                                        >
                                            <span>{short}</span>
                                            <div
                                                className={
                                                    settingControlsStyles.settingControl
                                                }
                                            >
                                                <NumericInput
                                                    label={label}
                                                    step={angle ? 1 : 0.01}
                                                    value={
                                                        Number.isFinite(value)
                                                            ? Number(
                                                                  value.toFixed(
                                                                      angle
                                                                          ? 2
                                                                          : 3,
                                                                  ),
                                                              )
                                                            : 0
                                                    }
                                                    disabled={
                                                        !state.connected ||
                                                        !state.selectedCamera
                                                            ?.active
                                                    }
                                                    onChange={(next) =>
                                                        state.selectedCamera
                                                            ?.active &&
                                                        state.setRobotToCamera(
                                                            state.selectedCamera
                                                                .id,
                                                            {
                                                                ...state
                                                                    .selectedCamera
                                                                    .robotToCamera,
                                                                [key]: angle
                                                                    ? (next *
                                                                          Math.PI) /
                                                                      180
                                                                    : next,
                                                            },
                                                        )
                                                    }
                                                />
                                            </div>
                                        </label>
                                    ),
                                )}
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
