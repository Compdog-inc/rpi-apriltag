import assert from "node:assert/strict";
import fs from "node:fs";
import { createRequire } from "node:module";
import test from "node:test";
import vm from "node:vm";
import ts from "typescript";

const require = createRequire(import.meta.url);
const source = fs.readFileSync(new URL("../src/features/documentation/components/documentation-content.ts", import.meta.url), "utf8");
const code = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
const exports = {};
vm.runInNewContext(code, { exports, require, URL });

test("documentation links distinguish internal routes from external URLs", () => {
    assert.equal(exports.documentationLink([], "./setup"), "/documentation/setup");
    assert.equal(exports.documentationLink(["developer", "structure"], "../setup"), "/documentation/setup");
    assert.equal(exports.documentationLink(["developer", "structure"], "image-tool"), "/documentation/developer/image-tool");
    assert.equal(exports.documentationLink([], "/dashboard"), "/dashboard");
    assert.equal(exports.documentationLink([], "#section"), "#section");
    assert.equal(exports.isExternalDocumentationLink("https://example.com"), true);
    assert.equal(exports.isExternalDocumentationLink("//example.com"), true);
    assert.equal(exports.isExternalDocumentationLink("mailto:help@example.com"), true);
    assert.equal(exports.isExternalDocumentationLink("/documentation/setup"), false);
    assert.equal(exports.isExternalDocumentationLink("#section"), false);
});

test("documentation code copies nested highlighted text without markup", () => {
    assert.equal(exports.documentationCodeText({
        type: "element", tagName: "pre", children: [{
            type: "element", tagName: "code", children: [
                { type: "text", value: "sudo " },
                { type: "element", tagName: "span", children: [{ type: "text", value: "scripts/imgtool.sh" }] },
                { type: "text", value: " build\r\n" },
            ],
        }],
    }), "sudo scripts/imgtool.sh build\n");
    assert.equal(exports.documentationCodeText(undefined), "");
    assert.equal(exports.documentationCodeText({ type: "element", value: "not text" }), "");
});
