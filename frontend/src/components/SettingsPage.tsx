"use client";

import { useEffect, useRef, useState } from "react";
import pageLayoutStyles from "./PageLayout.module.css";
import metricStyles from "./Metric.module.css";
import styles from "./SettingsPage.module.css";
import { MetricHistoryGraph } from "./MetricHistoryGraph";
import { formatSystemMetric, formatUptime, identityTransform } from "./workspace-utils";
import { Metric, WaitingForState } from "./WorkspaceStatus";
import { Panel } from "./Panel";
import { isSettingsExport } from "../lib/device-protocol";
import { useLogTransfer } from "../lib/use-log-transfer";
import { downloadLogLines } from "../lib/log-download";
import { LogViewer } from "./LogViewer";
import type { ClientRequest, DeviceState, ServerMessage, SettingsExport } from "../lib/device-protocol";

export default function SettingsPage({
    state,
    sampleTimestamp,
    sendCommand,
    subscribeLogs,
    connected,
}: {
    state: DeviceState | null;
    sampleTimestamp: number | null;
    sendCommand: (message: ClientRequest) => Promise<boolean>;
    subscribeLogs: (listener: (message: Extract<ServerMessage, { type: "logPage" | "logLive" }>) => void) => () => void;
    connected: boolean;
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
        if (connected && !previousConnection.current && viewLogs) startLogs(true);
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

    const runDeviceAction = async (type: "restartSoftware" | "rebootDevice" | "factoryReset") => {
        const action = type === "restartSoftware" ? "restart the software" :
            type === "rebootDevice" ? "reboot the device" : "factory reset all settings";
        if (!window.confirm(`Are you sure you want to ${action}?`)) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const accepted = await sendCommand({ type });
            if (!accepted) {
                throw new Error(`The device did not confirm the request to ${action}.`);
            }
            setActionMessage(type === "restartSoftware" ? "Software restart requested." :
                type === "rebootDevice" ? "Device reboot requested." : "Factory reset completed.");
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
                setRobotMessage(ok ? "Serial port saved." : "Unable to save serial port.");
            })
            .catch((error: unknown) => {
                setRobotError(true);
                setRobotMessage(error instanceof Error ? error.message : "Unable to save serial port.");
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
                    <div className={styles.maintenanceCard}>
                        <input ref={importInput} className={styles.hiddenFileInput} type="file"
                            accept="application/json,.json" aria-label="Select settings file to import"
                            onChange={(event) => { void importSettings(event.currentTarget.files?.[0]); }} />
                        <div className={styles.maintenanceActions}>
                            <button className={styles.maintenanceButton} type="button" disabled={!state}
                                onClick={() => { setViewLogs(true); setDownloadProgress(false); logs.start(true); }}>View Logs</button>
                            <button className={`${styles.maintenanceButton} ${styles.downloadButton} ${downloadProgress && logs.running ? styles.downloading : ""}`}
                                type="button" disabled={!state || logs.running} aria-busy={downloadProgress && logs.running}
                                onClick={downloadLogs}>
                                Download Logs
                                {downloadProgress && logs.running && (
                                    <span className={styles.downloadProgress} role="progressbar" aria-label="Log download progress"
                                        aria-valuemin={0} aria-valuemax={logs.progress.total || undefined}
                                        aria-valuenow={logs.progress.total ? logs.progress.pages : undefined}
                                        aria-valuetext={logs.progress.total ? `${logs.progress.pages} of ${logs.progress.total} pages` : "Loading log pages"}>
                                        <span className={logs.progress.total ? styles.downloadProgressValue : styles.downloadProgressIndeterminate}
                                            style={logs.progress.total ? { width: `${logs.progress.pages / logs.progress.total * 100}%` } : undefined} />
                                    </span>
                                )}
                            </button>
                            <button className={styles.maintenanceButton} type="button" disabled={!state || actionBusy}
                                onClick={() => importInput.current?.click()}>Import Settings</button>
                            <button className={styles.maintenanceButton} type="button" disabled={!state || actionBusy}
                                onClick={exportSettings}>Export Settings</button>
                            <button className={styles.maintenanceButton} type="button" disabled={!state || actionBusy}
                                onClick={() => void runDeviceAction("restartSoftware")}>Restart Software</button>
                            <button className={`${styles.maintenanceButton} ${styles.maintenanceDanger}`} type="button"
                                disabled={!state || actionBusy || !supportsDeviceReboot}
                                onClick={() => void runDeviceAction("rebootDevice")}>Reboot Device</button>
                            <button className={`${styles.maintenanceButton} ${styles.maintenanceDanger} ${styles.fullButton}`}
                                type="button" disabled={!state || actionBusy}
                                onClick={() => void runDeviceAction("factoryReset")}>Factory Reset</button>
                        </div>
                        {(actionMessage || actionError || (downloadProgress && logs.error)) && (
                            <p className={actionError || (downloadProgress && logs.error) ? styles.maintenanceError : styles.maintenanceStatus}
                                role={actionError || (downloadProgress && logs.error) ? "alert" : "status"}>
                                {actionError ?? (downloadProgress ? logs.error : null) ?? actionMessage}
                            </p>
                        )}
                    </div>
                    </>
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
                    </>
                ) : <WaitingForState />}
            </Panel>
            <Panel title="Robot connection" className={pageLayoutStyles.fullWidth}>
                {state ? (
                    <>
                        <div className={metricStyles.deviceInfoList}>
                            <Metric label="Status" value={state.robot?.connected ? "Connected" : "Disconnected"} />
                            <Metric label="Robot time" value={state.robot?.timeSeconds == null ? "Unavailable" : `${state.robot.timeSeconds.toFixed(3)} s`} />
                            <Metric label="Robot pose" value={state.robot?.poseRecent ? "Receiving" : "Unavailable"} />
                            <Metric label="External pose mode" value={state.robot?.externalPoseMode ?? "Unavailable"} />
                        </div>
                        <div className={styles.robotPort}>
                            <label htmlFor="robot-port">Serial port</label>
                            <select
                                id="robot-port"
                                value={state.robot?.port ?? ""}
                                disabled={!state.robot || robotBusy}
                                onChange={(event) => changeRobotPort(event.currentTarget.value)}
                            >
                                <option value="">None</option>
                                {state.robot?.port && !state.robot.serialPorts?.includes(state.robot.port) && (
                                    <option value={state.robot.port}>{state.robot.port} (not detected)</option>
                                )}
                                {state.robot?.serialPorts?.map((port) => <option key={port} value={port}>{port}</option>)}
                            </select>
                        </div>
                        {robotMessage && <p className={robotError ? styles.maintenanceError : styles.maintenanceStatus} role={robotError ? "alert" : "status"}>{robotMessage}</p>}
                    </>
                ) : <WaitingForState />}
            </Panel>
            {viewLogs && <LogViewer history={logs.history} live={logs.live} progress={logs.progress}
                complete={logs.complete} error={logs.error} onClose={() => { setViewLogs(false); logs.stop(); }}
                onDownload={() => downloadLogLines([...logs.history, ...logs.live])} />}
        </div>
    );
}
