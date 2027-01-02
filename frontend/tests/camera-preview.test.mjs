import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";

const css = fs.readFileSync(new URL("../src/features/dashboard/components/camera/CameraPreview.module.css", import.meta.url), "utf8");

function rules(selector) {
    const escaped = selector.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
    return css.match(new RegExp(`${escaped}\\s*\\{([^}]+)\\}`, "g"))?.map((rule) => rule.slice(rule.indexOf("{") + 1, -1)) ?? [];
}

test("dashboard stream is contained in normal and fullscreen preview bounds", () => {
    const image = rules(".preview img")[0];
    assert.match(image, /position:\s*absolute/);
    assert.match(image, /inset:\s*0/);
    assert.match(image, /width:\s*100%/);
    assert.match(image, /height:\s*100%/);
    assert.match(image, /max-height:\s*100%/);
    assert.match(image, /object-fit:\s*contain/);
    assert.match(image, /object-position:\s*center/);
    const fullscreen = rules(".preview:fullscreen")[0];
    assert.match(fullscreen, /width:\s*100vw/);
    assert.match(fullscreen, /height:\s*100dvh/);
    assert.match(fullscreen, /min-height:\s*0/);
});
