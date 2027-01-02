"use client";

import { useEffect, useRef, useState } from "react";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";
import { ConnectionStatus } from "@/core/state/slices/connection.slice";
import pageLayoutStyles from "@/shared/components/PageLayout.module.css";
import metricStyles from "@/shared/components/Metric.module.css";
import styles from "./SettingsPage.module.css";
import { MetricHistoryGraph } from "./MetricHistoryGraph";
import { formatSystemMetric, formatUptime } from "@/shared/utils/workspace";
import { Metric, WaitingForState } from "@/shared/components/WorkspaceStatus";
import { Panel } from "@/shared/components/Panel";
import { SettingRow, Toggle } from "@/shared/components/SettingControls";
import { useLogTransfer, downloadLogLines } from "@/features/logs/logs.hooks";
import { LogViewer } from "@/features/logs/components/LogViewer";
import { ExternalPoseMode } from "@/core/state/slices/deviceStatus.slice";
import { ProfilingChart } from "./ProfilingChart";

function poseModeName(mode: ExternalPoseMode) {
    return mode === ExternalPoseMode.ExternalOnly
        ? "EXTERNAL_ONLY"
        : mode === ExternalPoseMode.Filtered
          ? "FILTERED"
          : mode === ExternalPoseMode.InternalOnly
            ? "INTERNAL_ONLY"
            : String(mode);
}

export default function SettingsPage() {
    const {
        state,
        connected,
        sampleTimestamp,
        keepRadioEnabled,
        setKeepRadioEnabled,
        restartSoftware,
        rebootDevice,
        factoryReset,
        requestSettingsExport,
        requestSettingsImport,
        setRobotSerialPort,
        robotSettings,
        robotSerialPort,
        availableRobotSerialPorts,
        fieldLayout,
        availableFieldLayouts,
        setFieldLayout,
        replayMemoryLimit,
        setReplayMemoryLimit,
    } = useWorkspaceStore(
        useShallow((store) => {
            return {
                state: store.deviceInfo?.name ? store.deviceInfo : null,
                connected:
                    store.connectionStatus === ConnectionStatus.Connected,
                sampleTimestamp: store.lastMessageTime || null,
                keepRadioEnabled: store.keepRadioEnabled,
                robotSerialPort: store.robotSerialPort,
                availableRobotSerialPorts: store.availableRobotSerialPorts,
                fieldLayout: store.fieldLayout,
                availableFieldLayouts: store.availableFieldLayouts,
                setFieldLayout: store.setFieldLayout,
                replayMemoryLimit: store.replayMemoryLimit,
                setReplayMemoryLimit: store.setReplayMemoryLimit,
                setKeepRadioEnabled: store.setKeepRadioEnabled,
                restartSoftware: store.restartSoftware,
                rebootDevice: store.rebootDevice,
                factoryReset: store.factoryReset,
                requestSettingsExport: store.requestSettingsExport,
                requestSettingsImport: store.requestSettingsImport,
                setRobotSerialPort: store.setRobotSerialPort,
                robotSettings: store.robotConnection,
            };
        }),
    );
    const systemMetrics = useWorkspaceStore((store) => store.deviceMetrics);
    const robotTime = robotSettings.robotTimeSeconds;
    const importInput = useRef<HTMLInputElement>(null);
    const [actionMessage, setActionMessage] = useState<string | null>(null);
    const [actionError, setActionError] = useState<string | null>(null);
    const [actionBusy, setActionBusy] = useState(false);
    const [robotMessage, setRobotMessage] = useState<string | null>(null);
    const [robotError, setRobotError] = useState(false);
    const [robotBusy, setRobotBusy] = useState(false);
    const [viewLogs, setViewLogs] = useState(false);
    const [downloadProgress, setDownloadProgress] = useState(false);
    const logs = useLogTransfer();
    const startLogs = logs.start;
    const previousConnection = useRef(connected);
    useEffect(() => {
        if (connected && !previousConnection.current && viewLogs)
            startLogs(true);
        previousConnection.current = connected;
    }, [connected, viewLogs, startLogs]);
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
            value: formatSystemMetric(
                systemMetrics?.cpuTemperatureCelsius,
                "°C",
            ),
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

    const exportSettings = async () => {
        if (!state) return;
        const data = await requestSettingsExport();
        if (!data) {
            setActionError("Unable to export settings.");
            return;
        }
        const archive = new Blob([new Uint8Array(data)], {
            type: "application/zip",
        });
        const url = URL.createObjectURL(archive);
        const anchor = window.document.createElement("a");
        anchor.href = url;
        anchor.download = "goatvision-settings.zip";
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
            if (file.size > 1024 * 1024)
                throw new Error("Settings archive is too large.");
            const accepted = await requestSettingsImport(
                new Uint8Array(await file.arrayBuffer()),
            );
            if (!accepted) {
                throw new Error(
                    "The device did not confirm the settings import.",
                );
            }
            setActionMessage("Settings imported.");
        } catch (error) {
            setActionError(
                error instanceof Error
                    ? error.message
                    : "Unable to import settings.",
            );
        } finally {
            setActionBusy(false);
            if (importInput.current) importInput.current.value = "";
        }
    };

    const runDeviceAction = async (
        type: "restartSoftware" | "rebootDevice" | "factoryReset",
    ) => {
        const action =
            type === "restartSoftware"
                ? "restart the software"
                : type === "rebootDevice"
                  ? "reboot the device"
                  : "factory reset all settings";
        if (!window.confirm(`Are you sure you want to ${action}?`)) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const accepted = await (
                type === "restartSoftware"
                    ? restartSoftware
                    : type === "rebootDevice"
                      ? rebootDevice
                      : factoryReset
            )();
            if (!accepted) {
                throw new Error(
                    `The device did not confirm the request to ${action}.`,
                );
            }
            setActionMessage(
                type === "restartSoftware"
                    ? "Software restart requested."
                    : type === "rebootDevice"
                      ? "Device reboot requested."
                      : "Factory reset completed.",
            );
        } catch (error) {
            setActionError(
                error instanceof Error ? error.message : `Unable to ${action}.`,
            );
        } finally {
            setActionBusy(false);
        }
    };

    const supportsDeviceReboot =
        state?.platform.toLowerCase().includes("orange pi") ?? false;

    const changeRobotPort = (port: string) => {
        setRobotBusy(true);
        setRobotMessage(null);
        setRobotError(false);
        void setRobotSerialPort(port)
            .then((ok) => {
                setRobotError(!ok);
                setRobotMessage(
                    ok ? "Serial port saved." : "Unable to save serial port.",
                );
            })
            .catch((error: unknown) => {
                setRobotError(true);
                setRobotMessage(
                    error instanceof Error
                        ? error.message
                        : "Unable to save serial port.",
                );
            })
            .finally(() => setRobotBusy(false));
    };

    const downloadLogs = () => {
        setDownloadProgress(true);
        logs.start(false, downloadLogLines);
    };

    return (
        <div className={pageLayoutStyles.settingsPageGrid}>
            <Panel title="Device Control">
                {state ? (
                    <>
                        <div className={metricStyles.deviceInfoList}>
                            <Metric
                                label="Version"
                                value={state.version || "Unknown"}
                            />
                            <Metric
                                label="Image version"
                                value={state.imageVersion || "Unavailable"}
                            />
                            <Metric
                                label="Hardware model"
                                value={state.hardwareModel || "Unavailable"}
                            />
                            <Metric
                                label="Platform"
                                value={state.platform || "Unknown"}
                            />
                            <Metric
                                label="GPU acceleration"
                                value={
                                    typeof state.gpuAcceleration === "boolean"
                                        ? state.gpuAcceleration
                                            ? "Enabled"
                                            : "Disabled"
                                        : state.gpuAcceleration || "Unavailable"
                                }
                            />
                            <Metric
                                label="IP address"
                                value={state.ipAddress || "Unavailable"}
                            />
                            <Metric
                                label="Uptime"
                                value={formatUptime(state.uptimeSeconds)}
                            />
                            <Metric
                                label="Disk usage"
                                value={
                                    state.diskUsagePercent == null
                                        ? "Unavailable"
                                        : `${state.diskUsagePercent.toFixed(1)}% used`
                                }
                            />
                            <input
                                ref={importInput}
                                className={styles.hiddenFileInput}
                                type="file"
                                accept="application/zip,.zip"
                                aria-label="Select settings ZIP to import"
                                onChange={(event) => {
                                    void importSettings(
                                        event.currentTarget.files?.[0],
                                    );
                                }}
                            />
                            <div className={styles.maintenanceActions}>
                                <button
                                    className={styles.maintenanceButton}
                                    type="button"
                                    disabled={!state}
                                    onClick={() => {
                                        setViewLogs(true);
                                        setDownloadProgress(false);
                                        logs.start(true);
                                    }}
                                >
                                    View Logs
                                </button>
                                <button
                                    className={`${styles.maintenanceButton} ${styles.downloadButton} ${downloadProgress && logs.running ? styles.downloading : ""}`}
                                    type="button"
                                    disabled={!state || logs.running}
                                    aria-busy={downloadProgress && logs.running}
                                    onClick={downloadLogs}
                                >
                                    Download Logs
                                    {downloadProgress && logs.running && (
                                        <span
                                            className={styles.downloadProgress}
                                            role="progressbar"
                                            aria-label="Log download progress"
                                            aria-valuemin={0}
                                            aria-valuemax={
                                                logs.progress.total || undefined
                                            }
                                            aria-valuenow={
                                                logs.progress.total
                                                    ? logs.progress.pages
                                                    : undefined
                                            }
                                            aria-valuetext={
                                                logs.progress.total
                                                    ? `${logs.progress.pages} of ${logs.progress.total} pages`
                                                    : "Loading log pages"
                                            }
                                        >
                                            <span
                                                className={
                                                    logs.progress.total
                                                        ? styles.downloadProgressValue
                                                        : styles.downloadProgressIndeterminate
                                                }
                                                style={
                                                    logs.progress.total
                                                        ? {
                                                              width: `${(logs.progress.pages / logs.progress.total) * 100}%`,
                                                          }
                                                        : undefined
                                                }
                                            />
                                        </span>
                                    )}
                                </button>
                                <button
                                    className={styles.maintenanceButton}
                                    type="button"
                                    disabled={!state || actionBusy}
                                    onClick={() => importInput.current?.click()}
                                >
                                    Import Settings
                                </button>
                                <button
                                    className={styles.maintenanceButton}
                                    type="button"
                                    disabled={!state || actionBusy}
                                    onClick={() => void exportSettings()}
                                >
                                    Export Settings
                                </button>
                                <button
                                    className={styles.maintenanceButton}
                                    type="button"
                                    disabled={!state || actionBusy}
                                    onClick={() =>
                                        void runDeviceAction("restartSoftware")
                                    }
                                >
                                    Restart Software
                                </button>
                                <button
                                    className={`${styles.maintenanceButton} ${styles.maintenanceDanger}`}
                                    type="button"
                                    disabled={
                                        !state ||
                                        actionBusy ||
                                        !supportsDeviceReboot
                                    }
                                    onClick={() =>
                                        void runDeviceAction("rebootDevice")
                                    }
                                >
                                    Reboot Device
                                </button>
                                <button
                                    className={`${styles.maintenanceButton} ${styles.maintenanceDanger} ${styles.fullButton}`}
                                    type="button"
                                    disabled={!state || actionBusy}
                                    onClick={() =>
                                        void runDeviceAction("factoryReset")
                                    }
                                >
                                    Factory Reset
                                </button>
                                {(actionMessage ||
                                    actionError ||
                                    (downloadProgress && logs.error)) && (
                                    <p
                                        className={
                                            actionError ||
                                            (downloadProgress && logs.error)
                                                ? styles.maintenanceError
                                                : styles.maintenanceStatus
                                        }
                                        role={
                                            actionError ||
                                            (downloadProgress && logs.error)
                                                ? "alert"
                                                : "status"
                                        }
                                    >
                                        {actionError ??
                                            (downloadProgress
                                                ? logs.error
                                                : null) ??
                                            actionMessage}
                                    </p>
                                )}
                            </div>
                        </div>
                    </>
                ) : (
                    <WaitingForState />
                )}
            </Panel>

            <Panel title="Device Metrics">
                {state ? (
                    <>
                        <div className={styles.systemMetricList}>
                            {metrics.map((metric) => (
                                <div
                                    className={styles.systemMetric}
                                    key={metric.label}
                                >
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
                                        <div
                                            className={
                                                styles.systemMetricTimeAxis
                                            }
                                        >
                                            <span>60s ago</span>
                                            <span>now</span>
                                        </div>
                                    </div>
                                </div>
                            ))}
                        </div>
                        <ProfilingChart profiling={systemMetrics.profiling} />
                        <div className={styles.heading}>Robot connection</div>
                        <div className={metricStyles.deviceInfoList}>
                            <Metric
                                label="Status"
                                value={
                                    robotSettings.connected
                                        ? "Connected"
                                        : "Disconnected"
                                }
                            />
                            <Metric
                                label="Robot time"
                                value={
                                    robotTime == null
                                        ? "Unavailable"
                                        : `${robotTime.toFixed(3)} s`
                                }
                            />
                            <Metric
                                label="Robot pose"
                                value={
                                    robotSettings.poseRecent
                                        ? "Receiving"
                                        : "Unavailable"
                                }
                            />
                            <Metric
                                label="External pose mode"
                                value={
                                    poseModeName(
                                        robotSettings.externalPoseMode,
                                    ) ?? "Unavailable"
                                }
                            />
                        </div>
                    </>
                ) : (
                    <WaitingForState />
                )}
            </Panel>
            <Panel
                title="Global Settings"
                className={pageLayoutStyles.fullWidth}
            >
                {state ? (
                    <div className={styles.settingsList}>
                        <SettingRow label="Replay memory per camera" description="Maximum buffered replay memory per active camera (MB).">
                            <input aria-label="Replay memory per camera" type="number" min={1} max={4096} value={replayMemoryLimit} disabled={!connected}
                                onChange={(event) => { const value = event.currentTarget.valueAsNumber; if (Number.isFinite(value) && value >= 1 && value <= 4096) void setReplayMemoryLimit(value); }} />
                        </SettingRow>
                        <SettingRow label="Field layout" description="Select the field used for tag locations and robot pose.">
                            <select aria-label="Field layout" value={fieldLayout.name} disabled={!connected}
                                onChange={(event) => void setFieldLayout(event.currentTarget.value)}>
                                {!fieldLayout.name && <option value="">Select a field layout</option>}
                                {availableFieldLayouts.map((name) => <option key={name} value={name}>{name}</option>)}
                            </select>
                        </SettingRow>
                        <SettingRow
                            label="Keep radio enabled"
                            description="Overrides the GPIO kill switch. Make sure to disable before competition."
                        >
                            <Toggle
                                label="Keep radio enabled"
                                checked={keepRadioEnabled ?? true}
                                disabled={!connected}
                                onChange={(value) => {
                                    void setKeepRadioEnabled(value);
                                }}
                            />
                        </SettingRow>
                        <SettingRow
                            label="Robot serial port"
                            description="Choose which serial port to use for robot connection."
                        >
                            <select
                                aria-label="Robot serial port"
                                value={robotSerialPort}
                                disabled={!connected || robotBusy}
                                onChange={(event) =>
                                    changeRobotPort(event.currentTarget.value)
                                }
                            >
                                <option value="">None</option>
                                {robotSerialPort &&
                                    !availableRobotSerialPorts.includes(
                                        robotSerialPort,
                                    ) && (
                                        <option value={robotSerialPort}>
                                            {robotSerialPort} (not detected)
                                        </option>
                                    )}
                                {availableRobotSerialPorts.map((port) => (
                                    <option key={port} value={port}>
                                        {port}
                                    </option>
                                ))}
                            </select>
                        </SettingRow>
                        {robotMessage && (
                            <p
                                className={
                                    robotError
                                        ? styles.maintenanceError
                                        : styles.maintenanceStatus
                                }
                                role={robotError ? "alert" : "status"}
                            >
                                {robotMessage}
                            </p>
                        )}
                    </div>
                ) : (
                    <WaitingForState />
                )}
            </Panel>
            {viewLogs && (
                <LogViewer
                    history={logs.history}
                    live={logs.live}
                    progress={logs.progress}
                    complete={logs.complete}
                    error={logs.error}
                    onClose={() => {
                        setViewLogs(false);
                        logs.stop();
                    }}
                    onDownload={() =>
                        downloadLogLines([...logs.history, ...logs.live])
                    }
                />
            )}
        </div>
    );
}
