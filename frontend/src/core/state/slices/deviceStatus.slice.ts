import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { ClientMessageType } from "@/core/websocket/protocol";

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
    gpuAcceleration?: string | boolean;
    ipAddress?: string;
    diskUsagePercent?: number | null;
}

export interface DeviceMetrics {
    cpuUsagePercent?: number | null;
    memoryUsagePercent?: number | null;
    cpuTemperatureCelsius?: number | null;
    networkUsageMbps?: number | null;
    profiling?: {
        capture: number;
        detection: number;
        pose: number;
        stream: number;
        server: number;
        replay: number;
        other: number;
        websocket: number;
        grab: number;
        total: number;
        frames: number;
    };
}

export interface DeviceStatusSlice {
    robotConnection: RobotConnectionStatus;
    deviceInfo: DeviceInfo;
    deviceMetrics: DeviceMetrics;
    restartSoftware: () => Promise<boolean>;
    rebootDevice: () => Promise<boolean>;
    factoryReset: () => Promise<boolean>;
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
        restartSoftware: async () => {
            return (await ws.sendAsync({
                type: ClientMessageType.RESTART_SOFTWARE,
            })).success;
        },
        rebootDevice: async () => {
            return (await ws.sendAsync({
                type: ClientMessageType.REBOOT_DEVICE,
            })).success;
        },
        factoryReset: async () => {
            return (await ws.sendAsync({
                type: ClientMessageType.FACTORY_RESET,
            })).success;
        },
    });
