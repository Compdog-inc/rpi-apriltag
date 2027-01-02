"use client";

import Link from "next/link";
import { usePathname } from "next/navigation";
import { Icon, type IconName } from "./Icon";
import styles from "./WorkspaceSidebar.module.css";
import connectionStyles from "./WorkspaceConnection.module.css";
import { useScrollDirection } from "@/shared/utils/useScrollDirection";
import { useWorkspaceStore } from "@/core/providers/WorkspaceStoreProvider";
import { useShallow } from "zustand/react/shallow";
import { ConnectionStatus } from "@/core/state/slices/connection.slice";

type Tab = "dashboard" | "settings" | "matching" | "replays" | "documentation";

export const navigation: {
    id: Tab;
    href: string;
    label: string;
    icon: IconName;
}[] = [
    { id: "dashboard", href: "/dashboard", label: "Dashboard", icon: "grid" },
    { id: "settings", href: "/settings", label: "Settings", icon: "settings" },
    {
        id: "matching",
        href: "/matching",
        label: "Camera matching",
        icon: "target",
    },
    { id: "replays", href: "/replays", label: "Replays", icon: "replay" },
    {
        id: "documentation",
        href: "/documentation",
        label: "Documentation",
        icon: "book",
    },
];

export function WorkspaceSidebar({ compact, onToggleCompact }: { compact: boolean; onToggleCompact: () => void }) {
    const pathname = usePathname();
    const activeTab =
        navigation.find(
            (item) =>
                pathname === item.href || pathname.startsWith(`${item.href}/`),
        )?.id ?? "dashboard";
    const hidden = useScrollDirection();

    const state = useWorkspaceStore(
        useShallow((state) => ({
            connectionStatus: state.connectionStatus,
            robotOnline: state.robotConnection.connected,
            reconnectNow: state.reconnectNow,
        })),
    );

    const sidebarCompactString = compact ? "Expand sidebar" : "Compact sidebar";

    const robotStateString = state.robotOnline
        ? "Robot connected"
        : "Robot disconnected";

    const connectionStatus =
        state.connectionStatus === ConnectionStatus.Connected
            ? "Connected to backend"
            : state.connectionStatus === ConnectionStatus.Connecting
              ? "Trying to connect to backend..."
              : "Trying to reconnect to backend...";

    return (
        <aside
            className={`${styles.sidebar} ${compact ? `${styles.compact} ${connectionStyles.compactSidebar}` : ""} ${hidden ? styles.sidebarHidden : ""}`}
        >
            <Link
                className={styles.brand}
                href="/dashboard"
                aria-label="Goat Vision dashboard"
                title="Goat Vision"
            >
                <span className={styles.brandMark}>
                    <Icon name="target" size={23} />
                </span>
                <span className={styles.brandName}>
                    GOAT<span>VISION</span>
                </span>
            </Link>

            <nav className={styles.navigation} aria-label="Main navigation">
                {navigation.map((item) => (
                    <Link
                        href={item.href}
                        key={item.id}
                        aria-label={item.label}
                        title={item.label}
                        aria-current={
                            activeTab === item.id ? "page" : undefined
                        }
                        className={`${styles.navItem} ${activeTab === item.id ? styles.navActive : ""}`}
                    >
                        <Icon name={item.icon} />
                        <span>{item.label}</span>
                    </Link>
                ))}
            </nav>

            <div className={connectionStyles.sidebarBottom}>
                <button
                    className={`${connectionStyles.sidebarAction} ${connectionStyles.hideOnMobile}`}
                    type="button"
                    onClick={onToggleCompact}
                    aria-label={sidebarCompactString}
                    title={sidebarCompactString}
                >
                    <span className={connectionStyles.sideActionIcon}>↔</span>
                    <span>{sidebarCompactString}</span>
                </button>
                <div
                    className={connectionStyles.sidebarConnection}
                    title={robotStateString}
                >
                    <Icon name="link" size={16} />
                    <span
                        className={`${connectionStyles.connectionDot} ${state.robotOnline ? connectionStyles.dotOnline : connectionStyles.dotOffline}`}
                        aria-hidden="true"
                    />
                    <span
                        className={connectionStyles.connectionText}
                        role="status"
                    >
                        {robotStateString}
                    </span>
                </div>
                <div
                    className={connectionStyles.sidebarConnection}
                    title={connectionStatus}
                >
                    <span
                        className={`${connectionStyles.connectionDot} ${state.connectionStatus === ConnectionStatus.Connected ? connectionStyles.dotOnline : connectionStyles.dotOffline}`}
                        aria-hidden="true"
                    />
                    <span
                        className={connectionStyles.connectionText}
                        role="status"
                    >
                        {connectionStatus}
                    </span>
                    <button
                        className={connectionStyles.sidebarReconnect}
                        type="button"
                        onClick={state.reconnectNow}
                        title="Reconnect to device"
                        aria-label="Reconnect to device"
                    >
                        <Icon name="refresh" size={16} />
                    </button>
                </div>
            </div>
        </aside>
    );
}
