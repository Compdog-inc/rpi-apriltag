import { nanoid } from "nanoid";
import { z } from "zod";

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
}

export const ServerMessageDraftSchema = z.discriminatedUnion("type", [
    z.object({
        type: z.literal(ServerMessageType.STATE_UPDATE),
    }),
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
        archive: z.array(z.uint32()),
    }),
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
        end: z.uint64().optional(),
        cursor: z.uint64().optional(),
        generation: z.string().optional(),
    }),
    z.object({
        type: z.literal(ClientMessageType.SUBSCRIBE_LOGS),
        generation: z.string().optional(),
        cursor: z.uint64().optional(),
    }),
    z.object({
        type: z.literal(ClientMessageType.UNSUBSCRIBE_LOGS),
    }),
    z.object({
        type: z.literal(ClientMessageType.IMPORT_SETTINGS),
        archive: z.array(z.uint32()),
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_CAMERA_SETTINGS),
        cameraId: z.string(),
        settings: z.any(),
    }),
    z.object({
        type: z.literal(ClientMessageType.UPDATE_DETECTION_SETTINGS),
        cameraId: z.string(),
        settings: z.any(),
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
        settings: z.any(),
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
]);

export const ClientMessageSchema = withMessageId(ClientMessageDraftSchema);

export type ClientMessage = z.infer<typeof ClientMessageSchema>;
export type ServerMessage = z.infer<typeof ServerMessageSchema>;
export type ClientMessageResponse = z.infer<typeof ClientMessageResponseSchema>;
export type ClientMessageDraft = z.infer<typeof ClientMessageDraftSchema>;

export function makeRequestId(): string {
    return nanoid(REQUEST_ID_LENGTH);
}
