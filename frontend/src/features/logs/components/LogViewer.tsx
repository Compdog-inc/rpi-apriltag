"use client";

import {
    useEffect,
    useId,
    useLayoutEffect,
    useMemo,
    useRef,
    useState,
} from "react";
import styles from "./LogViewer.module.css";
import { Icon } from "@/shared/components/Icon";
import { LogFilters, logLevel, type LogLevel } from "./LogFilters";

export function LogProgress({
    pages,
    total,
}: {
    pages: number;
    total: number;
}) {
    return (
        <div className={styles.progress}>
            <progress
                aria-label="Log pages loaded"
                max={Math.max(total, 1)}
                value={pages}
            />
            <span>
                {total ? `${pages} / ${total} pages` : `${pages} pages loaded`}
            </span>
        </div>
    );
}

export function LogViewer({
    history,
    live,
    progress,
    complete,
    error,
    onClose,
    onDownload,
}: {
    history: string[];
    live: string[];
    progress: { pages: number; total: number };
    complete: boolean;
    error: string | null;
    onClose: () => void;
    onDownload: () => void;
}) {
    const dialog = useRef<HTMLDialogElement>(null);
    const output = useRef<HTMLDivElement>(null);
    const atBottom = useRef(true);
    const previousHeight = useRef(0);
    const [search, setSearch] = useState("");
    const [minimumTime, setMinimumTime] = useState("");
    const [selected, setSelected] = useState<LogLevel[]>([
        "error",
        "warning",
        "info",
    ]);
    const [hidden, setHidden] = useState({ history: 0, live: 0 });
    const all = useMemo(
        () => [
            ...history.slice(0, Math.max(0, history.length - hidden.history)),
            ...live.slice(hidden.live),
        ],
        [history, live, hidden],
    );
    const filtered = useMemo(
        () =>
            all.filter((line) => {
                const level = logLevel(line);
                const timestamp = line.match(
                    /\[(\d{4}-\d{2}-\d{2})[ T](\d{2}:\d{2}:\d{2})/,
                );
                const time = timestamp
                    ? new Date(`${timestamp[1]}T${timestamp[2]}`).getTime()
                    : null;
                return (
                    (!level || selected.includes(level)) &&
                    (!search ||
                        line.toLowerCase().includes(search.toLowerCase())) &&
                    (!minimumTime ||
                        time === null ||
                        time >= new Date(minimumTime).getTime())
                );
            }),
        [all, search, selected, minimumTime],
    );

    useEffect(() => {
        const element = dialog.current;
        element?.showModal();
        return () => element?.close();
    }, []);

    useLayoutEffect(() => {
        const element = output.current;
        if (!element) return;
        const change = element.scrollHeight - previousHeight.current;
        if (atBottom.current) element.scrollTop = element.scrollHeight;
        else if (change > 0) element.scrollTop += change;
        previousHeight.current = element.scrollHeight;
    }, [filtered]);

    const titleId = useId();

    return (
        <dialog
            ref={dialog}
            className={styles.dialog}
            aria-labelledby={titleId}
            onCancel={(event) => {
                event.preventDefault();
                onClose();
            }}
        >
            <header>
                <h2 id={titleId}>Program Logs</h2>
                <div>
                    <button
                        type="button"
                        className={styles.download}
                        onClick={onDownload}
                        disabled={!complete}
                    >
                        <Icon name="download" size={16} />
                        Download
                    </button>
                    <button
                        type="button"
                        onClick={() => {
                            setHidden({
                                history: history.length,
                                live: live.length,
                            });
                            atBottom.current = true;
                        }}
                    >
                        <Icon name="trash" size={16} />
                        Clear Client Logs
                    </button>
                    <button type="button" onClick={onClose}>
                        <Icon name="close" size={16} />
                        Close
                    </button>
                </div>
            </header>
            <LogFilters
                search={search}
                minimumTime={minimumTime}
                selected={selected}
                onSearch={(value) => {
                    setSearch(value);
                    atBottom.current = true;
                }}
                onTime={(value) => {
                    setMinimumTime(value);
                    atBottom.current = true;
                }}
                onLevel={(level) => {
                    setSelected((current) =>
                        current.includes(level)
                            ? current.filter((item) => item !== level)
                            : [...current, level],
                    );
                    atBottom.current = true;
                }}
            />
            {!complete && <LogProgress {...progress} />}
            {error && (
                <p className={styles.error} role="alert">
                    {error}
                </p>
            )}
            <div
                ref={output}
                className={styles.output}
                role="log"
                aria-label="Device logs"
                onScroll={() => {
                    const element = output.current;
                    if (element)
                        atBottom.current =
                            element.scrollHeight -
                                element.scrollTop -
                                element.clientHeight <
                            30;
                }}
            >
                {filtered.length ? (
                    filtered.map((line, index) => (
                        <div
                            key={`${index}-${line}`}
                            className={styles[logLevel(line) ?? "plain"]}
                        >
                            {line || " "}
                        </div>
                    ))
                ) : (
                    <span className={styles.empty}>
                        {complete ? "No available logs" : "Loading logs…"}
                    </span>
                )}
            </div>
        </dialog>
    );
}
