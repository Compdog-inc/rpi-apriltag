import type { StateCreator } from "zustand";
import type { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { ClientMessageType } from "@/core/websocket/protocol";

export interface ReplayInfo { name: string; size: number; createdAt: number }
export interface ReplaysSlice {
    replays: ReplayInfo[];
    listReplays: () => Promise<boolean>;
    recordReplay: (seconds: number) => Promise<boolean>;
    deleteReplay: (name: string) => Promise<boolean>;
    downloadReplay: (name: string) => Promise<Uint8Array | null>;
}

export const createReplaysSlice = (ws: WebSocketManager): StateCreator<WorkspaceStore, [["zustand/immer", never], ["zustand/devtools", never]], [], ReplaysSlice> => (set) => ({
    replays: [],
    listReplays: async () => (await ws.sendAsync({ type: ClientMessageType.LIST_REPLAYS })).success,
    recordReplay: async (seconds) => {
        const result = await ws.sendAsync({ type: ClientMessageType.RECORD_REPLAY, seconds }, 120000);
        if (result.success) await ws.sendAsync({ type: ClientMessageType.LIST_REPLAYS });
        return result.success;
    },
    deleteReplay: async (name) => {
        const result = await ws.sendAsync({ type: ClientMessageType.DELETE_REPLAY, name });
        if (result.success) set((state) => { state.replays = state.replays.filter((item) => item.name !== name); });
        return result.success;
    },
    downloadReplay: (name) => ws.requestChunks({ type: ClientMessageType.GET_REPLAY, name }),
});
