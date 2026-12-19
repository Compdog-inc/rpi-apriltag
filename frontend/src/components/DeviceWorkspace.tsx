"use client";

import Link from "next/link";
import { usePathname, useRouter } from "next/navigation";
import { createContext, useContext, useEffect, useMemo, useRef, useState, useSyncExternalStore, type ReactNode } from "react";
import styles from "../app/page.module.css";
import Dashboard from "./Dashboard";
import SettingsPage from "./SettingsPage";
import MatchingPage from "./MatchingPage";
import DocumentationPage from "./DocumentationPage";
import { Icon, streamUrl, type IconName } from "./WorkspaceUI";
import { useDeviceSocket } from "../lib/use-device-socket";
import type {
    CameraSettings,
    CameraPipelineState,
    CameraState,
    DetectionSettings,
    DeviceState,
} from "../lib/device-protocol";

type Tab = "dashboard" | "settings" | "matching" | "documentation";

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

const WorkspaceContext = createContext<WorkspaceValue | null>(null);

function useWorkspace(): WorkspaceValue {
    const workspace = useContext(WorkspaceContext);
    if (!workspace) throw new Error("Workspace context is unavailable");
    return workspace;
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
