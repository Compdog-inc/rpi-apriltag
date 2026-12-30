"use client";

import { createContext, useContext, useEffect, useState } from "react";

import { useStore } from "zustand";

import {
    createWorkspaceStore,
    type WorkspaceStore,
} from "@/core/state/workspace.store";

import { WebSocketManager } from "@/core/websocket/WebSocketManager";

const WorkspaceStoreContext = createContext<ReturnType<
    typeof createWorkspaceStore
> | null>(null);

export function WorkspaceStoreProvider({
    children,
}: {
    children: React.ReactNode;
}) {
    const [ws] = useState(() => new WebSocketManager());
    const [store] = useState(() => createWorkspaceStore(ws));

    useEffect(() => {
        ws.setStore(store);
        ws.connect();

        return () => {
            ws.disconnect();
        };
    }, [ws, store]);

    return (
        <WorkspaceStoreContext.Provider value={store}>
            {children}
        </WorkspaceStoreContext.Provider>
    );
}

export function useWorkspaceStore<T>(
    selector: (state: WorkspaceStore) => T,
): T {
    const store = useContext(WorkspaceStoreContext);

    if (!store) {
        throw new Error("WorkspaceRuntime provider is missing");
    }

    return useStore(store, selector);
}
