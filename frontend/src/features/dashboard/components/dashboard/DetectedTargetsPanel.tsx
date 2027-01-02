"use client";

import panelStyles from "@/shared/components/Panel.module.css";
import detectedTargetsStyles from "./DetectedTargets.module.css";
import { Icon } from "@/shared/components/Icon";
import { Metric } from "@/shared/components/WorkspaceStatus";
import { Panel } from "@/shared/components/Panel";
import {
    formatSystemMetric,
    formatTargetPose,
} from "@/shared/utils/workspace";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";

export function DetectedTargetsPanel() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            selectedCamera: state.selectedCamera,
            robotPose: state.robotPose,
        })),
    );

    return (
        <Panel
            title="Detected targets"
            action={
                <span className={detectedTargetsStyles.targetCount}>
                    {state.selectedCamera?.active
                        ? (state.selectedCamera.targets.length ?? 0)
                        : 0}{" "}
                    TARGETS
                </span>
            }
            className={panelStyles.targetsPanel}
        >
            {state.selectedCamera?.active &&
            state.selectedCamera.targets.length ? (
                <div className={detectedTargetsStyles.tableWrap}>
                    <table className={detectedTargetsStyles.targetTable}>
                        <thead>
                            <tr>
                                <th>Tag ID</th>
                                <th>Yaw</th>
                                <th>Pitch</th>
                                <th>Area</th>
                                {state.selectedCamera.detectionSettings
                                    .enablePoseEstimation && (
                                    <>
                                        <th>Ambiguity</th>
                                        <th>3D pose</th>
                                    </>
                                )}
                            </tr>
                        </thead>
                        <tbody>
                            {state.selectedCamera.targets.map(
                                (target, index) => (
                                    <tr key={`${target.id}-${index}`}>
                                        <td>
                                            <span
                                                className={
                                                    detectedTargetsStyles.tagId
                                                }
                                            >
                                                {state.selectedCamera?.active &&
                                                state.selectedCamera
                                                    .detectionSettings
                                                    .enablePoseEstimation &&
                                                target.tag3d
                                                    ? `${target.id}:${target.discriminator ?? 0}`
                                                    : `${target.id}`}
                                            </span>
                                        </td>
                                        <td>{target.yaw.toFixed(1)}°</td>
                                        <td>{target.pitch.toFixed(1)}°</td>
                                        <td>
                                            {(target.area * 100).toFixed(2)}%
                                        </td>
                                        {state.selectedCamera?.active &&
                                            state.selectedCamera
                                                .detectionSettings
                                                .enablePoseEstimation &&
                                            (
                                                <>
                                                    <td>
                                                        {target.ambiguity?.toFixed(
                                                            2,
                                                        )}
                                                    </td>
                                                    <td
                                                        className={
                                                            detectedTargetsStyles.poseReadout
                                                        }
                                                    >
                                                        {formatTargetPose(
                                                            target.tag3d,
                                                        )}
                                                    </td>
                                                </>
                                            )}
                                    </tr>
                                ),
                            )}
                        </tbody>
                    </table>
                </div>
            ) : (
                <div className={panelStyles.emptyTargets}>
                    <span className={detectedTargetsStyles.emptyTargetIcon}>
                        <Icon name="target" size={21} />
                    </span>
                    <strong>
                        {state.selectedCamera?.active
                            ? "No targets detected"
                            : "Waiting for device data"}
                    </strong>
                </div>
            )}
            {state.selectedCamera?.active &&
                state.selectedCamera.detectionSettings.enablePoseEstimation && (
                    <div className={detectedTargetsStyles.robotPoseSection}>
                        <div className={detectedTargetsStyles.robotPoseHeading}>
                            <strong>Robot pose</strong>
                        </div>
                        {state.robotPose ? (
                            <div
                                className={
                                    detectedTargetsStyles.robotPoseValues
                                }
                            >
                                <Metric
                                    label="Position"
                                    value={`X ${state.robotPose.pose.x.toFixed(3)} m, Y ${state.robotPose.pose.y.toFixed(3)} m, Z ${state.robotPose.pose.z.toFixed(3)} m`}
                                />
                                <Metric
                                    label="Rotation"
                                    value={`Roll ${formatSystemMetric((state.robotPose.pose.roll * 180) / Math.PI, "°")}, Pitch ${formatSystemMetric((state.robotPose.pose.pitch * 180) / Math.PI, "°")}, Yaw ${formatSystemMetric((state.robotPose.pose.yaw * 180) / Math.PI, "°")}`}
                                />
                            </div>
                        ) : (
                            <p className={detectedTargetsStyles.robotPoseEmpty}>
                                Waiting for targets
                            </p>
                        )}
                    </div>
                )}
        </Panel>
    );
}
