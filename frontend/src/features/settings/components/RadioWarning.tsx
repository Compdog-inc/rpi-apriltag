"use client";

import { useEffect, useRef, useState, useId } from "react";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import styles from "./RadioWarning.module.css";
import { useShallow } from "zustand/react/shallow";

export function RadioWarning() {
    const state = useWorkspaceStore(
        useShallow((state) => ({
            keepRadioEnabled: state.keepRadioEnabled,
            setKeepRadioEnabled: state.setKeepRadioEnabled,
        })),
    );

    const dialog = useRef<HTMLDialogElement>(null);
    const [open, setOpen] = useState(false);
    const [busy, setBusy] = useState(false);

    useEffect(() => {
        if (open) dialog.current?.showModal();
        else dialog.current?.close();
    }, [open]);

    const titleId = useId();

    return (
        <>
            {state.keepRadioEnabled && (
                <div className={styles.alert} role="alert">
                    <span>
                        <strong>Radio is always enabled.</strong> The GPIO kill
                        switch is ignored.
                    </span>
                    <div>
                        <button type="button" onClick={() => setOpen(true)}>
                            More details
                        </button>
                        <button
                            type="button"
                            disabled={busy}
                            onClick={() => {
                                setBusy(true);
                                void state
                                    .setKeepRadioEnabled(false)
                                    .finally(() => setBusy(false));
                            }}
                        >
                            Turn off
                        </button>
                    </div>
                </div>
            )}
            <dialog
                ref={dialog}
                className={styles.dialog}
                aria-labelledby={titleId}
                onCancel={() => setOpen(false)}
            >
                <h2 id={titleId}>Radio and competition safety</h2>
                <p>
                    During competition, wireless communication other than the
                    official radio is illegal. Disable this setting before
                    competing.
                </p>
                <p>
                    Wi-Fi is useful during development to view the camera while
                    the coprocessor is on the robot. With Keep radio enabled
                    off, the GPIO kill switch controls radio: it is enabled when
                    the switch is active and disabled when inactive.
                </p>
                <button type="button" onClick={() => setOpen(false)}>
                    Close
                </button>
            </dialog>
        </>
    );
}
