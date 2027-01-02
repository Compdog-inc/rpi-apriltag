import { createStore } from "zustand/vanilla";
import { immer } from "zustand/middleware/immer";
import { devtools } from "zustand/middleware";

import { WebSocketManager } from "../websocket/WebSocketManager";

import {
    createConnectionSlice,
    ConnectionSlice,
} from "./slices/connection.slice";
import {
    createDeviceStatusSlice,
    DeviceStatusSlice,
} from "./slices/deviceStatus.slice";
import {
    createGlobalSettingsSlice,
    GlobalSettingsSlice,
} from "./slices/globalSettings.slice";
import { createLogsSlice, LogsSlice } from "./slices/logs.slice";
import { createCameraSlice, CameraSlice } from "./slices/camera.slice";
import { createReplaysSlice, ReplaysSlice } from "./slices/replays.slice";

export type WorkspaceStore = ConnectionSlice &
    DeviceStatusSlice &
    GlobalSettingsSlice &
    LogsSlice &
    CameraSlice & ReplaysSlice;

export const createWorkspaceStore = (ws: WebSocketManager) => {
    return createStore<WorkspaceStore>()(
        devtools(
            immer((...a) => ({
                ...createConnectionSlice(ws)(...a),
                ...createDeviceStatusSlice(ws)(...a),
                ...createGlobalSettingsSlice(ws)(...a),
                ...createLogsSlice(ws)(...a),
                ...createCameraSlice(ws)(...a),
                ...createReplaysSlice(ws)(...a),
            })),
        ),
    );
};
