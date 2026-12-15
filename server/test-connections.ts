export function testConnections(query: (sql: string, values: string[]) => Promise<unknown>) {
    let tail = Promise.resolve();
    return async () => {
        let unlock: (() => void) | undefined;
        return {
            async beginTransaction() {
                const previous = tail;
                tail = new Promise<void>((resolve) => { unlock = resolve; });
                await previous;
            },
            query,
            async commit() { unlock?.(); },
            async rollback() { unlock?.(); },
            release() {},
        };
    };
}
