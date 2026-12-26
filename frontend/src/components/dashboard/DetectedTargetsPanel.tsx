"use client";

import panelStyles from "../shared/Panel.module.css";
import detectedTargetsStyles from "./DetectedTargets.module.css";
import { Icon } from "../shared/Icon";
import { Metric } from "../shared/WorkspaceStatus";
import { Panel } from "../shared/Panel";
import { formatSystemMetric, formatTargetPose } from "../workspace/workspace-utils";
import type { DetectionSettings, DeviceState } from "../../lib/device-protocol";

export function DetectedTargetsPanel({ state, detectionSettings }: {
    state: DeviceState | null;
    detectionSettings: DetectionSettings | null;
}) {
    return (
        <Panel
            title="Detected targets"
            action={<span className={detectedTargetsStyles.targetCount}>{state?.vision.targets.length ?? 0} TARGETS</span>}
            className={panelStyles.targetsPanel}
        >
            {state?.vision.targets.length ? (
                <div className={detectedTargetsStyles.tableWrap}>
                    <table className={detectedTargetsStyles.targetTable}>
                        <thead>
                        <tr>
                            <th>Tag ID</th><th>Yaw</th><th>Pitch</th><th>Area</th>
                            {detectionSettings?.poseEstimation && <><th>Ambiguity</th><th>3D pose</th></>}
                        </tr>
                        </thead>
                        <tbody>
                            {state.vision.targets.map((target, index) => (
                                <tr key={`${target.id}-${index}`}>
                                    <td>
                                        <span className={detectedTargetsStyles.tagId}>
                                            {detectionSettings?.poseEstimation
                                                ? `${target.id}:${target.discriminator ?? 0}`
                                                : `${target.id}`}
                                        </span>
                                    </td>
                                    <td>{target.yaw.toFixed(1)}°</td>
                                    <td>{target.pitch.toFixed(1)}°</td>
                                    <td>{(target.area * 100).toFixed(2)}%</td>
                                    {detectionSettings?.poseEstimation && (<>
                                        <td>{target.ambiguity?.toFixed(2)}</td>
                                        <td className={detectedTargetsStyles.poseReadout}>{formatTargetPose(target.pose3d)}</td>
                                    </>)}
                                </tr>
                            ))}
                        </tbody>
                    </table>
                </div>
            ) : (
                <div className={panelStyles.emptyTargets}>
                    <span className={detectedTargetsStyles.emptyTargetIcon}><Icon name="target" size={21} /></span>
                    <strong>{state ? "No targets detected" : "Waiting for device data"}</strong>
                </div>
            )}
            {state && detectionSettings?.poseEstimation && (
                <div className={detectedTargetsStyles.robotPoseSection}>
                    <div className={detectedTargetsStyles.robotPoseHeading}>
                        <strong>Robot pose</strong>
                    </div>
                    {state.vision.robotPose ? (
                        <div className={detectedTargetsStyles.robotPoseValues}>
                            <Metric
                                label="Position"
                                value={`X ${state.vision.robotPose.x.toFixed(3)} m, Y ${state.vision.robotPose.y.toFixed(3)} m, Z ${state.vision.robotPose.z.toFixed(3)} m`}
                            />
                            <Metric
                                label="Rotation"
                                value={`Roll ${formatSystemMetric(state.vision.robotPose.roll * 180 / Math.PI, "°")}, Pitch ${formatSystemMetric(state.vision.robotPose.pitch * 180 / Math.PI, "°")}, Yaw ${formatSystemMetric(state.vision.robotPose.yaw * 180 / Math.PI, "°")}`}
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
