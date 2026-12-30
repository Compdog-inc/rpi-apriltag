"use client";

import { useRouter, useSearchParams } from "next/navigation";
import { useEffect } from "react";

export default function RedirectToDashboard() {
    const router = useRouter();
    const searchParams = useSearchParams();

    useEffect(() => {
        const query = searchParams.toString();

        router.replace(`/dashboard${query ? `?${query}` : ""}`);
    }, [router, searchParams]);

    return null;
}
