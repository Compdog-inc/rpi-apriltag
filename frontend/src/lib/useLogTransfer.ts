"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import type { ClientRequest, ServerMessage } from "./device-protocol";
import { LiveLogCursor } from "./log-live";

type LogMessage = Extract<ServerMessage, { type: "logPage" | "logLive" }>;
type LogPage = Extract<LogMessage, { type: "logPage" }>;

export function useLogTransfer(sendCommand: (message: ClientRequest) => Promise<boolean>,
    subscribe: (listener: (message: LogMessage) => void) => () => void) {
    const session = useRef<{ stop: () => void } | null>(null);
    const [history, setHistory] = useState<string[]>([]);
    const [live, setLive] = useState<string[]>([]);
    const [progress, setProgress] = useState({ pages: 0, total: 0 });
    const [running, setRunning] = useState(false);
    const [complete, setComplete] = useState(false);
    const [error, setError] = useState<string | null>(null);

    const stop = useCallback(() => {
        session.current?.stop();
        session.current = null;
        setRunning(false);
    }, []);

    const start = useCallback((view: boolean, onComplete?: (lines: string[]) => void) => {
        stop();
        setHistory([]);
        setLive([]);
        setProgress({ pages: 0, total: 0 });
        setComplete(false);
        setError(null);
        setRunning(true);
        let active = true;
        let subscribed = false;
        let latest: LogPage | null = null;
        let fetching = false;
        let restartRequested = false;
        const liveCursor = new LiveLogCursor();
        let detach = () => {};
        const current = {
            stop: () => {
                active = false;
                detach();
                if (subscribed) void sendCommand({ type: "unsubscribeLogs" });
            },
        };
        session.current = current;
        detach = subscribe((message) => {
            if (!active) return;
            if (message.type === "logPage") latest = message;
            else if (message.reset) {
                liveCursor.reset(message.generation);
                setHistory([]);
                setLive([]);
                setProgress({ pages: 0, total: 0 });
                setComplete(false);
                if (fetching) restartRequested = true;
                else void fetch();
            } else if (message.lines.length) {
                if (!liveCursor.accept(message.generation, message.cursor)) return;
                setLive((previous) => [...previous, ...message.lines]);
            }
        });

        const fetch = async () => {
            fetching = true;
            let cursor: number | undefined;
            let end: number | undefined;
            let generation: string | undefined;
            let count = 0;
            const collected: string[] = [];
            try {
                for (;;) {
                    latest = null;
                    const ok = await sendCommand({ type: "getLogs", ...(cursor === undefined ? {} : { cursor, end, generation }) });
                    if (!active) return;
                    const page = latest as LogPage | null;
                    if (!ok || !page) throw new Error("Unable to fetch the log page.");
                    if (page.reset || restartRequested) {
                        restartRequested = false;
                        cursor = undefined;
                        end = undefined;
                        generation = undefined;
                        collected.length = 0;
                        count = 0;
                        setHistory([]);
                        continue;
                    }
                    if (count === 0) {
                        end = page.end;
                        generation = page.generation;
                        if (view) {
                            liveCursor.reset(generation, end);
                            subscribed = await sendCommand({ type: "subscribeLogs", generation, cursor: end });
                            if (!subscribed) throw new Error("Unable to subscribe to live logs.");
                            if (restartRequested) continue;
                        }
                    }
                    collected.unshift(...page.lines);
                    setHistory([...collected]);
                    ++count;
                    setProgress({ pages: count, total: Math.max(page.totalPages, count) });
                    if (!page.hasMore) {
                        setComplete(true);
                        setRunning(false);
                        onComplete?.([...collected]);
                        return;
                    }
                    cursor = page.cursor;
                }
            } catch (failure) {
                if (active) {
                    setError(failure instanceof Error ? failure.message : "Unable to load logs.");
                    setRunning(false);
                }
            } finally {
                fetching = false;
            }
        };
        void fetch();
    }, [sendCommand, stop, subscribe]);

    useEffect(() => () => session.current?.stop(), []);
    return { history, live, progress, running, complete, error, start, stop };
}
