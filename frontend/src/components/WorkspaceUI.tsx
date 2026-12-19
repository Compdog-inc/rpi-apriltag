"use client";

import { useEffect, useRef, type ReactNode } from "react";
import type { CameraState, Pose3D } from "../lib/device-protocol";
import styles from "../app/page.module.css";

export type IconName = "grid" | "camera" | "settings" | "target" | "book" | "link" | "refresh" | "chevron" | "expand" | "collapse";


export function cameraDisplayName(camera: CameraState): string {
    return camera.displayName || camera.name;
}

export function Icon({ name, size = 18 }: { name: IconName; size?: number }) {
    const shape: Record<IconName, ReactNode> = {
        grid: <><rect x="3" y="3" width="7" height="7" rx="1" /><rect x="14" y="3" width="7" height="7" rx="1" /><rect x="3" y="14" width="7" height="7" rx="1" /><rect x="14" y="14" width="7" height="7" rx="1" /></>,
        camera: <><path d="M4 7h3l1.5-2h7L17 7h3a1 1 0 0 1 1 1v11H3V8a1 1 0 0 1 1-1Z" /><circle cx="12" cy="13" r="3.5" /></>,
        settings: <><path d="M12 8.5a3.5 3.5 0 1 0 0 7 3.5 3.5 0 0 0 0-7Z" /><path d="m19.4 15 .1.1a1.8 1.8 0 0 1-2.5 2.5l-.1-.1a1.8 1.8 0 0 0-3 .9v.2a1.8 1.8 0 0 1-3.6 0v-.2a1.8 1.8 0 0 0-3-.9l-.1.1a1.8 1.8 0 0 1-2.5-2.5l.1-.1a1.8 1.8 0 0 0-.9-3H3.7a1.8 1.8 0 0 1 0-3.6h.2a1.8 1.8 0 0 0 .9-3l-.1-.1a1.8 1.8 0 0 1 2.5-2.5l.1.1a1.8 1.8 0 0 0 3-.9v-.2a1.8 1.8 0 0 1 3.6 0v.2a1.8 1.8 0 0 0 3 .9l.1-.1a1.8 1.8 0 0 1 2.5 2.5l-.1.1a1.8 1.8 0 0 0 .9 3h.2a1.8 1.8 0 0 1 0 3.6h-.2a1.8 1.8 0 0 0-.9 3Z" /></>,
        target: <><circle cx="12" cy="12" r="8.5" /><circle cx="12" cy="12" r="3.5" /><path d="M12 1v3M12 20v3M1 12h3M20 12h3" /></>,
        book: <><path d="M4 4.5A2.5 2.5 0 0 1 6.5 2H20v17H6.5A2.5 2.5 0 0 0 4 21.5v-17Z" /><path d="M4 18.5A2.5 2.5 0 0 1 6.5 16H20M8 6h8M8 10h8" /></>,
        link: <><path d="M10 13a5 5 0 0 0 7.1 0l2-2A5 5 0 0 0 12 3.9l-1.1 1.1" /><path d="M14 11a5 5 0 0 0-7.1 0l-2 2A5 5 0 0 0 12 20.1l1.1-1.1" /></>,
        refresh: <><path d="M20 7v5h-5" /><path d="M4.8 9A7.5 7.5 0 0 1 18 6.5L20 12M4 17v-5h5" /><path d="M19.2 15A7.5 7.5 0 0 1 6 17.5L4 12" /></>,
        chevron: <path d="m7 10 5 5 5-5" />,
        expand: <path d="M8 3H5a2 2 0 0 0-2 2v3m13-5h3a2 2 0 0 1 2 2v3M21 16v3a2 2 0 0 1-2 2h-3M3 16v3a2 2 0 0 0 2 2h3" />,
        collapse: <path d="M8 3v5H3m13-5v5h5M3 16h5v5m13-5h-5v5" />,
    };

    return (
        <svg
            aria-hidden="true"
            width={size}
            height={size}
            viewBox="0 0 24 24"
            fill="none"
            stroke="currentColor"
            strokeWidth="1.7"
            strokeLinecap="round"
            strokeLinejoin="round"
        >
            {shape[name]}
        </svg>
    );
}

export function Panel({
    title,
    action,
    children,
    className = "",
}: {
    title: ReactNode;
    action?: ReactNode;
    children: ReactNode;
    className?: string;
}) {
    return (
        <section className={`${styles.panel} ${className}`}>
            <header className={styles.panelHeader}>
                <h2>{title}</h2>
                {action}
            </header>
            {children}
        </section>
    );
}

export function SettingRow({
    label,
    description,
    children,
}: {
    label: string;
    description?: string;
    children: ReactNode;
}) {
    return (
        <div className={styles.settingRow}>
            <div className={styles.settingLabel}>
                <span>{label}</span>
                {description && <small>{description}</small>}
            </div>
            <div className={styles.settingControl}>{children}</div>
        </div>
    );
}

export function Toggle({
    label,
    checked,
    disabled,
    onChange,
}: {
    label: string;
    checked: boolean;
    disabled: boolean;
    onChange: (value: boolean) => void;
}) {
    return (
        <button
            type="button"
            role="switch"
            aria-label={label}
            aria-checked={checked}
            disabled={disabled}
            className={`${styles.toggle} ${checked ? styles.toggleOn : ""}`}
            onClick={() => onChange(!checked)}
        >
            <span />
        </button>
    );
}

export function RangeSetting({
    label,
    value,
    min,
    max,
    step = 1,
    disabled,
    format = (number) => String(number),
    onChange,
}: {
    label: string;
    value: number;
    min: number;
    max: number;
    step?: number;
    disabled: boolean;
    format?: (value: number) => string;
    onChange: (value: number) => void;
}) {
    return (
        <SettingRow label={label}>
            <input
                aria-label={label}
                type="range"
                min={min}
                max={max}
                step={step}
                value={value}
                disabled={disabled}
                onChange={(event) => onChange(Number(event.currentTarget.value))}
            />
            <output className={styles.rangeValue}>{format(value)}</output>
        </SettingRow>
    );
}

export function NumericInput({
    label,
    value,
    step,
    disabled,
    onChange,
}: {
    label: string;
    value: number;
    step: number;
    disabled: boolean;
    onChange: (value: number) => void;
}) {
    const inputRef = useRef<HTMLInputElement>(null);

    useEffect(() => {
        const input = inputRef.current;
        if (input && document.activeElement !== input) input.value = String(value);
    }, [value]);

    return (
        <input
            ref={inputRef}
            aria-label={label}
            type="number"
            step={step}
            defaultValue={String(value)}
            disabled={disabled}
            onChange={(event) => {
                const nextValue = event.currentTarget.valueAsNumber;
                if (Number.isFinite(nextValue)) onChange(nextValue);
            }}
            onBlur={() => {
                const input = inputRef.current;
                if (input) input.value = String(value);
            }}
        />
    );
}

export function formatUptime(seconds: number | undefined): string {
    if (seconds === undefined) return "—";
    const days = Math.floor(seconds / 86400);
    const hours = Math.floor((seconds % 86400) / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    return days > 0 ? `${days}d ${hours}h` : `${hours}h ${minutes}m`;
}

export function formatSystemMetric(value: number | null | undefined, unit: string): string {
    return value === null || value === undefined ? "Unavailable" : `${value.toFixed(1)}${unit}`;
}

export function formatTargetPose(pose: Pose3D | null | undefined): string {
    if (!pose) return "—";
    const degrees = 180 / Math.PI;
    return `X ${pose.x.toFixed(2)} · Y ${pose.y.toFixed(2)} · Z ${pose.z.toFixed(2)} m / ` +
        `R ${(pose.roll * degrees).toFixed(1)}° · P ${(pose.pitch * degrees).toFixed(1)}° · Y ${(pose.yaw * degrees).toFixed(1)}°`;
}

export const identityTransform: Pose3D = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };

export function streamUrl(cameraId: string): string {
    const protocol = window.location.protocol === "https:" ? "https:" : "http:";
    return `${protocol}//${window.location.hostname}:5801/${encodeURIComponent(cameraId)}`;
}

export function Metric({ label, value }: { label: string; value: string }) {
    return (
        <div className={styles.metricRow}>
            <span>{label}</span>
            <strong>{value}</strong>
        </div>
    );
}

export function WaitingForState() {
    return (
        <div className={styles.waitingState}>
            <span className={styles.spinner} />
            <span>Connect to the device to load live settings.</span>
        </div>
    );
}
