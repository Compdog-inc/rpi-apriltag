import type { ReactNode } from "react";
import { WorkspaceStoreProvider } from "@/core/providers/WorkspaceStoreProvider";
import WorkspaceShell from "@/shared/components/WorkspaceShell";

export default function WorkspaceLayout({ children }: { children: ReactNode }) {
    return (
        <WorkspaceStoreProvider>
            <WorkspaceShell>{children}</WorkspaceShell>
        </WorkspaceStoreProvider>
    );
}
