import { decodeMulti } from "@msgpack/msgpack";
import { gunzipSync, strFromU8, unzipSync } from "fflate";
import type { Tag3d, FieldLayout } from "@/core/state/slices/globalSettings.slice";
import type { RobotPoseEstimate, TagDetection } from "@/core/state/slices/camera.slice";
import type { Pose3d } from "@/shared/utils/geometry";

export interface ReplayFrame {
    frameIndex?: number;
    time?: number;
    camera?: {
        id?: string;
        name?: string;
        displayName?: string;
        robotToCamera?: Pose3d | null;
        currentWidth?: number | null;
        currentHeight?: number | null;
        currentFramerate?: number | null;
        currentLatency?: number | null;
        targets?: TagDetection[];
        detectionSettings?: { enablePoseEstimation?: boolean };
    };
    device?: Record<string, unknown>;
    robotPose?: RobotPoseEstimate | null;
    fieldLayout?: FieldLayout | null;
    targets?: TagDetection[];
    rawRobotPose?: Pose3d | null;
}

export interface ReplayCamera {
    id: string;
    name: string;
    frames: ReplayFrame[];
    images: Uint8Array[];
}

export interface ReplayArchive {
    cameras: ReplayCamera[];
    logs: string;
}

const decoder = new TextDecoder();

export function extractAviFrames(bytes: Uint8Array): Uint8Array[] {
    const frames: Uint8Array[] = [];
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const text = (offset: number, length: number) => decoder.decode(bytes.subarray(offset, offset + length));
    if (bytes.length < 12 || text(0, 4) !== "RIFF" || text(8, 4) !== "AVI ") return frames;
    const limit = Math.min(bytes.length, view.getUint32(4, true) + 8);
    const visit = (start: number, end: number) => {
        let offset = start;
        while (offset + 8 <= end) {
            const id = text(offset, 4);
            const size = view.getUint32(offset + 4, true);
            const data = offset + 8;
            if (data > end || size > end - data) break;
            if (id === "LIST" && size >= 4) {
                if (text(data, 4) === "movi") visit(data + 4, data + size);
            } else if (/^\d{2}(db|dc)$/i.test(id)) {
                const chunk = bytes.subarray(data, data + size);
                const jpeg = jpegBytes(chunk);
                if (jpeg) frames.push(jpeg);
            }
            offset = data + size + (size % 2);
        }
    };
    visit(12, limit);
    return frames;
}

export function jpegBytes(chunk: Uint8Array): Uint8Array | null {
    if (chunk.length < 4) return null;
    if (chunk[0] === 0xff && chunk[1] === 0xd8) {
        const end = chunk.length >= 2 && chunk[chunk.length - 2] === 0xff && chunk[chunk.length - 1] === 0xd9;
        if (end) return chunk;
        for (let i = chunk.length - 2; i >= 2; i--) {
            if (chunk[i] === 0xff && chunk[i + 1] === 0xd9) return chunk.subarray(0, i + 2);
        }
        return chunk;
    }
    return null;
}

function object(value: unknown): Record<string, unknown> {
    return value !== null && typeof value === "object" ? value as Record<string, unknown> : {};
}

function number(value: unknown): number | undefined {
    return typeof value === "number" && Number.isFinite(value) ? value : undefined;
}

function pose(value: unknown): Pose3d | undefined {
    const item = object(value);
    if (["x", "y", "z", "roll", "pitch", "yaw"].every((key) => typeof item[key] === "number")) return item as unknown as Pose3d;
    return undefined;
}

function target(value: unknown): TagDetection | undefined {
    const item = object(value);
    if (typeof item.id !== "number") return undefined;
    const tag = object(item.tag3d);
    const tagPose = pose(tag.pose);
    return {
        id: item.id,
        yaw: number(item.yaw) ?? 0,
        pitch: number(item.pitch) ?? 0,
        area: number(item.area) ?? 0,
        ambiguity: number(item.ambiguity),
        tag3d: tagPose ? { id: number(tag.id) ?? item.id, discriminator: number(tag.discriminator) ?? 0, pose: tagPose } : undefined,
    };
}

function field(value: unknown): FieldLayout | undefined {
    const item = object(value);
    if (!Array.isArray(item.tags)) return undefined;
    const tags: Tag3d[] = [];
    for (const value of item.tags) {
        const tag = object(value);
        const tagPose = pose(tag.pose);
        if (typeof tag.id === "number" && tagPose) tags.push({ id: tag.id, discriminator: number(tag.discriminator) ?? 0, pose: tagPose });
    }
    return { name: typeof item.name === "string" ? item.name : "", tags, tagSizeMeters: number(item.tagSizeMeters) ?? 0 };
}

function frame(value: unknown): ReplayFrame | undefined {
    if (!value || typeof value !== "object") return undefined;
    const item = object(value);
    const camera = object(item.camera);
    const robot = object(item.robotPose);
    const robotTransform = pose(robot.pose);
    const detection = object(camera.detectionSettings);
    return {
        frameIndex: number(item.frameIndex),
        time: number(item.time),
        camera: {
            id: typeof camera.id === "string" ? camera.id : undefined,
            name: typeof camera.name === "string" ? camera.name : undefined,
            displayName: typeof camera.displayName === "string" ? camera.displayName : undefined,
            robotToCamera: pose(camera.robotToCamera),
            currentWidth: number(camera.currentWidth),
            currentHeight: number(camera.currentHeight),
            currentFramerate: number(camera.currentFramerate),
            currentLatency: number(camera.currentLatency),
            detectionSettings: { enablePoseEstimation: detection.enablePoseEstimation === true },
            targets: Array.isArray(camera.targets) ? camera.targets.flatMap((value) => {
                const tag = target(value);
                return tag ? [tag] : [];
            }) : undefined,
        },
        device: object(item.device),
        robotPose: robotTransform ? {
            pose: robotTransform,
            usedTags: Array.isArray(robot.usedTags) ? robot.usedTags.flatMap((value) => {
                const tag = object(value);
                return typeof tag.id === "number" ? [{ id: tag.id, discriminator: number(tag.discriminator) ?? 0 }] : [];
            }) : [],
        } : undefined,
        fieldLayout: field(item.fieldLayout),
        targets: Array.isArray(item.targets) ? item.targets.flatMap((value) => {
            const tag = target(value);
            return tag ? [tag] : [];
        }) : undefined,
        rawRobotPose: pose(item.rawRobotPose),
    };
}

export function parseReplayArchive(bytes: Uint8Array): ReplayArchive {
    const files = unzipSync(bytes);
    const cameras = new Map<string, ReplayCamera>();
    let logs = "";
    const entries = Object.entries(files).filter(([name]) => !name.endsWith("/"));
    for (const [path, data] of entries) {
        const name = path.split("/").pop() ?? path;
        if (name === "goatvision.log.gz" || name === "goatvision.log") {
            logs = strFromU8(name.endsWith(".gz") ? gunzipSync(data) : data);
            continue;
        }
        if (!name.endsWith(".avi") && !name.endsWith(".msgpackl")) continue;
        const id = name.slice(0, name.lastIndexOf("."));
        let camera = cameras.get(id);
        if (!camera) {
            camera = { id, name: id, frames: [], images: [] };
            cameras.set(id, camera);
        }
        if (name.endsWith(".avi")) {
            camera.images = extractAviFrames(data);
        } else {
            for (const value of decodeMulti(data)) {
                const parsed = frame(value);
                if (parsed) camera.frames.push(parsed);
            }
        }
    }
    for (const camera of cameras.values()) {
        const first = camera.frames[0]?.camera;
        camera.name = first?.displayName || first?.name || camera.id;
        camera.frames.sort((left, right) => (left.frameIndex ?? 0) - (right.frameIndex ?? 0));
    }
    return { cameras: Array.from(cameras.values()), logs };
}

export async function importReplayFile(file: Pick<File, "name" | "arrayBuffer">): Promise<ReplayArchive> {
    if (!file.name.toLowerCase().endsWith(".replay")) throw new Error("Choose a .replay file.");
    const archive = parseReplayArchive(new Uint8Array(await file.arrayBuffer()));
    if (!archive.cameras.length) throw new Error("No camera recordings found in this replay.");
    return archive;
}

export function replayTargets(frame?: ReplayFrame): TagDetection[] {
    return frame?.targets ?? frame?.camera?.targets ?? [];
}

export function replayTag3d(frame?: ReplayFrame): Tag3d[] {
    return replayTargets(frame).flatMap((target) => target.tag3d ? [target.tag3d] : []);
}

export function replayFrameAt(camera: ReplayCamera, index: number): ReplayFrame | undefined {
    return camera.frames[index];
}

export function replayImageAt(camera: ReplayCamera, index: number): Uint8Array | undefined {
    const frameIndex = camera.frames[index]?.frameIndex;
    const imageIndex = frameIndex !== undefined ? frameIndex - (camera.frames[0]?.frameIndex ?? 0) : index;
    return camera.images[imageIndex];
}

export function replayDuration(camera: ReplayCamera): number {
    const first = camera.frames[0]?.time;
    const last = camera.frames[camera.frames.length - 1]?.time;
    return first !== undefined && last !== undefined ? Math.max(0, last - first) : 0;
}

export interface ReplayTimeline {
    values: number[];
    timed: boolean;
}

export function replayTimeline(cameras: ReplayCamera[]): ReplayTimeline {
    const times = new Set<number>();
    let maxFrames = 0;
    for (const camera of cameras) {
        maxFrames = Math.max(maxFrames, camera.frames.length, camera.images.length);
        for (const frame of camera.frames) if (frame.time !== undefined) times.add(frame.time);
    }
    return times.size
        ? { values: Array.from(times).sort((a, b) => a - b), timed: true }
        : { values: Array.from({ length: maxFrames }, (_, index) => index), timed: false };
}

export function replayFrameIndexAt(camera: ReplayCamera | undefined, timeline: ReplayTimeline, index: number): number {
    if (!camera || index < 0) return -1;
    if (!timeline.timed || camera.frames.length === 0 || camera.frames[0].time === undefined) {
        return index < Math.max(camera?.frames.length ?? 0, camera?.images.length ?? 0) ? index : -1;
    }
    const time = timeline.values[index];
    if (time === undefined) return -1;
    let low = 0, high = camera.frames.length - 1, result = -1;
    while (low <= high) {
        const middle = Math.floor((low + high) / 2);
        const frameTime = camera.frames[middle].time;
        if (frameTime !== undefined && frameTime <= time) {
            result = middle;
            low = middle + 1;
        } else high = middle - 1;
    }
    return result;
}

const cameraColors = ["#f97316", "#38bdf8", "#a78bfa", "#34d399", "#f472b6", "#facc15", "#22d3ee", "#fb7185", "#84cc16", "#c084fc", "#60a5fa", "#fbbf24"];

export function replayCameraColors(cameras: ReplayCamera[]): Record<string, string> {
    const colors: Record<string, string> = {};
    const used = new Set<string>();
    for (const camera of [...cameras].sort((left, right) => left.id.localeCompare(right.id))) {
        let hash = 0;
        for (const char of camera.id) hash = (hash * 31 + char.charCodeAt(0)) >>> 0;
        let index = hash % cameraColors.length;
        for (let attempt = 0; attempt < cameraColors.length && used.has(cameraColors[index]); attempt++) index = (index + 1) % cameraColors.length;
        const hue = (hash + used.size * 137) % 360;
        const color = used.has(cameraColors[index]) ? `#${[0, 8, 4].map((n) => {
            const k = (n + hue / 30) % 12;
            return Math.round((0.65 - 0.75 * Math.min(0.65, 0.35) * Math.max(-1, Math.min(k - 3, 9 - k, 1))) * 255).toString(16).padStart(2, "0");
        }).join("")}` : cameraColors[index];
        colors[camera.id] = color;
        used.add(color);
    }
    return colors;
}
