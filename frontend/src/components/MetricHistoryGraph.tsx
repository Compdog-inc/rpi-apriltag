"use client";

import { useEffect, useRef, useState } from "react";
import styles from "./SettingsPage.module.css";

const metricHistoryLength = 60;

export function MetricHistoryGraph({
    label,
    value,
    sampleTimestamp,
    maximum,
    color,
}: {
    label: string;
    value: number | null | undefined;
    sampleTimestamp: number | null;
    maximum?: number;
    color: string;
}) {
    const [history, setHistory] = useState<(number | null)[]>(() =>
        Array.from({ length: metricHistoryLength }, () => null),
    );
    const latestSample = useRef({
        timestamp: sampleTimestamp,
        value: value != null && Number.isFinite(value) ? value : null,
    });
    const lastSampledTimestamp = useRef<number | null>(null);

    useEffect(() => {
        latestSample.current = {
            timestamp: sampleTimestamp,
            value: value != null && Number.isFinite(value) ? value : null,
        };
    }, [sampleTimestamp, value]);

    useEffect(() => {
        const appendNewSample = () => {
            const sample = latestSample.current;
            if (
                sample.timestamp === null ||
                sample.timestamp === lastSampledTimestamp.current
            ) {
                return;
            }
            lastSampledTimestamp.current = sample.timestamp;
            setHistory((previous) => [...previous.slice(1), sample.value]);
        };

        appendNewSample();
        const timer = setInterval(appendNewSample, 1000);
        return () => clearInterval(timer);
    }, []);

    const networkMaximum = Math.max(
        1,
        ...history.filter((sample): sample is number => sample !== null),
    );
    const visibleMaximum = maximum ?? networkMaximum * 1.1;
    const graphWidth = 600;
    const graphHeight = 48;
    const topInset = 4;
    const bottomInset = 4;
    const graphPath = history.reduce(
        (path, sample, index) => {
            if (sample === null) return { path: path.path, drawing: false };
            const x = 4 + (index / (metricHistoryLength - 1)) * (graphWidth - 8);
            const y = graphHeight - bottomInset -
                (Math.min(Math.max(sample, 0), visibleMaximum) / visibleMaximum) *
                    (graphHeight - topInset - bottomInset);
            return {
                path: `${path.path}${path.drawing ? "L" : "M"}${x.toFixed(2)},${y.toFixed(2)} `,
                drawing: true,
            };
        },
        { path: "", drawing: false },
    ).path;
    const latestHistorySample = history.at(-1);
    const latestY = latestHistorySample == null
        ? null
        : graphHeight - bottomInset -
          (Math.min(Math.max(latestHistorySample, 0), visibleMaximum) / visibleMaximum) *
              (graphHeight - topInset - bottomInset);

    return (
        <svg
            className={styles.systemMetricGraph}
            viewBox={`0 0 ${graphWidth} ${graphHeight}`}
            preserveAspectRatio="none"
            role="img"
            aria-label={`${label} over the last 60 seconds`}
        >
            <title>{label} history, rolling 60-second window</title>
            {[0.25, 0.5, 0.75].map((fraction) => {
                const y = graphHeight - bottomInset -
                    fraction * (graphHeight - topInset - bottomInset);
                return (
                    <line
                        key={fraction}
                        x1="0"
                        x2={graphWidth}
                        y1={y}
                        y2={y}
                        className={styles.systemMetricGridline}
                    />
                );
            })}
            <path
                d={graphPath}
                fill="none"
                stroke={color}
                strokeWidth="2.2"
                strokeLinecap="round"
                strokeLinejoin="round"
                vectorEffect="non-scaling-stroke"
            />
            {latestY !== null && (
                <circle
                    cx={graphWidth - 4}
                    cy={latestY}
                    r="3"
                    fill={color}
                    className={styles.systemMetricCurrentPoint}
                />
            )}
        </svg>
    );
}
