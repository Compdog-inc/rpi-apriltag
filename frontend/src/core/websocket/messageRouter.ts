import { createWorkspaceStore } from "../state/workspace.store";
import { ServerMessage } from "./protocol";

export function routeMessage(
    message: ServerMessage,
    store: ReturnType<typeof createWorkspaceStore>,
) {
    const state = store.getState();

    // switch (message.type) {
    //     case "":
    //         state.applySnapshot({
    //             ...message.payload,
    //             revision: message.revision,
    //         });
    //         break;

    //     case "LOG_UPSERT":
    //         if (message.revision <= state.serverRevision) return;

    //         state.applyLogUpdate(message.payload);
    //         break;

    //     case "LOG_DELETE":
    //         if (message.revision <= state.serverRevision) return;

    //         state.removeLog(message.payload.id);
    //         break;

    //     case "CONNECTION_READY":
    //         state.setConnectionStatus("connected");
    //         break;
    // }
}
