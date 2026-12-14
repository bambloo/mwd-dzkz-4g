import { createServer, type Server, type Socket } from "net";
import { createServer as createTlsServer, type TlsOptions } from "tls";
import { MobileClient, type MobileRequestHandler } from "./mobile-client.ts";

export class MobileServer {
    private readonly server: Server;
    private readonly clients = new Set<MobileClient>();

    constructor(
        handler: MobileRequestHandler,
        tlsOptions?: TlsOptions,
        onClose?: () => void,
    ) {
        const accept = (socket: Socket) => {
            const client = new MobileClient(socket, handler);
            this.clients.add(client);
            socket.once("close", () => this.clients.delete(client));
        };
        this.server = tlsOptions
            ? createTlsServer(tlsOptions, accept)
            : createServer(accept);
        if (onClose) this.server.once("close", onClose);
    }

    get listening(): boolean {
        return this.server.listening;
    }

    address() {
        return this.server.address();
    }

    once(event: "listening", callback: () => void): void {
        this.server.once(event, callback);
    }

    listen(port: number, host: string, callback?: () => void): void {
        this.server.listen(port, host, callback);
    }

    onError(callback: (error: Error) => void): void {
        this.server.on("error", callback);
    }

    close(callback?: (error?: Error) => void): void {
        for (const client of this.clients) client.close();
        this.server.close(callback);
    }
}
