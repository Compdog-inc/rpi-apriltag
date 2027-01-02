"use client";

import { useEffect, useId, useRef, useState, type FormEvent } from "react";
import styles from "./RenameCameraDialog.module.css";
import actions from "./CameraActions.module.css";
import calibrationStyles from "./CalibrationDialog.module.css";
import type { CameraCalibration } from "@/core/state/slices/camera.slice";

export function CalibrationDialog({
    calibration,
    width,
    height,
    onSave,
    onClose,
}: {
    calibration?: CameraCalibration | null;
    width?: number;
    height?: number;
    onSave: (calibration: CameraCalibration) => Promise<boolean>;
    onClose: () => void;
}) {
    const dialog = useRef<HTMLDialogElement>(null);
    const [values, setValues] = useState<string[]>([
        calibration?.fx.toString() ?? "",
        calibration?.fy.toString() ?? "",
        calibration?.cx.toString() ?? "",
        calibration?.cy.toString() ?? "",
        ...Array.from(
            { length: 8 },
            (_, i) => calibration?.distortion[i]?.toString() ?? "0",
        ),
    ]);
    const [saving, setSaving] = useState(false);
    const [error, setError] = useState<string | null>(null);
    useEffect(() => {
        const element = dialog.current;
        element?.showModal();
        return () => element?.close();
    }, []);

    const submit = async (event: FormEvent) => {
        event.preventDefault();
        const numbers = values.map(Number);
        if (
            values.some((value) => !value.trim()) ||
            numbers.some((value) => !Number.isFinite(value)) ||
            numbers[0] <= 0 ||
            numbers[1] <= 0
        ) {
            setError("Enter finite values, with positive fx and fy.");
            return;
        }
        setSaving(true);
        setError(null);
        const accepted = await onSave({
            fx: numbers[0],
            fy: numbers[1],
            cx: numbers[2],
            cy: numbers[3],
            distortion: numbers.slice(4),
            width: calibration?.width ?? width ?? 0,
            height: calibration?.height ?? height ?? 0,
        });
        if (accepted) onClose();
        else {
            setSaving(false);
            setError(
                "Calibration could not be saved. Check the connection and try again.",
            );
        }
    };

    const titleId = useId();

    return (
        <dialog
            ref={dialog}
            className={styles.renameDialog}
            aria-labelledby={titleId}
            onCancel={(event) => {
                event.preventDefault();
                if (!saving) onClose();
            }}
        >
            <form onSubmit={submit}>
                <h2 id={titleId}>
                    {calibration ? "Edit" : "Add"} Calibration{" "}
                    {(calibration?.width ?? width) && (calibration?.height ?? height)
                        ? `(${calibration?.width ?? width}×${calibration?.height ?? height})`
                        : ""}
                </h2>
                <p className={calibrationStyles.description}>
                    Enter the camera matrix and OpenCV distortion coefficients
                    for the selected capture mode.
                </p>
                <div className={calibrationStyles.fields}>
                    {[
                        "fx",
                        "fy",
                        "cx",
                        "cy",
                        "k1",
                        "k2",
                        "p1",
                        "p2",
                        "k3",
                        "k4",
                        "k5",
                        "k6",
                    ].map((label, index) => (
                        <label key={label}>
                            {label}
                            <input
                                type="number"
                                step="any"
                                value={values[index]}
                                disabled={saving}
                                aria-label={label}
                                required
                                onChange={(event) => {
                                    const next = event.currentTarget.value;
                                    setValues((current) =>
                                        current.map((value, i) =>
                                            i === index ? next : value,
                                        ),
                                    );
                                }}
                            />
                        </label>
                    ))}
                </div>
                {error && <p role="alert">{error}</p>}
                <div className={styles.renameActions}>
                    <button
                        type="button"
                        className={actions.cameraDetailsAction}
                        disabled={saving}
                        onClick={onClose}
                    >
                        Cancel
                    </button>
                    <button
                        type="submit"
                        className={actions.cameraAction}
                        disabled={saving}
                    >
                        {saving ? "Saving…" : "Save"}
                    </button>
                </div>
            </form>
        </dialog>
    );
}
