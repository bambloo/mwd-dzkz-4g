import { readFileSync } from "fs";
import { fileURLToPath } from "url";
import { timingSafeEqual } from "crypto";
import mariadb, { type Pool } from "mariadb";
import { Device, DeviceManager, type DeviceRecord } from "./device.ts";
import {
    MobileClient,
    type MobileRequest,
    type MobileRequestHandler,
    type MobileResult,
} from "./mobile-client.ts";
import { MobileServer } from "./mobile-tcp.ts";
import { UserManager, type Session } from "./user-manager.ts";

const success = (data: unknown): MobileResult => ({ ok: true, data });
const failure = (message: string, error = "REQUEST_FAILED"): MobileResult => ({
    ok: false,
    error,
    message,
});

export function resolveTlsPaths(env: NodeJS.ProcessEnv = process.env) {
    return {
        cert: env.TLS_CERT || fileURLToPath(new URL("./development-cert.pem", import.meta.url)),
        key: env.TLS_KEY || fileURLToPath(new URL("./development-key.pem", import.meta.url)),
    };
}

export class MobileService implements MobileRequestHandler {
    private readonly db: Pool;
    private readonly users: UserManager;
    private readonly subscriptions = new Map<MobileClient, string>();
    private readonly manager = DeviceManager.instance;
    private readonly heartbeat: ReturnType<typeof setInterval>;
    private readonly claimCode: string;

    constructor(db: Pool, claimCode: string) {
        this.claimCode = claimCode;
        this.db = db;
        this.users = new UserManager(db);
        this.manager.on("status", this.onStatus);
        this.manager.on("online", this.onConnection);
        this.manager.on("offline", this.onConnection);
        this.manager.on("recordAdded", this.onRecordAdded);
        this.heartbeat = setInterval(() => {
            for (const [client, token] of this.subscriptions) {
                const session = this.users.getSession(token);
                if (!session) {
                    this.subscriptions.delete(client);
                    client.send({ event: "sessionExpired" });
                } else client.send({ event: "ping" });
            }
        }, 15000);
        this.heartbeat.unref();
    }

    init(): Promise<void> {
        return this.users.init().then(() => this.manager.initDatabase(this.db));
    }

    disconnect(client: MobileClient): void {
        this.subscriptions.delete(client);
    }

    close(): void {
        clearInterval(this.heartbeat);
        this.manager.off("status", this.onStatus);
        this.manager.off("online", this.onConnection);
        this.manager.off("offline", this.onConnection);
        this.manager.off("recordAdded", this.onRecordAdded);
        this.manager.releaseDatabase(this.db);
        this.subscriptions.clear();
    }

    private readonly onStatus = (device: Device) => {
        if (this.manager.getDevice(device.device_info.id) === device)
            void this.notify(device);
    };

    private readonly onConnection = (device: Device) => {
        void this.notify(device);
    };

    private readonly onRecordAdded = () => {
        this.notifyAdminListChanged();
    };

    private notify(device: Device): Promise<void> {
        return this.manager
            .findRecord(device.device_info.id)
            .then((record) => {
                if (!record) return;
                for (const [client, token] of this.subscriptions) {
                    const session = this.users.getSession(token);
                    if (session && this.canAccess(session, record)) {
                        client.send({
                            event: "device",
                            device: this.snapshot(record, session),
                        });
                    }
                }
            })
            .catch((error) => {
                console.error("Device notification failed:", error);
            });
    }

    private canAccess(session: Session, record: DeviceRecord): boolean {
        return record.ownerId === session.userId || (session.isAdmin && record.ownerId === null);
    }

    private notifyAdminListChanged(): void {
        for (const [client, token] of this.subscriptions) {
            if (this.users.getSession(token)?.isAdmin)
                client.send({ event: "deviceListChanged" });
        }
    }

    private snapshot(record: DeviceRecord, session: Session) {
        const device = this.manager.getDevice(record.deviceId);
        return {
            deviceId: record.deviceId,
            name: record.name,
            location: record.location,
            canManage: record.ownerId === session.userId,
            online: !!device,
            status: device?.status || null,
        };
    }

    private validDetails(name: unknown, location: unknown): boolean {
        return (
            typeof name === "string" &&
            name.trim().length > 0 &&
            name.length <= 64 &&
            typeof location === "string" &&
            location.length <= 128
        );
    }

    handle(
        client: MobileClient,
        request: MobileRequest,
    ): Promise<MobileResult> {
        return Promise.resolve().then(() => {
            const { command, token } = request;
            const body =
                request.data &&
                typeof request.data === "object" &&
                !Array.isArray(request.data)
                    ? request.data
                    : {};
            if (command === "register") return this.register(body);
            if (command === "login") return this.login(body);

            const session = this.users.getSession(token);
            if (!session) {
                return failure("Login required", "AUTH_REQUIRED");
            }
            switch (command) {
                case "logout":
                    return this.logout(token!);
                case "subscribe":
                    return this.subscribe(client, token!);
                case "userInfo":
                    return this.users.getUsername(session.userId).then((username) =>
                        username ? success({ username }) : failure("Login required", "AUTH_REQUIRED"));
                case "changePassword":
                    return this.users.changePassword(token!, session, body.currentPassword, body.newPassword)
                        .then((result) => {
                            if (result === "invalid") return failure("Invalid password");
                            if (result === "incorrect") return failure("Incorrect current password");
                            return success({ ok: true });
                        });
                case "deviceList":
                    return this.deviceList(session);
                case "deviceAdd":
                    return this.deviceAdd(session, body);
                case "deviceUpdate":
                    return this.deviceUpdate(session, body);
                case "deviceRemove":
                    return this.deviceRemove(session, body);
                case "deviceControl":
                    return this.deviceControl(session, body);
                default:
                    return failure("Unknown command");
            }
        });
    }

    private register(body: any): Promise<MobileResult> {
        return this.users
            .register(body.username, body.password)
            .then((result) => {
                if (result === "invalid") return failure("Invalid credentials");
                if (result === "exists")
                    return failure("Username already exists");
                return success({ ok: true });
            });
    }

    private login(body: any): Promise<MobileResult> {
        return this.users
            .login(body.username, body.password)
            .then((token) =>
                token ? success({ token, isAdmin: this.users.getSession(token)!.isAdmin }) : failure("Invalid credentials"),
            );
    }

    private logout(token: string): MobileResult {
        this.users.logout(token);
        for (const [subscriber, subscribedToken] of this.subscriptions) {
            if (subscribedToken === token) {
                this.subscriptions.delete(subscriber);
                subscriber.send({ event: "sessionExpired" });
            }
        }
        return success({ ok: true });
    }

    private subscribe(client: MobileClient, token: string): MobileResult {
        if (this.subscriptions.has(client))
            return failure("Already subscribed");
        this.subscriptions.set(client, token);
        return success({ ok: true });
    }

    private deviceList(session: Session): Promise<MobileResult> {
        return this.manager
            .listRecords(session.userId, session.isAdmin)
            .then((records) =>
                success(records.map((record) => this.snapshot(record, session))),
            );
    }

    private deviceAdd(session: Session, body: any): Promise<MobileResult> {
        if (session.isAdmin)
            return Promise.resolve(failure("Administrator cannot bind devices", "FORBIDDEN"));
        const { deviceId, name, location, code } = body;
        if (
            typeof deviceId !== "string" ||
            !/^[0-9]{8}$/.test(deviceId) ||
            !this.validDetails(name, location) ||
            typeof code !== "string"
        ) {
            return Promise.resolve(failure("Invalid device information"));
        }
        const expected = Buffer.from(this.claimCode);
        const received = Buffer.from(code);
        if (
            received.length !== expected.length ||
            !timingSafeEqual(received, expected)
        )
            return Promise.resolve(failure("Invalid binding code"));
        const record = {
            deviceId,
            ownerId: session.userId,
            name: name.trim(),
            location: location.trim(),
        };
        return this.manager.addRecord(record).then((added) => {
            if (!added) return failure("Device already bound");
            this.notifyAdminListChanged();
            return success(this.snapshot(record, session));
        });
    }

    private deviceUpdate(session: Session, body: any): Promise<MobileResult> {
        if (
            typeof body.deviceId !== "string" ||
            !/^[0-9]{8}$/.test(body.deviceId)
        )
            return Promise.resolve(failure("Invalid device ID"));
        const { name, location } = body;
        if (!this.validDetails(name, location))
            return Promise.resolve(failure("Invalid device information"));
        return this.manager
            .updateRecord(
                session.userId,
                body.deviceId,
                name.trim(),
                location.trim(),
            )
            .then((updated) =>
                updated ? success({ ok: true }) : failure("Device not found"),
            );
    }

    private deviceRemove(session: Session, body: any): Promise<MobileResult> {
        if (
            typeof body.deviceId !== "string" ||
            !/^[0-9]{8}$/.test(body.deviceId)
        )
            return Promise.resolve(failure("Invalid device ID"));
        return this.manager
            .removeRecord(session.userId, body.deviceId)
            .then((removed) => {
                if (!removed) return failure("Device not found");
                this.notifyAdminListChanged();
                return success({ ok: true });
            });
    }

    private deviceControl(session: Session, body: any): Promise<MobileResult> {
        if (
            typeof body.deviceId !== "string" ||
            !/^[0-9]{8}$/.test(body.deviceId)
        )
            return Promise.resolve(failure("Invalid device ID"));
        return this.manager
            .findRecord(body.deviceId)
            .then((record) => {
                if (!record || !this.canAccess(session, record)) return failure("Device not found");
                const { action, minutes } = body;
                if (action !== "stop" && action !== "start")
                    return failure("Invalid action");
                if (
                    action === "start" &&
                    minutes !== undefined &&
                    (!Number.isInteger(minutes) || minutes < 0 || minutes > 999)
                ) {
                    return failure("Minutes must be between 0 and 999");
                }
                const device = this.manager.getDevice(record.deviceId);
                const sent =
                    device &&
                    (action === "stop"
                        ? device.stopDetect()
                        : minutes
                          ? device.startTimedDetect(minutes)
                          : device.startDetect());
                return sent
                    ? success({ sent: true, confirmed: false })
                    : failure("Device is offline");
            });
    }
}

export function startMobileServer() {
    return Promise.resolve().then(() => {
        const claimCode = process.env.DEVICE_CLAIM_CODE;
        const { cert, key } = resolveTlsPaths();
        if (!claimCode || claimCode.length < 12)
            throw new Error("DEVICE_CLAIM_CODE must be at least 12 characters");
        if (!process.env.TLS_CERT || !process.env.TLS_KEY)
            console.warn("Using shared development TLS credentials; do not use them in production.");
        const port = Number(process.env.MARIADB_PORT || 3306);
        if (!Number.isInteger(port) || port < 1 || port > 65535)
            throw new Error("Invalid MARIADB_PORT");
        const client = mariadb.createPool({
            host: process.env.MARIADB_HOST || "127.0.0.1",
            port,
            user: process.env.MARIADB_USER || "mwd",
            password: process.env.MARIADB_PASSWORD || "mwdhuang",
            database: process.env.MARIADB_DATABASE || "mwd_dzkz",
            connectionLimit: 5,
            foundRows: true,
        });
        return Promise.resolve()
            .then(() => {
                const service = new MobileService(client, claimCode);
                return service
                    .init()
                    .then(() => {
                        const server = new MobileServer(
                            service,
                            {
                                cert: readFileSync(cert),
                                key: readFileSync(key),
                            },
                            () => service.close(),
                        );
                        server.onError((error) =>
                            console.error("Mobile TCP error:", error),
                        );
                        server.listen(19981, "0.0.0.0", () =>
                            console.log(
                                "Mobile TLS listening on tls://0.0.0.0:19981",
                            ),
                        );
                        return { server, client };
                    })
                    .catch((error) => {
                        service.close();
                        throw error;
                    });
            })
            .catch((error) =>
                client.end().then(() => {
                    throw error;
                }),
            );
    });
}
