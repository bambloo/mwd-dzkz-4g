import type { Socket } from "net";
import { StringDecoder } from "string_decoder";

export interface MobileRequest {
    id: number;
    command: string;
    token?: string;
    data?: any;
}

export interface MobileRequestHandler {
    handle(client: MobileClient, request: MobileRequest): Promise<MobileResult>;
    disconnect(client: MobileClient): void;
}

export type MobileResult =
    | { ok: true; data: unknown }
    | { ok: false; error: string; message: string };

export class MobileClient {
    private readonly decoder = new StringDecoder("utf8");
    private readonly socket: Socket;
    private readonly handler: MobileRequestHandler;
    private input = "";
    private closed = false;

    constructor(socket: Socket, handler: MobileRequestHandler) {
        this.socket = socket;
        this.handler = handler;
        socket.on("data", (chunk) => this.receive(chunk));
        socket.on("error", () => {});
        socket.on("close", () => this.cleanup());
    }

    send(message: object): void {
        if (!this.socket.destroyed)
            this.socket.write(JSON.stringify(message) + "\n");
    }

    close(): void {
        this.cleanup();
        this.socket.destroy();
    }

    private cleanup(): void {
        if (this.closed) return;
        this.closed = true;
        this.handler.disconnect(this);
    }

    private receive(chunk: Buffer | string): void {
        this.input +=
            typeof chunk === "string" ? chunk : this.decoder.write(chunk);
        let end: number;
        while ((end = this.input.indexOf("\n")) !== -1) {
            const line = this.input.slice(0, end);
            this.input = this.input.slice(end + 1);
            if (Buffer.byteLength(line) > 8192) {
                this.close();
                return;
            }
            this.dispatch(line);
            if (this.socket.destroyed) return;
        }
        if (Buffer.byteLength(this.input) > 8192) this.close();
    }

    private dispatch(line: string): void {
        let request: MobileRequest;
        try {
            request = JSON.parse(line);
        } catch {
            this.close();
            return;
        }
        if (
            !request ||
            !Number.isSafeInteger(request.id) ||
            request.id < 1 ||
            typeof request.command !== "string" ||
            !/^[a-zA-Z]{1,32}$/.test(request.command) ||
            (request.token !== undefined &&
                (typeof request.token !== "string" ||
                    !/^[0-9a-f]{64}$/.test(request.token)))
        ) {
            this.close();
            return;
        }
        void this.handler.handle(this, request).then(
            (result) => this.send({ id: request.id, ...result }),
            () =>
                this.send({
                    id: request.id,
                    ok: false,
                    error: "INTERNAL_ERROR",
                    message: "Internal error",
                }),
        );
    }
}
