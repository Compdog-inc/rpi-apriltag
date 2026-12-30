export interface CameraMode {
    width: number;
    height: number;
    framerate: number;
    format: string;
}

export interface CameraSettings {
    modeIndex: number;
    autoExposure: boolean;
    exposure: number;
    brightness: number;
    gain: number;
    backlightCompensation: number;
    robotToCamera?: Pose3D;
    calibrations?: CameraCalibration[] | null;
    stream?: StreamSettings;
    streamResolutions?: { width: number; height: number; divisor: number }[];
    streamFrameRates?: number[];
    controlRanges?: Partial<
        Record<
            "exposure" | "brightness" | "gain" | "backlightCompensation",
            {
                minimum: number;
                maximum: number;
                step: number;
            }
        >
    >;
}

export interface CameraCalibration {
    fx: number;
    fy: number;
    cx: number;
    cy: number;
    distortion: number[];
    width?: number;
    height?: number;
}

export interface StreamSettings {
    orientation: number;
    resolutionDivisor: number;
    fps: number;
}

export function isCameraCalibration(
    value: unknown,
): value is CameraCalibration {
    return (
        isRecord(value) &&
        isFiniteNumber(value.fx) &&
        value.fx > 0 &&
        isFiniteNumber(value.fy) &&
        value.fy > 0 &&
        isFiniteNumber(value.cx) &&
        isFiniteNumber(value.cy) &&
        Array.isArray(value.distortion) &&
        value.distortion.length === 8 &&
        value.distortion.every(isFiniteNumber) &&
        (!("width" in value) || isFiniteNumber(value.width)) &&
        (!("height" in value) || isFiniteNumber(value.height))
    );
}

function isStreamSettings(value: unknown): value is StreamSettings {
    return (
        isRecord(value) &&
        Number.isInteger(value.orientation) &&
        Number(value.orientation) >= 0 &&
        Number(value.orientation) <= 3 &&
        Number.isInteger(value.resolutionDivisor) &&
        Number(value.resolutionDivisor) >= 1 &&
        Number.isInteger(value.fps) &&
        Number(value.fps) >= 0
    );
}

function isControlRanges(value: unknown): boolean {
    if (!isRecord(value)) return false;
    return Object.entries(value).every(
        ([name, range]) =>
            [
                "exposure",
                "brightness",
                "gain",
                "backlightCompensation",
            ].includes(name) &&
            isRecord(range) &&
            isFiniteNumber(range.minimum) &&
            isFiniteNumber(range.maximum) &&
            range.minimum <= range.maximum &&
            isFiniteNumber(range.step) &&
            range.step > 0,
    );
}

export interface DetectionSettings {
    tagIds: number[];
    decimate: number;
    blur: number;
    threads: number;
    decisionMargin: number;
    refineEdges: boolean;
    poseEstimation?: boolean;
    snapRobotPoseToFloor?: boolean;
    alwaysUseSingleTagPoseEstimation?: boolean;
    singleTagPoseAlgorithm?: SingleTagPoseAlgorithm;
}

export type SingleTagPoseAlgorithm =
    | "lowestAmbiguity"
    | "closestToFloor"
    | "closestToPose"
    | "averagePose"
    | "distanceTrigSolve";

export interface SettingsExport {
    version: 1;
    cameras: {
        device: {
            id: string;
            name: string;
        };
        physicalId?: string;
        displayName?: string | null;
        active: boolean;
        settings: CameraSettings;
        detection: DetectionSettings;
    }[];
}

export interface Pose3D {
    x: number;
    y: number;
    z: number;
    roll: number;
    pitch: number;
    yaw: number;
    tagCount?: number;
    usedTags?: { id: number; discriminator: number }[];
    sourceCameraId?: string;
}

export interface Target {
    id: number;
    discriminator?: number;
    yaw: number;
    pitch: number;
    area: number;
    ambiguity?: number | null;
    pose3d?: Pose3D | null;
}

export interface CameraState {
    id: string;
    name: string;
    physicalId?: string;
    displayName?: string;
    active: boolean;
    configured?: boolean;
    discovered: boolean;
    connected: boolean;
    width: number;
    height: number;
    fps: number;
    modes: CameraMode[];
    settings: CameraSettings;
}

export interface VisionState {
    family: string;
    settings: DetectionSettings;
    targets: Target[];
    robotPose?: Pose3D | null;
    rawRobotPose?: Pose3D | null;
}

export interface CameraPipelineState {
    camera: CameraState;
    vision: VisionState;
    metrics: {
        fps: number;
        latencyMs: number;
        framesProcessed: number;
    };
}

export interface FieldTagState {
    id: number;
    discriminator: number;
    pose: Pose3D;
}

export interface DeviceState {
    protocolVersion: number;
    global?: { keepRadioEnabled: boolean };
    robot?: {
        port: string;
        connected: boolean;
        poseRecent: boolean;
        externalPoseMode: "EXTERNAL_ONLY" | "FILTERED" | "INTERNAL_ONLY";
        serialPorts?: string[];
        timeSeconds: number | null;
    };
    device: {
        name: string;
        platform: string;
        version: string;
        uptimeSeconds: number;
        imageVersion?: string;
        hardwareModel?: string;
        gpuAcceleration?: string;
        ipAddress?: string;
        diskUsagePercent?: number | null;
    };
    camera: CameraState;
    cameras: CameraPipelineState[];
    fieldTags?: FieldTagState[];
    tagSizeMeters?: number;
    vision: VisionState;
    metrics: {
        fps: number;
        latencyMs: number;
        framesProcessed: number;
        activeCameras: number;
        connectedCameras: number;
    };
    systemMetrics?: {
        cpuUsagePercent: number | null;
        memoryUsagePercent: number | null;
        cpuTemperatureCelsius: number | null;
        networkUsageMbps: number | null;
    };
}

export type ClientMessage =
    | { type: "getState"; requestId: string }
    | { type: "subscribeCamera"; requestId: string; cameraId: string }
    | { type: "restartSoftware"; requestId: string }
    | { type: "rebootDevice"; requestId: string }
    | { type: "factoryReset"; requestId: string }
    | {
          type: "setGlobalSettings";
          requestId: string;
          settings: { keepRadioEnabled: boolean };
      }
    | { type: "exportSettingsArchive"; requestId: string }
    | { type: "importSettingsArchive"; requestId: string; archive: Uint8Array }
    | {
          type: "getLogs";
          requestId: string;
          cursor?: number;
          end?: number;
          generation?: string;
      }
    | {
          type: "subscribeLogs";
          requestId: string;
          generation?: string;
          cursor?: number;
      }
    | { type: "unsubscribeLogs"; requestId: string }
    | { type: "setRobotSerialPort"; requestId: string; port: string }
    | { type: "importSettings"; requestId: string; settings: SettingsExport }
    | {
          type: "activateCamera" | "deactivateCamera";
          requestId: string;
          cameraId: string;
      }
    | {
          type: "renameCamera";
          requestId: string;
          cameraId: string;
          name: string;
      }
    | {
          type: "setCameraSettings";
          requestId: string;
          cameraId: string;
          settings: Partial<CameraSettings>;
      }
    | {
          type: "setDetectionSettings";
          requestId: string;
          cameraId: string;
          settings: Partial<DetectionSettings>;
      };

export type ClientRequest = ClientMessage extends infer Message
    ? Message extends ClientMessage
        ? Omit<Message, "requestId">
        : never
    : never;

export type ServerMessage =
    | { type: "state"; data: DeviceState }
    | {
          type: "cameraTelemetry";
          cameraId: string;
          metrics: CameraPipelineState["metrics"];
          vision: {
              targets: Target[];
              robotPose: Pose3D | null;
              rawRobotPose?: Pose3D | null;
          };
      }
    | { type: "ack"; requestId: string; ok: true }
    | { type: "settingsArchive"; requestId: string; archive: Uint8Array }
    | {
          type: "logPage";
          requestId: string;
          generation: string;
          reset: boolean;
          lines: string[];
          cursor: number;
          end: number;
          hasMore: boolean;
          totalPages: number;
      }
    | {
          type: "logLive";
          generation: string;
          reset: boolean;
          lines: string[];
          cursor: number;
      }
    | { type: "error"; requestId?: string; message: string };

export function applyCameraTelemetry(
    state: DeviceState,
    message: Extract<ServerMessage, { type: "cameraTelemetry" }>,
): DeviceState {
    const cameras = state.cameras.map((pipeline) =>
        pipeline.camera.id === message.cameraId
            ? {
                  ...pipeline,
                  camera: { ...pipeline.camera, fps: message.metrics.fps },
                  metrics: message.metrics,
                  vision: {
                      ...pipeline.vision,
                      targets: message.vision.targets,
                      robotPose: message.vision.robotPose,
                      rawRobotPose: message.vision.rawRobotPose ?? null,
                  },
              }
            : pipeline,
    );
    const updatedPipeline = cameras.find(
        (pipeline) => pipeline.camera.id === message.cameraId,
    );
    if (!updatedPipeline) return state;
    return {
        ...state,
        cameras,
        ...(state.camera.id === message.cameraId
            ? { camera: updatedPipeline.camera, vision: updatedPipeline.vision }
            : {}),
    };
}

function isRecord(value: unknown): value is Record<string, unknown> {
    return typeof value === "object" && value !== null;
}

function isFiniteNumber(value: unknown): value is number {
    return typeof value === "number" && Number.isFinite(value);
}

function isNullableFiniteNumber(value: unknown): value is number | null {
    return value === null || isFiniteNumber(value);
}

function isPose3D(value: unknown): value is Pose3D {
    return (
        isRecord(value) &&
        isFiniteNumber(value.x) &&
        isFiniteNumber(value.y) &&
        isFiniteNumber(value.z) &&
        isFiniteNumber(value.roll) &&
        isFiniteNumber(value.pitch) &&
        isFiniteNumber(value.yaw) &&
        (!("sourceCameraId" in value) ||
            typeof value.sourceCameraId === "string") &&
        (!("tagCount" in value) ||
            (Number.isInteger(value.tagCount) &&
                Number(value.tagCount) >= 0)) &&
        (!("usedTags" in value) ||
            (Array.isArray(value.usedTags) &&
                value.usedTags.every(
                    (tag) =>
                        isRecord(tag) &&
                        Number.isInteger(tag.id) &&
                        Number(tag.id) >= 0 &&
                        Number(tag.id) <= 255 &&
                        Number.isInteger(tag.discriminator) &&
                        Number(tag.discriminator) >= 0 &&
                        Number(tag.discriminator) <= 255,
                )))
    );
}

function isCameraState(value: unknown): value is CameraState {
    if (!isRecord(value) || !isRecord(value.settings)) return false;
    const settings = value.settings;
    return (
        typeof value.id === "string" &&
        typeof value.name === "string" &&
        (!("physicalId" in value) || typeof value.physicalId === "string") &&
        (!("displayName" in value) || typeof value.displayName === "string") &&
        typeof value.active === "boolean" &&
        (!("configured" in value) || typeof value.configured === "boolean") &&
        typeof value.discovered === "boolean" &&
        typeof value.connected === "boolean" &&
        isFiniteNumber(value.width) &&
        isFiniteNumber(value.height) &&
        isFiniteNumber(value.fps) &&
        Array.isArray(value.modes) &&
        value.modes.every(
            (mode) =>
                isRecord(mode) &&
                isFiniteNumber(mode.width) &&
                isFiniteNumber(mode.height) &&
                isFiniteNumber(mode.framerate) &&
                typeof mode.format === "string",
        ) &&
        Number.isInteger(settings.modeIndex) &&
        typeof settings.autoExposure === "boolean" &&
        isFiniteNumber(settings.exposure) &&
        isFiniteNumber(settings.brightness) &&
        isFiniteNumber(settings.gain) &&
        isFiniteNumber(settings.backlightCompensation) &&
        (!("controlRanges" in settings) ||
            isControlRanges(settings.controlRanges)) &&
        (!("calibration" in settings) ||
            settings.calibration === null ||
            isCameraCalibration(settings.calibration)) &&
        (!("stream" in settings) || isStreamSettings(settings.stream)) &&
        (!("streamResolutions" in settings) ||
            (Array.isArray(settings.streamResolutions) &&
                settings.streamResolutions.every(
                    (item) =>
                        isRecord(item) &&
                        isFiniteNumber(item.width) &&
                        isFiniteNumber(item.height) &&
                        isFiniteNumber(item.divisor),
                ))) &&
        (!("streamFrameRates" in settings) ||
            (Array.isArray(settings.streamFrameRates) &&
                settings.streamFrameRates.every(isFiniteNumber))) &&
        (!("robotToCamera" in settings) || isPose3D(settings.robotToCamera))
    );
}

export function isSingleTagPoseAlgorithm(
    value: unknown,
): value is SingleTagPoseAlgorithm {
    return (
        value === "lowestAmbiguity" ||
        value === "closestToFloor" ||
        value === "closestToPose" ||
        value === "averagePose" ||
        value === "distanceTrigSolve"
    );
}

function isDetectionSettings(value: unknown): value is DetectionSettings {
    return (
        isRecord(value) &&
        Array.isArray(value.tagIds) &&
        value.tagIds.every(
            (id) =>
                Number.isInteger(id) && Number(id) >= 0 && Number(id) <= 255,
        ) &&
        isFiniteNumber(value.decimate) &&
        isFiniteNumber(value.blur) &&
        Number.isInteger(value.threads) &&
        isFiniteNumber(value.decisionMargin) &&
        typeof value.refineEdges === "boolean" &&
        (!("poseEstimation" in value) ||
            typeof value.poseEstimation === "boolean") &&
        (!("snapRobotPoseToFloor" in value) ||
            typeof value.snapRobotPoseToFloor === "boolean") &&
        (!("alwaysUseSingleTagPoseEstimation" in value) ||
            typeof value.alwaysUseSingleTagPoseEstimation === "boolean") &&
        (!("singleTagPoseAlgorithm" in value) ||
            isSingleTagPoseAlgorithm(value.singleTagPoseAlgorithm))
    );
}

export function isSettingsExport(value: unknown): value is SettingsExport {
    return (
        isRecord(value) &&
        value.version === 1 &&
        Array.isArray(value.cameras) &&
        value.cameras.every(
            (camera) =>
                isRecord(camera) &&
                isRecord(camera.device) &&
                typeof camera.device.id === "string" &&
                typeof camera.device.name === "string" &&
                (!("physicalId" in camera) ||
                    typeof camera.physicalId === "string") &&
                (!("displayName" in camera) ||
                    camera.displayName === null ||
                    typeof camera.displayName === "string") &&
                typeof camera.active === "boolean" &&
                isRecord(camera.settings) &&
                Number.isInteger(camera.settings.modeIndex) &&
                typeof camera.settings.autoExposure === "boolean" &&
                isFiniteNumber(camera.settings.exposure) &&
                isFiniteNumber(camera.settings.brightness) &&
                isFiniteNumber(camera.settings.gain) &&
                isFiniteNumber(camera.settings.backlightCompensation) &&
                (!("controlRanges" in camera.settings) ||
                    isControlRanges(camera.settings.controlRanges)) &&
                (!("calibration" in camera.settings) ||
                    camera.settings.calibration === null ||
                    isCameraCalibration(camera.settings.calibration)) &&
                (!("stream" in camera.settings) ||
                    isStreamSettings(camera.settings.stream)) &&
                (!("robotToCamera" in camera.settings) ||
                    isPose3D(camera.settings.robotToCamera)) &&
                isDetectionSettings(camera.detection),
        )
    );
}

function isVisionState(value: unknown): value is VisionState {
    return (
        isRecord(value) &&
        typeof value.family === "string" &&
        isDetectionSettings(value.settings) &&
        Array.isArray(value.targets) &&
        value.targets.every(
            (target) =>
                isRecord(target) &&
                isFiniteNumber(target.id) &&
                (!("discriminator" in target) ||
                    (Number.isInteger(target.discriminator) &&
                        Number(target.discriminator) >= 0 &&
                        Number(target.discriminator) <= 255)) &&
                isFiniteNumber(target.yaw) &&
                isFiniteNumber(target.pitch) &&
                isFiniteNumber(target.area) &&
                (!("ambiguity" in target) ||
                    target.ambiguity === null ||
                    isFiniteNumber(target.ambiguity)) &&
                (!("pose3d" in target) ||
                    target.pose3d === null ||
                    isPose3D(target.pose3d)),
        ) &&
        (!("robotPose" in value) ||
            value.robotPose === null ||
            isPose3D(value.robotPose)) &&
        (!("rawRobotPose" in value) ||
            value.rawRobotPose === null ||
            isPose3D(value.rawRobotPose))
    );
}

function isCameraPipelineState(value: unknown): value is CameraPipelineState {
    if (
        !isRecord(value) ||
        !isCameraState(value.camera) ||
        !isVisionState(value.vision) ||
        !isRecord(value.metrics)
    ) {
        return false;
    }
    return (
        isFiniteNumber(value.metrics.fps) &&
        isFiniteNumber(value.metrics.latencyMs) &&
        isFiniteNumber(value.metrics.framesProcessed)
    );
}

export function isDeviceState(value: unknown): value is DeviceState {
    if (
        !(
            isRecord(value) &&
            isRecord(value.device) &&
            isCameraState(value.camera) &&
            Array.isArray(value.cameras) &&
            value.cameras.every(isCameraPipelineState) &&
            isVisionState(value.vision) &&
            isRecord(value.metrics) &&
            value.protocolVersion === 1 &&
            (!("global" in value) ||
                (isRecord(value.global) &&
                    typeof value.global.keepRadioEnabled === "boolean")) &&
            (!("robot" in value) ||
                (isRecord(value.robot) &&
                    typeof value.robot.port === "string" &&
                    typeof value.robot.connected === "boolean" &&
                    typeof value.robot.poseRecent === "boolean" &&
                    (value.robot.externalPoseMode === "EXTERNAL_ONLY" ||
                        value.robot.externalPoseMode === "FILTERED" ||
                        value.robot.externalPoseMode === "INTERNAL_ONLY") &&
                    (!("serialPorts" in value.robot) ||
                        (Array.isArray(value.robot.serialPorts) &&
                            value.robot.serialPorts.every(
                                (port) => typeof port === "string",
                            ))) &&
                    isNullableFiniteNumber(value.robot.timeSeconds))) &&
            typeof value.device.name === "string" &&
            typeof value.device.platform === "string" &&
            typeof value.device.version === "string" &&
            isFiniteNumber(value.device.uptimeSeconds) &&
            (!("imageVersion" in value.device) ||
                typeof value.device.imageVersion === "string") &&
            (!("hardwareModel" in value.device) ||
                typeof value.device.hardwareModel === "string") &&
            (!("gpuAcceleration" in value.device) ||
                typeof value.device.gpuAcceleration === "string") &&
            (!("ipAddress" in value.device) ||
                typeof value.device.ipAddress === "string") &&
            (!("diskUsagePercent" in value.device) ||
                isNullableFiniteNumber(value.device.diskUsagePercent)) &&
            isFiniteNumber(value.metrics.fps) &&
            isFiniteNumber(value.metrics.latencyMs) &&
            isFiniteNumber(value.metrics.framesProcessed) &&
            Number.isInteger(value.metrics.activeCameras) &&
            Number.isInteger(value.metrics.connectedCameras) &&
            (!("fieldTags" in value) ||
                (Array.isArray(value.fieldTags) &&
                    value.fieldTags.every(
                        (tag) =>
                            isRecord(tag) &&
                            Number.isInteger(tag.id) &&
                            Number(tag.id) >= 0 &&
                            Number(tag.id) <= 255 &&
                            Number.isInteger(tag.discriminator) &&
                            Number(tag.discriminator) >= 0 &&
                            Number(tag.discriminator) <= 255 &&
                            isPose3D(tag.pose),
                    ))) &&
            (!("tagSizeMeters" in value) ||
                (isFiniteNumber(value.tagSizeMeters) &&
                    value.tagSizeMeters > 0))
        )
    )
        return false;

    if (!("systemMetrics" in value)) return true;
    if (!isRecord(value.systemMetrics)) return false;
    return (
        isNullableFiniteNumber(value.systemMetrics.cpuUsagePercent) &&
        isNullableFiniteNumber(value.systemMetrics.memoryUsagePercent) &&
        isNullableFiniteNumber(value.systemMetrics.cpuTemperatureCelsius) &&
        isNullableFiniteNumber(value.systemMetrics.networkUsageMbps)
    );
}

export function isCameraTelemetry(
    value: unknown,
): value is Extract<ServerMessage, { type: "cameraTelemetry" }> {
    return (
        isRecord(value) &&
        value.type === "cameraTelemetry" &&
        typeof value.cameraId === "string" &&
        isRecord(value.metrics) &&
        isFiniteNumber(value.metrics.fps) &&
        isFiniteNumber(value.metrics.latencyMs) &&
        isFiniteNumber(value.metrics.framesProcessed) &&
        isRecord(value.vision) &&
        Array.isArray(value.vision.targets) &&
        value.vision.targets.every(
            (target) =>
                isRecord(target) &&
                isFiniteNumber(target.id) &&
                (!("discriminator" in target) ||
                    (Number.isInteger(target.discriminator) &&
                        Number(target.discriminator) >= 0 &&
                        Number(target.discriminator) <= 255)) &&
                isFiniteNumber(target.yaw) &&
                isFiniteNumber(target.pitch) &&
                isFiniteNumber(target.area) &&
                (!("ambiguity" in target) ||
                    target.ambiguity === null ||
                    isFiniteNumber(target.ambiguity)) &&
                (!("pose3d" in target) ||
                    target.pose3d === null ||
                    isPose3D(target.pose3d)),
        ) &&
        (value.vision.robotPose === null || isPose3D(value.vision.robotPose)) &&
        (!("rawRobotPose" in value.vision) ||
            value.vision.rawRobotPose === null ||
            isPose3D(value.vision.rawRobotPose))
    );
}

export function isServerMessage(value: unknown): value is ServerMessage {
    if (!isRecord(value)) return false;
    if (value.type === "state") return isDeviceState(value.data);
    if (value.type === "cameraTelemetry") return isCameraTelemetry(value);
    if (value.type === "logPage")
        return (
            typeof value.requestId === "string" &&
            typeof value.generation === "string" &&
            typeof value.reset === "boolean" &&
            Array.isArray(value.lines) &&
            value.lines.every((line) => typeof line === "string") &&
            isFiniteNumber(value.cursor) &&
            isFiniteNumber(value.end) &&
            typeof value.hasMore === "boolean" &&
            isFiniteNumber(value.totalPages)
        );
    if (value.type === "logLive")
        return (
            typeof value.generation === "string" &&
            typeof value.reset === "boolean" &&
            Array.isArray(value.lines) &&
            value.lines.every((line) => typeof line === "string") &&
            isFiniteNumber(value.cursor)
        );
    if (value.type === "ack")
        return typeof value.requestId === "string" && value.ok === true;
    if (value.type === "settingsArchive")
        return (
            typeof value.requestId === "string" &&
            value.archive instanceof Uint8Array
        );
    if (value.type === "error") {
        return (
            typeof value.message === "string" &&
            (!("requestId" in value) || typeof value.requestId === "string")
        );
    }
    return false;
}

export function makeRequestId(): string {
    if (typeof crypto !== "undefined" && "randomUUID" in crypto) {
        return crypto.randomUUID();
    }

    return `${Date.now()}-${Math.random().toString(36).slice(2)}`;
}
