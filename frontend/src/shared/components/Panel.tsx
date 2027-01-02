import type { ReactNode } from "react";
import panelStyles from "./Panel.module.css";

export function Panel({
    title,
    action,
    children,
    className = "",
}: {
    title: ReactNode;
    action?: ReactNode;
    children: ReactNode;
    className?: string;
}) {
    return (
        <section className={`${panelStyles.panel} ${className}`}>
            <header className={panelStyles.panelHeader}>
                <h2>{title}</h2>
                {action}
            </header>
            {children}
        </section>
    );
}
