"use client";

import { useEffect, useRef, useState } from "react";
import pageLayoutStyles from "../shared/PageLayout.module.css";
import metricStyles from "../shared/Metric.module.css";
import styles from "./SettingsPage.module.css";
import { MetricHistoryGraph } from "./MetricHistoryGraph";
import { formatSystemMetric, formatUptime } from "../workspace/workspace-utils";
import { Metric, WaitingForState } from "../shared/WorkspaceStatus";
import { Panel } from "../shared/Panel";
import { SettingRow, Toggle } from "../shared/SettingControls";
import { useLogTransfer } from "../../lib/useLogTransfer";
import { downloadLogLines } from "../../lib/log-download";
import { LogViewer } from "../logs/LogViewer";
import type {
    ClientRequest,
    DeviceState,
    ServerMessage,
} from "../../lib/device-protocol";

export default function SettingsPage({
    state,
    sampleTimestamp,
    sendCommand,
    subscribeLogs,
    connected,
    setKeepRadio,
    keepRadioEnabled,
}: {
    state: DeviceState | null;
    sampleTimestamp: number | null;
    sendCommand: (
        message: ClientRequest,
        archive?: (data: Uint8Array) => void,
    ) => Promise<boolean>;
    subscribeLogs: (
        listener: (
            message: Extract<ServerMessage, { type: "logPage" | "logLive" }>,
        ) => void,
    ) => () => void;
    connected: boolean;
    setKeepRadio: (value: boolean) => Promise<boolean>;
    keepRadioEnabled: boolean | undefined;
}) {
    const importInput = useRef<HTMLInputElement>(null);
    const [actionMessage, setActionMessage] = useState<string | null>(null);
    const [actionError, setActionError] = useState<string | null>(null);
    const [actionBusy, setActionBusy] = useState(false);
    const [robotMessage, setRobotMessage] = useState<string | null>(null);
    const [robotError, setRobotError] = useState(false);
    const [robotBusy, setRobotBusy] = useState(false);
    const [viewLogs, setViewLogs] = useState(false);
    const [downloadProgress, setDownloadProgress] = useState(false);
    const logs = useLogTransfer(sendCommand, subscribeLogs);
    const startLogs = logs.start;
    const previousConnection = useRef(connected);
    useEffect(() => {
        if (connected && !previousConnection.current && viewLogs)
            startLogs(true);
        previousConnection.current = connected;
    }, [connected, viewLogs, startLogs]);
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
        let archive: Blob | undefined;
        const accepted = await sendCommand(
            { type: "exportSettingsArchive" },
            (data) => {
                archive = new Blob([new Uint8Array(data)], {
                    type: "application/zip",
                });
            },
        );
        if (!accepted || !archive) {
            setActionError("Unable to export settings.");
            return;
        }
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
            const accepted = await sendCommand({
                type: "importSettingsArchive",
                archive: new Uint8Array(await file.arrayBuffer()),
            });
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
            const accepted = await sendCommand({ type });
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
        state?.device.platform.toLowerCase().includes("orange pi") ?? false;

    const changeRobotPort = (port: string) => {
        setRobotBusy(true);
        setRobotMessage(null);
        setRobotError(false);
        void sendCommand({ type: "setRobotSerialPort", port })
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
                                value={state.device.version || "Unknown"}
                            />
                            <Metric
                                label="Image version"
                                value={
                                    state.device.imageVersion || "Unavailable"
                                }
                            />
                            <Metric
                                label="Hardware model"
                                value={
                                    state.device.hardwareModel || "Unavailable"
                                }
                            />
                            <Metric
                                label="Platform"
                                value={state.device.platform || "Unknown"}
                            />
                            <Metric
                                label="GPU acceleration"
                                value={
                                    state.device.gpuAcceleration ||
                                    "Unavailable"
                                }
                            />
                            <Metric
                                label="IP address"
                                value={state.device.ipAddress || "Unavailable"}
                            />
                            <Metric
                                label="Uptime"
                                value={formatUptime(state.device.uptimeSeconds)}
                            />
                            <Metric
                                label="Disk usage"
                                value={
                                    state.device.diskUsagePercent == null
                                        ? "Unavailable"
                                        : `${state.device.diskUsagePercent.toFixed(1)}% used`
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
                        <div className={styles.heading}>Robot connection</div>
                        <div className={metricStyles.deviceInfoList}>
                            <Metric
                                label="Status"
                                value={
                                    state.robot?.connected
                                        ? "Connected"
                                        : "Disconnected"
                                }
                            />
                            <Metric
                                label="Robot time"
                                value={
                                    state.robot?.timeSeconds == null
                                        ? "Unavailable"
                                        : `${state.robot.timeSeconds.toFixed(3)} s`
                                }
                            />
                            <Metric
                                label="Robot pose"
                                value={
                                    state.robot?.poseRecent
                                        ? "Receiving"
                                        : "Unavailable"
                                }
                            />
                            <Metric
                                label="External pose mode"
                                value={
                                    state.robot?.externalPoseMode ??
                                    "Unavailable"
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
                        <SettingRow
                            label="Keep radio enabled"
                            description="Overrides the GPIO kill switch. Make sure to disable before competition."
                        >
                            <Toggle
                                label="Keep radio enabled"
                                checked={keepRadioEnabled ?? true}
                                disabled={!connected}
                                onChange={(value) => {
                                    void setKeepRadio(value);
                                }}
                            />
                        </SettingRow>
                        <SettingRow
                            label="Robot serial port"
                            description="Choose which serial port to use for robot connection."
                        >
                            <select
                                aria-label="Robot serial port"
                                value={state.robot?.port ?? ""}
                                disabled={!state.robot || robotBusy}
                                onChange={(event) =>
                                    changeRobotPort(event.currentTarget.value)
                                }
                            >
                                <option value="">None</option>
                                {state.robot?.port &&
                                    !state.robot.serialPorts?.includes(
                                        state.robot.port,
                                    ) && (
                                        <option value={state.robot.port}>
                                            {state.robot.port} (not detected)
                                        </option>
                                    )}
                                {state.robot?.serialPorts?.map((port) => (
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
