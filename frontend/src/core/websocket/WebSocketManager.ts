import type { createWorkspaceStore } from "@/core/state/workspace.store";

import { routeMessage } from "./messageRouter";
import { ServerMessageSchema } from "./protocol";
import { ConnectionStatus } from "@/core/state/slices/connection.slice";

export class WebSocketManager {
    private socket: WebSocket | null = null;
    private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
    private attempts = 0;
    private stopped = false;
    private store?: ReturnType<typeof createWorkspaceStore>;

    constructor() {}

    setStore(store: ReturnType<typeof createWorkspaceStore>) {
        this.store = store;
    }

    connect() {
        if (this.stopped || this.socket || !this.store) return;

        this.store.getState().setConnectionStatus(ConnectionStatus.Connecting);

        const socket = new WebSocket(process.env.NEXT_PUBLIC_WS_URL!);

        this.socket = socket;

        socket.onopen = () => {
            if (!this.store) return;

            this.attempts = 0;

            this.store
                .getState()
                .setConnectionStatus(ConnectionStatus.Connected);

            socket.send(
                JSON.stringify({
                    type: "RESYNC_REQUEST",
                }),
            );
        };

        socket.onmessage = (event) => {
            if (!this.store) return;

            try {
                const message = ServerMessageSchema.parse(
                    JSON.parse(event.data),
                );

                routeMessage(message, this.store);
            } catch (error) {
                console.error("Invalid WebSocket message", error);
            }
        };

        socket.onclose = () => {
            this.socket = null;

            if (!this.stopped) {
                this.scheduleReconnect();
            }
        };

        socket.onerror = () => {
            socket.close();
        };
    }

    private scheduleReconnect() {
        if (!this.store) return;

        this.store
            .getState()
            .setConnectionStatus(ConnectionStatus.Reconnecting);

        const delay = Math.min(1000 * 2 ** this.attempts, 30000);

        const jitter = Math.random() * 1000;

        this.attempts++;

        this.reconnectTimer = setTimeout(() => {
            this.reconnectTimer = null;
            this.connect();
        }, delay + jitter);
    }

    disconnect() {
        this.stopped = true;

        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
            this.reconnectTimer = null;
        }

        this.socket?.close();
        this.socket = null;
    }

    send(data: unknown) {
        if (this.socket?.readyState !== WebSocket.OPEN) {
            return false;
        }

        this.socket.send(JSON.stringify(data));
        return true;
    }
}
