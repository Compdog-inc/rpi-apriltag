"use client";
/* eslint-disable @next/next/no-img-element -- Live MJPEG streams must bypass Next's image optimizer. */

import { useRef, useState, useEffect } from "react";
import { streamUrl, cameraDisplayName } from "@/shared/utils/workspace";
import { Icon } from "./Icon";
import styles from "@/features/dashboard/components/camera/CameraPreview.module.css";
import { CameraState } from "@/core/state/slices/camera.slice";

export default function CameraStream({
    camera,
    backendConnected,
    embed,
}: {
    camera?: CameraState | null;
    backendConnected: boolean;
    embed?: boolean;
}) {
    const previewRef = useRef<HTMLDivElement>(null);
    const [isFullscreen, setIsFullscreen] = useState(false);
    const [fullscreenError, setFullscreenError] = useState<string | null>(null);

    useEffect(() => {
        const syncFullscreen = () => {
            setIsFullscreen(document.fullscreenElement === previewRef.current);
        };
        document.addEventListener("fullscreenchange", syncFullscreen);
        return () =>
            document.removeEventListener("fullscreenchange", syncFullscreen);
    }, []);

    const toggleFullscreen = async () => {
        setFullscreenError(null);
        try {
            if (document.fullscreenElement === previewRef.current) {
                await document.exitFullscreen();
            } else if (previewRef.current) {
                await previewRef.current.requestFullscreen();
            }
        } catch {
            setFullscreenError(
                "Fullscreen is unavailable or permission was denied.",
            );
        }
    };

    const [failedCameraId, setFailedCameraId] = useState<string | null>(null);
    const [retry, setRetry] = useState(0);
    const failed = failedCameraId === camera?.id;

    useEffect(() => {
        if (!failed) return;

        const timer = setTimeout(() => {
            setFailedCameraId(null);
            setRetry((current) => current + 1);
        }, 500);
        return () => clearTimeout(timer);
    }, [camera?.id, failed]);

    return (
        <div
            className={`${styles.preview} ${embed ? styles.embed : ""}`}
            ref={previewRef}
        >
            {camera?.active && !failed ? (
                <img
                    src={streamUrl(camera.id, retry.toFixed())}
                    alt={`${cameraDisplayName(camera)} processed video stream`}
                    onError={() => setFailedCameraId(camera.id)}
                />
            ) : (
                <div className={styles.previewPlaceholder}>
                    <span className={styles.previewIcon}>
                        <Icon name="camera" size={26} />
                    </span>
                    <strong>
                        {camera?.active
                            ? "Waiting for stream"
                            : "Activate this camera to view its stream."}
                    </strong>
                </div>
            )}
            <span
                className={`${styles.liveLabel} ${styles.previewStatus} ${backendConnected && camera?.active && camera?.connected && !failed ? "" : styles.liveLabelOffline}`}
            >
                <i />{" "}
                {!backendConnected || !camera?.active
                    ? "OFFLINE"
                    : camera.connected && !failed
                      ? "LIVE"
                      : "DISCONNECTED"}
            </span>
            <div className={styles.previewOverlay}>
                <span>
                    {`${camera?.active ? (camera.currentWidth ?? "—") : "—"} × ${camera?.active ? (camera.currentHeight ?? "—") : "—"}`}
                </span>
            </div>
            <button
                className={styles.fullscreenButton}
                type="button"
                onClick={toggleFullscreen}
                aria-label={
                    isFullscreen
                        ? "Exit full screen"
                        : "View stream full screen"
                }
                title={isFullscreen ? "Exit full screen" : "View full screen"}
            >
                <Icon name={isFullscreen ? "collapse" : "expand"} size={16} />
            </button>
            {fullscreenError && (
                <span className={styles.fullscreenError} role="status">
                    {fullscreenError}
                </span>
            )}
        </div>
    );
}
