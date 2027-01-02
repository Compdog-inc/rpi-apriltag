import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { Pose3d } from "@/shared/utils/geometry";
import { ClientMessageType } from "@/core/websocket/protocol";

export interface Tag3d {
    id: number;
    discriminator: number;
    pose: Pose3d;
}

export interface FieldLayout {
    tags: Tag3d[];
    tagSizeMeters: number;
}

export interface GlobalSettingsSlice {
    keepRadioEnabled: boolean;
    fieldLayout: FieldLayout;
    setKeepRadioEnabled: (keep: boolean) => Promise<void>;
    requestSettingsExport: () => void;
    requestSettingsImport: () => void;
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
        fieldLayout: {
            tags: [],
            tagSizeMeters: 0,
        },
        setKeepRadioEnabled: async (keep: boolean) => {
            ws.send("setKeepRadioEnabled");
            set((state) => {
                state.keepRadioEnabled = keep;
            });
        },
        requestSettingsExport: async () => {
            await ws.sendAsync({
                type: ClientMessageType.EXPORT_SETTINGS,
            });
        },
        requestSettingsImport: async () => {
            await ws.sendAsync({
                type: ClientMessageType.IMPORT_SETTINGS,
                archive: [],
            });
        },
    });
