import { z } from "zod";

// Server -> Client
export const ServerMessageSchema = z.discriminatedUnion("type", [
    z.object({
        type: z.literal("CONNECTION_READY"),
    }),

    z.object({
        type: z.literal("COMMAND_ERROR"),
        payload: z.object({
            requestId: z.string().optional(),
            message: z.string(),
        }),
    }),
]);

export type ServerMessage = z.infer<typeof ServerMessageSchema>;
