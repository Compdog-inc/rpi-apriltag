import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";

export interface LogsSlice {
    requestLogs: () => void;
    subscribeToLogs: () => void;
    unsubscribeFromLogs: () => void;
}

export const createLogsSlice =
    (
        ws: WebSocketManager,
    ): StateCreator<
        WorkspaceStore,
        [["zustand/immer", never], ["zustand/devtools", never]],
        [],
        LogsSlice
    > =>
    () => ({
        requestLogs: () => {
            ws.send("requestLogs");
        },
        subscribeToLogs: () => {
            ws.send("subscribeToLogs");
        },
        unsubscribeFromLogs: () => {
            ws.send("unsubscribeFromLogs");
        },
    });
