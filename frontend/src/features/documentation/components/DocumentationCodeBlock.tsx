"use client";

import { useEffect, useState, type ReactNode } from "react";
import { Icon } from "@/shared/components/Icon";
import styles from "./DocumentationPage.module.css";

export default function DocumentationCodeBlock({ text, children }: { text: string; children: ReactNode }) {
    const [status, setStatus] = useState<"idle" | "copied" | "failed">("idle");

    useEffect(() => {
        if (status === "idle") return;
        const timer = setTimeout(() => setStatus("idle"), 1800);
        return () => clearTimeout(timer);
    }, [status]);

    const copy = async () => {
        try {
            if (navigator.clipboard?.writeText) {
                try {
                    await navigator.clipboard.writeText(text);
                    setStatus("copied");
                    return;
                } catch {
                    // Insecure contexts and denied clipboard permissions can still support a user-initiated copy.
                }
            }
            const focused = document.activeElement;
            const input = document.createElement("textarea");
            input.value = text;
            input.style.position = "fixed";
            input.style.opacity = "0";
            document.body.appendChild(input);
            let copied = false;
            try {
                input.select();
                copied = document.execCommand("copy");
            } finally {
                input.remove();
                if (focused instanceof HTMLElement) focused.focus();
            }
            if (!copied) throw new Error("Copy unavailable");
            setStatus("copied");
        } catch {
            setStatus("failed");
        }
    };

    const label = status === "copied" ? "Copied" : status === "failed" ? "Copy failed" : "Copy code";
    return <div className={styles.codeBlock}>
        <pre>{children}</pre>
        <button className={styles.copyButton} type="button" onClick={() => void copy()} aria-label={label} title={label}>
            <Icon name={status === "copied" ? "check" : "copy"} size={16} />
        </button>
    </div>;
}
