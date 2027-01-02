import Link from "next/link";
import fs from "node:fs";
import path from "node:path";
import ReactMarkdown from "react-markdown";
import remarkGfm from "remark-gfm";
import rehypeHighlight from "rehype-highlight";
import { documentationCodeText, documentationHref, documentationLink, documentationPages, isExternalDocumentationLink } from "./documentation-content";
import styles from "./DocumentationPage.module.css";
import DocumentationCodeBlock from "./DocumentationCodeBlock";

export default function DocumentationPage({ slug = [] }: { slug?: string[] }) {
    const pages = documentationPages();
    const current = pages.find((page) => page.slug.join("/") === slug.join("/"));
    if (!current) return null;
    const groups = [...new Set(pages.map((page) => page.group))];
    const index = pages.findIndex((page) => page === current);
    const previous = pages[index - 1], next = pages[index + 1];
    return <div className={styles.layout}>
        <aside className={styles.sidebar} aria-label="Documentation navigation">
            <Link href="/documentation" className={styles.brand}>GoatVision <span>Docs</span></Link>
            {groups.map((group) => <nav key={group} aria-label={group}>
                <strong>{group}</strong>
                {pages.filter((page) => page.group === group).map((page) => <Link key={documentationHref(page.slug)}
                    href={documentationHref(page.slug)} aria-current={page === current ? "page" : undefined}>
                    {page.title}
                </Link>)}
            </nav>)}
        </aside>
        <article className={styles.article}>
            <div className={styles.eyebrow}>{current.group}</div>
            <ReactMarkdown remarkPlugins={[remarkGfm]} rehypePlugins={[[rehypeHighlight, { detect: false }]]} components={{
                pre: ({ node, children }) => <DocumentationCodeBlock text={documentationCodeText(node)}>{children}</DocumentationCodeBlock>,
                p: ({ node, children }) => node?.children.length === 1 && node.children[0].type === "element" && node.children[0].tagName === "img"
                    ? <>{children}</> : <p>{children}</p>,
                img: ({ src, alt }) => {
                    const name = typeof src === "string" ? path.basename(src) : "";
                    const publicPath = path.join(process.cwd(), "public", "documentation", "images", name);
                    const fallbackPath = path.join(process.cwd(), "frontend", "public", "documentation", "images", name);
                    if (name && (fs.existsSync(publicPath) || fs.existsSync(fallbackPath)))
                        // eslint-disable-next-line @next/next/no-img-element
                        return <img src={`/documentation/images/${name}`} alt={alt ?? ""} />;
                    return <figure className={styles.placeholder}><div>Screenshot placeholder</div><figcaption>{alt}</figcaption></figure>;
                },
                a: ({ href, children }) => {
                    if (!href) return <span>{children}</span>;
                    const target = documentationLink(slug, href);
                    return isExternalDocumentationLink(target)
                        ? <Link href={target} target="_blank" rel="noopener noreferrer">{children}</Link>
                        : <Link href={target}>{children}</Link>;
                },
            }}>{current.body}</ReactMarkdown>
            <footer className={styles.pagination}>
                {previous ? <Link href={documentationHref(previous.slug)}><span>Previous</span>{previous.title}</Link> : <span />}
                {next && <Link href={documentationHref(next.slug)}><span>Next</span>{next.title}</Link>}
            </footer>
        </article>
    </div>;
}
