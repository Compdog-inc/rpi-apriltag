import type { NextConfig } from "next";

const nextConfig: NextConfig = {
    output: "export",
    images: {
        unoptimized: true,
    },
    reactCompiler: true,
    agentRules: false,
    experimental: {
        agentUpgrade: false,
    },
};

export default nextConfig;
