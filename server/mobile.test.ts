import assert from "node:assert/strict";
import { once, EventEmitter } from "node:events";
import { createConnection, type Socket, type AddressInfo } from "node:net";
import { createInterface } from "node:readline";
import { connect as connectTls, createSecureContext, TLSSocket } from "node:tls";
import { fileURLToPath } from "node:url";
import { readFileSync } from "node:fs";
import { randomBytes } from "node:crypto";
import { test } from "node:test";
import type { Pool } from "mariadb";
import { DeviceManager } from "./device.ts";
import { MobileServer } from "./mobile-tcp.ts";
import type {
    MobileClient,
    MobileRequest,
    MobileRequestHandler,
} from "./mobile-client.ts";
import { MobileService, resolveTlsPaths, startMobileServer } from "./mobile.ts";

test("TLS paths default independently and allow environment overrides", () => {
    const defaultCert = fileURLToPath(new URL("./development-cert.pem", import.meta.url));
    const defaultKey = fileURLToPath(new URL("./development-key.pem", import.meta.url));
    assert.deepEqual(resolveTlsPaths({}), { cert: defaultCert, key: defaultKey });
    assert.deepEqual(resolveTlsPaths({ TLS_CERT: "custom-cert" }), { cert: "custom-cert", key: defaultKey });
    assert.deepEqual(resolveTlsPaths({ TLS_KEY: "custom-key" }), { cert: defaultCert, key: "custom-key" });
    assert.deepEqual(resolveTlsPaths({ TLS_CERT: "custom-cert", TLS_KEY: "custom-key" }), { cert: "custom-cert", key: "custom-key" });
    assert.doesNotThrow(() => createSecureContext({ cert: readFileSync(defaultCert), key: readFileSync(defaultKey) }));
});

test("user information and password commands require authentication", async () => {
    let user: { id: string; username: string; salt: string; hash: string } | undefined;
    const db = {
        async query(sql: string, values: string[]) {
            if (sql.startsWith("INSERT")) {
                const [id, username, salt, hash] = values;
                user = { id, username, salt, hash };
                return {};
            }
            if (sql.includes("WHERE username")) return user?.username === values[0] ? [user] : [];
            if (sql.startsWith("SELECT")) return user?.id === values[0] ? [user] : [];
            if (sql.startsWith("UPDATE")) {
                const [salt, hash, id, oldSalt, oldHash] = values;
                if (!user || user.id !== id || user.salt !== oldSalt || user.hash !== oldHash)
                    return { affectedRows: 0 };
                user.salt = salt;
                user.hash = hash;
                return { affectedRows: 1 };
            }
            throw new Error(`Unexpected query: ${sql}`);
        },
    };
    const service = new MobileService(db as unknown as Pool, "test-binding-code");
    const client = {} as MobileClient;
    const call = (command: string, data?: object, token?: string) =>
        service.handle(client, { id: 1, command, data, token });
    try {
        assert.deepEqual(await call("userInfo"), { ok: false, error: "AUTH_REQUIRED", message: "Login required" });
        assert.equal((await call("register", { username: "alice", password: "password123" })).ok, true);
        const login = await call("login", { username: "alice", password: "password123" });
        assert.equal(login.ok, true);
        if (!login.ok) throw new Error("Login failed");
        const token = (login.data as { token: string }).token;
        assert.deepEqual(await call("userInfo", undefined, token), { ok: true, data: { username: "alice" } });
        assert.deepEqual(await call("changePassword", { currentPassword: "wrongpass", newPassword: "newpassword" }, token),
            { ok: false, error: "REQUEST_FAILED", message: "Incorrect current password" });
        assert.deepEqual(await call("changePassword", { currentPassword: "password123", newPassword: "short" }, token),
            { ok: false, error: "REQUEST_FAILED", message: "Invalid password" });
        assert.equal((await call("changePassword", { currentPassword: "password123", newPassword: "newpassword" }, token)).ok, true);
        assert.equal((await call("login", { username: "alice", password: "password123" })).ok, false);
        assert.equal((await call("login", { username: "alice", password: "newpassword" })).ok, true);
    } finally {
        service.close();
    }
});

class TestClient extends EventEmitter {
    private readonly socket: Socket;
    private nextId = 0;
    private readonly pending = new Map<number, (message: any) => void>();

    constructor(port: number, ca?: Buffer) {
        super();
        this.socket = ca
            ? connectTls({ port, host: "127.0.0.1", ca })
            : createConnection({ port, host: "127.0.0.1" });
        const lines = createInterface({ input: this.socket });
        lines.on("line", (line) => {
            const message = JSON.parse(line);
            if (message.id) {
                this.pending.get(message.id)?.(message);
                this.pending.delete(message.id);
            } else this.emit(message.event, message);
        });
    }

    connected(): Promise<void> {
        return once(
            this.socket,
            this.socket instanceof TLSSocket ? "secureConnect" : "connect",
        ).then(() => undefined);
    }
    request(command: string, data?: object, token?: string): Promise<any> {
        const id = ++this.nextId;
        const result = new Promise((resolve) => this.pending.set(id, resolve));
        this.socket.write(JSON.stringify({ id, command, data, token }) + "\n");
        return result;
    }
    close() {
        this.socket.destroy();
    }
}

test("TCP server handles requests, events and disconnects", () => {
    let disconnected = 0;
    const handler: MobileRequestHandler = {
        handle(client: MobileClient, request: MobileRequest) {
            if (request.command === "subscribe")
                setImmediate(() =>
                    client.send({
                        event: "device",
                        device: { deviceId: "123" },
                    }),
                );
            return Promise.resolve({
                ok: true as const,
                data: { command: request.command },
            });
        },
        disconnect() {
            disconnected++;
        },
    };
    const server = new MobileServer(handler);
    let connection: TestClient;
    let raw: Socket;
    return new Promise<void>((resolve) =>
        server.listen(0, "127.0.0.1", resolve),
    ).then(() => {
        connection = new TestClient((server.address() as AddressInfo).port);
        return connection
            .connected()
            .then(() => connection.request("deviceList"))
            .then((result) => {
                assert.deepEqual(result.data, { command: "deviceList" });
                const event = once(connection, "device");
                return connection.request("subscribe").then((response) => {
                    assert.equal(response.ok, true);
                    return event;
                });
            })
            .then((event) => {
                assert.equal(event[0].device.deviceId, "123");
                raw = createConnection({
                    port: (server.address() as AddressInfo).port,
                    host: "127.0.0.1",
                });
                return once(raw, "connect");
            })
            .then(() => {
                const response = once(raw, "data");
                raw.write('{"id":7,"command":"device');
                raw.write('List"}\n');
                return response;
            })
            .then((response) => {
                assert.equal(JSON.parse(response[0].toString()).id, 7);
                const closed = once(raw, "close");
                raw.write("invalid json\n");
                return closed;
            })
            .finally(() => {
                connection.close();
                if (raw) raw.destroy();
                return new Promise<void>((resolve, reject) =>
                    server.close((error) =>
                        error ? reject(error) : resolve(),
                    ),
                );
            })
            .then(() => {
                assert.equal(disconnected, 2);
            });
    });
});

test(
    "accounts, device ownership, controls and live events over TLS",
    {
        skip:
            !process.env.MARIADB_TEST_DATABASE ||
            !process.env.TLS_CERT ||
            !process.env.TLS_KEY,
    },
    () => {
        process.env.MARIADB_DATABASE = process.env.MARIADB_TEST_DATABASE;
        process.env.DEVICE_CLAIM_CODE = "test-binding-code";
        class FakeSocket extends EventEmitter {
            writable = true;
            destroyed = false;
            messages: string[] = [];
            write(message: string) {
                this.messages.push(message);
                return true;
            }
            destroy() {
                this.destroyed = true;
            }
        }
        const socket = new FakeSocket();
        const suffix = randomBytes(6).toString("hex");
        const usernames = [`alice_${suffix}`, `bob_${suffix}`];
        const createdUsers: string[] = [];
        return startMobileServer().then(({ server, client }) => {
            let connection: TestClient;
            let alice: string;
            let bob: string;
            let id: string;
            const ready = server.listening
                ? Promise.resolve()
                : new Promise<void>((resolve) =>
                      server.once("listening", resolve),
                  );
            return ready
                .then(() => DeviceManager.instance.allocateDeviceId())
                .then((allocatedId) => {
                    id = allocatedId;
                    const ca = readFileSync(
                        process.env.TLS_TEST_CA || process.env.TLS_CERT!,
                    );
                    connection = new TestClient(19981, ca);
                    return connection
                        .connected()
                        .then(() =>
                            usernames.reduce(
                                (chain, username) =>
                                    chain.then(() =>
                                        connection
                                            .request("register", {
                                                username,
                                                password: "password123",
                                            })
                                            .then((result) => {
                                                assert.equal(result.ok, true);
                                                createdUsers.push(username);
                                            }),
                                    ),
                                Promise.resolve(),
                            ),
                        )
                        .then(() =>
                            connection.request("register", {
                                username: usernames[0],
                                password: "password123",
                            }),
                        )
                        .then((result) => assert.equal(result.ok, false))
                        .then(() =>
                            connection.request("login", {
                                username: usernames[0],
                                password: "incorrect",
                            }),
                        )
                        .then((result) => assert.equal(result.ok, false))
                        .then(() =>
                            connection.request("login", {
                                username: usernames[0],
                                password: "password123",
                            }),
                        )
                        .then((result) => {
                            alice = result.data.token;
                        })
                        .then(() =>
                            connection.request("login", {
                                username: usernames[1],
                                password: "password123",
                            }),
                        )
                        .then((result) => {
                            bob = result.data.token;
                        })
                        .then(() => connection.request("userInfo"))
                        .then((result) => assert.equal(result.error, "AUTH_REQUIRED"))
                        .then(() => connection.request("userInfo", undefined, alice))
                        .then((result) => assert.equal(result.data.username, usernames[0]))
                        .then(() => connection.request("changePassword", {
                            currentPassword: "wrongpass", newPassword: "newpassword123",
                        }, alice))
                        .then((result) => assert.equal(result.message, "Incorrect current password"))
                        .then(() => connection.request("changePassword", {
                            currentPassword: "password123", newPassword: "newpassword123",
                        }, alice))
                        .then((result) => assert.equal(result.ok, true))
                        .then(() => connection.request("login", {
                            username: usernames[0], password: "password123",
                        }))
                        .then((result) => assert.equal(result.ok, false))
                        .then(() => connection.request("login", {
                            username: usernames[0], password: "newpassword123",
                        }))
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request(
                                "deviceAdd",
                                {
                                    deviceId: id,
                                    name: "Pump",
                                    location: "A",
                                    code: "wrong",
                                },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, false))
                        .then(() =>
                            connection.request(
                                "deviceAdd",
                                {
                                    deviceId: id,
                                    name: "Pump",
                                    location: "A",
                                    code: "test-binding-code",
                                },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request("deviceList", undefined, bob),
                        )
                        .then((result) => assert.equal(result.data.length, 0))
                        .then(() =>
                            connection.request(
                                "deviceControl",
                                { deviceId: id, action: "start" },
                                bob,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, false))
                        .then(() => {
                            DeviceManager.instance.onConnection(
                                socket as unknown as Socket,
                            );
                            socket.emit("data", Buffer.from(`i,${id}#`));
                            return connection.request(
                                "subscribe",
                                undefined,
                                alice,
                            );
                        })
                        .then((result) => {
                            assert.equal(result.ok, true);
                            const event = once(connection, "device");
                            socket.emit(
                                "data",
                                Buffer.from("s,1,190361,65472,6,123#"),
                            );
                            return event;
                        })
                        .then((event) => {
                            assert.equal(event[0].device.deviceId, id);
                            assert.deepEqual(event[0].device.status, {
                                running: true,
                                voltage: 331,
                                current: 499,
                                error: 6,
                                remainingSeconds: 123,
                            });
                            connection.close();
                            connection = new TestClient(19981, ca);
                            return connection.connected();
                        })
                        .then(() =>
                            connection.request("subscribe", undefined, alice),
                        )
                        .then((result) => {
                            assert.equal(result.ok, true);
                            const event = once(connection, "device");
                            socket.emit(
                                "data",
                                Buffer.from("s,0,190361,65472,0,0#"),
                            );
                            return event;
                        })
                        .then((event) =>
                            assert.equal(event[0].device.status.running, false),
                        )
                        .then(() =>
                            connection.request(
                                "deviceControl",
                                { deviceId: id, action: "start", minutes: 5 },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request(
                                "deviceControl",
                                { deviceId: id, action: "stop" },
                                alice,
                            ),
                        )
                        .then((result) => {
                            assert.equal(result.ok, true);
                            assert.deepEqual(socket.messages, [
                                "d,1,5#",
                                "d,0#",
                            ]);
                        })
                        .then(() =>
                            connection.request(
                                "deviceUpdate",
                                { deviceId: id, name: "Pump 2", location: "B" },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request(
                                "deviceUpdate",
                                { deviceId: id, name: "Pump 2", location: "B" },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request("deviceList", undefined, alice),
                        )
                        .then((result) =>
                            assert.equal(result.data[0].name, "Pump 2"),
                        )
                        .then(() =>
                            connection.request(
                                "deviceRemove",
                                { deviceId: id },
                                alice,
                            ),
                        )
                        .then((result) => assert.equal(result.ok, true))
                        .then(() => connection.request("logout", {}, alice))
                        .then((result) => assert.equal(result.ok, true))
                        .then(() =>
                            connection.request("deviceList", undefined, alice),
                        )
                        .then((result) =>
                            assert.equal(result.error, "AUTH_REQUIRED"),
                        );
                })
                .finally(() => {
                    if (connection) connection.close();
                    socket.emit("close");
                    return new Promise<void>((resolve, reject) =>
                        server.close((error) =>
                            error ? reject(error) : resolve(),
                        ),
                    )
                        .then(() =>
                            id ? client.query("DELETE FROM devices WHERE deviceId = ?", [id]) : undefined,
                        )
                        .then(() =>
                            createdUsers.reduce(
                                (chain, username) =>
                                    chain.then(() =>
                                        client
                                            .query(
                                                "DELETE FROM devices WHERE ownerId IN (SELECT id FROM users WHERE username = ?)",
                                                [username],
                                            )
                                            .then(() =>
                                                client.query(
                                                    "DELETE FROM users WHERE username = ?",
                                                    [username],
                                                ),
                                            )
                                            .then(() => undefined),
                                    ),
                                Promise.resolve(),
                            ),
                        )
                        .finally(() => client.end());
                });
        });
    },
);
