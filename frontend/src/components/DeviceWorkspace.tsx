"use client";

/* eslint-disable @next/next/no-img-element -- Live MJPEG streams must bypass Next's image optimizer. */
import Link from "next/link";
import { usePathname, useRouter } from "next/navigation";
import { createContext, useContext, useEffect, useMemo, useRef, useState, useSyncExternalStore, type FormEvent, type ReactNode } from "react";
import styles from "../app/page.module.css";
import PoseViewer3D from "./PoseViewer3D";
import { isSettingsExport, isSingleTagPoseAlgorithm } from "../lib/device-protocol";
import { useDeviceSocket } from "../lib/use-device-socket";
import type {
    CameraSettings,
    CameraPipelineState,
    CameraState,
    DetectionSettings,
    DeviceState,
    Pose3D,
    SettingsExport,
} from "../lib/device-protocol";

type Tab = "dashboard" | "settings" | "matching" | "documentation";
type IconName = "grid" | "camera" | "settings" | "target" | "book" | "link" | "refresh" | "chevron" | "expand" | "collapse";

const navigation: { id: Tab; href: string; label: string; icon: IconName }[] = [
    { id: "dashboard", href: "/dashboard", label: "Dashboard", icon: "grid" },
    { id: "settings", href: "/settings", label: "Settings", icon: "settings" },
    { id: "matching", href: "/matching", label: "Camera matching", icon: "target" },
    { id: "documentation", href: "/documentation", label: "Documentation", icon: "book" },
];

interface WorkspaceValue {
    state: DeviceState | null;
    status: "connecting" | "connected" | "reconnecting";
    connected: boolean;
    lastMessageAt: number | null;
    error: string | null;
    now: number;
    selectedCameraId: string | null;
    selectedPipeline: CameraPipelineState | null;
    selectedCamera: CameraState | null;
    viewState: DeviceState | null;
    cameraSettings: CameraSettings | null;
    detectionSettings: DetectionSettings | null;
    changeCameraSettings: (patch: Partial<CameraSettings>) => void;
    changeDetectionSettings: (patch: Partial<DetectionSettings>) => void;
    activateCamera: (cameraId: string) => Promise<boolean>;
    deactivateCamera: (cameraId: string) => Promise<boolean>;
    selectCamera: (cameraId: string) => void;
    reconnectNow: () => void;
    clearError: () => void;
    sendCommand: ReturnType<typeof useDeviceSocket>["sendCommand"];
}

function cameraDisplayName(camera: CameraState): string {
    return camera.displayName || camera.name;
}

const WorkspaceContext = createContext<WorkspaceValue | null>(null);

function useWorkspace(): WorkspaceValue {
    const workspace = useContext(WorkspaceContext);
    if (!workspace) throw new Error("Workspace context is unavailable");
    return workspace;
}

function Icon({ name, size = 18 }: { name: IconName; size?: number }) {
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

function Panel({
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

function SettingRow({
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

function Toggle({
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

function RangeSetting({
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

function NumericInput({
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

function formatUptime(seconds: number | undefined): string {
    if (seconds === undefined) return "—";
    const days = Math.floor(seconds / 86400);
    const hours = Math.floor((seconds % 86400) / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    return days > 0 ? `${days}d ${hours}h` : `${hours}h ${minutes}m`;
}

function formatSystemMetric(value: number | null | undefined, unit: string): string {
    return value === null || value === undefined ? "Unavailable" : `${value.toFixed(1)}${unit}`;
}

function formatTargetPose(pose: Pose3D | null | undefined): string {
    if (!pose) return "—";
    const degrees = 180 / Math.PI;
    return `X ${pose.x.toFixed(2)} · Y ${pose.y.toFixed(2)} · Z ${pose.z.toFixed(2)} m / ` +
        `R ${(pose.roll * degrees).toFixed(1)}° · P ${(pose.pitch * degrees).toFixed(1)}° · Y ${(pose.yaw * degrees).toFixed(1)}°`;
}

const identityTransform: Pose3D = { x: 0, y: 0, z: 0, roll: 0, pitch: 0, yaw: 0 };

function streamUrl(cameraId: string): string {
    const protocol = window.location.protocol === "https:" ? "https:" : "http:";
    return `${protocol}//${window.location.hostname}:5801/${encodeURIComponent(cameraId)}`;
}

function subscribeToLocation(callback: () => void) {
    window.addEventListener("popstate", callback);
    return () => window.removeEventListener("popstate", callback);
}

function getLocationSearch() {
    return window.location.search;
}

function getServerLocationSearch() {
    return "";
}

export default function DeviceWorkspace({ children }: { children: ReactNode }) {
    const pathname = usePathname();
    const activeTab = navigation.find((item) => item.href === pathname)?.id ?? "dashboard";
    const search = useSyncExternalStore(subscribeToLocation, getLocationSearch, getServerLocationSearch);
    const [compact, setCompact] = useState(false);
    const [selectedCameraId, setSelectedCameraId] = useState<string | null>(null);
    const [cameraDraft, setCameraDraft] = useState<Partial<CameraSettings>>({});
    const [detectionDraft, setDetectionDraft] = useState<Partial<DetectionSettings>>({});
    const [now, setNow] = useState(0);
    const cameraTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const detectionTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const cameraClearTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const detectionClearTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const cameraPatch = useRef<Partial<CameraSettings>>({});
    const detectionPatch = useRef<Partial<DetectionSettings>>({});
    const { status, state, lastMessageAt, error, sendCommand, reconnectNow, clearError } = useDeviceSocket();

    const connected = status === "connected";
    const requestedCameraId = activeTab === "dashboard"
        ? new URLSearchParams(search).get("camera") || selectedCameraId
        : selectedCameraId;
    const selectedPipeline = useMemo(
        () =>
            state?.cameras.find(({ camera }) => camera.id === requestedCameraId) ??
            state?.cameras.find(({ camera }) => camera.active) ??
            state?.cameras[0] ??
            null,
        [state, requestedCameraId],
    );
    const resolvedSelectedCameraId = selectedPipeline?.camera.id ?? null;
    const selectedCamera = selectedPipeline?.camera ?? state?.camera ?? null;
    const viewState = useMemo(
        () =>
            state && selectedPipeline
                ? {
                      ...state,
                      camera: selectedPipeline.camera,
                      vision: selectedPipeline.vision,
                      metrics: { ...state.metrics, ...selectedPipeline.metrics },
                  }
                : state,
        [state, selectedPipeline],
    );
    const cameraSettings = useMemo(
        () => (selectedCamera ? { ...selectedCamera.settings, ...cameraDraft } : null),
        [selectedCamera, cameraDraft],
    );
    const detectionSettings = useMemo(
        () => (selectedPipeline ? { ...selectedPipeline.vision.settings, ...detectionDraft } : null),
        [selectedPipeline, detectionDraft],
    );

    useEffect(
        () => () => {
            if (cameraTimer.current) clearTimeout(cameraTimer.current);
            if (detectionTimer.current) clearTimeout(detectionTimer.current);
            if (cameraClearTimer.current) clearTimeout(cameraClearTimer.current);
            if (detectionClearTimer.current) clearTimeout(detectionClearTimer.current);
        },
        [],
    );

    useEffect(() => {
        const timer = setInterval(() => setNow(Date.now()), 1000);
        return () => clearInterval(timer);
    }, []);

    useEffect(() => {
        if (!connected) return;
        const cameraId =
            activeTab === "dashboard" && selectedCamera?.active
                ? resolvedSelectedCameraId ?? ""
                : "";
        void sendCommand({ type: "subscribeCamera", cameraId });
    }, [activeTab, connected, resolvedSelectedCameraId, selectedCamera?.active, sendCommand]);

    const changeCameraSettings = (patch: Partial<CameraSettings>) => {
        if (!resolvedSelectedCameraId) return;
        const cameraId = resolvedSelectedCameraId;
        cameraPatch.current = { ...cameraPatch.current, ...patch };
        setCameraDraft((current) => ({ ...current, ...patch }));
        if (cameraTimer.current) clearTimeout(cameraTimer.current);
        if (cameraClearTimer.current) clearTimeout(cameraClearTimer.current);
        cameraTimer.current = setTimeout(async () => {
            const accepted = await sendCommand({
                type: "setCameraSettings",
                cameraId,
                settings: cameraPatch.current,
            });
            cameraPatch.current = {};
            if (accepted) {
                cameraClearTimer.current = setTimeout(() => setCameraDraft({}), 700);
            } else {
                setCameraDraft({});
            }
        }, 240);
    };

    const changeDetectionSettings = (patch: Partial<DetectionSettings>) => {
        if (!resolvedSelectedCameraId) return;
        const cameraId = resolvedSelectedCameraId;
        detectionPatch.current = { ...detectionPatch.current, ...patch };
        setDetectionDraft((current) => ({ ...current, ...patch }));
        if (detectionTimer.current) clearTimeout(detectionTimer.current);
        if (detectionClearTimer.current) clearTimeout(detectionClearTimer.current);
        detectionTimer.current = setTimeout(async () => {
            const accepted = await sendCommand({
                type: "setDetectionSettings",
                cameraId,
                settings: detectionPatch.current,
            });
            detectionPatch.current = {};
            if (accepted) {
                detectionClearTimer.current = setTimeout(() => setDetectionDraft({}), 700);
            } else {
                setDetectionDraft({});
            }
        }, 240);
    };

    const activateCamera = (cameraId: string) =>
        sendCommand({ type: "activateCamera", cameraId });
    const deactivateCamera = (cameraId: string) =>
        sendCommand({ type: "deactivateCamera", cameraId });
    const selectCamera = (cameraId: string) => {
        if (cameraTimer.current) clearTimeout(cameraTimer.current);
        if (detectionTimer.current) clearTimeout(detectionTimer.current);
        if (cameraClearTimer.current) clearTimeout(cameraClearTimer.current);
        if (detectionClearTimer.current) clearTimeout(detectionClearTimer.current);
        cameraPatch.current = {};
        detectionPatch.current = {};
        setCameraDraft({});
        setDetectionDraft({});
        setSelectedCameraId(cameraId);
        if (activeTab === "dashboard") {
            const url = new URL(window.location.href);
            url.searchParams.set("camera", cameraId);
            window.history.replaceState(window.history.state, "", url);
        }
    };

    const pageTitle = navigation.find((item) => item.id === activeTab)?.label ?? "Dashboard";
    const stale = lastMessageAt !== null && now - lastMessageAt > 2500;
    const connectionStatus = connected
        ? stale ? "No recent updates" : "Connected"
        : status === "connecting" ? "Connecting" : "Reconnecting";

    const contextValue: WorkspaceValue = {
        state,
        status,
        connected,
        lastMessageAt,
        error,
        now,
        selectedCameraId: resolvedSelectedCameraId,
        selectedPipeline,
        selectedCamera,
        viewState,
        cameraSettings,
        detectionSettings,
        changeCameraSettings,
        changeDetectionSettings,
        activateCamera,
        deactivateCamera,
        selectCamera,
        reconnectNow,
        clearError,
        sendCommand,
    };

    return (
        <WorkspaceContext.Provider value={contextValue}>
        <div className={`${styles.appShell} ${compact ? styles.compact : ""}`}>
            <aside className={styles.sidebar}>
                <Link className={styles.brand} href="/dashboard" aria-label="Goat Vision dashboard" title="Goat Vision">
                    <span className={styles.brandMark}><Icon name="target" size={23} /></span>
                    <span className={styles.brandName}>GOAT<span>VISION</span></span>
                </Link>

                <nav className={styles.navigation} aria-label="Main navigation">
                    {navigation.map((item) => (
                        <Link
                            href={item.href}
                            key={item.id}
                            aria-label={item.label}
                            title={item.label}
                            aria-current={activeTab === item.id ? "page" : undefined}
                            className={`${styles.navItem} ${activeTab === item.id ? styles.navActive : ""}`}
                        >
                            <Icon name={item.icon} />
                            <span>{item.label}</span>
                        </Link>
                    ))}
                </nav>

                <div className={styles.sidebarBottom}>
                    <button
                        className={styles.sidebarAction}
                        type="button"
                        onClick={() => setCompact(!compact)}
                        aria-label={compact ? "Expand sidebar" : "Compact sidebar"}
                        title={compact ? "Expand sidebar" : "Compact sidebar"}
                    >
                        <span className={styles.sideActionIcon}>↔</span>
                        <span>{compact ? "Expand sidebar" : "Compact sidebar"}</span>
                    </button>
                    <div className={styles.sidebarConnection} title={connectionStatus}>
                        <span className={`${styles.connectionDot} ${connected && !stale ? styles.dotOnline : styles.dotOffline}`} aria-hidden="true" />
                        <span className={styles.connectionText} role="status">{connectionStatus}</span>
                        <button
                            className={styles.sidebarReconnect}
                            type="button"
                            onClick={reconnectNow}
                            title="Reconnect to device"
                            aria-label="Reconnect to device"
                        >
                            <Icon name="refresh" size={16} />
                        </button>
                    </div>
                </div>
            </aside>

            <main className={styles.main}>
                {error && (
                    <div className={styles.errorBanner} role="status">
                        <span>{error}</span>
                        <button type="button" aria-label="Dismiss message" onClick={clearError}>Dismiss</button>
                    </div>
                )}

                <div className={styles.pageContent}>
                    <div className={styles.pageHeading}>
                        <h1>{pageTitle}</h1>
                    </div>

                    {children}
                </div>
            </main>
        </div>
        </WorkspaceContext.Provider>
    );
}

export function DashboardRoute() {
    const workspace = useWorkspace();
    const stream = workspace.selectedCamera?.active && workspace.selectedCamera.id
        ? streamUrl(workspace.selectedCamera.id)
        : null;
    const selectableCameras = workspace.state?.cameras
        .map(({ camera }) => camera)
        .filter((camera) => camera.active || camera.id === workspace.selectedCameraId) ?? [];
    return (
        <Dashboard
            state={workspace.viewState}
            selectableCameras={selectableCameras}
            selectedCameraId={workspace.selectedCameraId}
            onSelectCamera={workspace.selectCamera}
            onRenameCamera={(cameraId, name) => {
                workspace.clearError();
                return workspace.sendCommand({ type: "renameCamera", cameraId, name });
            }}
            renameError={workspace.error}
            cameraSettings={workspace.cameraSettings}
            detectionSettings={workspace.detectionSettings}
            connected={workspace.connected}
            stream={stream}
            streamFailed={false}
            onStreamError={() => {}}
            onStreamLoad={() => {}}
            onCameraChange={workspace.changeCameraSettings}
            onDetectionChange={workspace.changeDetectionSettings}
        />
    );
}

export function SettingsRoute() {
    const workspace = useWorkspace();
    return (
        <SettingsPage
            state={workspace.state}
            sampleTimestamp={workspace.lastMessageAt}
            sendCommand={workspace.sendCommand}
        />
    );
}

export function MatchingRoute() {
    const workspace = useWorkspace();
    const router = useRouter();
    return (
        <MatchingPage
            state={workspace.state}
            onActivate={workspace.activateCamera}
            onDeactivate={workspace.deactivateCamera}
            onSelect={(cameraId) => {
                workspace.selectCamera(cameraId);
                router.push(`/dashboard?camera=${encodeURIComponent(cameraId)}`);
            }}
        />
    );
}

export function DocumentationRoute() {
    return <DocumentationPage />;
}

function Dashboard({
    state,
    selectableCameras,
    selectedCameraId,
    onSelectCamera,
    onRenameCamera,
    renameError,
    cameraSettings,
    detectionSettings,
    connected,
    stream,
    streamFailed,
    onStreamError,
    onStreamLoad,
    onCameraChange,
    onDetectionChange,
}: {
    state: DeviceState | null;
    selectableCameras: CameraState[];
    selectedCameraId: string | null;
    onSelectCamera: (cameraId: string) => void;
    onRenameCamera: (cameraId: string, name: string) => Promise<boolean>;
    renameError: string | null;
    cameraSettings: CameraSettings | null;
    detectionSettings: DetectionSettings | null;
    connected: boolean;
    stream: string | null;
    streamFailed: boolean;
    onStreamError: () => void;
    onStreamLoad: () => void;
    onCameraChange: (patch: Partial<CameraSettings>) => void;
    onDetectionChange: (patch: Partial<DetectionSettings>) => void;
}) {
    const enabled = connected && !!state?.camera.active;
    const cameraEnabled = enabled;
    const previewRef = useRef<HTMLDivElement>(null);
    const [isFullscreen, setIsFullscreen] = useState(false);
    const [fullscreenError, setFullscreenError] = useState<string | null>(null);
    const [renamingCamera, setRenamingCamera] = useState<CameraState | null>(null);
    const robotToCamera = cameraSettings?.robotToCamera ?? identityTransform;
    const robotToCameraDegrees = {
        roll: robotToCamera.roll * 180 / Math.PI,
        pitch: robotToCamera.pitch * 180 / Math.PI,
        yaw: robotToCamera.yaw * 180 / Math.PI,
    };

    useEffect(() => {
        const syncFullscreen = () => {
            setIsFullscreen(document.fullscreenElement === previewRef.current);
        };
        document.addEventListener("fullscreenchange", syncFullscreen);
        return () => document.removeEventListener("fullscreenchange", syncFullscreen);
    }, []);

    const toggleFullscreen = async () => {
        setFullscreenError(null);
        try {
            if (document.fullscreenElement === previewRef.current) {
                await document.exitFullscreen();
            } else if (previewRef.current) {
                await previewRef.current.requestFullscreen();
            }
        } catch {
            setFullscreenError("Fullscreen is unavailable or permission was denied.");
        }
    };

    return (
        <>
            <div className={styles.dashboardTop}>
                <Panel
                    title={
                        <span className={styles.cameraHeaderTitle}>
                            {selectableCameras.length > 1 ? (
                                <select
                                    className={styles.cameraSelector}
                                    aria-label="Select camera pipeline"
                                    value={selectedCameraId ?? ""}
                                    onChange={(event) => onSelectCamera(event.currentTarget.value)}
                                >
                                    {selectableCameras.map((camera) => (
                                        <option key={camera.id} value={camera.id}>{cameraDisplayName(camera)}</option>
                                    ))}
                                </select>
                            ) : state?.camera ? cameraDisplayName(state.camera) : "Camera"}
                            {selectedCameraId && state?.camera && (
                                <button
                                    type="button"
                                    className={styles.renameButton}
                                    onClick={() => setRenamingCamera(state?.camera ?? null)}
                                    disabled={!connected}
                                    aria-label="Rename camera"
                                >
                                    Rename
                                </button>
                            )}
                        </span>
                    }
                    className={styles.previewPanel}
                    action={
                        <div className={styles.streamHeaderAction}>
                            <span className={`${styles.liveLabel} ${state?.camera.connected ? "" : styles.liveLabelOffline}`}>
                                <i /> {state?.camera.connected ? "LIVE" : state?.camera.active ? "DISCONNECTED" : "INACTIVE"}
                            </span>
                            <div className={styles.streamMetrics}>
                                <span><strong>{state?.metrics.fps.toFixed(1) ?? "—"}</strong> fps</span>
                                <span><strong>{state?.metrics.latencyMs.toFixed(1) ?? "—"}</strong> ms</span>
                                <span><strong>{state?.metrics.framesProcessed.toLocaleString() ?? "—"}</strong> frames</span>
                            </div>
                        </div>
                    }
                >
                    <div className={styles.preview} ref={previewRef}>
                        {stream && !streamFailed ? (
                            <img
                                src={stream}
                                alt={`${state?.camera ? cameraDisplayName(state.camera) : "Camera"} processed video stream`}
                                onError={onStreamError}
                                onLoad={onStreamLoad}
                            />
                        ) : (
                            <div className={styles.previewPlaceholder}>
                                <span className={styles.previewIcon}><Icon name="camera" size={26} /></span>
                                <strong>{streamFailed ? "Stream unavailable" : state?.camera.active ? "Waiting for stream" : "Activate this camera to view its stream."}</strong>
                                {streamFailed && <span>The stream will reconnect when it is available.</span>}
                            </div>
                        )}
                        <div className={styles.previewOverlay}>
                            <span>{state ? `${state.camera.width} × ${state.camera.height}` : "—"}</span>
                        </div>
                        <button
                            className={styles.fullscreenButton}
                            type="button"
                            onClick={toggleFullscreen}
                            disabled={!stream || streamFailed}
                            aria-label={isFullscreen ? "Exit full screen" : "View stream full screen"}
                            title={isFullscreen ? "Exit full screen" : "View full screen"}
                        >
                            <Icon name={isFullscreen ? "collapse" : "expand"} size={16} />
                        </button>
                        {fullscreenError && (
                            <span className={styles.fullscreenError} role="status">
                                {fullscreenError}
                            </span>
                        )}
                    </div>
                </Panel>

                <div className={`${styles.panel} ${styles.poseViewerPanel}`}>
                    <PoseViewer3D
                        enabled={detectionSettings?.poseEstimation ?? false}
                        targets={state?.vision.targets ?? []}
                        robotPose={state?.vision.robotPose ?? null}
                        robotToCamera={robotToCamera}
                        fieldTags={state?.fieldTags ?? []}
                        tagSizeMeters={state?.tagSizeMeters ?? 0.018}
                    />
                </div>
            </div>

            {!cameraEnabled && (
                <div className={styles.dashboardControlHint}>
                    Activate this camera in <Link href="/matching">Camera matching</Link> before changing pipeline settings.
                </div>
            )}

            <div className={styles.dashboardBottom}>
                <Panel title="Camera input">
                    {cameraSettings ? (
                        <div className={styles.settingsList}>
                            <SettingRow label="Auto exposure">
                                <Toggle
                                    label="Auto exposure"
                                    checked={cameraSettings.autoExposure}
                                    disabled={!cameraEnabled}
                                    onChange={(value) => onCameraChange({ autoExposure: value })}
                                />
                            </SettingRow>
                            <RangeSetting
                                label="Exposure"
                                value={cameraSettings.exposure}
                                min={-13}
                                max={0}
                                disabled={!cameraEnabled || cameraSettings.autoExposure}
                                onChange={(value) => onCameraChange({ exposure: value })}
                            />
                            <RangeSetting
                                label="Brightness"
                                value={cameraSettings.brightness}
                                min={-100}
                                max={100}
                                disabled={!cameraEnabled}
                                onChange={(value) => onCameraChange({ brightness: value })}
                            />
                            <RangeSetting
                                label="Camera gain"
                                value={cameraSettings.gain}
                                min={0}
                                max={100}
                                disabled={!cameraEnabled}
                                onChange={(value) => onCameraChange({ gain: value })}
                            />
                            <SettingRow label="Backlight compensation">
                                <select
                                    aria-label="Backlight compensation"
                                    value={cameraSettings.backlightCompensation}
                                    disabled={!cameraEnabled}
                                    onChange={(event) => onCameraChange({ backlightCompensation: Number(event.currentTarget.value) })}
                                >
                                    <option value={0}>Off</option>
                                    <option value={1}>Low</option>
                                    <option value={2}>High</option>
                                </select>
                            </SettingRow>
                            <SettingRow label="Capture mode">
                                <select
                                    aria-label="Capture mode"
                                    value={cameraSettings.modeIndex}
                                    disabled={!cameraEnabled}
                                    onChange={(event) => onCameraChange({ modeIndex: Number(event.currentTarget.value) })}
                                >
                                    {state?.camera.modes.map((mode, index) => (
                                        <option key={`${mode.width}-${mode.height}-${mode.framerate}-${index}`} value={index}>
                                            {mode.width} × {mode.height} · {mode.framerate} fps · {mode.format}
                                        </option>
                                    ))}
                                </select>
                            </SettingRow>
                            <div className={styles.transformSettings}>
                                <div className={styles.transformHeading}>
                                    <strong>Robot to camera</strong>
                                    <span>Position in meters · rotation in degrees</span>
                                </div>
                                {([
                                    [
                                        { key: "x", short: "X", label: "X position (m)", value: robotToCamera.x, angle: false },
                                        { key: "y", short: "Y", label: "Y position (m)", value: robotToCamera.y, angle: false },
                                        { key: "z", short: "Z", label: "Z position (m)", value: robotToCamera.z, angle: false },
                                    ],
                                    [
                                        { key: "yaw", short: "Yaw", label: "Yaw (°)", value: robotToCameraDegrees.yaw, angle: true },
                                        { key: "pitch", short: "Pitch", label: "Pitch (°)", value: robotToCameraDegrees.pitch, angle: true },
                                        { key: "roll", short: "Roll", label: "Roll (°)", value: robotToCameraDegrees.roll, angle: true },
                                    ],
                                ] as const).map((row, index) => (
                                    <div className={styles.transformRow} key={index}>
                                        {row.map(({ key, short, label, value, angle }) => (
                                            <label className={styles.transformField} key={key}>
                                                <span>{short}</span>
                                                <div className={styles.settingControl}>
                                                    <NumericInput
                                                        label={label}
                                                        step={angle ? 1 : 0.01}
                                                        value={Number.isFinite(value) ? Number(value.toFixed(angle ? 2 : 3)) : 0}
                                                        disabled={!cameraEnabled}
                                                        onChange={(next) =>
                                                            onCameraChange({
                                                                robotToCamera: {
                                                                    ...robotToCamera,
                                                                    [key]: angle ? next * Math.PI / 180 : next,
                                                                },
                                                            })
                                                        }
                                                    />
                                                </div>
                                            </label>
                                        ))}
                                    </div>
                                ))}
                            </div>
                        </div>
                    ) : (
                        <WaitingForState />
                    )}
                </Panel>

                <Panel title="AprilTag detection">
                    {detectionSettings ? (
                        <div className={styles.settingsList}>
                            <RangeSetting label="Decimate" value={detectionSettings.decimate} min={1} max={8} step={0.25} disabled={!enabled} format={(value) => value.toFixed(2)} onChange={(value) => onDetectionChange({ decimate: value })} />
                            <RangeSetting label="Blur" value={detectionSettings.blur} min={0} max={5} step={0.1} disabled={!enabled} format={(value) => value.toFixed(1)} onChange={(value) => onDetectionChange({ blur: value })} />
                            <RangeSetting label="Threads" value={detectionSettings.threads} min={1} max={16} disabled={!enabled} onChange={(value) => onDetectionChange({ threads: value })} />
                            <RangeSetting label="Decision margin" value={detectionSettings.decisionMargin} min={0} max={255} disabled={!enabled} onChange={(value) => onDetectionChange({ decisionMargin: value })} />
                            <SettingRow label="Refine edges">
                                <Toggle label="Refine edges" checked={detectionSettings.refineEdges} disabled={!enabled} onChange={(value) => onDetectionChange({ refineEdges: value })} />
                            </SettingRow>
                            <SettingRow label="3D AprilTag mode">
                                <Toggle
                                    label="3D AprilTag mode"
                                    checked={detectionSettings.poseEstimation ?? false}
                                    disabled={!enabled}
                                    onChange={(value) => onDetectionChange({ poseEstimation: value })}
                                />
                            </SettingRow>
                            <SettingRow label="Snap robot pose to floor" description="Keep the estimated robot level at floor height.">
                                <Toggle
                                    label="Snap robot pose to floor"
                                    checked={detectionSettings.snapRobotPoseToFloor ?? false}
                                    disabled={!enabled || !detectionSettings.poseEstimation}
                                    onChange={(value) => onDetectionChange({ snapRobotPoseToFloor: value })}
                                />
                            </SettingRow>
                            <SettingRow
                                label="Always use single-tag estimation"
                                description="Prefer the selected single-tag method even when multiple tags are visible."
                            >
                                <Toggle
                                    label="Always use single-tag estimation"
                                    checked={detectionSettings.alwaysUseSingleTagPoseEstimation ?? false}
                                    disabled={!enabled || !detectionSettings.poseEstimation}
                                    onChange={(value) =>
                                        onDetectionChange({ alwaysUseSingleTagPoseEstimation: value })
                                    }
                                />
                            </SettingRow>
                            <SettingRow label="Single-tag pose algorithm">
                                <select
                                    aria-label="Single-tag pose algorithm"
                                    value={detectionSettings.singleTagPoseAlgorithm ?? "closestToFloor"}
                                    disabled={!enabled || !detectionSettings.poseEstimation}
                                    onChange={(event) => {
                                        const algorithm = event.currentTarget.value;
                                        if (isSingleTagPoseAlgorithm(algorithm)) {
                                            onDetectionChange({ singleTagPoseAlgorithm: algorithm });
                                        }
                                    }}
                                >
                                    <option value="lowestAmbiguity">Lowest ambiguity</option>
                                    <option value="closestToFloor">Closest to floor</option>
                                    <option value="closestToPose">Closest to floor-seeded pose</option>
                                    <option value="averagePose">Ambiguity-weighted average</option>
                                    <option value="distanceTrigSolve">Distance + heading</option>
                                </select>
                            </SettingRow>
                            <SettingRow label="Tag IDs" description="Comma-separated · empty means all IDs">
                                <input
                                    key={state?.vision.settings.tagIds.join(",") ?? "waiting"}
                                    className={styles.tagFilterInput}
                                    type="text"
                                    aria-label="AprilTag IDs to detect"
                                    defaultValue={state?.vision.settings.tagIds.join(", ") ?? ""}
                                    placeholder="0, 1, 2"
                                    disabled={!enabled}
                                    onBlur={(event) => {
                                        const input = event.currentTarget;
                                        const text = input.value.trim();
                                        const ids = text === "" ? [] : text.split(",").map((part) => part.trim());
                                        if (ids.some((id) => !/^\d{1,3}$/.test(id) || Number(id) > 255)) {
                                            input.setCustomValidity("Enter comma-separated whole numbers from 0 to 255.");
                                            input.reportValidity();
                                            return;
                                        }
                                        input.setCustomValidity("");
                                        onDetectionChange({ tagIds: ids.map(Number) });
                                    }}
                                />
                            </SettingRow>
                            <div className={styles.familyNote}>
                                <span>Tag family</span>
                                <strong>{state?.vision.family ?? "Circle21h7"}</strong>
                            </div>
                        </div>
                    ) : (
                        <WaitingForState />
                    )}
                </Panel>

                <Panel
                    title="Detected targets"
                    action={<span className={styles.targetCount}>{state?.vision.targets.length ?? 0} TARGETS</span>}
                    className={styles.targetsPanel}
                >
                    {state?.vision.targets.length ? (
                        <div className={styles.tableWrap}>
                            <table className={styles.targetTable}>
                                <thead>
                                <tr>
                                    <th>Tag ID</th><th>Yaw</th><th>Pitch</th><th>Area</th><th>Confidence</th>
                                    {detectionSettings?.poseEstimation && <th>3D pose</th>}
                                </tr>
                                </thead>
                                <tbody>
                                    {state.vision.targets.map((target, index) => (
                                        <tr key={`${target.id}-${index}`}>
                                            <td>
                                                <span className={styles.tagId}>
                                                    {detectionSettings?.poseEstimation
                                                        ? `${target.id}:${target.discriminator ?? 0}`
                                                        : `#${target.id}`}
                                                </span>
                                            </td>
                                            <td>{target.yaw.toFixed(1)}°</td>
                                            <td>{target.pitch.toFixed(1)}°</td>
                                            <td>{(target.area * 100).toFixed(2)}%</td>
                                            <td>{(target.confidence * 100).toFixed(0)}%</td>
                                            {detectionSettings?.poseEstimation && (
                                                <td className={styles.poseReadout}>{formatTargetPose(target.pose3d)}</td>
                                            )}
                                        </tr>
                                    ))}
                                </tbody>
                            </table>
                        </div>
                    ) : (
                        <div className={styles.emptyTargets}>
                            <span className={styles.emptyTargetIcon}><Icon name="target" size={21} /></span>
                            <strong>{state ? "No targets detected" : "Waiting for device data"}</strong>
                        </div>
                    )}
                    {state && (
                        <div className={styles.robotPoseSection}>
                            <div className={styles.robotPoseHeading}>
                                <strong>Robot pose</strong>
                            </div>
                            {state.vision.robotPose ? (
                                <div className={styles.robotPoseValues}>
                                    <Metric
                                        label="Position"
                                        value={`X ${state.vision.robotPose.x.toFixed(3)} m · Y ${state.vision.robotPose.y.toFixed(3)} m · Z ${state.vision.robotPose.z.toFixed(3)} m`}
                                    />
                                    <Metric
                                        label="Rotation"
                                        value={`Roll ${formatSystemMetric(state.vision.robotPose.roll * 180 / Math.PI, "°")} · Pitch ${formatSystemMetric(state.vision.robotPose.pitch * 180 / Math.PI, "°")} · Yaw ${formatSystemMetric(state.vision.robotPose.yaw * 180 / Math.PI, "°")}`}
                                    />
                                </div>
                            ) : (
                                <p className={styles.robotPoseEmpty}>
                                    —
                                </p>
                            )}
                        </div>
                    )}
                </Panel>
            </div>
            {renamingCamera && (
                <RenameCameraDialog
                    camera={renamingCamera}
                    onRename={onRenameCamera}
                    serverError={renameError}
                    onClose={() => setRenamingCamera(null)}
                />
            )}
        </>
    );
}

function RenameCameraDialog({
    camera,
    onRename,
    serverError,
    onClose,
}: {
    camera: CameraState;
    onRename: (cameraId: string, name: string) => Promise<boolean>;
    serverError: string | null;
    onClose: () => void;
}) {
    const dialogRef = useRef<HTMLDialogElement>(null);
    const inputRef = useRef<HTMLInputElement>(null);
    const [name, setName] = useState(cameraDisplayName(camera));
    const [saving, setSaving] = useState(false);
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        const dialog = dialogRef.current;
        dialog?.showModal();
        inputRef.current?.focus();
        inputRef.current?.select();
        return () => dialog?.close();
    }, []);

    const submit = async (event: FormEvent<HTMLFormElement>) => {
        event.preventDefault();
        const nextName = name.trim();
        if (!nextName || new TextEncoder().encode(nextName).length > 256 || /[\x00-\x1f\x7f]/.test(nextName)) {
            setError("Enter a name of up to 256 bytes without control characters.");
            return;
        }
        setSaving(true);
        setError(null);
        const accepted = await onRename(camera.id, nextName);
        if (accepted) onClose();
        else {
            setSaving(false);
            setError("Rename failed. Check the connection and try again.");
        }
    };

    return (
        <dialog
            ref={dialogRef}
            className={styles.renameDialog}
            aria-labelledby="rename-camera-title"
            onCancel={(event) => {
                event.preventDefault();
                if (!saving) onClose();
            }}
        >
            <form onSubmit={submit}>
                <h2 id="rename-camera-title">Rename camera</h2>
                <label htmlFor="camera-name">Camera name</label>
                <input
                    ref={inputRef}
                    id="camera-name"
                    value={name}
                    onChange={(event) => setName(event.currentTarget.value)}
                    disabled={saving}
                />
                {error && <p role="alert">{serverError ?? error}</p>}
                <div className={styles.renameActions}>
                    <button type="button" className={styles.cameraDetailsAction} disabled={saving} onClick={onClose}>Cancel</button>
                    <button type="submit" className={styles.cameraAction} disabled={saving}>{saving ? "Saving…" : "Save"}</button>
                </div>
            </form>
        </dialog>
    );
}

function Metric({ label, value }: { label: string; value: string }) {
    return (
        <div className={styles.metricRow}>
            <span>{label}</span>
            <strong>{value}</strong>
        </div>
    );
}

const metricHistoryLength = 60;

function MetricHistoryGraph({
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

function WaitingForState() {
    return (
        <div className={styles.waitingState}>
            <span className={styles.spinner} />
            <span>Connect to the device to load live settings.</span>
        </div>
    );
}

function CameraStream({ camera }: { camera: CameraState }) {
    const [failedCameraId, setFailedCameraId] = useState<string | null>(null);
    const [retry, setRetry] = useState(0);
    const failed = failedCameraId === camera.id;

    useEffect(() => {
        if (!failed) return;
        const timer = setTimeout(() => {
            setFailedCameraId(null);
            setRetry((current) => current + 1);
        }, 3000);
        return () => clearTimeout(timer);
    }, [camera.id, failed]);

    if (failed) {
        return <div className={styles.previewPlaceholder}><Icon name="camera" size={24} /><span>MJPEG stream unavailable</span></div>;
    }
    return (
        <img
            src={`${streamUrl(camera.id)}?retry=${retry}`}
            alt={`${cameraDisplayName(camera)} MJPEG stream`}
            onError={() => setFailedCameraId(camera.id)}
        />
    );
}

function SettingsPage({
    state,
    sampleTimestamp,
    sendCommand,
}: {
    state: DeviceState | null;
    sampleTimestamp: number | null;
    sendCommand: WorkspaceValue["sendCommand"];
}) {
    const importInput = useRef<HTMLInputElement>(null);
    const [actionMessage, setActionMessage] = useState<string | null>(null);
    const [actionError, setActionError] = useState<string | null>(null);
    const [actionBusy, setActionBusy] = useState(false);
    const systemMetrics = state?.systemMetrics;
    const metrics = [
        {
            label: "CPU usage",
            value: formatSystemMetric(systemMetrics?.cpuUsagePercent, "%"),
            current: systemMetrics?.cpuUsagePercent,
            maximum: 100,
            color: "#ff6b73",
        },
        {
            label: "Memory usage",
            value: formatSystemMetric(systemMetrics?.memoryUsagePercent, "%"),
            current: systemMetrics?.memoryUsagePercent,
            maximum: 100,
            color: "#db5969",
        },
        {
            label: "CPU temperature",
            value: formatSystemMetric(systemMetrics?.cpuTemperatureCelsius, "°C"),
            current: systemMetrics?.cpuTemperatureCelsius,
            maximum: 100,
            color: "#ff9495",
        },
        {
            label: "Network usage",
            value: formatSystemMetric(systemMetrics?.networkUsageMbps, " Mb/s"),
            current: systemMetrics?.networkUsageMbps,
            color: "#c54455",
        },
    ];

    const exportSettings = () => {
        if (!state) return;
        const document: SettingsExport = {
            version: 1,
            cameras: state.cameras
                .filter(({ camera }) => camera.active || camera.configured === true)
                .map(({ camera, vision }) => ({
                device: { id: camera.id, name: camera.name },
                physicalId: camera.physicalId,
                displayName: camera.displayName ?? null,
                active: camera.active,
                settings: {
                    ...camera.settings,
                    robotToCamera: camera.settings.robotToCamera ?? identityTransform,
                },
                detection: vision.settings,
                })),
        };
        const blob = new Blob([JSON.stringify(document, null, 2)], {
            type: "application/json",
        });
        const url = URL.createObjectURL(blob);
        const anchor = window.document.createElement("a");
        anchor.href = url;
        anchor.download = "goatvision-settings.json";
        anchor.click();
        window.setTimeout(() => URL.revokeObjectURL(url), 0);
        setActionError(null);
        setActionMessage("Settings exported.");
    };

    const importSettings = async (file: File | undefined) => {
        if (!file) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const parsed: unknown = JSON.parse(await file.text());
            if (!isSettingsExport(parsed)) {
                throw new Error("This file is not a valid Goat Vision settings export.");
            }
            const accepted = await sendCommand({ type: "importSettings", settings: parsed });
            if (!accepted) {
                throw new Error("The device did not confirm the settings import.");
            }
            setActionMessage("Settings imported.");
        } catch (error) {
            setActionError(
                error instanceof Error ? error.message : "Unable to import settings.",
            );
        } finally {
            setActionBusy(false);
            if (importInput.current) importInput.current.value = "";
        }
    };

    const runDeviceAction = async (type: "restartSoftware" | "rebootDevice") => {
        const action = type === "restartSoftware" ? "restart the software" : "reboot the device";
        if (!window.confirm(`Are you sure you want to ${action}?`)) return;
        setActionBusy(true);
        setActionError(null);
        setActionMessage(null);
        try {
            const accepted = await sendCommand({ type });
            if (!accepted) {
                throw new Error(`The device did not confirm the request to ${action}.`);
            }
            setActionMessage(type === "restartSoftware" ? "Software restart requested." : "Device reboot requested.");
        } catch (error) {
            setActionError(
                error instanceof Error ? error.message : `Unable to ${action}.`,
            );
        } finally {
            setActionBusy(false);
        }
    };

    const supportsDeviceReboot =
        state?.device.platform.toLowerCase().includes("orange pi") ?? false;

    return (
        <div className={styles.settingsPageGrid}>
            <Panel title="Device Control">
                {state ? (
                    <div className={styles.deviceInfoList}>
                        <Metric label="Version" value={state.device.version || "Unknown"} />
                        <Metric label="Image version" value={state.device.imageVersion || "Unavailable"} />
                        <Metric label="Hardware model" value={state.device.hardwareModel || "Unavailable"} />
                        <Metric label="Platform" value={state.device.platform || "Unknown"} />
                        <Metric label="GPU acceleration" value={state.device.gpuAcceleration || "Unavailable"} />
                        <Metric label="IP address" value={state.device.ipAddress || "Unavailable"} />
                        <Metric label="Uptime" value={formatUptime(state.device.uptimeSeconds)} />
                        <Metric
                            label="Disk usage"
                            value={
                                state.device.diskUsagePercent == null
                                    ? "Unavailable"
                                    : `${state.device.diskUsagePercent.toFixed(1)}% used`
                            }
                        />
                    </div>
                ) : <WaitingForState />}
            </Panel>

            <Panel title="Device Metrics">
                {state ? (
                    <>
                        <div className={styles.systemMetricList}>
                            {metrics.map((metric) => (
                                <div className={styles.systemMetric} key={metric.label}>
                                    <div className={styles.systemMetricHeading}>
                                        <span>{metric.label}</span>
                                        <strong>{metric.value}</strong>
                                    </div>
                                    <div className={styles.systemMetricChart}>
                                        <MetricHistoryGraph
                                            label={metric.label}
                                            value={metric.current}
                                            sampleTimestamp={sampleTimestamp}
                                            maximum={metric.maximum}
                                            color={metric.color}
                                        />
                                        <div className={styles.systemMetricTimeAxis}>
                                            <span>60s ago</span>
                                            <span>now</span>
                                        </div>
                                    </div>
                                </div>
                            ))}
                        </div>
                        <p className={styles.telemetryNote}>
                            Rolling 60-second history · samples update once per second. Some sensors may not be available on this platform.
                        </p>
                    </>
                ) : <WaitingForState />}
            </Panel>
            <Panel title="Control connection" className={styles.fullWidth}>
                <div className={styles.networkInfo}>
                    <div className={styles.networkIcon}><Icon name="link" size={20} /></div>
                    <div><strong>Device control channel</strong><span>Device state and settings are exchanged over the persistent WebSocket connection.</span></div>
                    <code>/ws · port 5800</code>
                </div>
            </Panel>
            <Panel title="Device actions" className={styles.fullWidth}>
                <input
                    ref={importInput}
                    className={styles.hiddenFileInput}
                    type="file"
                    accept="application/json,.json"
                    aria-label="Select settings file to import"
                    onChange={(event) => {
                        void importSettings(event.currentTarget.files?.[0]);
                    }}
                />
                <div className={styles.maintenanceActions}>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={() => importInput.current?.click()}
                    >
                        Import settings
                    </button>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={exportSettings}
                    >
                        Export settings
                    </button>
                    <button
                        className={styles.maintenanceButton}
                        type="button"
                        disabled={!state || actionBusy}
                        onClick={() => void runDeviceAction("restartSoftware")}
                    >
                        Restart software
                    </button>
                    {supportsDeviceReboot && (
                        <button
                            className={`${styles.maintenanceButton} ${styles.maintenanceDanger}`}
                            type="button"
                            disabled={actionBusy}
                            onClick={() => void runDeviceAction("rebootDevice")}
                        >
                            Reboot device
                        </button>
                    )}
                </div>
                {(actionMessage || actionError) && (
                    <p
                        className={actionError ? styles.maintenanceError : styles.maintenanceStatus}
                        role={actionError ? "alert" : "status"}
                    >
                        {actionError ?? actionMessage}
                    </p>
                )}
            </Panel>
        </div>
    );
}

function MatchingPage({
    state,
    onActivate,
    onDeactivate,
    onSelect,
}: {
    state: DeviceState | null;
    onActivate: (cameraId: string) => Promise<boolean>;
    onDeactivate: (cameraId: string) => Promise<boolean>;
    onSelect: (cameraId: string) => void;
}) {
    const [pendingCameraId, setPendingCameraId] = useState<string | null>(null);
    const cameras = [...(state?.cameras ?? [])].sort(
        (left, right) => Number(right.camera.active) - Number(left.camera.active),
    );
    const activeCameras = cameras.filter(({ camera }) => camera.active);
    const inactiveCameras = cameras.filter(({ camera }) => !camera.active);
    const activate = async (cameraId: string) => {
        setPendingCameraId(cameraId);
        try {
            await onActivate(cameraId);
        } finally {
            setPendingCameraId(null);
        }
    };
    const deactivate = async (cameraId: string) => {
        setPendingCameraId(cameraId);
        try {
            await onDeactivate(cameraId);
        } finally {
            setPendingCameraId(null);
        }
    };
    const renderCameraCard = ({ camera, vision, metrics }: CameraPipelineState) => (
        <article className={styles.cameraMatchingCard} key={camera.id}>
            <header className={styles.matchingCardHeader}>
                <div className={styles.matchingCardIdentity}>
                    <h3>{cameraDisplayName(camera)}</h3>
                    <small title={`${camera.name} · ${camera.physicalId || camera.id}`}>
                        {camera.name} · {camera.physicalId || camera.id}
                    </small>
                </div>
                <span
                    className={`${styles.matchingCardStatus} ${
                        camera.active
                            ? styles.matchingStatusActive
                            : camera.discovered
                              ? styles.matchingStatusAvailable
                              : styles.matchingStatusOffline
                    }`}
                >
                    {camera.active
                        ? camera.connected ? "Active" : "Not connected"
                        : camera.discovered ? "Unassigned" : "Disconnected"}
                </span>
            </header>
            {camera.active ? (
                <>
                    <div className={styles.matchingCardFacts}>
                        <Metric label="Pipeline" value={vision.family} />
                        <Metric
                            label="Connection"
                            value={camera.connected ? "Connected" : "Camera not connected"}
                        />
                        <Metric
                            label="Resolution"
                            value={camera.width && camera.height ? `${camera.width} × ${camera.height}` : "—"}
                        />
                        <Metric
                            label="Frames processed"
                            value={`${metrics.framesProcessed.toLocaleString()} (${metrics.fps.toFixed(1)} fps)`}
                        />
                    </div>
                    <div className={styles.matchingCardPreview}>
                        <CameraStream camera={camera} />
                    </div>
                </>
            ) : (
                <div className={styles.matchingCardUnassigned}>
                    <Metric
                        label="Status"
                        value={
                            !camera.discovered
                                ? "Disconnected · saved settings retained"
                                : camera.modes.length
                                  ? "Connected and ready"
                                  : "No supported capture mode"
                        }
                    />
                </div>
            )}
            <footer className={styles.matchingCardActions}>
                <button
                    type="button"
                    className={styles.cameraDetailsAction}
                    onClick={() => onSelect(camera.id)}
                >
                    Details
                </button>
                <button
                    type="button"
                    className={styles.cameraAction}
                    disabled={
                        pendingCameraId === camera.id ||
                        (!camera.active && (!camera.discovered || camera.modes.length === 0))
                    }
                    onClick={() =>
                        void (camera.active ? deactivate(camera.id) : activate(camera.id))
                    }
                >
                    {pendingCameraId === camera.id
                        ? camera.active ? "Deactivating…" : "Activating…"
                        : camera.active
                          ? "Deactivate"
                          : camera.discovered && camera.modes.length === 0
                            ? "No supported mode"
                            : "Activate"}
                </button>
            </footer>
        </article>
    );

    return (
        <div className={styles.matchingGrid}>
            <Panel title="Cameras" className={styles.fullWidth}>
                {cameras.length ? (
                    <div className={styles.cameraMatchingList}>
                        {activeCameras.length > 0 && (
                            <div className={styles.cameraMatchingGroup}>
                                {activeCameras.map(renderCameraCard)}
                            </div>
                        )}
                        {inactiveCameras.length > 0 && (
                            <div className={styles.cameraMatchingGroup}>
                                {inactiveCameras.map(renderCameraCard)}
                            </div>
                        )}
                    </div>
                ) : (
                    state ? (
                        <div className={styles.emptyTargets}>
                            <strong>No cameras discovered</strong>
                            <span>Connect a camera to see it appear here. Discovery updates automatically.</span>
                        </div>
                    ) : <WaitingForState />
                )}
            </Panel>
        </div>
    );
}

function DocumentationPage() {
    return (
        <div className={styles.docsGrid}>
            <Panel title="Connection overview" className={styles.fullWidth}>
                <p className={styles.docIntro}>The browser connects directly to the coprocessor. Device state and control messages share one WebSocket channel; camera video is the only separate stream.</p>
                <div className={styles.protocolCards}>
                    <div className={styles.protocolCard}><span className={styles.protocolNumber}>01</span><strong>Control channel</strong><code>ws://&lt;device&gt;:5800/ws</code><span>Persistent connection with automatic reconnect and live state updates.</span></div>
                    <div className={styles.protocolCard}><span className={styles.protocolNumber}>02</span><strong>Camera stream</strong><code>http://&lt;device&gt;:5801/&lt;camera-id&gt;</code><span>MJPEG video loaded directly by the camera preview.</span></div>
                    <div className={styles.protocolCard}><span className={styles.protocolNumber}>03</span><strong>Settings changes</strong><code>MessagePack over WebSocket</code><span>Every setting update receives an acknowledgement or a clear error response.</span></div>
                </div>
            </Panel>
            <Panel title="Message examples">
                <div className={styles.codeExample}>
                    <span>Activate a discovered camera</span>
                    <pre>{`{
  "type": "activateCamera",
  "requestId": "unique-id",
  "cameraId": "camera-stable-id"
}`}</pre>
                </div>
                <div className={styles.codeExample}>
                    <span>Set camera settings</span>
                    <pre>{`{
  "type": "setCameraSettings",
  "requestId": "unique-id",
  "cameraId": "camera-stable-id",
  "settings": {
    "autoExposure": false,
    "exposure": -9
  }
}`}</pre>
                </div>
                <div className={styles.codeExample}>
                    <span>Server acknowledgement</span>
                    <pre>{`{
  "type": "ack",
  "requestId": "unique-id",
  "ok": true
}`}</pre>
                </div>
            </Panel>
            <Panel title="Reliability">
                <ul className={styles.reliabilityList}>
                    <li>Reconnect uses exponential backoff with jitter to avoid hammering a weak link.</li>
                    <li>Unsaved changes are not silently queued while disconnected.</li>
                    <li>Settings stay disabled until a live device state is received.</li>
                    <li>Changes that are not acknowledged are reported instead of appearing successful.</li>
                    <li>Camera names can be changed on the dashboard. Hardware identity remains separate and is shown on camera matching cards.</li>
                </ul>
            </Panel>
        </div>
    );
}
