export class LiveLogCursor {
    private generation: string | undefined;
    private cursor = -1;

    reset(generation?: string, cursor = -1) {
        this.generation = generation;
        this.cursor = cursor;
    }

    accept(generation: string, cursor: number) {
        if (this.generation !== generation) this.reset(generation);
        if (cursor <= this.cursor) return false;
        this.cursor = cursor;
        return true;
    }
}
