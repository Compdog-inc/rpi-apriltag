"use client";

import { useEffect, useMemo, useRef, useState } from "react";
import Image from "next/image";
import { useShallow } from "zustand/react/shallow";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { Icon } from "@/shared/components/Icon";
import { Panel } from "@/shared/components/Panel";
import { PoseViewerCanvas } from "@/features/dashboard/components/pose/PoseViewer3D";
import { formatTargetPose } from "@/shared/utils/workspace";
import { importReplayFile, parseReplayArchive, replayCameraColors, replayFrameAt, replayFrameIndexAt, replayImageAt, replayTag3d, replayTargets, replayTimeline, type ReplayArchive, type ReplayCamera } from "../replayArchive";
import styles from "./ReplaysPage.module.css";

const emptyField = { name: "", tags: [], tagSizeMeters: 0 };

function formatTime(time: number) {
    const minutes = Math.floor(time / 60);
    const seconds = Math.floor(time % 60);
    return `${minutes}:${String(seconds).padStart(2, "0")}`;
}

function sizeLabel(size: number) {
    return size >= 1024 * 1024 ? `${(size / 1024 / 1024).toFixed(1)} MB` : `${Math.max(1, Math.round(size / 1024))} KB`;
}

function dateLabel(value: number) {
    const date = new Date(value < 1e12 ? value * 1000 : value);
    return Number.isNaN(date.getTime()) ? "Unknown date" : date.toLocaleString();
}

function download(name: string, data: Uint8Array) {
    const url = URL.createObjectURL(new Blob([new Uint8Array(data)], { type: "application/octet-stream" }));
    const anchor = document.createElement("a");
    anchor.href = url;
    anchor.download = name;
    anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function CameraPreview({ camera, index, color, selected, onSelect }: { camera: ReplayCamera; index: number; color: string; selected: boolean; onSelect: () => void }) {
    const [image, setImage] = useState<string | null>(null);
    useEffect(() => {
        let active = true;
        const bytes = replayImageAt(camera, index);
        if (!bytes) {
            queueMicrotask(() => { if (active) setImage(null); });
            return () => { active = false; };
        }
        const url = URL.createObjectURL(new Blob([new Uint8Array(bytes)], { type: "image/jpeg" }));
        queueMicrotask(() => { if (active) setImage(url); });
        return () => { active = false; URL.revokeObjectURL(url); };
    }, [camera, index]);
    return <div className={`${styles.cameraPreview} ${selected ? styles.cameraSelected : ""}`} style={{ borderColor: selected ? color : undefined }}>
        <button type="button" className={styles.cameraHeading} onClick={onSelect} aria-pressed={selected}><span className={styles.cameraDot} style={{ background: color }} />{camera.name}</button>
        <div className={styles.preview}>{image ? <Image unoptimized width={512} height={320} src={image} alt={`${camera.name} replay frame ${index + 1}`} /> : <span>{index < 0 ? "No camera frame at this time." : "No camera image for this frame."}</span>}</div>
    </div>;
}

export default function ReplaysPage() {
    const state = useWorkspaceStore(useShallow((store) => ({
        connected: store.isConnected(),
        replays: store.replays,
        listReplays: store.listReplays,
        recordReplay: store.recordReplay,
        downloadReplay: store.downloadReplay,
        deleteReplay: store.deleteReplay,
        replayMemoryLimit: store.replayMemoryLimit,
        setReplayMemoryLimit: store.setReplayMemoryLimit,
    })));
    const [seconds, setSeconds] = useState(10);
    const [memoryOverride, setMemory] = useState<string | null>(null);
    const memory = memoryOverride ?? String(state.replayMemoryLimit);
    const [busy, setBusy] = useState<string | null>(null);
    const [error, setError] = useState<string | null>(null);
    const [notice, setNotice] = useState<string | null>(null);
    const [archive, setArchive] = useState<ReplayArchive | null>(null);
    const [selected, setSelected] = useState<string | null>(null);
    const [localName, setLocalName] = useState<string | null>(null);
    const [cameraId, setCameraId] = useState("");
    const [view, setView] = useState<"grid" | "single">("grid");
    const cameraViewRef = useRef<HTMLDivElement>(null);
    const [fullscreen, setFullscreen] = useState(false);
    const [hiddenRaw, setHiddenRaw] = useState<Record<string, boolean>>({});
    const [index, setIndex] = useState(0);
    const [playing, setPlaying] = useState(false);
    const [speed, setSpeed] = useState(1);
    const [logs, setLogs] = useState(false);
    const files = useRef(new Map<string, Uint8Array>());
    const importInput = useRef<HTMLInputElement>(null);
    const opening = useRef(0);
    const previousConnection = useRef(false);
    const connected = state.connected;
    const listReplays = state.listReplays;
    const timeline = useMemo(() => replayTimeline(archive?.cameras ?? []), [archive]);
    const camera = archive?.cameras.find((item) => item.id === cameraId);
    const cameraIndex = replayFrameIndexAt(camera, timeline, index);
    const frame = camera ? replayFrameAt(camera, cameraIndex) : undefined;
    const targets = replayTargets(frame);
    const total = timeline.values.length;
    const startTime = timeline.values[0];
    const currentTime = timeline.timed && startTime !== undefined && timeline.values[index] !== undefined ? Math.max(0, timeline.values[index] - startTime) : 0;
    const duration = timeline.timed && startTime !== undefined && total ? Math.max(0, timeline.values[total - 1] - startTime) : 0;
    const field = frame?.fieldLayout ?? (archive?.cameras.flatMap((item) => item.frames).find((item) => item.fieldLayout)?.fieldLayout) ?? emptyField;
    const colors = useMemo(() => replayCameraColors(archive?.cameras ?? []), [archive]);
    const rawPoseMarkers = useMemo(() => (archive?.cameras ?? []).flatMap((item) => {
        if (hiddenRaw[item.id]) return [];
        const frameIndex = replayFrameIndexAt(item, timeline, index);
        const pose = replayFrameAt(item, frameIndex)?.rawRobotPose;
        return pose ? [{ id: item.id, pose, color: colors[item.id] }] : [];
    }), [archive, hiddenRaw, timeline, index, colors]);
    const poseFrame = frame ?? archive?.cameras.map((item) => replayFrameAt(item, replayFrameIndexAt(item, timeline, index))).find((item) => item?.robotPose);

    useEffect(() => {
        if (connected && !previousConnection.current) void listReplays().catch(() => setError("Unable to list replays."));
        previousConnection.current = connected;
    }, [connected, listReplays]);

    useEffect(() => {
        if (!playing || !total) return;
        const step = () => {
            if (index >= total - 1) { setPlaying(false); return; }
            const next = index + 1;
            if (next >= total - 1) setPlaying(false);
            setIndex(next);
        };
        const frameTime = timeline.values[index];
        const nextTime = timeline.values[index + 1];
        const delay = timeline.timed && frameTime !== undefined && nextTime !== undefined
            ? Math.max(1, (nextTime - frameTime) * 1000 / speed)
            : 1000 / (frame?.camera?.currentFramerate || 30) / speed;
        const timer = setTimeout(step, delay);
        return () => clearTimeout(timer);
    }, [playing, timeline, frame?.camera?.currentFramerate, index, total, speed]);

    const action = async (key: string, callback: () => Promise<void>) => {
        setBusy(key);
        setError(null);
        setNotice(null);
        try { await callback(); }
        catch (error) { setError(error instanceof Error ? error.message : "The replay request failed."); }
        finally { setBusy(null); }
    };

    const openArchive = (parsed: ReplayArchive, name: string, local: boolean) => {
        setArchive(parsed);
        setSelected(local ? null : name);
        setLocalName(local ? name : null);
        setCameraId(parsed.cameras[0].id);
        setHiddenRaw({});
        setIndex(0);
        setPlaying(false);
        setLogs(false);
    };

    const load = (name: string) => action(name, async () => {
        const request = ++opening.current;
        let data = files.current.get(name);
        if (!data) {
            data = await state.downloadReplay(name) ?? undefined;
            if (!data) throw new Error("Unable to download replay.");
        }
        if (request !== opening.current) return;
        files.current.set(name, data);
        const parsed = parseReplayArchive(data);
        if (!parsed.cameras.length) throw new Error("No camera recordings found in this replay.");
        openArchive(parsed, name, false);
    });

    const importLocal = (file: File) => action("import", async () => {
        const request = ++opening.current;
        const parsed = await importReplayFile(file);
        if (request !== opening.current) return;
        openArchive(parsed, file.name, true);
        setNotice("Local replay opened. It has not been uploaded or saved to the device.");
    });

    const record = () => action("record", async () => {
        if (!Number.isFinite(seconds) || seconds <= 0 || seconds > 3600) throw new Error("Enter a duration between 1 and 3600 seconds.");
        if (!await state.recordReplay(seconds)) throw new Error("Unable to record replay.");
        setNotice("Replay recorded.");
    });

    const remove = (name: string) => action(`delete:${name}`, async () => {
        if (!window.confirm(`Delete ${name}?`)) return;
        if (!await state.deleteReplay(name)) throw new Error("Unable to delete replay.");
        files.current.delete(name);
        if (selected === name) { setArchive(null); setSelected(null); setPlaying(false); }
        setNotice("Replay deleted.");
    });

    const save = (name: string) => action(`download:${name}`, async () => {
        let data = files.current.get(name);
        if (!data) data = await state.downloadReplay(name) ?? undefined;
        if (!data) throw new Error("Unable to download replay.");
        files.current.set(name, data);
        download(name, data);
    });

    const setLimit = () => action("memory", async () => {
        const value = Number(memory);
        if (!Number.isInteger(value) || value < 1) throw new Error("Enter a positive memory limit in MB.");
        if (!await state.setReplayMemoryLimit(value)) throw new Error("Unable to save replay memory limit.");
        setNotice("Replay memory limit saved.");
    });

    const togglePlayback = () => {
        if (!total) return;
        if (index >= total - 1) setIndex(0);
        setPlaying((current) => !current);
    };

    const seek = (value: number) => {
        setIndex(Math.min(Math.max(0, value), Math.max(0, total - 1)));
        setPlaying(false);
    };

    const selectCamera = (id: string) => { setCameraId(id); };

    useEffect(() => {
        const sync = () => setFullscreen(document.fullscreenElement === cameraViewRef.current);
        document.addEventListener("fullscreenchange", sync);
        return () => document.removeEventListener("fullscreenchange", sync);
    }, []);

    const toggleFullscreen = async () => {
        try {
            if (document.fullscreenElement === cameraViewRef.current) await document.exitFullscreen();
            else if (cameraViewRef.current) await cameraViewRef.current.requestFullscreen();
        } catch {
            setError("Fullscreen is unavailable or permission was denied.");
        }
    };

    return <div className={styles.page}>
        <header className={styles.header}>
            <div><h1>Replays</h1><p>Record, download, and inspect recent camera frames.</p></div>
            <div className={styles.record}>
                <label htmlFor="replay-seconds">Seconds</label>
                <input id="replay-seconds" type="number" min="1" max="3600" value={seconds} onChange={(event) => setSeconds(event.target.valueAsNumber)} />
                <button type="button" disabled={!state.connected || !!busy} onClick={record}><Icon name="record" />{busy === "record" ? "Recording…" : "Record replay"}</button>
            </div>
        </header>
        {error && <p role="alert" className={styles.error}>{error}</p>}
        {notice && <p role="status" className={styles.notice}>{notice}</p>}
        <div className={styles.layout}>
            <aside className={styles.sidebar}>
                <Panel title="Replay archive" action={<div className={styles.archiveActions}><button type="button" disabled={!!busy} onClick={() => importInput.current?.click()} aria-label="Import local replay">Import</button><button type="button" disabled={!state.connected || !!busy} onClick={() => void action("list", async () => { if (!await state.listReplays()) throw new Error("Unable to list replays."); })} aria-label="Refresh replay list"><Icon name="refresh" /></button></div>}>
                    <input ref={importInput} type="file" accept=".replay" aria-label="Local replay file" className={styles.hiddenInput} onChange={(event) => { const file = event.currentTarget.files?.[0]; event.currentTarget.value = ""; if (file) void importLocal(file); }} />
                    <div className={styles.list}>
                        {localName && <div className={styles.localReplay}><span>Local replay · not saved to device</span><strong title={localName}>{localName}</strong></div>}
                        {state.replays.length ? [...state.replays].sort((a, b) => b.createdAt - a.createdAt).map((item) => <div key={item.name} className={`${styles.replay} ${selected === item.name ? styles.selected : ""}`}>
                            <button type="button" className={styles.replayName} disabled={!!busy} onClick={() => void load(item.name)} title={item.name}>
                                <strong>{item.name}</strong><span>{dateLabel(item.createdAt)} · {sizeLabel(item.size)}</span>
                            </button>
                            <div className={styles.replayActions}>
                                <button type="button" title="Download replay" aria-label={`Download ${item.name}`} disabled={!state.connected || !!busy} onClick={() => void save(item.name)}><Icon name="download" size={16} /></button>
                                <button type="button" title="Delete replay" aria-label={`Delete ${item.name}`} disabled={!state.connected || !!busy} onClick={() => void remove(item.name)}><Icon name="trash" size={16} /></button>
                            </div>
                        </div>) : <p className={styles.empty}>{state.connected ? "No replays available." : "Connect to the device to list replays."}</p>}
                    </div>
                </Panel>
                <Panel title="Cameras">
                    <div className={styles.cameraList}>
                        {archive?.cameras.length ? archive.cameras.map((item) => <div key={item.id} className={styles.cameraItem}>
                            <button type="button" className={styles.cameraChoice} aria-pressed={cameraId === item.id} onClick={() => selectCamera(item.id)}><span className={styles.cameraDot} style={{ background: colors[item.id] }} /><span>{item.name}</span></button>
                            <label title={`Show raw robot pose for ${item.name}`}><input type="checkbox" aria-label={`Show raw pose for ${item.name}`} checked={!hiddenRaw[item.id]} onChange={(event) => setHiddenRaw((current) => ({ ...current, [item.id]: !event.target.checked }))} /><span>Raw pose</span></label>
                        </div>) : <p className={styles.empty}>Select a replay to list cameras.</p>}
                    </div>
                </Panel>
                <Panel title="Replay memory">
                    <div className={styles.memory}><label htmlFor="replay-memory">Buffer per camera (MB)</label><div><input id="replay-memory" type="number" min="1" value={memory} onChange={(event) => setMemory(event.target.value)} /><button type="button" disabled={!state.connected || !!busy} onClick={() => void setLimit()}>Save</button></div></div>
                </Panel>
            </aside>
            <section className={styles.viewer}>
                <div className={styles.visuals}>
                    <Panel title="Camera views" action={archive && <div className={styles.viewActions}><button type="button" aria-pressed={view === "grid"} onClick={() => setView("grid")}>Grid</button><button type="button" aria-pressed={view === "single"} onClick={() => setView("single")}>Single camera</button><select aria-label="Replay camera" value={cameraId} onChange={(event) => selectCamera(event.target.value)}>{archive.cameras.map((item) => <option key={item.id} value={item.id}>{item.name}</option>)}</select></div>}>
                        <div ref={cameraViewRef} className={`${styles.cameraGrid} ${view === "single" ? styles.singleCamera : ""}`}>
                            {archive && <button type="button" className={styles.fullscreenButton} aria-label={fullscreen ? "Exit camera fullscreen" : "View cameras fullscreen"} title={fullscreen ? "Exit fullscreen" : "View fullscreen"} onClick={() => void toggleFullscreen()}><Icon name={fullscreen ? "collapse" : "expand"} size={18} /></button>}
                            {archive?.cameras.length ? (view === "grid" ? archive.cameras : archive.cameras.filter((item) => item.id === cameraId)).map((item) => <CameraPreview key={item.id} camera={item} index={replayFrameIndexAt(item, timeline, index)} color={colors[item.id]} selected={item.id === cameraId} onSelect={() => selectCamera(item.id)} />) : <div className={styles.preview}><span>{busy ? "Loading replay…" : "Select a replay to begin playback."}</span></div>}
                        </div>
                    </Panel>
                    <Panel title="3D pose"><div className={styles.pose}><PoseViewerCanvas enabled={!!camera} fieldLayout={field} robotToCamera={frame?.camera?.robotToCamera ?? undefined} targets={replayTag3d(frame)} robotPose={poseFrame?.robotPose} rawPoseMarkers={rawPoseMarkers} defaultView="Robot Pose in Field Space" placeholder={<span className={styles.empty}>Select a replay to view poses.</span>} /></div></Panel>
                </div>
                <Panel title="Timeline">
                    <div className={styles.timeline}>
                        <input type="range" aria-label="Replay timeline" min="0" max={Math.max(0, total - 1)} value={Math.min(index, Math.max(0, total - 1))} disabled={!total} onChange={(event) => seek(event.target.valueAsNumber)} />
                        <div className={styles.controls}>
                            <button type="button" aria-label="Previous frame" disabled={!total || index === 0} onClick={() => seek(index - 1)}><Icon name="previous" /></button>
                            <button type="button" aria-label={playing ? "Pause" : "Play"} disabled={!total} onClick={togglePlayback}><Icon name={playing ? "pause" : "play"} /></button>
                            <button type="button" aria-label="Next frame" disabled={!total || index >= total - 1} onClick={() => seek(index + 1)}><Icon name="next" /></button>
                            <span>Frame {total ? index + 1 : 0} / {total}</span>
                            <span>{formatTime(currentTime)} / {formatTime(duration)}</span>
                            <label>Speed <select aria-label="Playback speed" value={speed} onChange={(event) => setSpeed(Number(event.target.value))}>{[0.25, 0.5, 1, 2, 4].map((value) => <option key={value} value={value}>{value}×</option>)}</select></label>
                        </div>
                    </div>
                </Panel>
                <Panel title={camera ? `Detected targets · ${camera.name}` : "Detected targets"} action={<span>{targets.length} targets</span>}>
                    <div className={styles.targets}>{targets.length ? <table><thead><tr><th>Tag ID</th><th>Yaw</th><th>Pitch</th><th>Area</th><th>Ambiguity</th><th>3D pose</th></tr></thead><tbody>{targets.map((target, key) => <tr key={`${target.id}-${key}`}><td>{target.tag3d ? `${target.tag3d.id}:${target.tag3d.discriminator}` : target.id}</td><td>{target.yaw.toFixed(1)}°</td><td>{target.pitch.toFixed(1)}°</td><td>{(target.area * 100).toFixed(2)}%</td><td>{target.ambiguity?.toFixed(2) ?? "—"}</td><td>{formatTargetPose(target.tag3d?.pose)}</td></tr>)}</tbody></table> : <p className={styles.empty}>{camera ? "No targets detected in this frame." : "Select a replay to view targets."}</p>}</div>
                </Panel>
                {archive?.logs && <Panel title="Device log" action={<button type="button" onClick={() => setLogs(!logs)}>{logs ? "Hide" : "Show"}</button>}>{logs && <pre className={styles.logs}>{archive.logs}</pre>}</Panel>}
            </section>
        </div>
    </div>;
}
