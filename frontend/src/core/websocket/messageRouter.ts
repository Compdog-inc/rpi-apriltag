import { createWorkspaceStore } from "../state/workspace.store";
import { ServerMessage, ServerMessageType } from "./protocol";

export function routeMessage(
    message: ServerMessage,
    store: ReturnType<typeof createWorkspaceStore>,
) {
    switch (message.type) {
        case ServerMessageType.STATE_UPDATE:
            store.setState((state) => {
                if (message.availableCameras) {
                    const selectedId = state.selectedCamera?.id;
                    state.availableCameras = message.availableCameras.map(
                        (camera) => {
                            const previous = state.availableCameras.find(
                                (item) => item.id === camera.id,
                            );
                            return previous?.active && camera.active
                                ? { ...previous, ...camera }
                                : camera;
                        },
                    );
                    state.selectedCamera =
                        state.availableCameras.find(
                            (camera) => camera.id === selectedId,
                        ) ??
                        state.availableCameras.find(
                            (camera) => camera.active,
                        ) ??
                        state.availableCameras[0] ??
                        null;
                }
                if (message.fieldLayout)
                    state.fieldLayout = message.fieldLayout;
                if (message.deviceInfo) state.deviceInfo = message.deviceInfo;
                if (message.deviceMetrics)
                    state.deviceMetrics = message.deviceMetrics;
                if (message.robotConnection)
                    state.robotConnection = message.robotConnection;
                if (message.keepRadioEnabled !== undefined)
                    state.keepRadioEnabled = message.keepRadioEnabled;
                if (message.robotSerialPort !== undefined)
                    state.robotSerialPort = message.robotSerialPort;
                if (message.availableRobotSerialPorts)
                    state.availableRobotSerialPorts =
                        message.availableRobotSerialPorts;
                if (message.availableFieldLayouts) state.availableFieldLayouts = message.availableFieldLayouts;
                if (message.replayMemoryLimit !== undefined) state.replayMemoryLimit = message.replayMemoryLimit;
                if (message.replays) state.replays = message.replays;
                if ("robotPose" in message) state.robotPose = message.robotPose;
                if ("lastContributingCameraId" in message)
                    state.lastContributingCameraId =
                        message.lastContributingCameraId;
            });
            break;
        case ServerMessageType.CAMERA_TELEMETRY:
            store.setState((state) => {
                const camera = state.availableCameras.find(
                    (item) => item.id === message.cameraId,
                );
                if (camera?.active) {
                    camera.targets = message.targets;
                    camera.rawRobotPose = message.rawRobotPose;
                    camera.currentFramerate = message.metrics.fps;
                    camera.currentLatency = message.metrics.latencyMs;
                }
                if (state.selectedCamera?.id === camera?.id && camera?.active)
                    state.selectedCamera = camera;
                if ("robotPose" in message) state.robotPose = message.robotPose;
                if ("sourceCameraId" in message)
                    state.lastContributingCameraId = message.sourceCameraId;
            });
            break;
        case ServerMessageType.LOG_LIVE:
            store.getState().receiveLiveLogs(message);
            break;
        case ServerMessageType.REPLAYS:
            store.setState((state) => { state.replays = message.replays; });
            break;
    }
}
