import fs from "node:fs";
import path from "node:path";
import matter from "gray-matter";

export interface DocumentationPageData {
    slug: string[];
    title: string;
    description: string;
    group: string;
    order: number;
    body: string;
}

function documentationDirectory() {
    const local = path.join(process.cwd(), "docs");
    return fs.existsSync(local) ? local : path.join(process.cwd(), "frontend", "docs");
}

export function documentationPages(): DocumentationPageData[] {
    const root = documentationDirectory();
    const pages: DocumentationPageData[] = [];
    const walk = (directory: string, prefix: string[] = []) => {
        for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
            if (entry.isDirectory()) walk(path.join(directory, entry.name), [...prefix, entry.name]);
            else if (entry.name.endsWith(".md")) {
                const slug = entry.name === "index.md" ? prefix : [...prefix, entry.name.slice(0, -3)];
                const parsed = matter(fs.readFileSync(path.join(directory, entry.name), "utf8"));
                pages.push({
                    slug, title: String(parsed.data.title ?? slug.at(-1) ?? "Documentation"),
                    description: String(parsed.data.description ?? ""), group: String(parsed.data.group ?? "Documentation"),
                    order: Number(parsed.data.order ?? 0), body: parsed.content,
                });
            }
        }
    };
    walk(root);
    const groups = ["Start here", "Using GoatVision", "Developer guide"];
    return pages.sort((a, b) => groups.indexOf(a.group) - groups.indexOf(b.group) || a.order - b.order || a.title.localeCompare(b.title));
}

export function documentationHref(slug: string[]) {
    return `/documentation${slug.length ? `/${slug.join("/")}` : ""}`;
}

export function documentationLink(slug: string[], href: string) {
    if (href.startsWith("/") || href.startsWith("#") || isExternalDocumentationLink(href)) return href;
    const base = `/documentation/${slug.slice(0, -1).join("/")}${slug.length > 1 ? "/" : ""}`;
    const url = new URL(href, `https://docs.invalid${base}`);
    return url.pathname + url.search + url.hash;
}

export function isExternalDocumentationLink(href: string) {
    return href.startsWith("//") || /^[a-z][a-z\d+.-]*:/i.test(href);
}

export function documentationCodeText(node: unknown): string {
    if (!node || typeof node !== "object") return "";
    if ("type" in node && node.type === "text" && "value" in node && typeof node.value === "string") return node.value.replace(/\r\n?/g, "\n");
    if ("children" in node && Array.isArray(node.children)) return node.children.map(documentationCodeText).join("");
    return "";
}
