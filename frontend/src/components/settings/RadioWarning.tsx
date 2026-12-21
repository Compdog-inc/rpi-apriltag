"use client";

import { useEffect, useRef, useState } from "react";
import styles from "./RadioWarning.module.css";

export function RadioWarning({ onDisable }: { onDisable: () => Promise<boolean> }) {
    const dialog = useRef<HTMLDialogElement>(null);
    const [open, setOpen] = useState(false);
    const [busy, setBusy] = useState(false);
    useEffect(() => {
        if (open) dialog.current?.showModal();
        else dialog.current?.close();
    }, [open]);
    return <>
        <div className={styles.alert} role="alert">
            <span><strong>Radio is always enabled.</strong> The GPIO kill switch is ignored.</span>
            <div>
                <button type="button" onClick={() => setOpen(true)}>More details</button>
                <button type="button" disabled={busy} onClick={() => {
                    setBusy(true);
                    void onDisable().finally(() => setBusy(false));
                }}>Turn off</button>
            </div>
        </div>
        <dialog ref={dialog} className={styles.dialog} aria-labelledby="radio-title" onCancel={() => setOpen(false)}>
            <h2 id="radio-title">Radio and competition safety</h2>
            <p>During competition, wireless communication other than the official radio is illegal. Disable this setting before competing.</p>
            <p>Wi-Fi is useful during development to view the camera while the coprocessor is on the robot. With Keep radio enabled off, the GPIO kill switch controls radio: it is enabled when the switch is active and disabled when inactive.</p>
            <button type="button" onClick={() => setOpen(false)}>Close</button>
        </dialog>
    </>;
}
