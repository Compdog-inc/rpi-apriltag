import type { DeviceMetrics } from "@/core/state/slices/deviceStatus.slice";
import styles from "./SettingsPage.module.css";

const stages = [
    { key: "capture", label: "Camera wait / copy", color: "#60a5fa" },
    { key: "detection", label: "Detection", color: "#a78bfa" },
    { key: "pose", label: "Pose / tracking / drawing", color: "#f472b6" },
    { key: "stream", label: "Stream processing", color: "#fbbf24" },
    { key: "server", label: "MJPEG server", color: "#2dd4bf" },
    { key: "replay", label: "Replay recording", color: "#fb923c" },
    { key: "websocket", label: "WebSocket server", color: "#34d399" },
    { key: "other", label: "Settings / snapshot / other", color: "#94a3b8" },
] as const;

export function ProfilingChart({ profiling }: { profiling?: DeviceMetrics["profiling"] }) {
    const total = profiling ? stages.reduce((sum, stage) => sum + profiling[stage.key], 0) : 0;
    return (
        <section className={styles.profiling} aria-label="Pipeline profiling">
            <div className={styles.profilingHeading}>
                <h3>Pipeline timing</h3>
                <span>{profiling?.frames ? `${profiling.frames} frame${profiling.frames === 1 ? "" : "s"} · ${profiling.total.toFixed(1)} ms / frame` : "No frames this interval"}</span>
            </div>
            <div className={styles.profilingBar} role="img" aria-label="Average time per pipeline stage">
                {profiling && total > 0 ? stages.map((stage) => (
                    <div key={stage.key} style={{ width: `${profiling[stage.key] / total * 100}%`, backgroundColor: stage.color }} title={`${stage.label}: ${profiling[stage.key].toFixed(2)} ms`} />
                )) : null}
            </div>
            <div className={styles.profilingLegend}>
                {stages.map((stage) => (
                    <div key={stage.key}>
                        <i style={{ backgroundColor: stage.color }} />
                        <span>{stage.label}</span>
                        <strong>{profiling ? `${profiling[stage.key].toFixed(2)} ms` : "—"}</strong>
                    </div>
                ))}
            </div>
            <div className={styles.profilingParallel}>
                <span>Hardware frame grab / wait (parallel)</span>
                <strong>{profiling ? `${profiling.grab.toFixed(2)} ms` : "—"}</strong>
            </div>
            <p>Average per frame across active cameras since the last update. Hardware grabbing includes backend frame retrieval and waiting; it overlaps the pipeline and is excluded from the total. Server work also overlaps but is included for visibility.</p>
        </section>
    );
}
