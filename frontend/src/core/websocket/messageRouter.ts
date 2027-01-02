import { createWorkspaceStore } from "../state/workspace.store";
import { ServerMessage, ServerMessageType } from "./protocol";

export function routeMessage(
    message: ServerMessage,
    store: ReturnType<typeof createWorkspaceStore>,
) {
    switch (message.type) {
        case ServerMessageType.STATE_UPDATE:
            store.setState((state) => {
                state.availableCameras = [
                    {
                        id: "bruh",
                        name: "bruh",
                        physicalId: "bruh2",
                        active: true,
                        connected: true,
                        calibrations: [],
                        cameraSettings: {
                            autoExposure: true,
                            backlightCompensation: 2,
                            exposure: 0,
                            brightness: 0,
                            gain: 0,
                            streamFramerate: 30,
                            streamOrientation: 0,
                            streamResolutionDivisor: 1,
                            supportedModes: [],
                        },
                        controlRanges: {
                            exposure: { step: 1, minimum: 0, maximum: 100 },
                            brightness: { step: 1, minimum: 0, maximum: 100 },
                            gain: { step: 1, minimum: 0, maximum: 100 },
                            backlightCompensation: {
                                step: 1,
                                minimum: 0,
                                maximum: 60,
                            },
                        },
                        detectionSettings: {
                            alwaysUseSingleTagPoseEstimation: true,
                            blur: 0,
                            decimate: 0,
                            decisionMargin: 0,
                            enablePoseEstimation: true,
                            refineEdges: true,
                            singleTagPoseAlgorithm: 0,
                            snapRobotPoseToFloor: true,
                            tagFamily: "tag36h11",
                            tagFilterIds: [],
                            threads: 1,
                        },
                        robotToCamera: {
                            pitch: 0,
                            yaw: 0,
                            roll: 0,
                            x: 0,
                            y: 0,
                            z: 0,
                        },
                        targets: [],
                        currentFramerate: 30,
                        currentHeight: 1080,
                        currentLatency: Math.random(),
                        currentWidth: 1920,
                    },
                    {
                        id: "bruh2",
                        name: "bruh2",
                        physicalId: "bruh3",
                        active: true,
                        connected: true,
                    },
                ];
                state.selectedCamera = state.availableCameras[0];
            });
            break;
    }
}
