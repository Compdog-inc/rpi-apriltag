export class RateLimitedSetting {
    private lastSent = 0;
    private timer: ReturnType<typeof setTimeout> | undefined;
    private pending: number | undefined;
    private sent: number | undefined;
    private hasSent = false;

    constructor(private readonly send: (value: number) => void, private readonly now = () => Date.now()) {}

    change(value: number) {
        if (value === this.pending || (this.pending === undefined && value === this.sent)) return;
        this.pending = value;
        const remaining = 100 - (this.now() - this.lastSent);
        if (this.hasSent && remaining > 0) {
            if (this.timer === undefined) this.timer = setTimeout(() => this.flush(), remaining);
        } else this.flush();
    }

    flush() {
        if (this.timer !== undefined) clearTimeout(this.timer);
        this.timer = undefined;
        if (this.pending === undefined || this.pending === this.sent) { this.pending = undefined; return; }
        const value = this.pending;
        this.pending = undefined;
        this.sent = value;
        this.lastSent = this.now();
        this.hasSent = true;
        this.send(value);
    }

    cancel() {
        if (this.timer !== undefined) clearTimeout(this.timer);
        this.timer = undefined;
        this.pending = undefined;
        this.sent = undefined;
        this.lastSent = 0;
        this.hasSent = false;
    }
}
