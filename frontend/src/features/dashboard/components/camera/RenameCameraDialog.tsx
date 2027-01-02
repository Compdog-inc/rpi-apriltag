"use client";

import { useEffect, useRef, useState, SubmitEvent, useId } from "react";
import renameCameraDialogStyles from "./RenameCameraDialog.module.css";
import cameraActionsStyles from "./CameraActions.module.css";
import { cameraDisplayName } from "@/shared/utils/workspace";
import type { CameraState } from "@/core/state/slices/camera.slice";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";

export default function RenameCameraDialog({
    camera,
    onClose,
}: {
    camera: CameraState;
    onClose: () => void;
}) {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            setCameraDisplayName: state.setCameraDisplayName,
        })),
    );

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

    const submit = async (event: SubmitEvent<HTMLFormElement>) => {
        event.preventDefault();
        const nextName = name.trim();
        if (
            !nextName ||
            new TextEncoder().encode(nextName).length > 256 ||
            /[\x00-\x1f\x7f]/.test(nextName)
        ) {
            setError(
                "Enter a name of up to 256 bytes without control characters.",
            );
            return;
        }
        setSaving(true);
        setError(null);
        const accepted = await state.setCameraDisplayName(camera.id, nextName);
        if (accepted) onClose();
        else {
            setSaving(false);
            setError("Rename failed. Check the connection and try again.");
        }
    };

    const titleId = useId();
    const cameraNameId = useId();

    return (
        <dialog
            ref={dialogRef}
            className={renameCameraDialogStyles.renameDialog}
            aria-labelledby={titleId}
            onCancel={(event) => {
                event.preventDefault();
                if (!saving) onClose();
            }}
        >
            <form onSubmit={submit}>
                <h2 id={titleId}>Rename camera</h2>
                <label htmlFor={cameraNameId}>Camera name</label>
                <input
                    ref={inputRef}
                    id={cameraNameId}
                    value={name}
                    onChange={(event) => setName(event.currentTarget.value)}
                    disabled={saving}
                />
                {error && <p role="alert">{error}</p>}
                <div className={renameCameraDialogStyles.renameActions}>
                    <button
                        type="button"
                        className={cameraActionsStyles.cameraDetailsAction}
                        disabled={saving}
                        onClick={onClose}
                    >
                        Cancel
                    </button>
                    <button
                        type="submit"
                        className={cameraActionsStyles.cameraAction}
                        disabled={saving}
                    >
                        {saving ? "Saving…" : "Save"}
                    </button>
                </div>
            </form>
        </dialog>
    );
}
