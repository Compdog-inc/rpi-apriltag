"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";

interface LogPage {
    lines: string[];
    cursor: number;
    end: number;
    generation: string;
    hasMore: boolean;
    totalPages: number;
    reset?: boolean;
}

export function downloadLogLines(lines: string[]) {
    const blob = new Blob([lines.join("\n") + (lines.length ? "\n" : "")], { type: "text/plain" });
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement("a");
    anchor.href = url;
    anchor.download = "goatvision.log";
    anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 0);
}

export function useLogTransfer() {
    const store = useWorkspaceStore(useShallow((state) => ({
        requestLogs: state.requestLogs,
        subscribeToLogs: state.subscribeToLogs,
        unsubscribeFromLogs: state.unsubscribeFromLogs,
        history: state.logHistory,
        live: state.logLive,
        progress: state.logProgress,
        error: state.logError,
        complete: state.logComplete,
    })));
    const { requestLogs, subscribeToLogs, unsubscribeFromLogs } = store;
    const session = useRef<{ stop: () => void } | null>(null);
    const [history, setHistory] = useState<string[]>([]);
    const [progress, setProgress] = useState({ pages: 0, total: 0 });
    const [running, setRunning] = useState(false);
    const [complete, setComplete] = useState(false);
    const [error, setError] = useState<string | null>(null);
    const started = useRef(false);

    const stop = useCallback(() => {
        session.current?.stop();
        session.current = null;
        setRunning(false);
    }, []);

    const start = useCallback((view: boolean, onComplete?: (lines: string[]) => void) => {
        started.current = true;
        stop();
        setHistory([]);
        setProgress({ pages: 0, total: 0 });
        setComplete(false);
        setError(null);
        setRunning(true);
        let active = true;
        let subscribed = false;
        const current = {
            stop: () => {
                active = false;
                if (subscribed) void unsubscribeFromLogs();
            },
        };
        session.current = current;

        const fetch = async () => {
            let cursor: number | undefined;
            let end: number | undefined;
            let generation: string | undefined;
            const collected: string[] = [];
            let count = 0;
            try {
                for (;;) {
                    const page = await requestLogs(cursor === undefined ? undefined : { cursor, end, generation }) as LogPage | null;
                    if (!active) return;
                    if (!page) throw new Error("Unable to fetch the log page.");
                    if (page.reset) {
                        cursor = undefined;
                        end = undefined;
                        generation = undefined;
                        collected.length = 0;
                        count = 0;
                        setHistory([]);
                        setProgress({ pages: 0, total: 0 });
                        continue;
                    }
                    if (count === 0) {
                        end = page.end;
                        generation = page.generation;
                        if (view) {
                            subscribed = await subscribeToLogs({ generation, cursor: end });
                            if (!active) {
                                if (subscribed) void unsubscribeFromLogs();
                                return;
                            }
                            if (!subscribed) throw new Error("Unable to subscribe to live logs.");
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
            }
        };
        void fetch();
    }, [stop, requestLogs, subscribeToLogs, unsubscribeFromLogs]);

    useEffect(() => () => session.current?.stop(), []);
    return {
        history: started.current ? history : store.history ?? history,
        live: store.live ?? [],
        progress: started.current ? progress : store.progress ?? progress,
        running,
        complete: started.current ? complete : !!store.complete,
        error: error ?? store.error ?? null,
        start,
        stop,
    };
}
