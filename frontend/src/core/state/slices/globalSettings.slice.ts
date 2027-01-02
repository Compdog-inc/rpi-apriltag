import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { Pose3d } from "@/shared/utils/geometry";
import { ClientMessageType } from "@/core/websocket/protocol";
import { ServerMessageType } from "@/core/websocket/protocol";

export interface Tag3d {
    id: number;
    discriminator: number;
    pose: Pose3d;
}

export interface FieldLayout {
    name: string;
    tags: Tag3d[];
    tagSizeMeters: number;
}

export interface GlobalSettingsSlice {
    keepRadioEnabled: boolean;
    robotSerialPort: string;
    availableRobotSerialPorts: string[];
    availableFieldLayouts: string[];
    replayMemoryLimit: number;
    fieldLayout: FieldLayout;
    setKeepRadioEnabled: (keep: boolean) => Promise<boolean>;
    requestSettingsExport: () => Promise<Uint8Array | null>;
    requestSettingsImport: (archive: Uint8Array) => Promise<boolean>;
    setRobotSerialPort: (port: string) => Promise<boolean>;
    setFieldLayout: (name: string) => Promise<boolean>;
    setReplayMemoryLimit: (mb: number) => Promise<boolean>;
}

export const createGlobalSettingsSlice =
    (
        ws: WebSocketManager,
    ): StateCreator<
        WorkspaceStore,
        [["zustand/immer", never], ["zustand/devtools", never]],
        [],
        GlobalSettingsSlice
    > =>
    (set) => ({
        keepRadioEnabled: false,
        robotSerialPort: "",
        availableRobotSerialPorts: [],
        availableFieldLayouts: [],
        replayMemoryLimit: 512,
        fieldLayout: {
            name: "",
            tags: [],
            tagSizeMeters: 0,
        },
        setKeepRadioEnabled: async (keep: boolean) => {
            const response = await ws.sendAsync({ type: ClientMessageType.UPDATE_GLOBAL_SETTINGS, settings: { keepRadioEnabled: keep } });
            if (response.success) set((state) => { state.keepRadioEnabled = keep; });
            return response.success;
        },
        requestSettingsExport: async () => {
            return ws.requestWithData({ type: ClientMessageType.EXPORT_SETTINGS }, (message) =>
                message.type === ServerMessageType.SETTINGS_ARCHIVE ? new Uint8Array(message.archive) : undefined);
        },
        requestSettingsImport: async (archive) => {
            return (await ws.sendAsync({ type: ClientMessageType.IMPORT_SETTINGS, archive })).success;
        },
        setRobotSerialPort: async (port) => {
            const response = await ws.sendAsync({ type: ClientMessageType.UPDATE_GLOBAL_SETTINGS, settings: { robotSerialPort: port } });
            if (response.success) set((state) => { state.robotSerialPort = port; });
            return response.success;
        },
        setFieldLayout: async (name) => {
            const response = await ws.sendAsync({ type: ClientMessageType.UPDATE_GLOBAL_SETTINGS, settings: { fieldLayout: name } });
            return response.success;
        },
        setReplayMemoryLimit: async (mb) => {
            const response = await ws.sendAsync({ type: ClientMessageType.UPDATE_GLOBAL_SETTINGS, settings: { replayMemoryLimit: mb } });
            if (response.success) set((state) => { state.replayMemoryLimit = mb; });
            return response.success;
        },
    });
