---
title: Frontend architecture
description: Routing, state, components, and change points.
group: Developer guide
order: 2
---

# Frontend architecture

## Routes and workspace

The `(workspace)` layout mounts `DeviceWorkspace` once across tabs. It owns the socket, selected camera, drafts and global radio state. `DashboardRoute`, `MatchingRoute`, `SettingsRoute` and `DocumentationRoute` connect feature components to workspace state.

Documentation uses a catch-all static route and a Markdown registry. Files are rendered with `react-markdown` and `remark-gfm`; `gray-matter` reads frontmatter.

## Protocol and connection

- `use-device-socket.ts` owns reconnect backoff, pending requests and binary MessagePack handling.
- `device-protocol.ts` defines request/response types, runtime validation and telemetry merging.
- `use-log-transfer.ts` fetches newest history first and then older pages; `log-live.ts` rejects duplicate cursors.

## Components

`Dashboard` renders the preview and feature panels. `CameraSettingsPanel` and `DetectionSettingsPanel` own controls. `MatchingPage` handles activation and navigation. `SettingsPage` owns maintenance and backups. `LogViewer` and `LogFilters` implement search and filtering. `PoseViewer3D` owns canvas lifecycle; `PoseViewer3DScene.ts` builds and updates the scene.

## Adding a feature

Update protocol types and validation, implement native handling if needed, wire through `DeviceWorkspace`, then add a feature component and module CSS. Reuse shared controls and avoid duplicating socket or formatting logic.

## State and drafts

`DeviceWorkspace` keeps camera and detection drafts separately from confirmed state. This allows responsive controls without pretending an unacknowledged change succeeded. When changing this behavior, preserve camera selection, reconnect handling and pending request cleanup.

`use-device-socket` rejects invalid messages and resolves pending requests by `requestId`. Archive responses carry binary data; log pages carry cursor and generation information. Do not convert these to HTTP endpoints: the browser control contract is WebSocket-only.

## Rendering and styling

Feature CSS modules are colocated with their components. Shared variables live in `app/globals.css`; use them rather than introducing a second palette. The documentation renderer maps Markdown links to Next.js links so navigation remains client-side, and renders missing screenshot references as labeled placeholders.
