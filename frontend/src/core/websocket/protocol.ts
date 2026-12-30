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
]);

export const ServerMessageSchema = withMessageId(ServerMessageDraftSchema);

export enum ClientMessageType {
    RESYNC_REQUEST,
    COMMAND,
}

export const ClientMessageDraftSchema = z.discriminatedUnion("type", [
    z.object({
        type: z.literal(ClientMessageType.RESYNC_REQUEST),
    }),
    z.object({
        type: z.literal(ClientMessageType.COMMAND),
        command: z.string(),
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
