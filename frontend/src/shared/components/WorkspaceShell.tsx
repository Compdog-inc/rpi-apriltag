"use client";

import { useState, type ReactNode } from "react";
import { WorkspaceSidebar } from "./WorkspaceSidebar";
import { RadioWarning } from "@/features/settings/components/RadioWarning";
import styles from "./WorkspaceLayout.module.css";

export default function WorkspaceShell({ children }: { children: ReactNode }) {
    const [compact, setCompact] = useState(false);
    return (
        <div className={`${styles.appShell} ${compact ? styles.compact : ""}`}>
            <WorkspaceSidebar compact={compact} onToggleCompact={() => setCompact((previous) => !previous)} />
            <main className={styles.main}>
                <RadioWarning />
                <div className={styles.pageContent}>{children}</div>
            </main>
        </div>
    );
}
