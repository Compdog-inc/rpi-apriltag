import metricStyles from "./Metric.module.css";
import panelStyles from "./Panel.module.css";

export function Metric({ label, value }: { label: string; value: string }) {
    return (
        <div className={metricStyles.metricRow}>
            <span>{label}</span>
            <strong>{value}</strong>
        </div>
    );
}

export function WaitingForState() {
    return (
        <div className={panelStyles.waitingState}>
            <span className={panelStyles.spinner} />
            <span>Connect to the device to load live settings.</span>
        </div>
    );
}
