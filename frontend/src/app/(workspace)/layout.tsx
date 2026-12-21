import type { ReactNode } from "react";
import DeviceWorkspace from "../../components/workspace/DeviceWorkspace";

export default function WorkspaceLayout({ children }: { children: ReactNode }) {
    return <DeviceWorkspace>{children}</DeviceWorkspace>;
}
