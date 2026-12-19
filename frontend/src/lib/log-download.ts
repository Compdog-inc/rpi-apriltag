export function downloadLogLines(lines: string[]) {
    const blob = new Blob([lines.join("\n") + (lines.length ? "\n" : "")], { type: "text/plain" });
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement("a");
    anchor.href = url;
    anchor.download = "goatvision.log";
    anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 0);
}
