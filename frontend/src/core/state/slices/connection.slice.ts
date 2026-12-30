import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";

export enum ConnectionStatus {
    Reconnecting,
    Connecting,
    Connected,
}

export interface ConnectionSlice {
    connectionStatus: ConnectionStatus;
    lastMessageTime: number;
    isConnected: () => boolean;
    setConnectionStatus: (status: ConnectionStatus) => void;
    reconnectNow: () => void;
}

export const createConnectionSlice =
    (
        ws: WebSocketManager,
    ): StateCreator<
        WorkspaceStore,
        [["zustand/immer", never], ["zustand/devtools", never]],
        [],
        ConnectionSlice
    > =>
    (set, get) => ({
        connectionStatus: ConnectionStatus.Connecting,
        lastMessageTime: 0,
        isConnected: () =>
            get().connectionStatus === ConnectionStatus.Connected,
        setConnectionStatus: (status: ConnectionStatus) =>
            set((state) => {
                state.connectionStatus = status;
            }),
        reconnectNow: () => {
            ws.connect();
        },
    });
