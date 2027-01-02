import Dashboard from "@/features/dashboard/components/dashboard/Dashboard";
import { Suspense } from "react";

export const metadata = { title: "Goatvision - Dashboard" };

export default function DashboardRoute() {
    return <Suspense><Dashboard /></Suspense>;
}
