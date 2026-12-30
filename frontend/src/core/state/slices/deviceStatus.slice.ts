import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";

export enum ExternalPoseMode {
    ExternalOnly,
    Filtered,
    InternalOnly,
}

export interface RobotConnectionStatus {
    connected: boolean;
    poseRecent: boolean;
    externalPoseMode: ExternalPoseMode;
    robotTimeSeconds?: number | null;
}

export interface DeviceInfo {
    name: string;
    platform: string;
    version: string;
    uptimeSeconds: number;
    imageVersion?: string;
    hardwareModel?: string;
    gpuAcceleration?: boolean;
    ipAddress?: string;
    diskUsagePercent?: number | null;
}

export interface DeviceMetrics {
    cpuUsagePercent?: number | null;
    memoryUsagePercent?: number | null;
    cpuTemperatureCelsius?: number | null;
    networkUsageMbps?: number | null;
}

export interface DeviceStatusSlice {
    robotConnection: RobotConnectionStatus;
    deviceInfo: DeviceInfo;
    deviceMetrics: DeviceMetrics;
    requestUpdate: () => void;
    restartSoftware: () => void;
    rebootDevice: () => void;
    factoryReset: () => void;
}

export const createDeviceStatusSlice =
    (
        ws: WebSocketManager,
    ): StateCreator<
        WorkspaceStore,
        [["zustand/immer", never], ["zustand/devtools", never]],
        [],
        DeviceStatusSlice
    > =>
    () => ({
        robotConnection: {
            connected: false,
            poseRecent: false,
            externalPoseMode: ExternalPoseMode.ExternalOnly,
            robotTimeSeconds: null,
        },
        deviceInfo: {
            name: "",
            platform: "",
            version: "",
            uptimeSeconds: 0,
        },
        deviceMetrics: {
            cpuUsagePercent: null,
            memoryUsagePercent: null,
            cpuTemperatureCelsius: null,
            networkUsageMbps: null,
        },
        requestUpdate: () => {
            ws.send("requestUpdate");
        },
        restartSoftware: () => {
            ws.send("restartSoftware");
        },
        rebootDevice: () => {
            ws.send("rebootDevice");
        },
        factoryReset: () => {
            ws.send("factoryReset");
        },
    });
