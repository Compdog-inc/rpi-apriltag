import type { createWorkspaceStore } from "@/core/state/workspace.store";

import { decode, encode } from "@msgpack/msgpack";
import { routeMessage } from "./messageRouter";
import {
    ServerMessageSchema,
    ClientMessage,
    ClientMessageDraft,
    makeRequestId,
    ClientMessageResponse,
    ClientMessageType,
    ServerMessageType,
    ClientMessageSchema,
    ServerMessage,
} from "./protocol";
import { ConnectionStatus } from "@/core/state/slices/connection.slice";
import { z, ZodError } from "zod";

interface PendingRequest {
    resolve: (response: ClientMessageResponse) => void;
    timeout: ReturnType<typeof setTimeout>;
}

function getSocketUrl(): string {
    const address = new URL(window.location.href);
    address.protocol = address.protocol === "https:" ? "wss:" : "ws:";
    address.pathname = "/ws";
    address.search = "";
    address.hash = "";

    address.port = "5800";
    return address.toString();
}

export class WebSocketManager {
    private socket: WebSocket | null = null;
    private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
    private connectionTimeoutTimer: ReturnType<typeof setTimeout> | null = null;
    private attempts = 0;
    private stopped = false;
    private store?: ReturnType<typeof createWorkspaceStore>;

    private pendingRequests: Record<string, PendingRequest> = {};
    private listeners = new Set<(message: ServerMessage) => void>();

    subscribe(listener: (message: ServerMessage) => void) {
        this.listeners.add(listener);
        return () => {
            this.listeners.delete(listener);
        };
    }

    constructor() {}

    setStore(store: ReturnType<typeof createWorkspaceStore>) {
        this.store = store;
    }

    async connect() {
        if (!this.store) return;

        if (
            this.socket &&
            (this.socket.readyState === WebSocket.OPEN ||
                this.socket.readyState === WebSocket.CONNECTING)
        )
            return;
        else if (this.socket) {
            // If the socket exists but is closing, wait for it to close before creating a new one
            await new Promise<void>((resolve) => {
                if (!this.socket || this.socket.readyState != WebSocket.CLOSING)
                    return resolve();
                this.socket.addEventListener("close", () => resolve(), {
                    once: true,
                });
            });
        }

        this.stopped = false;

        this.clearPendingRequests();

        this.store
            .getState()
            .setConnectionStatus(
                this.attempts === 0
                    ? ConnectionStatus.Connecting
                    : ConnectionStatus.Reconnecting,
            );

        let socket: WebSocket;
        try {
            socket = new WebSocket(getSocketUrl());
        } catch (error) {
            console.error("Failed to create WebSocket", error);
            this.scheduleReconnect();
            return;
        }

        this.socket = socket;
        socket.binaryType = "arraybuffer";

        socket.addEventListener("open", () => {
            if (!this.store) return;

            this.attempts = 0;

            this.store
                .getState()
                .setConnectionStatus(ConnectionStatus.Connected);

            this.resetConnectionTimeout();

            void this.sendAsync({
                type: ClientMessageType.RESYNC_REQUEST,
            });
        });

        socket.addEventListener("message", (event) => {
            if (!this.store) return;

            let data: unknown;
            try {
                data = decode(new Uint8Array(event.data));
                const message = ServerMessageSchema.parse(data);

                this.resetConnectionTimeout();
                this.store.setState((state) => {
                    state.lastMessageTime = Date.now();
                });

                if (message.type === ServerMessageType.ACK) {
                    this.resolvePendingRequest(message.id, message);
                } else if (message.type === ServerMessageType.PARSE_ERROR) {
                    console.error("Parse error from server:", message.message);
                    this.resolvePendingRequest(message.id, {
                        success: false,
                        error: message.message ?? "Invalid message",
                    });
                } else {
                    routeMessage(message, this.store);
                    for (const listener of this.listeners) listener(message);
                }
            } catch (error) {
                if (error instanceof ZodError) {
                    console.groupCollapsed(
                        "%cInvalid WebSocket message",
                        "color:#fff;background:rgba(255,0,0,0.3);font-weight:normal;",
                    );
                    console.error(z.prettifyError(error));
                    if (data) {
                        console.info("Received data:", data);
                    }
                    console.groupEnd();
                } else {
                    console.error(
                        "Unexpected error while handling WebSocket message",
                        error,
                    );
                }
            }
        });

        socket.addEventListener("close", () => {
            if (this.socket !== socket) return;
            this.socket = null;

            if (this.store) {
                this.store
                    .getState()
                    .setConnectionStatus(ConnectionStatus.Reconnecting);
            }

            this.clearPendingRequests();

            if (!this.stopped) {
                this.scheduleReconnect();
            }
        });

        socket.addEventListener("error", () => {
            socket.close();
        });
    }

    private clearPendingRequests() {
        for (const key in this.pendingRequests) {
            this.resolvePendingRequest(key, {
                success: false,
                error: "Disconnected",
            });
        }
    }

    private resolvePendingRequest(
        key: string,
        response: ClientMessageResponse,
    ) {
        const request = this.pendingRequests[key];
        if (request) {
            clearTimeout(request.timeout);
            request.resolve(response);
            delete this.pendingRequests[key];
        }
    }

    private scheduleReconnect() {
        if (!this.store) return;

        this.store
            .getState()
            .setConnectionStatus(ConnectionStatus.Reconnecting);

        const delay = Math.min(1000 * 2 ** Math.trunc(this.attempts / 4), 5000);

        const jitter = Math.random() * 1000;

        this.attempts++;

        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
        }

        this.reconnectTimer = setTimeout(() => {
            this.reconnectTimer = null;
            this.connect();
        }, delay + jitter);

        if (this.connectionTimeoutTimer) {
            clearTimeout(this.connectionTimeoutTimer);
            this.connectionTimeoutTimer = null;
        }
    }

    private resetConnectionTimeout() {
        if (this.connectionTimeoutTimer) {
            clearTimeout(this.connectionTimeoutTimer);
        }

        this.connectionTimeoutTimer = setTimeout(() => {
            console.log("Connection timeout reached, closing socket");
            if (this.socket) {
                this.socket.close();
            }
        }, 5000);
    }

    private finalizeClientMessage(message: ClientMessageDraft): ClientMessage {
        return {
            ...message,
            id: makeRequestId(),
        };
    }

    async requestWithData<T>(
        message: ClientMessageDraft,
        select: (message: ServerMessage) => T | undefined,
    ): Promise<T | null> {
        const finalized = this.finalizeClientMessage(message);
        return new Promise((resolve) => {
            let settled = false;
            const unsubscribe = this.subscribe((response) => {
                if (response.id !== finalized.id) return;
                const value = select(response);
                if (value !== undefined && !settled) {
                    settled = true;
                    unsubscribe();
                    resolve(value);
                }

            });
            void this.sendRequest(finalized).then((response) => {
                if (!response.success && !settled) {
                    settled = true;
                    unsubscribe();
                    resolve(null);
                }
            });
            setTimeout(() => {
                if (!settled) {
                    settled = true;
                    unsubscribe();
                    resolve(null);
                }
            }, 5000);
        });
    }

    async requestChunks(message: ClientMessageDraft): Promise<Uint8Array | null> {
        const finalized = this.finalizeClientMessage(message);
        return new Promise((resolve) => {
            const chunks = new Map<number, Uint8Array>();
            let total = 0, settled = false;
            const finish = (value: Uint8Array | null) => { if (settled) return; settled = true; unsubscribe(); resolve(value); };
            const unsubscribe = this.subscribe((response) => {
                if (response.id !== finalized.id || response.type !== ServerMessageType.REPLAY_DATA) return;
                total = response.total;
                chunks.set(response.index, new Uint8Array(response.data));
                if (chunks.size !== total) return;
                const data = new Uint8Array([...chunks.values()].reduce((size, chunk) => size + chunk.length, 0));
                let offset = 0;
                for (let i = 0; i < total; ++i) { const chunk = chunks.get(i)!; data.set(chunk, offset); offset += chunk.length; }
                finish(data);
            });
            void this.sendRequest(finalized, 120000).then((response) => { if (!response.success) finish(null); });
            setTimeout(() => finish(null), 120000);
        });
    }

    disconnect() {
        if (this.connectionTimeoutTimer) {
            clearTimeout(this.connectionTimeoutTimer);
            this.connectionTimeoutTimer = null;
        }

        this.stopped = true;

        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
            this.reconnectTimer = null;
        }

        // request socket close
        this.socket?.close();
    }

    /**
     * Sends a client message draft over the WebSocket connection asynchronously.
     * Returns a promise that resolves once the message has been sent or failed.
     * @param message The client message draft to send
     * @returns A promise that resolves to a ClientMessageResponse
     */
    async sendAsync(
        message: ClientMessageDraft,
        timeout?: number,
    ): Promise<ClientMessageResponse> {
        return this.sendRequest(this.finalizeClientMessage(message), timeout);
    }

    private async sendRequest(
        finalizedMessage: ClientMessage,
        timeout = 2000,
    ): Promise<ClientMessageResponse> {
        return new Promise<ClientMessageResponse>((resolve) => {
            if (this.socket?.readyState !== WebSocket.OPEN) {
                resolve({ success: false, error: "Not connected" });
                return;
            }

            try {
                ClientMessageSchema.parse(finalizedMessage);

                this.pendingRequests[finalizedMessage.id] = {
                    resolve,
                    timeout: setTimeout(() => {
                        this.resolvePendingRequest(finalizedMessage.id, {
                            success: false,
                            error: "Request timed out",
                        });
                    }, timeout),
                };

                this.socket.send(
                    encode(finalizedMessage, {
                        ignoreUndefined: true,
                    }),
                );
            } catch {
                resolve({ success: false, error: "Failed to send message" });
            }
        });
    }
}
