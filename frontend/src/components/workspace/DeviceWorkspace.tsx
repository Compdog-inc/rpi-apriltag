"use client";

import { usePathname, useRouter } from "next/navigation";
import {
    createContext,
    useContext,
    useEffect,
    useMemo,
    useRef,
    useState,
    useSyncExternalStore,
    type ReactNode,
} from "react";
import workspaceLayoutStyles from "./WorkspaceLayout.module.css";
import workspaceSidebarStyles from "./WorkspaceSidebar.module.css";
import workspaceConnectionStyles from "./WorkspaceConnection.module.css";
import Dashboard from "../dashboard/Dashboard";
import SettingsPage from "../settings/SettingsPage";
import MatchingPage from "../matching/MatchingPage";
import { RadioWarning } from "../settings/RadioWarning";
import { navigation, WorkspaceSidebar } from "./WorkspaceSidebar";
import { streamUrl } from "./workspace-utils";
import { useDeviceSocket } from "../../lib/useDeviceSocket";
import type {
    CameraSettings,
    CameraPipelineState,
    CameraState,
    DetectionSettings,
    DeviceState,
} from "../../lib/device-protocol";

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
    subscribeLogs: ReturnType<typeof useDeviceSocket>["subscribeLogs"];
    setKeepRadio: (value: boolean) => Promise<boolean>;
    keepRadioEnabled: boolean | undefined;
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
    const activeTab =
        navigation.find(
            (item) =>
                pathname === item.href || pathname.startsWith(`${item.href}/`),
        )?.id ?? "dashboard";
    const search = useSyncExternalStore(
        subscribeToLocation,
        getLocationSearch,
        getServerLocationSearch,
    );
    const [compact, setCompact] = useState(false);
    const [selectedCameraId, setSelectedCameraId] = useState<string | null>(
        null,
    );
    const [cameraDraft, setCameraDraft] = useState<Partial<CameraSettings>>({});
    const [detectionDraft, setDetectionDraft] = useState<
        Partial<DetectionSettings>
    >({});
    const [now, setNow] = useState(0);
    const [radioDraft, setRadioDraft] = useState<boolean | null>(null);
    const cameraTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const detectionTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const cameraClearTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
    const detectionClearTimer = useRef<ReturnType<typeof setTimeout> | null>(
        null,
    );
    const cameraPatch = useRef<Partial<CameraSettings>>({});
    const detectionPatch = useRef<Partial<DetectionSettings>>({});
    const {
        status,
        state,
        lastMessageAt,
        error,
        sendCommand,
        reconnectNow,
        clearError,
        subscribeLogs,
    } = useDeviceSocket();

    const connected = status === "connected";
    const radioSetting = radioDraft ?? state?.global?.keepRadioEnabled;
    useEffect(() => {
        if (
            radioDraft !== null &&
            state?.global?.keepRadioEnabled === radioDraft
        ) {
            const timer = setTimeout(() => setRadioDraft(null), 0);
            return () => clearTimeout(timer);
        }
    }, [radioDraft, state?.global?.keepRadioEnabled]);
    const setKeepRadio = (value: boolean) => {
        setRadioDraft(value);
        return sendCommand({
            type: "setGlobalSettings",
            settings: { keepRadioEnabled: value },
        }).then((accepted) => {
            if (!accepted) setRadioDraft(null);
            return accepted;
        });
    };
    const requestedCameraId =
        activeTab === "dashboard"
            ? new URLSearchParams(search).get("camera") || selectedCameraId
            : selectedCameraId;
    const selectedPipeline = useMemo(
        () =>
            state?.cameras.find(
                ({ camera }) => camera.id === requestedCameraId,
            ) ??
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
                      metrics: {
                          ...state.metrics,
                          ...selectedPipeline.metrics,
                      },
                  }
                : state,
        [state, selectedPipeline],
    );
    const cameraSettings = useMemo(
        () =>
            selectedCamera
                ? { ...selectedCamera.settings, ...cameraDraft }
                : null,
        [selectedCamera, cameraDraft],
    );
    const detectionSettings = useMemo(
        () =>
            selectedPipeline
                ? { ...selectedPipeline.vision.settings, ...detectionDraft }
                : null,
        [selectedPipeline, detectionDraft],
    );

    useEffect(
        () => () => {
            if (cameraTimer.current) clearTimeout(cameraTimer.current);
            if (detectionTimer.current) clearTimeout(detectionTimer.current);
            if (cameraClearTimer.current)
                clearTimeout(cameraClearTimer.current);
            if (detectionClearTimer.current)
                clearTimeout(detectionClearTimer.current);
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
                ? (resolvedSelectedCameraId ?? "")
                : "";
        void sendCommand({ type: "subscribeCamera", cameraId });
    }, [
        activeTab,
        connected,
        resolvedSelectedCameraId,
        selectedCamera?.active,
        sendCommand,
    ]);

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
                cameraClearTimer.current = setTimeout(
                    () => setCameraDraft({}),
                    700,
                );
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
        if (detectionClearTimer.current)
            clearTimeout(detectionClearTimer.current);
        detectionTimer.current = setTimeout(async () => {
            const accepted = await sendCommand({
                type: "setDetectionSettings",
                cameraId,
                settings: detectionPatch.current,
            });
            detectionPatch.current = {};
            if (accepted) {
                detectionClearTimer.current = setTimeout(
                    () => setDetectionDraft({}),
                    700,
                );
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
        if (detectionClearTimer.current)
            clearTimeout(detectionClearTimer.current);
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

    const stale = lastMessageAt !== null && now - lastMessageAt > 2500;
    const connectionStatus = connected
        ? stale
            ? "No recent updates from backend"
            : "Connected to backend"
        : status === "connecting"
          ? "Trying to connect to backend..."
          : "Trying to reconnect to backend...";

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
        subscribeLogs,
        setKeepRadio,
        keepRadioEnabled: radioSetting,
    };

    return (
        <WorkspaceContext.Provider value={contextValue}>
            <div
                className={`${workspaceLayoutStyles.appShell} ${compact ? `${workspaceLayoutStyles.compact} ${workspaceSidebarStyles.compact} ${workspaceConnectionStyles.compact}` : ""}`}
            >
                <WorkspaceSidebar
                    activeTab={activeTab}
                    compact={compact}
                    onToggleCompact={() => setCompact(!compact)}
                    connectionStatus={connectionStatus}
                    online={connected && !stale}
                    robotOnline={
                        connected &&
                        !stale &&
                        (state?.robot?.connected ?? false)
                    }
                    onReconnect={reconnectNow}
                />

                <main className={workspaceLayoutStyles.main}>
                    {radioSetting && (
                        <RadioWarning onDisable={() => setKeepRadio(false)} />
                    )}
                    {error && (
                        <div
                            className={workspaceLayoutStyles.errorBanner}
                            role="status"
                        >
                            <span>{error}</span>
                            <button
                                type="button"
                                aria-label="Dismiss message"
                                onClick={clearError}
                            >
                                Dismiss
                            </button>
                        </div>
                    )}

                    <div className={workspaceLayoutStyles.pageContent}>
                        {children}
                    </div>
                </main>
            </div>
        </WorkspaceContext.Provider>
    );
}
export function DashboardRoute() {
    const workspace = useWorkspace();
    const stream =
        workspace.selectedCamera?.active && workspace.selectedCamera.id
            ? streamUrl(workspace.selectedCamera.id)
            : null;
    const selectableCameras =
        workspace.state?.cameras
            .map(({ camera }) => camera)
            .filter(
                (camera) =>
                    camera.active || camera.id === workspace.selectedCameraId,
            ) ?? [];
    return (
        <Dashboard
            state={workspace.viewState}
            selectableCameras={selectableCameras}
            selectedCameraId={workspace.selectedCameraId}
            onSelectCamera={workspace.selectCamera}
            onRenameCamera={(cameraId, name) => {
                workspace.clearError();
                return workspace.sendCommand({
                    type: "renameCamera",
                    cameraId,
                    name,
                });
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
            onCalibrationSave={(calibration) =>
                workspace.selectedCameraId
                    ? workspace.sendCommand({
                          type: "setCameraSettings",
                          cameraId: workspace.selectedCameraId,
                          settings: { calibration },
                      })
                    : Promise.resolve(false)
            }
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
            subscribeLogs={workspace.subscribeLogs}
            connected={workspace.connected}
            setKeepRadio={workspace.setKeepRadio}
            keepRadioEnabled={workspace.keepRadioEnabled}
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
                router.push(
                    `/dashboard?camera=${encodeURIComponent(cameraId)}`,
                );
            }}
        />
    );
}
