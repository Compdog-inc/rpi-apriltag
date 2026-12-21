import type { Metadata } from "next";
import { notFound } from "next/navigation";
import DocumentationPage from "../../../../components/documentation/DocumentationPage";
import { documentationPages } from "../../../../components/documentation/documentation-content";

export const dynamicParams = false;
export const dynamic = "force-static";

export function generateStaticParams() {
    return documentationPages().filter((page) => page.slug.length).map((page) => ({ slug: page.slug }));
}

export async function generateMetadata({ params }: { params: Promise<{ slug: string[] }> }): Promise<Metadata> {
    const { slug } = await params;
    const page = documentationPages().find((entry) => entry.slug.join("/") === slug.join("/"));
    return { title: page ? `Goatvision - ${page.title}` : "Goatvision - Documentation" };
}

export default async function Page({ params }: { params: Promise<{ slug: string[] }> }) {
    const { slug } = await params;
    if (!documentationPages().some((page) => page.slug.join("/") === slug.join("/"))) notFound();
    return <DocumentationPage slug={slug} />;
}
