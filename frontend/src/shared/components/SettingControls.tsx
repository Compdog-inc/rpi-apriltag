"use client";

import { useEffect, useRef, useState, type ReactNode } from "react";
import settingControlsStyles from "./SettingControls.module.css";
import { RateLimitedSetting } from "../utils/rateLimit";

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
        <div className={settingControlsStyles.settingRow}>
            <div className={settingControlsStyles.settingLabel}>
                <span>{label}</span>
                {description && <small>{description}</small>}
            </div>
            <div className={settingControlsStyles.settingControl}>
                {children}
            </div>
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
            className={`${settingControlsStyles.toggle} ${checked ? settingControlsStyles.toggleOn : ""}`}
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
    const [draft, setDraft] = useState(value);
    const dragging = useRef(false);
    const callback = useRef(onChange);
    const limiter = useRef<RateLimitedSetting | null>(null);
    useEffect(() => { callback.current = onChange; }, [onChange]);
    useEffect(() => {
        limiter.current = new RateLimitedSetting((next) => callback.current(next));
        return () => limiter.current?.cancel();
    }, []);
    useEffect(() => {
        if (!dragging.current) setDraft(value);
    }, [value]);
    useEffect(() => {
        const finish = () => {
            if (dragging.current) {
                dragging.current = false;
                limiter.current?.flush();
            }
        };
        window.addEventListener("pointerup", finish);
        window.addEventListener("pointercancel", finish);
        return () => {
            window.removeEventListener("pointerup", finish);
            window.removeEventListener("pointercancel", finish);
        };
    }, []);
    const release = () => {
        if (!dragging.current) return;
        dragging.current = false;
        limiter.current?.flush();
    };
    return (
        <SettingRow label={label}>
            <input
                aria-label={label}
                type="range"
                min={min}
                max={max}
                step={step}
                value={draft}
                disabled={disabled}
                onPointerDown={() => { dragging.current = true; }}
                onPointerUp={release}
                onPointerCancel={release}
                onLostPointerCapture={release}
                onBlur={release}
                onKeyUp={release}
                onChange={(event) => {
                    const next = Number(event.currentTarget.value);
                    setDraft(next);
                    if (dragging.current) limiter.current?.change(next);
                    else {
                        limiter.current?.change(next);
                        limiter.current?.flush();
                    }
                }}
            />
            <output className={settingControlsStyles.rangeValue}>
                {format(draft)}
            </output>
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
        if (input && document.activeElement !== input)
            input.value = String(value);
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
