import { CameraState } from "@/core/state/slices/camera.slice";
import { Pose3d } from "@/shared/utils/geometry";

export function cameraDisplayName(camera: CameraState): string {
    return camera.displayName || camera.name;
}

export function formatUptime(seconds: number | undefined): string {
    if (seconds === undefined) return "—";
    const days = Math.floor(seconds / 86400);
    const hours = Math.floor((seconds % 86400) / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    return days > 0
        ? `${days}d ${hours}h`
        : hours > 0
          ? `${hours}h ${minutes}m`
          : `${minutes}m`;
}

export function formatSystemMetric(
    value: number | null | undefined,
    unit: string,
): string {
    return value === null || value === undefined
        ? "Unavailable"
        : `${value.toFixed(1)}${unit}`;
}

export function formatTargetPose(pose: Pose3d | null | undefined): string {
    if (!pose) return "-";
    const degrees = 180 / Math.PI;
    return (
        `X ${pose.x.toFixed(2)} m, Y ${pose.y.toFixed(2)} m, Z ${pose.z.toFixed(2)} m / ` +
        `R ${(pose.roll * degrees).toFixed(1)}°, P ${(pose.pitch * degrees).toFixed(1)}°, Y ${(pose.yaw * degrees).toFixed(1)}°`
    );
}

export const identityTransform: Pose3d = {
    x: 0,
    y: 0,
    z: 0,
    roll: 0,
    pitch: 0,
    yaw: 0,
};

export function streamUrl(cameraId: string, cacheBust?: string): string {
    const protocol = window.location.protocol === "https:" ? "https:" : "http:";
    return `${protocol}//${window.location.hostname}:5801/${encodeURIComponent(cameraId)}${cacheBust ? `?t=${cacheBust}` : ""}`;
}
