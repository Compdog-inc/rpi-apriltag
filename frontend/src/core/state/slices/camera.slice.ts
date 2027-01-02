import { StateCreator } from "zustand";
import { WebSocketManager } from "@/core/websocket/WebSocketManager";
import type { WorkspaceStore } from "../workspace.store";
import { Pose3d } from "@/shared/utils/geometry";
import { ClientMessageType } from "@/core/websocket/protocol";
import { Tag3d } from "./globalSettings.slice";

export interface CameraMode {
    width: number;
    height: number;
    framerate: number;
    format: string;
}

export interface CameraCalibration {
    fx: number;
    fy: number;
    cx: number;
    cy: number;
    distortion: number[];
    width: number;
    height: number;
}

export enum StreamOrientation {
    Normal,
    Clockwise90,
    Flipped180,
    CounterClockwise90,
}

export interface CameraSettings {
    supportedModes: CameraMode[];
    currentMode?: CameraMode | null;
    autoExposure: boolean;
    exposure: number;
    brightness: number;
    gain: number;
    contrast: number;
    backlightCompensation: number;
    streamOrientation: StreamOrientation;
    streamResolutionDivisor: number;
    streamFramerate: number;
}

export enum SingleTagPoseAlgorithm {
    LowestAmbiguity,
    ClosestToFloor,
    ClosestToPose,
    AveragePose,
    DistanceTrigSolve,
}

export interface DetectionSettings {
    tagFamily: string;
    tagFilterIds: number[];
    decimate: number;
    blur: number;
    threads: number;
    decisionMargin: number;
    refineEdges: boolean;
    enablePoseEstimation: boolean;
    snapRobotPoseToFloor: boolean;
    alwaysUseSingleTagPoseEstimation: boolean;
    singleTagPoseAlgorithm: SingleTagPoseAlgorithm;
}

export interface ControlRange {
    minimum: number;
    maximum: number;
    step: number;
}

export interface TagDetection {
    id: number;
    yaw: number;
    pitch: number;
    area: number;
    ambiguity?: number | null;
    tag3d?: Tag3d | null;
}

export interface ActiveCameraState {
    active: true;
    connected: boolean;
    robotToCamera: Pose3d;
    calibrations: CameraCalibration[];
    controlRanges: {
        exposure?: ControlRange;
        brightness?: ControlRange;
        gain?: ControlRange;
        backlightCompensation?: ControlRange;
    };
    cameraSettings: CameraSettings;
    detectionSettings: DetectionSettings;
    rawRobotPose?: Pose3d | null;
    targets: TagDetection[];
    currentWidth?: number | null;
    currentHeight?: number | null;
    currentFramerate?: number | null;
    /**
     * The current latency of the camera stream in milliseconds.
     */
    currentLatency?: number | null;
}

export interface SharedCameraState {
    id: string;
    name: string;
    physicalId?: string;
    displayName?: string;
}

export type CameraState = SharedCameraState &
    (ActiveCameraState | { active: false });

export interface RobotPoseEstimate {
    pose: Pose3d;
    usedTags: { id: number; discriminator: number }[];
}

export interface CameraSlice {
    selectedCamera?: CameraState | null;
    availableCameras: CameraState[];
    robotPose?: RobotPoseEstimate | null;
    lastContributingCameraId?: string | null;
    activateCamera: (cameraId: string) => Promise<boolean>;
    deactivateCamera: (cameraId: string) => Promise<boolean>;
    setSelectedCamera: (cameraId: string) => Promise<boolean>;
    updateCameraCalibration: (
        cameraId: string,
        calibration: CameraCalibration,
    ) => Promise<boolean>;
    updateCameraSettings: (
        cameraId: string,
        settings: Partial<CameraSettings>,
    ) => Promise<boolean>;
    updateDetectionSettings: (
        cameraId: string,
        settings: Partial<DetectionSettings>,
    ) => Promise<boolean>;
    setRobotToCamera: (
        cameraId: string,
        robotToCamera: Pose3d,
    ) => Promise<boolean>;
    setCameraDisplayName: (
        cameraId: string,
        displayName: string,
    ) => Promise<boolean>;
    findCalibration: (cameraId: string) => CameraCalibration | undefined;
}

export const createCameraSlice =
    (
        ws: WebSocketManager,
    ): StateCreator<
        WorkspaceStore,
        [["zustand/immer", never], ["zustand/devtools", never]],
        [],
        CameraSlice
    > =>
    (set, get) => ({
        selectedCamera: null,
        availableCameras: [],
        robotPose: null,
        lastContributingCameraId: null,
        currentWidth: null,
        currentHeight: null,
        currentFramerate: null,
        currentLatency: null,
        activateCamera: async (cameraId: string) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.ACTIVATE_CAMERA,
                cameraId,
            });
            return response.success;
        },
        deactivateCamera: async (cameraId: string) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.DEACTIVATE_CAMERA,
                cameraId,
            });
            return response.success;
        },
        setSelectedCamera: async (cameraId: string) => {
            if (cameraId)
                set((state) => {
                    const selected = state.availableCameras.find(
                        (camera) => camera.id === cameraId,
                    );
                    if (selected) state.selectedCamera = selected;
                });
            const response = await ws.sendAsync({
                type: ClientMessageType.SUBSCRIBE_CAMERA,
                cameraId,
            });
            return response.success;
        },
        updateCameraCalibration: async (
            cameraId: string,
            calibration: CameraCalibration,
        ) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.UPDATE_CAMERA_CALIBRATION,
                cameraId,
                calibration,
            });
            return response.success;
        },
        updateCameraSettings: async (
            cameraId: string,
            settings: Partial<CameraSettings>,
        ) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.UPDATE_CAMERA_SETTINGS,
                cameraId,
                settings,
            });
            if (response.success)
                set((state) => {
                    const camera = state.availableCameras.find(
                        (item) => item.id === cameraId,
                    );
                    if (camera && camera.active)
                        camera.cameraSettings = {
                            ...camera.cameraSettings,
                            ...settings,
                        };
                });
            return response.success;
        },
        updateDetectionSettings: async (
            cameraId: string,
            settings: Partial<DetectionSettings>,
        ) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.UPDATE_DETECTION_SETTINGS,
                cameraId,
                settings,
            });
            if (response.success)
                set((state) => {
                    const camera = state.availableCameras.find(
                        (item) => item.id === cameraId,
                    );
                    if (camera && camera.active)
                        camera.detectionSettings = {
                            ...camera.detectionSettings,
                            ...settings,
                        };
                });
            return response.success;
        },
        setRobotToCamera: async (cameraId: string, robotToCamera: Pose3d) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.SET_ROBOT_TO_CAMERA,
                cameraId,
                robotToCamera,
            });
            return response.success;
        },
        setCameraDisplayName: async (cameraId: string, displayName: string) => {
            const response = await ws.sendAsync({
                type: ClientMessageType.SET_CAMERA_DISPLAY_NAME,
                cameraId,
                name: displayName,
            });
            if (response.success)
                set((state) => {
                    const camera = state.availableCameras.find(
                        (item) => item.id === cameraId,
                    );
                    if (camera) camera.displayName = displayName;
                    if (state.selectedCamera?.id === cameraId)
                        state.selectedCamera.displayName = displayName;
                });
            return response.success;
        },
        findCalibration: (cameraId: string) => {
            const camera =
                get().availableCameras[
                    get().availableCameras.findIndex(
                        (cam) => cam.id === cameraId,
                    )
                ];

            if (!camera?.active || !camera.cameraSettings.currentMode)
                return undefined;

            const { width, height } = camera.cameraSettings.currentMode;

            return camera.calibrations.find(
                (cal) => cal.width === width && cal.height === height,
            );
        },
    });

export const getStreamResolutions = (
    sourceWidth: number,
    sourceHeight: number,
) => {
    if (sourceWidth <= 0 || sourceHeight <= 0) return [];

    const result: { width: number; height: number; divisor: number }[] = [];
    for (let divisor = 1; divisor <= 65536; divisor *= 2) {
        const w = Math.trunc(sourceWidth / divisor);
        const h = Math.trunc(sourceHeight / divisor);
        if (w <= 0 || h <= 0) break;
        result.push({ width: w, height: h, divisor });
        if (w <= 320 && h <= 240) break;
    }

    if (result.length === 0)
        result.push({ width: sourceWidth, height: sourceHeight, divisor: 1 });

    return result;
};

export const getStreamFramerates = (captureFramerate: number) => {
    if (captureFramerate <= 0) return [];

    const result: number[] = [];
    for (const fps of [15, 30, 60]) {
        if (fps <= captureFramerate) result.push(fps);
    }

    if (!result.includes(captureFramerate)) result.push(captureFramerate);

    result.sort();

    return result;
};
