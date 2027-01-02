import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { ClientMessageType, ServerMessageType, type LogPage, type LogLive } from "@/core/websocket/protocol";

export interface LogsSlice {
    logHistory: string[];
    logLive: string[];
    logProgress: { pages: number; total: number };
    logError: string | null;
    logComplete: boolean;
    requestLogs: (params?: { end?: number; cursor?: number; generation?: string }) => Promise<LogPage | null>;
    subscribeToLogs: (params?: { generation?: string; cursor?: number }) => Promise<boolean>;
    unsubscribeFromLogs: () => Promise<boolean>;
    receiveLiveLogs: (message: LogLive) => void;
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
    (set) => ({
        logHistory: [], logLive: [], logProgress: { pages: 0, total: 0 }, logError: null, logComplete: false,
        requestLogs: async (params = {}) => {
            const message = await ws.requestWithData({ type: ClientMessageType.GET_LOGS, ...params },
                (message) => message.type === ServerMessageType.LOG_PAGE ? message : undefined);
            if (message) {
                set((state) => {
                    if (message.reset) state.logHistory = [];
                    state.logHistory = [...message.lines, ...state.logHistory];
                    state.logProgress = { pages: state.logProgress.pages + 1, total: message.totalPages };
                    state.logComplete = !message.hasMore;
                });
            }
            return message;
        },
        subscribeToLogs: async (params = {}) => {
            return (await ws.sendAsync({ type: ClientMessageType.SUBSCRIBE_LOGS, ...params })).success;
        },
        unsubscribeFromLogs: async () => (await ws.sendAsync({ type: ClientMessageType.UNSUBSCRIBE_LOGS })).success,
        receiveLiveLogs: (message) => {
            set((state) => {
                if (message.reset) state.logLive = [];
                state.logLive = [...state.logLive, ...message.lines];
            });
        },
    });
