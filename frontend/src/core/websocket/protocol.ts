import { nanoid } from "nanoid";
import { z } from "zod";

const nullableNumber = z.number().nullable().optional();
const bytes = z.union([
    z.custom<Uint8Array<ArrayBufferLike>>(
        (value) => value instanceof Uint8Array,
    ),
    z.array(z.number().int().min(0).max(255)),
]);
export const PoseSchema = z.object({
    x: z.number(),
    y: z.number(),
    z: z.number(),
    roll: z.number(),
    pitch: z.number(),
    yaw: z.number(),
});
export const Tag3DSchema = z.object({
    id: z.number(),
    discriminator: z.number(),
    pose: PoseSchema,
});
export const CalibrationSchema = z.object({
    fx: z.number(),
    fy: z.number(),
    cx: z.number(),
    cy: z.number(),
    distortion: z.array(z.number()).length(8),
    width: z.number().int(),
    height: z.number().int(),
});
const mode = z.object({
    width: z.number(),
    height: z.number(),
    framerate: z.number(),
    format: z.string(),
});
const range = z.object({
    minimum: z.number(),
    maximum: z.number(),
    step: z.number(),
});
export const CameraSettingsSchema = z.object({
    supportedModes: z.array(mode),
    currentMode: mode.nullable().optional(),
    autoExposure: z.boolean(),
    exposure: z.number(),
    brightness: z.number(),
    gain: z.number(),
    contrast: z.number().min(0).max(7),
    backlightCompensation: z.number(),
    streamOrientation: z.number(),
    streamResolutionDivisor: z.number(),
    streamFramerate: z.number(),
});
export const DetectionSettingsSchema = z.object({
    tagFamily: z.string(),
    tagFilterIds: z.array(z.number()),
    decimate: z.number(),
    blur: z.number(),
    threads: z.number(),
    decisionMargin: z.number(),
    refineEdges: z.boolean(),
    enablePoseEstimation: z.boolean(),
    snapRobotPoseToFloor: z.boolean(),
    alwaysUseSingleTagPoseEstimation: z.boolean(),
    singleTagPoseAlgorithm: z.number(),
});
export const TargetSchema = z.object({
    id: z.number(),
    yaw: z.number(),
    pitch: z.number(),
    area: z.number(),
    ambiguity: nullableNumber,
    tag3d: Tag3DSchema.nullable().optional(),
});
const baseCamera = z.object({
    id: z.string(),
    name: z.string(),
    physicalId: z.string().optional(),
    displayName: z.string().optional(),
});
export const CameraSchema = z.discriminatedUnion("active", [
    baseCamera.extend({ active: z.literal(false) }),
    baseCamera.extend({
        active: z.literal(true),
        connected: z.boolean(),
        robotToCamera: PoseSchema,
        calibrations: z.array(CalibrationSchema),
        controlRanges: z.object({
            exposure: range.optional(),
            brightness: range.optional(),
            gain: range.optional(),
            backlightCompensation: range.optional(),
        }),
        cameraSettings: CameraSettingsSchema,
        detectionSettings: DetectionSettingsSchema,
        rawRobotPose: PoseSchema.nullable().optional(),
        targets: z.array(TargetSchema),
        currentWidth: nullableNumber,
        currentHeight: nullableNumber,
        currentFramerate: nullableNumber,
        currentLatency: nullableNumber,
    }),
]);
export const RobotPoseSchema = z.object({
    pose: PoseSchema,
    usedTags: z.array(z.object({ id: z.number(), discriminator: z.number() })),
});
export const FieldLayoutSchema = z.object({
    name: z.string(),
    tags: z.array(Tag3DSchema),
    tagSizeMeters: z.number(),
});
export const DeviceInfoSchema = z.object({
    name: z.string(),
    platform: z.string(),
    version: z.string(),
    uptimeSeconds: z.number(),
    imageVersion: z.string().optional(),
    hardwareModel: z.string().optional(),
    gpuAcceleration: z.union([z.string(), z.boolean()]).optional(),
    ipAddress: z.string().optional(),
    diskUsagePercent: nullableNumber,
});
export const DeviceMetricsSchema = z.object({
    cpuUsagePercent: nullableNumber,
    memoryUsagePercent: nullableNumber,
    cpuTemperatureCelsius: nullableNumber,
    networkUsageMbps: nullableNumber,
    profiling: z.object({
        capture: z.number(),
        detection: z.number(),
        pose: z.number(),
        stream: z.number(),
        server: z.number(),
        replay: z.number(),
        other: z.number(),
        websocket: z.number(),
        grab: z.number(),
        total: z.number(),
        frames: z.number(),
    }).optional(),
});
export const RobotConnectionSchema = z.object({
    connected: z.boolean(),
    poseRecent: z.boolean(),
    externalPoseMode: z.number(),
    robotTimeSeconds: nullableNumber,
});
export const StateSchema = z.object({
    availableCameras: z.array(CameraSchema).optional(),
    fieldLayout: FieldLayoutSchema.optional(),
    deviceInfo: DeviceInfoSchema.optional(),
    deviceMetrics: DeviceMetricsSchema.optional(),
    robotConnection: RobotConnectionSchema.optional(),
    keepRadioEnabled: z.boolean().optional(),
    robotSerialPort: z.string().optional(),
    availableRobotSerialPorts: z.array(z.string()).optional(),
    availableFieldLayouts: z.array(z.string()).optional(),
    replayMemoryLimit: z.number().optional(),
    replays: z.array(z.object({ name: z.string(), size: z.number(), createdAt: z.number() })).optional(),
    robotPose: RobotPoseSchema.nullable().optional(),
    lastContributingCameraId: z.string().nullable().optional(),
});
export const LogPageSchema = z.object({
    generation: z.string(),
    reset: z.boolean(),
    lines: z.array(z.string()),
    cursor: z.number(),
    end: z.number(),
    hasMore: z.boolean(),
    totalPages: z.number(),
});
export const LogLiveSchema = z.object({
    generation: z.string(),
    reset: z.boolean(),
    lines: z.array(z.string()),
    cursor: z.number(),
});

const REQUEST_ID_LENGTH = 8;

const MessageIdSchema = z.object({
    id: z.nanoid({
        length: REQUEST_ID_LENGTH,
    }),
});

const withMessageId = <T extends z.ZodType>(schema: T) =>
    schema.and(MessageIdSchema);

export const ClientMessageResponseSchema = z.object({
    success: z.boolean(),
    error: z.string().optional(),
});

export enum ServerMessageType {
    ACK,
    PARSE_ERROR,
    STATE_UPDATE,
    SETTINGS_ARCHIVE,
    CAMERA_TELEMETRY,
    LOG_PAGE,
    LOG_LIVE,
    REPLAYS,
    REPLAY_DATA,
}

export const ServerMessageDraftSchema = z.discriminatedUnion("type", [
    StateSchema.extend({ type: z.literal(ServerMessageType.STATE_UPDATE) }),
    z.object({
        type: z.literal(ServerMessageType.PARSE_ERROR),
        message: z.string().optional(),
    }),
    z
        .object({
            type: z.literal(ServerMessageType.ACK),
        })
        .extend(ClientMessageResponseSchema.shape),
    z.object({
        type: z.literal(ServerMessageType.SETTINGS_ARCHIVE),
        archive: bytes,
    }),
    z.object({
        type: z.literal(ServerMessageType.CAMERA_TELEMETRY),
        cameraId: z.string(),
        metrics: z.object({
            fps: z.number(),
            latencyMs: z.number(),
            framesProcessed: z.number().optional(),
        }),
        targets: z.array(TargetSchema),
        rawRobotPose: PoseSchema.nullable().optional(),
        robotPose: RobotPoseSchema.nullable().optional(),
        sourceCameraId: z.string().nullable().optional(),
    }),
    LogPageSchema.extend({ type: z.literal(ServerMessageType.LOG_PAGE) }),
    LogLiveSchema.extend({ type: z.literal(ServerMessageType.LOG_LIVE) }),
    z.object({ type: z.literal(ServerMessageType.REPLAYS), replays: z.array(z.object({ name: z.string(), size: z.number(), createdAt: z.number() })) }),
    z.object({ type: z.literal(ServerMessageType.REPLAY_DATA), name: z.string(), index: z.number(), total: z.number(), data: bytes }),
]);

export const ServerMessageSchema = withMessageId(ServerMessageDraftSchema);

export enum ClientMessageType {
    RESYNC_REQUEST,
    SUBSCRIBE_CAMERA,
    GET_LOGS,
    SUBSCRIBE_LOGS,
    UNSUBSCRIBE_LOGS,
    IMPORT_SETTINGS,
    UPDATE_CAMERA_SETTINGS,
    UPDATE_DETECTION_SETTINGS,
    ACTIVATE_CAMERA,
    DEACTIVATE_CAMERA,
    EXPORT_SETTINGS,
    UPDATE_GLOBAL_SETTINGS,
    SET_CAMERA_DISPLAY_NAME,
    RESTART_SOFTWARE,
    REBOOT_DEVICE,
    FACTORY_RESET,
    UPDATE_CAMERA_CALIBRATION,
    SET_ROBOT_TO_CAMERA,
    LIST_REPLAYS,
    RECORD_REPLAY,
    GET_REPLAY,
    DELETE_REPLAY,
}

export const ClientMessageDraftSchema = z.discriminatedUnion("type", [
    z.object({
        type: z.literal(ClientMessageType.RESYNC_REQUEST),
    }),
    z.object({
        type: z.literal(ClientMessageType.SUBSCRIBE_CAMERA),
        cameraId: z.string(),
    }),
    z.object({
        type: z.literal(ClientMessageType.GET_LOGS),
        end: z.number().optional(),
        cursor: z.number().optional(),
        generation: z.string().optional(),
    }),
    z.object({
        type: z.literal(ClientMessageType.SUBSCRIBE_LOGS),
        generation: z.string().optional(),
        cursor: z.number().optional(),
    }),
    z.object({
        type: z.literal(ClientMessageType.UNSUBSCRIBE_LOGS),
    }),
    z.object({
        type: z.literal(ClientMessageType.IMPORT_SETTINGS),
        archive: bytes,
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_CAMERA_SETTINGS),
        cameraId: z.string(),
        settings: CameraSettingsSchema.partial(),
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_DETECTION_SETTINGS),
        cameraId: z.string(),
        settings: DetectionSettingsSchema.partial(),
    }),
    z.object({
        type: z.literal(ClientMessageType.ACTIVATE_CAMERA),
        cameraId: z.string(),
    }),
    z.object({
        type: z.literal(ClientMessageType.DEACTIVATE_CAMERA),
        cameraId: z.string(),
    }),
    z.object({
        type: z.literal(ClientMessageType.EXPORT_SETTINGS),
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_GLOBAL_SETTINGS),
        settings: z.object({
            keepRadioEnabled: z.boolean().optional(),
            robotSerialPort: z.string().optional(),
            fieldLayout: z.string().optional(),
            replayMemoryLimit: z.number().min(1).max(4096).optional(),
        }),
    }),
    z.object({
        type: z.literal(ClientMessageType.SET_CAMERA_DISPLAY_NAME),
        cameraId: z.string(),
        name: z.string(),
    }),
    z.object({
        type: z.literal(ClientMessageType.RESTART_SOFTWARE),
    }),
    z.object({
        type: z.literal(ClientMessageType.REBOOT_DEVICE),
    }),
    z.object({
        type: z.literal(ClientMessageType.FACTORY_RESET),
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_CAMERA_CALIBRATION),
        cameraId: z.string(),
        calibration: CalibrationSchema,
    }),
    z.object({
        type: z.literal(ClientMessageType.SET_ROBOT_TO_CAMERA),
        cameraId: z.string(),
        robotToCamera: PoseSchema,
    }),
    z.object({ type: z.literal(ClientMessageType.LIST_REPLAYS) }),
    z.object({ type: z.literal(ClientMessageType.RECORD_REPLAY), seconds: z.number().min(0.1).max(3600) }),
    z.object({ type: z.literal(ClientMessageType.GET_REPLAY), name: z.string() }),
    z.object({ type: z.literal(ClientMessageType.DELETE_REPLAY), name: z.string() }),
]);

export const ClientMessageSchema = withMessageId(ClientMessageDraftSchema);

export type ClientMessage = z.infer<typeof ClientMessageSchema>;
export type ServerMessage = z.infer<typeof ServerMessageSchema>;
export type ClientMessageResponse = z.infer<typeof ClientMessageResponseSchema>;
export type ClientMessageDraft = z.infer<typeof ClientMessageDraftSchema>;
export type LogPage = z.infer<typeof LogPageSchema>;
export type LogLive = z.infer<typeof LogLiveSchema>;
export function makeRequestId(): string {
    return nanoid(REQUEST_ID_LENGTH);
}
