import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
    title: "Goatvision",
    description: "Live camera and AprilTag controls for Goat Vision.",
};

export default function RootLayout({ children }: LayoutProps<"/">) {
    return (
        <html lang="en">
            <body>{children}</body>
        </html>
    );
}
