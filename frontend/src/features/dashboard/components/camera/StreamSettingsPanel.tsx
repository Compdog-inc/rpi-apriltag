"use client";

import { SettingRow } from "@/shared/components/SettingControls";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import {
    CameraSettings,
    getStreamFramerates,
    getStreamResolutions,
    StreamOrientation,
} from "@/core/state/slices/camera.slice";
import { useCallback } from "react";
import { useShallow } from "zustand/react/shallow";

export function StreamSettingsPanel() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            selectedCamera: state.selectedCamera,
            connected: state.isConnected(),
            updateCameraSettings: state.updateCameraSettings,
        })),
    );

    const streamOrientation = state.selectedCamera?.active
        ? state.selectedCamera.cameraSettings.streamOrientation
        : StreamOrientation.Normal;

    const disabled = !state.connected || !state.selectedCamera?.active;

    const set = useCallback(
        (patch: Partial<CameraSettings>) => {
            if (state.selectedCamera?.active) {
                state.updateCameraSettings(state.selectedCamera.id, patch);
            }
        },
        [state],
    );

    const setOrientationCallback = useCallback(
        (e: React.ChangeEvent<HTMLSelectElement>) => {
            set({ streamOrientation: Number(e.currentTarget.value) });
        },
        [set],
    );

    const setResolutionCallback = useCallback(
        (e: React.ChangeEvent<HTMLSelectElement>) => {
            set({ streamResolutionDivisor: Number(e.currentTarget.value) });
        },
        [set],
    );

    const setFramerateCallback = useCallback(
        (e: React.ChangeEvent<HTMLSelectElement>) => {
            set({ streamFramerate: Number(e.currentTarget.value) });
        },
        [set],
    );

    const streamResolutions = state.selectedCamera?.active
        ? getStreamResolutions(
              state.selectedCamera?.cameraSettings.currentMode?.width ?? 0,
              state.selectedCamera?.cameraSettings.currentMode?.height ?? 0,
          )
        : [];

    const streamFramerates = state.selectedCamera?.active
        ? getStreamFramerates(
              state.selectedCamera?.cameraSettings.currentMode?.framerate ?? 0,
          )
        : [];

    return (
        <>
            <SettingRow label="Stream orientation">
                <select
                    aria-label="Stream orientation"
                    value={streamOrientation}
                    disabled={disabled}
                    onChange={setOrientationCallback}
                >
                    <option value={0}>Normal</option>
                    <option value={1}>90° clockwise</option>
                    <option value={2}>180°</option>
                    <option value={3}>90° counterclockwise</option>
                </select>
            </SettingRow>
            <SettingRow label="Stream resolution">
                <select
                    aria-label="Stream resolution"
                    value={
                        state.selectedCamera?.active
                            ? (state.selectedCamera?.cameraSettings
                                  .streamResolutionDivisor ?? 1)
                            : 1
                    }
                    disabled={disabled}
                    onChange={setResolutionCallback}
                >
                    {streamResolutions.map((size) => (
                        <option key={size.divisor} value={size.divisor}>
                            {size.width} × {size.height}
                        </option>
                    ))}
                </select>
            </SettingRow>
            <SettingRow label="Stream framerate">
                <select
                    aria-label="Stream framerate"
                    value={
                        state.selectedCamera?.active
                            ? state.selectedCamera?.cameraSettings
                                  .streamFramerate ===
                              streamFramerates[streamFramerates.length - 1]
                                ? 0
                                : state.selectedCamera?.cameraSettings
                                      .streamFramerate
                            : 0
                    }
                    disabled={disabled}
                    onChange={setFramerateCallback}
                >
                    {streamFramerates.map((fps) => (
                        <option
                            key={fps}
                            value={
                                fps ===
                                streamFramerates[streamFramerates.length - 1]
                                    ? 0
                                    : fps
                            }
                        >
                            {fps} fps
                        </option>
                    ))}
                </select>
            </SettingRow>
        </>
    );
}
