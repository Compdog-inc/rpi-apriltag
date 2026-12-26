"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { decode, encode } from "@msgpack/msgpack";
import {
    applyCameraTelemetry,
    isServerMessage,
    makeRequestId,
    type ClientMessage,
    type ClientRequest,
    type DeviceState,
    type ServerMessage,
} from "./device-protocol";

export type ConnectionStatus = "connecting" | "connected" | "reconnecting";

const connectionError = "Connection interrupted. Reconnecting…";

interface PendingRequest {
    resolve: (ok: boolean) => void;
    archive?: (data: Uint8Array) => void;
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

export function useDeviceSocket() {
    const socketRef = useRef<WebSocket | null>(null);
    const subscribedCameraRef = useRef("");
    const latestTelemetryRef = useRef<Extract<ServerMessage, { type: "cameraTelemetry" }> | null>(null);
    const pendingRef = useRef(new Map<string, PendingRequest>());
    const retryTimerRef = useRef<ReturnType<typeof setTimeout> | null>(null);
    const stableTimerRef = useRef<ReturnType<typeof setTimeout> | null>(null);
    const reconnectRef = useRef<() => void>(() => {});
    const retryCountRef = useRef(0);
    const disposedRef = useRef(false);
    const [status, setStatus] = useState<ConnectionStatus>("connecting");
    const [state, setState] = useState<DeviceState | null>(null);
    const [lastMessageAt, setLastMessageAt] = useState<number | null>(null);
    const [error, setError] = useState<string | null>(null);
    const logListeners = useRef(new Set<(message: Extract<ServerMessage, { type: "logPage" | "logLive" }>) => void>());

    const sendMessage = useCallback((message: ClientMessage) => {
        const socket = socketRef.current;
        if (!socket || socket.readyState !== WebSocket.OPEN) return false;

        try {
            socket.send(encode(message, { ignoreUndefined: true }));
            return true;
        } catch {
            setError("Unable to send the change. Check the connection and try again.");
            return false;
        }
    }, []);

    const rejectPending = useCallback(() => {
        for (const [requestId, pending] of pendingRef.current) {
            clearTimeout(pending.timeout);
            pending.resolve(false);
            pendingRef.current.delete(requestId);
        }
    }, []);

    const scheduleReconnect = useCallback(() => {
        if (disposedRef.current || retryTimerRef.current) return;
        retryCountRef.current += 1;
        const backoff = Math.min(1000 * 2 ** (retryCountRef.current - 1), 15000);
        const jitter = 0.75 + Math.random() * 0.5;
        retryTimerRef.current = setTimeout(() => {
            retryTimerRef.current = null;
            reconnectRef.current();
        }, Math.round(backoff * jitter));
    }, []);

    const connect = useCallback(() => {
        if (disposedRef.current || socketRef.current?.readyState === WebSocket.OPEN) return;

        setStatus(retryCountRef.current === 0 ? "connecting" : "reconnecting");

        let socket: WebSocket;
        try {
            socket = new WebSocket(getSocketUrl());
        } catch {
            setStatus("reconnecting");
            setError(connectionError);
            scheduleReconnect();
            return;
        }

        socketRef.current = socket;
        socket.binaryType = "arraybuffer";

        socket.addEventListener("open", () => {
            if (socketRef.current !== socket) return;
            stableTimerRef.current = setTimeout(() => {
                if (socketRef.current === socket) retryCountRef.current = 0;
                stableTimerRef.current = null;
            }, 10000);
            setStatus("connected");
            setError(null);
            sendMessage({ type: "getState", requestId: makeRequestId() });
        });

        socket.addEventListener("message", (event: MessageEvent<unknown>) => {
            if (socketRef.current !== socket) return;
            try {
                if (!(event.data instanceof ArrayBuffer)) throw new Error("Expected binary MessagePack");
                const message: unknown = decode(new Uint8Array(event.data));
                if (!isServerMessage(message)) throw new Error("Invalid device message");
                setLastMessageAt(Date.now());
                if (message.type === "state") {
                    const latest = latestTelemetryRef.current;
                    const camera = message.data.cameras.find(
                        (pipeline) => pipeline.camera.id === subscribedCameraRef.current,
                    )?.camera;
                    if (!camera?.active || !camera.connected) latestTelemetryRef.current = null;
                    setState(
                        latest && camera?.active && camera.connected
                            ? applyCameraTelemetry(message.data, latest)
                            : message.data,
                    );
                    return;
                }

                if (message.type === "cameraTelemetry") {
                    if (message.cameraId !== subscribedCameraRef.current) return;
                    latestTelemetryRef.current = message;
                    setState((current) => current ? applyCameraTelemetry(current, message) : current);
                    return;
                }

                if (message.type === "logPage" || message.type === "logLive") {
                    for (const listener of logListeners.current) listener(message);
                    if (message.type === "logPage") {
                        const pending = pendingRef.current.get(message.requestId);
                        if (pending) {
                            clearTimeout(pending.timeout);
                            pendingRef.current.delete(message.requestId);
                            pending.resolve(true);
                        }
                    }
                    return;
                }

                if (message.type === "settingsArchive") {
                    const pending = pendingRef.current.get(message.requestId);
                    if (pending) {
                        clearTimeout(pending.timeout);
                        pendingRef.current.delete(message.requestId);
                        pending.archive?.(message.archive);
                        pending.resolve(true);
                    }
                    return;
                }

                if (
                    (message.type === "ack" || message.type === "error") &&
                    typeof message.requestId === "string"
                ) {
                    const pending = pendingRef.current.get(message.requestId);
                    if (pending) {
                        clearTimeout(pending.timeout);
                        pendingRef.current.delete(message.requestId);
                        pending.resolve(message.type === "ack" && message.ok);
                    }
                    if (message.type === "error") setError(message.message);
                    return;
                }

                if (message.type === "error") setError(message.message);
            } catch {
                setError("The device sent an unreadable update.");
            }
        });

        socket.addEventListener("close", () => {
            if (socketRef.current !== socket) return;
            socketRef.current = null;
            subscribedCameraRef.current = "";
            latestTelemetryRef.current = null;
            if (stableTimerRef.current) clearTimeout(stableTimerRef.current);
            stableTimerRef.current = null;
            setStatus("reconnecting");
            setError(connectionError);
            rejectPending();
            scheduleReconnect();
        });

        socket.addEventListener("error", () => {
            if (socketRef.current !== socket) return;
            setError(connectionError);
        });
    }, [rejectPending, scheduleReconnect, sendMessage]);

    useEffect(() => {
        reconnectRef.current = connect;
    }, [connect]);

    const sendCommand = useCallback(
        (message: ClientRequest, archive?: (data: Uint8Array) => void): Promise<boolean> => {
            const requestId = makeRequestId();
            const sent = sendMessage({ ...message, requestId } as ClientMessage);
            if (!sent) {
                setError("Not connected. Your change was not sent.");
                return Promise.resolve(false);
            }

            if (message.type === "subscribeCamera" && message.cameraId !== subscribedCameraRef.current) {
                subscribedCameraRef.current = message.cameraId;
                latestTelemetryRef.current = null;
            }

            return new Promise((resolve) => {
                const timeout = setTimeout(() => {
                    pendingRef.current.delete(requestId);
                    setError("The device did not confirm the change. Check its current value.");
                    resolve(false);
                }, 8000);
                pendingRef.current.set(requestId, { resolve, timeout, archive });
            });
        },
        [sendMessage],
    );

    useEffect(() => {
        disposedRef.current = false;
        connect();

        return () => {
            disposedRef.current = true;
            if (retryTimerRef.current) clearTimeout(retryTimerRef.current);
            if (stableTimerRef.current) clearTimeout(stableTimerRef.current);
            retryTimerRef.current = null;
            stableTimerRef.current = null;
            rejectPending();
            socketRef.current?.close();
            socketRef.current = null;
            subscribedCameraRef.current = "";
            latestTelemetryRef.current = null;
        };
    }, [connect, rejectPending]);

    const reconnectNow = useCallback(() => {
        retryCountRef.current = 0;
        if (retryTimerRef.current) clearTimeout(retryTimerRef.current);
        if (stableTimerRef.current) clearTimeout(stableTimerRef.current);
        retryTimerRef.current = null;
        stableTimerRef.current = null;
        const previous = socketRef.current;
        socketRef.current = null;
        subscribedCameraRef.current = "";
        latestTelemetryRef.current = null;
        previous?.close();
        connect();
    }, [connect]);

    const clearError = useCallback(() => setError(null), []);
    const subscribeLogs = useCallback((listener: (message: Extract<ServerMessage, { type: "logPage" | "logLive" }>) => void) => {
        logListeners.current.add(listener);
        return () => { logListeners.current.delete(listener); };
    }, []);

    return {
        status,
        state,
        lastMessageAt,
        error,
        sendCommand,
        reconnectNow,
        clearError,
        subscribeLogs,
    };
}
