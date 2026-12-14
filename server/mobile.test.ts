import assert from "node:assert/strict";
import { once, EventEmitter } from "node:events";
import { createConnection, type Socket, type AddressInfo } from "node:net";
import { createInterface } from "node:readline";
import { connect as connectTls, TLSSocket } from "node:tls";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { DeviceManager } from "./device.ts";
import { MobileServer } from "./mobile-tcp.ts";
import type { MobileClient, MobileRequest, MobileRequestHandler } from "./mobile-client.ts";
import { startMobileServer } from "./mobile.ts";

class TestClient extends EventEmitter {
  private readonly socket: Socket;
  private nextId = 0;
  private readonly pending = new Map<number, (message: any) => void>();

  constructor(port: number, ca?: Buffer) {
    super();
    this.socket = ca ? connectTls({ port, host: "127.0.0.1", ca }) : createConnection({ port, host: "127.0.0.1" });
    const lines = createInterface({ input: this.socket });
    lines.on("line", line => {
      const message = JSON.parse(line);
      if (message.id) {
        this.pending.get(message.id)?.(message);
        this.pending.delete(message.id);
      } else this.emit(message.event, message);
    });
  }

  async connected() { await once(this.socket, this.socket instanceof TLSSocket ? "secureConnect" : "connect"); }
  request(command: string, data?: object, token?: string): Promise<any> {
    const id = ++this.nextId;
    const result = new Promise(resolve => this.pending.set(id, resolve));
    this.socket.write(JSON.stringify({ id, command, data, token }) + "\n");
    return result;
  }
  close() { this.socket.destroy(); }
}

test("TCP server handles requests, events and disconnects", async () => {
  let disconnected = 0;
  const handler: MobileRequestHandler = {
    async handle(client: MobileClient, request: MobileRequest) {
      if (request.command === "subscribe") setImmediate(() => client.send({ event: "device", device: { deviceId: "123" } }));
      return { ok: true, data: { command: request.command } };
    },
    disconnect() { disconnected++; },
  };
  const server = new MobileServer(handler);
  await new Promise<void>(resolve => server.listen(0, "127.0.0.1", resolve));
  const connection = new TestClient((server.address() as AddressInfo).port);
  try {
    await connection.connected();
    assert.deepEqual((await connection.request("deviceList")).data, { command: "deviceList" });
    const event = once(connection, "device");
    assert.equal((await connection.request("subscribe")).ok, true);
    assert.equal((await event)[0].device.deviceId, "123");
    const raw = createConnection({ port: (server.address() as AddressInfo).port, host: "127.0.0.1" });
    await once(raw, "connect");
    const response = once(raw, "data");
    raw.write('{"id":7,"command":"device');
    raw.write('List"}\n');
    assert.equal(JSON.parse((await response)[0].toString()).id, 7);
    const closed = once(raw, "close");
    raw.write("invalid json\n");
    await closed;
  } finally {
    connection.close();
    await new Promise<void>((resolve, reject) => server.close(error => error ? reject(error) : resolve()));
  }
  assert.equal(disconnected, 2);
});

test("accounts, device ownership, controls and live events over TLS", { skip: !process.env.MONGODB_URI || !process.env.TLS_CERT || !process.env.TLS_KEY }, async () => {
  process.env.MONGODB_DATABASE = `mwd_test_${Date.now()}`;
  process.env.DEVICE_CLAIM_CODE = "test-binding-code";
  const { server, client } = await startMobileServer();
  if (!server.listening) await new Promise<void>(resolve => server.once("listening", resolve));
  const ca = readFileSync(process.env.TLS_TEST_CA || process.env.TLS_CERT!);
  let connection = new TestClient(19981, ca);
  await connection.connected();
  class FakeSocket extends EventEmitter {
    writable = true;
    destroyed = false;
    messages: string[] = [];
    write(message: string) { this.messages.push(message); return true; }
    destroy() { this.destroyed = true; }
  }
  const socket = new FakeSocket();
  try {
    for (const username of ["alice", "bob"]) {
      assert.equal((await connection.request("register", { username, password: "password123" })).ok, true);
    }
    const alice = (await connection.request("login", { username: "alice", password: "password123" })).data.token;
    const bob = (await connection.request("login", { username: "bob", password: "password123" })).data.token;
    const id = "0123456789abcdef";
    assert.equal((await connection.request("deviceAdd", { deviceId: id, name: "Pump", location: "A", code: "wrong" }, alice)).ok, false);
    assert.equal((await connection.request("deviceAdd", { deviceId: id, name: "Pump", location: "A", code: "test-binding-code" }, alice)).ok, true);
    assert.equal((await connection.request("deviceList", undefined, bob)).data.length, 0);
    assert.equal((await connection.request("deviceControl", { deviceId: id, action: "start" }, bob)).ok, false);
    DeviceManager.instance.onConnection(socket as unknown as Socket);
    socket.emit("data", Buffer.from(`i,${id}#`));
    assert.equal((await connection.request("subscribe", undefined, alice)).ok, true);
    const event = once(connection, "device");
    socket.emit("data", Buffer.from("s,1,190361,65472,6,123#"));
    const payload = (await event)[0].device;
    assert.equal(payload.deviceId, id);
    assert.deepEqual(payload.status, { running: true, voltage: 331, current: 499, error: 6, remainingSeconds: 123 });
    connection.close();
    connection = new TestClient(19981, ca);
    await connection.connected();
    assert.equal((await connection.request("subscribe", undefined, alice)).ok, true);
    const reconnectedEvent = once(connection, "device");
    socket.emit("data", Buffer.from("s,0,190361,65472,0,0#"));
    assert.equal((await reconnectedEvent)[0].device.status.running, false);
    assert.equal((await connection.request("deviceControl", { deviceId: id, action: "start", minutes: 5 }, alice)).ok, true);
    assert.equal((await connection.request("deviceControl", { deviceId: id, action: "stop" }, alice)).ok, true);
    assert.deepEqual(socket.messages, ["d,1,5#", "d,0#"]);
    assert.equal((await connection.request("deviceUpdate", { deviceId: id, name: "Pump 2", location: "B" }, alice)).ok, true);
    assert.equal((await connection.request("deviceList", undefined, alice)).data[0].name, "Pump 2");
    assert.equal((await connection.request("deviceRemove", { deviceId: id }, alice)).ok, true);
    assert.equal((await connection.request("logout", {}, alice)).ok, true);
    assert.equal((await connection.request("deviceList", undefined, alice)).error, "AUTH_REQUIRED");
  } finally {
    connection.close();
    socket.emit("close");
    await new Promise<void>((resolve, reject) => server.close(error => error ? reject(error) : resolve()));
    await client.db(process.env.MONGODB_DATABASE).dropDatabase();
    await client.close();
  }
});