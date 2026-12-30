import Dashboard from "@/components/dashboard/Dashboard";
import RedirectToDashboard from "@/shared/components/RedirectToDashboard";
import { Suspense } from "react";

export const metadata = { title: "Goatvision - Dashboard" };

export default function HomePage() {
    return (
        <>
            <Suspense>
                <RedirectToDashboard />
            </Suspense>
            <Dashboard />
        </>
    );
}
