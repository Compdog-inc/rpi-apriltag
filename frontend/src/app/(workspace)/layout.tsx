import type { ReactNode } from "react";
import { WorkspaceStoreProvider } from "@/core/providers/WorkspaceStoreProvider";
import { WorkspaceSidebar } from "@/components/workspace/WorkspaceSidebar";
import { RadioWarning } from "@/components/settings/RadioWarning";
import styles from "./layout.module.css";

export default function WorkspaceLayout({ children }: { children: ReactNode }) {
    return (
        <WorkspaceStoreProvider>
            <div className={styles.appShell}>
                <WorkspaceSidebar />
                <main className={styles.main}>
                    <RadioWarning />
                    <div className={styles.pageContent}>{children}</div>
                </main>
            </div>
        </WorkspaceStoreProvider>
    );
}
