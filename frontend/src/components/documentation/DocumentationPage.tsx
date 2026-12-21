import pageLayoutStyles from "../shared/PageLayout.module.css";
import styles from "./DocumentationPage.module.css";
import { Panel } from "../shared/Panel";

export default function DocumentationPage() {
    return (
        <div className={pageLayoutStyles.docsGrid}>
            <Panel title="Connection overview" className={pageLayoutStyles.fullWidth}>
                <p className={styles.docIntro}>The browser connects directly to the coprocessor. Device state and control messages share one WebSocket channel; camera video is the only separate stream.</p>
                <div className={styles.protocolCards}>
                    <div className={pageLayoutStyles.protocolCard}><span className={styles.protocolNumber}>01</span><strong>Control channel</strong><code>ws://&lt;device&gt;:5800/ws</code><span>Persistent connection with automatic reconnect and live state updates.</span></div>
                    <div className={pageLayoutStyles.protocolCard}><span className={styles.protocolNumber}>02</span><strong>Camera stream</strong><code>http://&lt;device&gt;:5801/&lt;camera-id&gt;</code><span>MJPEG video loaded directly by the camera preview.</span></div>
                    <div className={pageLayoutStyles.protocolCard}><span className={styles.protocolNumber}>03</span><strong>Settings changes</strong><code>MessagePack over WebSocket</code><span>Every setting update receives an acknowledgement or a clear error response.</span></div>
                </div>
            </Panel>
            <Panel title="Message examples">
                <div className={styles.codeExample}>
                    <span>Activate a discovered camera</span>
                    <pre>{`{
  "type": "activateCamera",
  "requestId": "unique-id",
  "cameraId": "camera-stable-id"
}`}</pre>
                </div>
                <div className={styles.codeExample}>
                    <span>Set camera settings</span>
                    <pre>{`{
  "type": "setCameraSettings",
  "requestId": "unique-id",
  "cameraId": "camera-stable-id",
  "settings": {
    "autoExposure": false,
    "exposure": -9
  }
}`}</pre>
                </div>
                <div className={styles.codeExample}>
                    <span>Server acknowledgement</span>
                    <pre>{`{
  "type": "ack",
  "requestId": "unique-id",
  "ok": true
}`}</pre>
                </div>
            </Panel>
            <Panel title="Reliability">
                <ul className={styles.reliabilityList}>
                    <li>Reconnect uses exponential backoff with jitter to avoid hammering a weak link.</li>
                    <li>Unsaved changes are not silently queued while disconnected.</li>
                    <li>Settings stay disabled until a live device state is received.</li>
                    <li>Changes that are not acknowledged are reported instead of appearing successful.</li>
                    <li>Camera names can be changed on the dashboard. Hardware identity remains separate and is shown on camera matching cards.</li>
                </ul>
            </Panel>
        </div>
    );
}
