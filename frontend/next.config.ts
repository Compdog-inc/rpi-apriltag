import type { NextConfig } from "next";

const nextConfig: NextConfig = {
    /* config options here */
    cacheComponents: true,
    partialPrefetching: true,
    reactCompiler: true,
    agentRules: false,
    experimental: {
        agentUpgrade: false,
    },
};

export default nextConfig;
