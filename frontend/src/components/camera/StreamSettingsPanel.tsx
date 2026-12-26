"use client";

import { SettingRow } from "../shared/SettingControls";
import type { CameraSettings, StreamSettings } from "../../lib/device-protocol";

export function StreamSettingsPanel({
    settings,
    disabled,
    onChange,
}: {
    settings: CameraSettings;
    disabled: boolean;
    onChange: (patch: Partial<CameraSettings>) => void;
}) {
    const stream = settings.stream ?? {
        orientation: 0,
        resolutionDivisor: 1,
        fps: 0,
    };
    const set = (patch: Partial<StreamSettings>) =>
        onChange({ stream: { ...stream, ...patch } });
    const rates = settings.streamFrameRates ?? [];
    return (
        <>
            <SettingRow label="Stream orientation">
                <select
                    aria-label="Stream orientation"
                    value={stream.orientation}
                    disabled={disabled}
                    onChange={(event) =>
                        set({ orientation: Number(event.currentTarget.value) })
                    }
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
                    value={stream.resolutionDivisor}
                    disabled={disabled || !settings.streamResolutions?.length}
                    onChange={(event) =>
                        set({
                            resolutionDivisor: Number(
                                event.currentTarget.value,
                            ),
                        })
                    }
                >
                    {settings.streamResolutions?.map((size) => (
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
                        stream.fps === rates[rates.length - 1] ? 0 : stream.fps
                    }
                    disabled={disabled || !rates.length}
                    onChange={(event) =>
                        set({ fps: Number(event.currentTarget.value) })
                    }
                >
                    {rates.map((fps) => (
                        <option
                            key={fps}
                            value={fps === rates[rates.length - 1] ? 0 : fps}
                        >
                            {fps} fps
                        </option>
                    ))}
                </select>
            </SettingRow>
        </>
    );
}
