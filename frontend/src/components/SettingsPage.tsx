"use client";

import { useEffect, useRef, useState } from "react";
import sharedStyles from "../app/page.module.css";
import styles from "./SettingsPage.module.css";
import { formatSystemMetric, formatUptime, Icon, identityTransform, Metric, Panel, WaitingForState } from "./WorkspaceUI";
import { isSettingsExport } from "../lib/device-protocol";
import type { ClientRequest, DeviceState, SettingsExport } from "../lib/device-protocol";

const metricHistoryLength = 60;

function MetricHistoryGraph({
    label,
    value,
    sampleTimestamp,
    maximum,
    color,
}: {
    label: string;
    value: number | null | undefined;
    sampleTimestamp: number | null;
    maximum?: number;
    color: string;
}) {
    const [history, setHistory] = useState<(number | null)[]>(() =>
        Array.from({ length: metricHistoryLength }, () => null),
    );
    const latestSample = useRef({
        timestamp: sampleTimestamp,
        value: value != null && Number.isFinite(value) ? value : null,
    });
    const lastSampledTimestamp = useRef<number | null>(null);

    useEffect(() => {
        latestSample.current = {
            timestamp: sampleTimestamp,
            value: value != null && Number.isFinite(value) ? value : null,
        };
    }, [sampleTimestamp, value]);

    useEffect(() => {
        const appendNewSample = () => {
            const sample = latestSample.current;
            if (
                sample.timestamp === null ||
                sample.timestamp === lastSampledTimestamp.current
            ) {
                return;
            }
            lastSampledTimestamp.current = sample.timestamp;
            setHistory((previous) => [...previous.slice(1), sample.value]);
        };

        appendNewSample();
        const timer = setInterval(appendNewSample, 1000);
        return () => clearInterval(timer);
    }, []);

    const networkMaximum = Math.max(
        1,
        ...history.filter((sample): sample is number => sample !== null),
    );
    const visibleMaximum = maximum ?? networkMaximum * 1.1;
    const graphWidth = 600;
    const graphHeight = 48;
    const topInset = 4;
    const bottomInset = 4;
    const graphPath = history.reduce(
        (path, sample, index) => {
            if (sample === null) return { path: path.path, drawing: false };
            const x = 4 + (index / (metricHistoryLength - 1)) * (graphWidth - 8);
            const y = graphHeight - bottomInset -
                (Math.min(Math.max(sample, 0), visibleMaximum) / visibleMaximum) *
                    (graphHeight - topInset - bottomInset);
            return {
                path: `${path.path}${path.drawing ? "L" : "M"}${x.toFixed(2)},${y.toFixed(2)} `,
                drawing: true,
            };
        },
        { path: "", drawing: false },
    ).path;
    const latestHistorySample = history.at(-1);
    const latestY = latestHistorySample == null
        ? null
        : graphHeight - bottomInset -
          (Math.min(Math.max(latestHistorySample, 0), visibleMaximum) / visibleMaximum) *
              (graphHeight - topInset - bottomInset);

    return (
        <svg
            className={styles.systemMetricGraph}
            viewBox={`0 0 ${graphWidth} ${graphHeight}`}
            preserveAspectRatio="none"
            role="img"
            aria-label={`${label} over the last 60 seconds`}
        >
            <title>{label} history, rolling 60-second window</title>
            {[0.25, 0.5, 0.75].map((fraction) => {
                const y = graphHeight - bottomInset -
                    fraction * (graphHeight - topInset - bottomInset);
                return (
                    <line
                        key={fraction}
                        x1="0"
                        x2={graphWidth}
                        y1={y}
                        y2={y}
                        className={styles.systemMetricGridline}
                    />
                );
            })}
            <path
                d={graphPath}
                fill="none"
                stroke={color}
                strokeWidth="2.2"
                strokeLinecap="round"
                strokeLinejoin="round"
                vectorEffect="non-scaling-stroke"
            />
            {latestY !== null && (
                <circle
                    cx={graphWidth - 4}
                    cy={latestY}
                    r="3"
                    fill={color}
                    className={styles.systemMetricCurrentPoint}
                />
            )}
        </svg>
    );
}

export default function SettingsPage({
    state,
    sampleTimestamp,
    sendCommand,
}: {
    state: DeviceState | null;
    sampleTimestamp: number | null;
    sendCommand: (message: ClientRequest) => Promise<boolean>;
}) {
    const importInput = useRef<HTMLInputElement>(null);
    const [actionMessage, setActionMessage] = useState<string | null>(null);
    const [actionError, setActionError] = useState<string | null>(null);
    const [actionBusy, setActionBusy] = useState(false);
    const systemMetrics = state?.systemMetrics;
    const metrics = [
        {
            label: "CPU usage",
            value: formatSystemMetric(systemMetrics?.cpuUsagePercent, "%"),
            current: systemMetrics?.cpuUsagePercent,
            maximum: 100,
            color: "#ff6b73",
        },
        {
            label: "Memory usage",
            value: formatSystemMetric(systemMetrics?.memoryUsagePercent, "%"),
            current: systemMetrics?.memoryUsagePercent,
            maximum: 100,
            color: "#db5969",
        },
        {
            label: "CPU temperature",
            value: formatSystemMetric(systemMetrics?.cpuTemperatureCelsius, "°C"),
            current: systemMetrics?.cpuTemperatureCelsius,
            maximum: 100,
            color: "#ff9495",
        },
        {
            label: "Network usage",
            value: formatSystemMetric(systemMetrics?.networkUsageMbps, " Mb/s"),
            current: systemMetrics?.networkUsageMbps,
            color: "#c54455",
        },
    ];

    const exportSettings = () => {
        if (!state) return;
        const document: SettingsExport = {
            version: 1,
            cameras: state.cameras
                .filter(({ camera }) => camera.active || camera.configured === true)
                .map(({ camera, vision }) => ({
                device: { id: camera.id, name: camera.name },
                physicalId: camera.physicalId,
                displayName: camera.displayName ?? null,
                active: camera.active,
                settings: {
                    ...camera.settings,
                    robotToCamera: camera.settings.robotToCamera ?? identityTransform,
                },
                detection: vision.settings,
                })),
        };
        const blob = new Blob([JSON.stringify(document, null, 2)], {
            type: "application/json",
        });
        const url = URL.createObjectURL(blob);
        const anchor = window.document.createElement("a");
        anchor.href = url;
        anchor.download = "goatvision-settings.json";
        anchor.click();
        window.setTimeout(() => URL.revokeObjectURL(url), 0);
        setActionError(null);
        setActionMessage("Settings exported.");
    };

    const importSettings = async (file: File | undefined) => {
        if (!file) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const parsed: unknown = JSON.parse(await file.text());
            if (!isSettingsExport(parsed)) {
                throw new Error("This file is not a valid Goat Vision settings export.");
            }
            const accepted = await sendCommand({ type: "importSettings", settings: parsed });
            if (!accepted) {
                throw new Error("The device did not confirm the settings import.");
            }
            setActionMessage("Settings imported.");
        } catch (error) {
            setActionError(
                error instanceof Error ? error.message : "Unable to import settings.",
            );
        } finally {
            setActionBusy(false);
            if (importInput.current) importInput.current.value = "";
        }
    };

    const runDeviceAction = async (type: "restartSoftware" | "rebootDevice") => {
        const action = type === "restartSoftware" ? "restart the software" : "reboot the device";
        if (!window.confirm(`Are you sure you want to ${action}?`)) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const accepted = await sendCommand({ type });
            if (!accepted) {
                throw new Error(`The device did not confirm the request to ${action}.`);
            }
            setActionMessage(type === "restartSoftware" ? "Software restart requested." : "Device reboot requested.");
        } catch (error) {
            setActionError(
                error instanceof Error ? error.message : `Unable to ${action}.`,
            );
        } finally {
            setActionBusy(false);
        }
    };

    const supportsDeviceReboot =
        state?.device.platform.toLowerCase().includes("orange pi") ?? false;

    return (
        <div className={sharedStyles.settingsPageGrid}>
            <Panel title="Device Control">
                {state ? (
                    <div className={sharedStyles.deviceInfoList}>
                        <Metric label="Version" value={state.device.version || "Unknown"} />
                        <Metric label="Image version" value={state.device.imageVersion || "Unavailable"} />
                        <Metric label="Hardware model" value={state.device.hardwareModel || "Unavailable"} />
                        <Metric label="Platform" value={state.device.platform || "Unknown"} />
                        <Metric label="GPU acceleration" value={state.device.gpuAcceleration || "Unavailable"} />
                        <Metric label="IP address" value={state.device.ipAddress || "Unavailable"} />
                        <Metric label="Uptime" value={formatUptime(state.device.uptimeSeconds)} />
                        <Metric
                            label="Disk usage"
                            value={
                                state.device.diskUsagePercent == null
                                    ? "Unavailable"
                                    : `${state.device.diskUsagePercent.toFixed(1)}% used`
                            }
                        />
                    </div>
                ) : <WaitingForState />}
            </Panel>

            <Panel title="Device Metrics">
                {state ? (
                    <>
                        <div className={styles.systemMetricList}>
                            {metrics.map((metric) => (
                                <div className={styles.systemMetric} key={metric.label}>
                                    <div className={styles.systemMetricHeading}>
                                        <span>{metric.label}</span>
                                        <strong>{metric.value}</strong>
                                    </div>
                                    <div className={styles.systemMetricChart}>
                                        <MetricHistoryGraph
                                            label={metric.label}
                                            value={metric.current}
                                            sampleTimestamp={sampleTimestamp}
                                            maximum={metric.maximum}
                                            color={metric.color}
                                        />
                                        <div className={styles.systemMetricTimeAxis}>
                                            <span>60s ago</span>
                                            <span>now</span>
                                        </div>
                                    </div>
                                </div>
                            ))}
                        </div>
                        <p className={styles.telemetryNote}>
                            Rolling 60-second history · samples update once per second. Some sensors may not be available on this platform.
                        </p>
                    </>
                ) : <WaitingForState />}
            </Panel>
            <Panel title="Control connection" className={sharedStyles.fullWidth}>
                <div className={sharedStyles.networkInfo}>
                    <div className={styles.networkIcon}><Icon name="link" size={20} /></div>
                    <div><strong>Device control channel</strong><span>Device state and settings are exchanged over the persistent WebSocket connection.</span></div>
                    <code>/ws · port 5800</code>
                </div>
            </Panel>
            <Panel title="Device actions" className={sharedStyles.fullWidth}>
                <input
                    ref={importInput}
                    className={styles.hiddenFileInput}
                    type="file"
                    accept="application/json,.json"
                    aria-label="Select settings file to import"
                    onChange={(event) => {
                        void importSettings(event.currentTarget.files?.[0]);
                    }}
                />
                <div className={styles.maintenanceActions}>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={() => importInput.current?.click()}
                    >
                        Import settings
                    </button>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={exportSettings}
                    >
                        Export settings
                    </button>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={() => void runDeviceAction("restartSoftware")}
                    >
                        Restart software
                    </button>
                    {supportsDeviceReboot && (
                        <button
                            className={`${styles.maintenanceButton} ${styles.maintenanceDanger}`}
                            type="button"
                            disabled={actionBusy}
                            onClick={() => void runDeviceAction("rebootDevice")}
                        >
                            Reboot device
                        </button>
                    )}
                </div>
                {(actionMessage || actionError) && (
                    <p
                        className={actionError ? styles.maintenanceError : styles.maintenanceStatus}
                        role={actionError ? "alert" : "status"}
                    >
                        {actionError ?? actionMessage}
                    </p>
                )}
            </Panel>
        </div>
    );
}
