"use client";

import styles from "./LogViewer.module.css";
import { Icon } from "@/shared/components/Icon";
import { Toggle } from "@/shared/components/SettingControls";

export const logLevels = ["error", "warning", "info", "debug"] as const;
export type LogLevel = typeof logLevels[number];

export function logLevel(line: string): LogLevel | undefined {
    const match = line.match(/\[(trace|debug|info|warning|warn|error|critical|fatal)\]/i)?.[1].toLowerCase();
    if (match === "trace" || match === "debug") return "debug";
    if (match === "critical" || match === "fatal" || match === "error") return "error";
    if (match === "warn" || match === "warning") return "warning";
    return match === "info" ? "info" : undefined;
}

export function LogFilters({ search, minimumTime, selected, onSearch, onTime, onLevel }: {
    search: string; minimumTime: string; selected: LogLevel[];
    onSearch: (value: string) => void; onTime: (value: string) => void; onLevel: (value: LogLevel) => void;
}) {
    return <div className={styles.toolbar}>
        <label className={styles.field}><span>Search</span><div>
            <Icon name="search" size={16} />
            <input aria-label="Search logs" placeholder="Search logs…" value={search}
                onChange={(event) => onSearch(event.currentTarget.value)} />
        </div></label>
        <label className={styles.field}><span>Minimum Time</span><div>
            <Icon name="clock" size={16} />
            <input aria-label="Minimum time" type="datetime-local" value={minimumTime}
                onChange={(event) => onTime(event.currentTarget.value)} />
        </div></label>
        <div className={styles.filters}>{logLevels.map((level) => <label key={level}>
            <span>{level === "warning" ? "Warn" : level[0].toUpperCase() + level.slice(1)}</span>
            <Toggle label={`${level} logs`} checked={selected.includes(level)} disabled={false} onChange={() => onLevel(level)} />
        </label>)}</div>
    </div>;
}
