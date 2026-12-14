import { readFileSync } from "fs";
import { randomBytes, scrypt as scryptCallback, timingSafeEqual } from "crypto";
import { promisify } from "util";
import { MongoClient, type Db } from "mongodb";
import { Device, DeviceManager } from "./device.ts";
import { MobileClient, type MobileRequest, type MobileRequestHandler, type MobileResult } from "./mobile-client.ts";
import { MobileServer } from "./mobile-tcp.ts";

const scrypt = promisify(scryptCallback);
const sessionLifetime = 24 * 60 * 60 * 1000;
type Session = { userId: string; expires: number };
const success = (data: unknown): MobileResult => ({ ok: true, data });
const failure = (message: string, error = "REQUEST_FAILED"): MobileResult => ({ ok: false, error, message });
type DeviceRecord = { deviceId: string; ownerId: string; name: string; location: string };

class MobileService implements MobileRequestHandler {
  private readonly users;
  private readonly devices;
  private readonly sessions = new Map<string, Session>();
  private readonly subscriptions = new Map<MobileClient, string>();
  private readonly manager = DeviceManager.instance;
  private readonly heartbeat: ReturnType<typeof setInterval>;
  private readonly claimCode: string;

  constructor(db: Db, claimCode: string) {
    this.claimCode = claimCode;
    this.users = db.collection<{ username: string; salt: string; hash: string }>("users");
    this.devices = db.collection<DeviceRecord>("devices");
    this.manager.on("status", this.onStatus);
    this.manager.on("online", this.onConnection);
    this.manager.on("offline", this.onConnection);
    this.heartbeat = setInterval(() => {
      for (const [client, token] of this.subscriptions) {
        const session = this.sessions.get(token);
        if (!session || session.expires <= Date.now()) {
          this.subscriptions.delete(client);
          if (session) this.sessions.delete(token);
          client.send({ event: "sessionExpired" });
        } else client.send({ event: "ping" });
      }
    }, 15000);
    this.heartbeat.unref();
  }

  async init(): Promise<void> {
    await this.users.createIndex({ username: 1 }, { unique: true });
    await this.devices.createIndex({ deviceId: 1 }, { unique: true });
    await this.devices.createIndex({ ownerId: 1 });
  }

  disconnect(client: MobileClient): void { this.subscriptions.delete(client); }

  close(): void {
    clearInterval(this.heartbeat);
    this.manager.off("status", this.onStatus);
    this.manager.off("online", this.onConnection);
    this.manager.off("offline", this.onConnection);
    this.subscriptions.clear();
  }

  private readonly onStatus = (device: Device) => {
    if (this.manager.getDevice(device.device_info.id) === device) void this.notify(device);
  };

  private readonly onConnection = (device: Device) => { void this.notify(device); };

  private async notify(device: Device): Promise<void> {
    try {
      const record = await this.devices.findOne({ deviceId: device.device_info.id });
      if (!record) return;
      for (const [client, token] of this.subscriptions) {
        const session = this.sessions.get(token);
        if (session && session.expires > Date.now() && session.userId === record.ownerId) {
          client.send({ event: "device", device: this.snapshot(record) });
        }
      }
    } catch (error) { console.error("Device notification failed:", error); }
  }

  private snapshot(record: DeviceRecord) {
    const device = this.manager.getDevice(record.deviceId);
    return { deviceId: record.deviceId, name: record.name, location: record.location, online: !!device, status: device?.status || null };
  }

  private validCredentials(username: unknown, password: unknown): username is string {
    return typeof username === "string" && /^[a-zA-Z0-9_]{3,32}$/.test(username) &&
      typeof password === "string" && password.length >= 8 && password.length <= 128;
  }

  private validDetails(name: unknown, location: unknown): boolean {
    return typeof name === "string" && name.trim().length > 0 && name.length <= 64 &&
      typeof location === "string" && location.length <= 128;
  }

  async handle(client: MobileClient, request: MobileRequest): Promise<MobileResult> {
    const { command, token } = request;
    const body = request.data && typeof request.data === "object" && !Array.isArray(request.data) ? request.data : {};
    if (command === "register") return this.register(body);
    if (command === "login") return this.login(body);

    const session = token && this.sessions.get(token);
    if (!session || session.expires <= Date.now()) {
      if (token) this.sessions.delete(token);
      return failure("Login required", "AUTH_REQUIRED");
    }
    switch (command) {
      case "logout": return this.logout(token!);
      case "subscribe": return this.subscribe(client, token!);
      case "deviceList": return this.deviceList(session);
      case "deviceAdd": return this.deviceAdd(session, body);
      case "deviceUpdate": return this.deviceUpdate(session, body);
      case "deviceRemove": return this.deviceRemove(session, body);
      case "deviceControl": return this.deviceControl(session, body);
      default: return failure("Unknown command");
    }
  }

  private async register(body: any): Promise<MobileResult> {
    const { username, password } = body;
    if (!this.validCredentials(username, password)) return failure("Invalid credentials");
    const salt = randomBytes(16).toString("hex");
    const hash = (await scrypt(password, salt, 64) as Buffer).toString("hex");
    try { await this.users.insertOne({ username, salt, hash }); }
    catch (error: any) {
      if (error.code === 11000) return failure("Username already exists");
      throw error;
    }
    return success({ ok: true });
  }

  private async login(body: any): Promise<MobileResult> {
    const { username, password } = body;
    if (!this.validCredentials(username, password)) return failure("Invalid credentials");
    const user = await this.users.findOne({ username });
    const actual = await scrypt(password, user?.salt || "00000000000000000000000000000000", 64) as Buffer;
    if (!user || !timingSafeEqual(actual, Buffer.from(user.hash, "hex"))) return failure("Invalid credentials");
    const newToken = randomBytes(32).toString("hex");
    this.sessions.set(newToken, { userId: user._id.toHexString(), expires: Date.now() + sessionLifetime });
    return success({ token: newToken });
  }

  private logout(token: string): MobileResult {
    this.sessions.delete(token);
    for (const [subscriber, subscribedToken] of this.subscriptions) {
      if (subscribedToken === token) {
        this.subscriptions.delete(subscriber);
        subscriber.send({ event: "sessionExpired" });
      }
    }
    return success({ ok: true });
  }

  private subscribe(client: MobileClient, token: string): MobileResult {
    if (this.subscriptions.has(client)) return failure("Already subscribed");
    this.subscriptions.set(client, token);
    return success({ ok: true });
  }

  private async deviceList(session: Session): Promise<MobileResult> {
    const records = await this.devices.find({ ownerId: session.userId }).toArray();
    return success(records.map(record => this.snapshot(record)));
  }

  private async deviceAdd(session: Session, body: any): Promise<MobileResult> {
    const { deviceId, name, location, code } = body;
    if (typeof deviceId !== "string" || !/^[0-9a-f]{16}$/i.test(deviceId) || !this.validDetails(name, location) || typeof code !== "string") {
      return failure("Invalid device information");
    }
    const expected = Buffer.from(this.claimCode);
    const received = Buffer.from(code);
    if (received.length !== expected.length || !timingSafeEqual(received, expected)) return failure("Invalid binding code");
    const record = { deviceId: deviceId.toLowerCase(), ownerId: session.userId, name: name.trim(), location: location.trim() };
    try { await this.devices.insertOne(record); }
    catch (error: any) {
      if (error.code === 11000) return failure("Device already bound");
      throw error;
    }
    return success(this.snapshot(record));
  }

  private async deviceUpdate(session: Session, body: any): Promise<MobileResult> {
    if (typeof body.deviceId !== "string" || !/^[0-9a-f]{16}$/.test(body.deviceId)) return failure("Invalid device ID");
    const { name, location } = body;
    if (!this.validDetails(name, location)) return failure("Invalid device information");
    const result = await this.devices.updateOne({ ownerId: session.userId, deviceId: body.deviceId }, { $set: { name: name.trim(), location: location.trim() } });
    return result.matchedCount ? success({ ok: true }) : failure("Device not found");
  }

  private async deviceRemove(session: Session, body: any): Promise<MobileResult> {
    if (typeof body.deviceId !== "string" || !/^[0-9a-f]{16}$/.test(body.deviceId)) return failure("Invalid device ID");
    const result = await this.devices.deleteOne({ ownerId: session.userId, deviceId: body.deviceId });
    return result.deletedCount ? success({ ok: true }) : failure("Device not found");
  }

  private async deviceControl(session: Session, body: any): Promise<MobileResult> {
    if (typeof body.deviceId !== "string" || !/^[0-9a-f]{16}$/.test(body.deviceId)) return failure("Invalid device ID");
    const record = await this.devices.findOne({ ownerId: session.userId, deviceId: body.deviceId });
    if (!record) return failure("Device not found");
    const { action, minutes } = body;
    if (action !== "stop" && action !== "start") return failure("Invalid action");
    if (action === "start" && minutes !== undefined && (!Number.isInteger(minutes) || minutes < 0 || minutes > 999)) {
      return failure("Minutes must be between 0 and 999");
    }
    const device = this.manager.getDevice(record.deviceId);
    const sent = device && (action === "stop" ? device.stopDetect() : minutes ? device.startTimedDetect(minutes) : device.startDetect());
    return sent ? success({ sent: true, confirmed: false }) : failure("Device is offline");
  }
}

export async function startMobileServer() {
  const uri = process.env.MONGODB_URI || "mongodb://127.0.0.1:27017";
  const claimCode = process.env.DEVICE_CLAIM_CODE;
  const cert = process.env.TLS_CERT;
  const key = process.env.TLS_KEY;
  if (!claimCode || claimCode.length < 12) throw new Error("DEVICE_CLAIM_CODE must be at least 12 characters");
  if (!cert || !key) throw new Error("TLS_CERT and TLS_KEY are required for mobile connections");
  const client = new MongoClient(uri);
  try {
    await client.connect();
    const service = new MobileService(client.db(process.env.MONGODB_DATABASE || "mwd_dzkz"), claimCode);
    try {
      await service.init();
      const server = new MobileServer(service, { cert: readFileSync(cert), key: readFileSync(key) }, () => service.close());
      server.onError(error => console.error("Mobile TCP error:", error));
      server.listen(19981, "0.0.0.0", () => console.log("Mobile TLS listening on tls://0.0.0.0:19981"));
      return { server, client };
    } catch (error) { service.close(); throw error; }
  } catch (error) { await client.close(); throw error; }
}