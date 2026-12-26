"use client";

import Link from "next/link";
import { Icon, type IconName } from "../shared/Icon";
import styles from "./WorkspaceSidebar.module.css";
import connectionStyles from "./WorkspaceConnection.module.css";
import { useScrollDirection } from "../../lib/useScrollDirection";

type Tab = "dashboard" | "settings" | "matching" | "documentation";

export const navigation: { id: Tab; href: string; label: string; icon: IconName }[] = [
    { id: "dashboard", href: "/dashboard", label: "Dashboard", icon: "grid" },
    { id: "settings", href: "/settings", label: "Settings", icon: "settings" },
    { id: "matching", href: "/matching", label: "Camera matching", icon: "target" },
    { id: "documentation", href: "/documentation", label: "Documentation", icon: "book" },
];

export function WorkspaceSidebar({
    activeTab,
    compact,
    onToggleCompact,
    connectionStatus,
    online,
    robotOnline,
    onReconnect,
}: {
    activeTab: Tab;
    compact: boolean;
    onToggleCompact: () => void;
    connectionStatus: string;
    online: boolean;
    robotOnline: boolean;
    onReconnect: () => void;
    }) {
    const hidden = useScrollDirection();
    
    return (
        <aside className={`${styles.sidebar} ${hidden ? styles.sidebarHidden : ""}`}>
            <Link className={styles.brand} href="/dashboard" aria-label="Goat Vision dashboard" title="Goat Vision">
                <span className={styles.brandMark}><Icon name="target" size={23} /></span>
                <span className={styles.brandName}>GOAT<span>VISION</span></span>
            </Link>

            <nav className={styles.navigation} aria-label="Main navigation">
                {navigation.map((item) => (
                    <Link
                        href={item.href}
                        key={item.id}
                        aria-label={item.label}
                        title={item.label}
                        aria-current={activeTab === item.id ? "page" : undefined}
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
                    aria-label={compact ? "Expand sidebar" : "Compact sidebar"}
                    title={compact ? "Expand sidebar" : "Compact sidebar"}
                >
                    <span className={connectionStyles.sideActionIcon}>↔</span>
                    <span>{compact ? "Expand sidebar" : "Compact sidebar"}</span>
                </button>
                <div className={connectionStyles.sidebarConnection} title={robotOnline ? "Robot connected" : "Robot disconnected"}>
                    <Icon name="link" size={16} />
                    <span className={`${connectionStyles.connectionDot} ${robotOnline ? connectionStyles.dotOnline : connectionStyles.dotOffline}`} aria-hidden="true" />
                    <span className={connectionStyles.connectionText} role="status">{robotOnline ? "Robot connected" : "Robot disconnected"}</span>
                </div>
                <div className={connectionStyles.sidebarConnection} title={connectionStatus}>
                    <span className={`${connectionStyles.connectionDot} ${online ? connectionStyles.dotOnline : connectionStyles.dotOffline}`} aria-hidden="true" />
                    <span className={connectionStyles.connectionText} role="status">{connectionStatus}</span>
                    <button
                        className={connectionStyles.sidebarReconnect}
                        type="button"
                        onClick={onReconnect}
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
