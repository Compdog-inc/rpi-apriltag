"use client";

import { useEffect, useRef, useState, type FormEvent } from "react";
import renameCameraDialogStyles from "./RenameCameraDialog.module.css";
import cameraActionsStyles from "./CameraActions.module.css";
import { cameraDisplayName } from "../workspace/workspace-utils";
import type { CameraState } from "../../lib/device-protocol";

export default function RenameCameraDialog({
    camera,
    onRename,
    serverError,
    onClose,
}: {
    camera: CameraState;
    onRename: (cameraId: string, name: string) => Promise<boolean>;
    serverError: string | null;
    onClose: () => void;
}) {
    const dialogRef = useRef<HTMLDialogElement>(null);
    const inputRef = useRef<HTMLInputElement>(null);
    const [name, setName] = useState(cameraDisplayName(camera));
    const [saving, setSaving] = useState(false);
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        const dialog = dialogRef.current;
        dialog?.showModal();
        inputRef.current?.focus();
        inputRef.current?.select();
        return () => dialog?.close();
    }, []);

    const submit = async (event: FormEvent<HTMLFormElement>) => {
        event.preventDefault();
        const nextName = name.trim();
        if (!nextName || new TextEncoder().encode(nextName).length > 256 || /[\x00-\x1f\x7f]/.test(nextName)) {
            setError("Enter a name of up to 256 bytes without control characters.");
            return;
        }
        setSaving(true);
        setError(null);
        const accepted = await onRename(camera.id, nextName);
        if (accepted) onClose();
        else {
            setSaving(false);
            setError("Rename failed. Check the connection and try again.");
        }
    };

    return (
        <dialog
            ref={dialogRef}
            className={renameCameraDialogStyles.renameDialog}
            aria-labelledby="rename-camera-title"
            onCancel={(event) => {
                event.preventDefault();
                if (!saving) onClose();
            }}
        >
            <form onSubmit={submit}>
                <h2 id="rename-camera-title">Rename camera</h2>
                <label htmlFor="camera-name">Camera name</label>
                <input
                    ref={inputRef}
                    id="camera-name"
                    value={name}
                    onChange={(event) => setName(event.currentTarget.value)}
                    disabled={saving}
                />
                {error && <p role="alert">{serverError ?? error}</p>}
                <div className={renameCameraDialogStyles.renameActions}>
                    <button type="button" className={cameraActionsStyles.cameraDetailsAction} disabled={saving} onClick={onClose}>Cancel</button>
                    <button type="submit" className={cameraActionsStyles.cameraAction} disabled={saving}>{saving ? "Saving…" : "Save"}</button>
                </div>
            </form>
        </dialog>
    );
}
