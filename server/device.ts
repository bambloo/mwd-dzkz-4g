import { Socket } from "net";
import { randomInt, timingSafeEqual } from "crypto";
import { EventEmitter } from "events";
import type { Pool } from "mariadb";

export type DeviceRecord = {
    deviceId: string;
    ownerId: string | null;
    name: string;
    location: string;
    pairingCode: string;
};

const newPairingCode = () => randomInt(10_000).toString().padStart(4, "0");

interface DeviceInfo {
    id: string;
}

export class Device {
    socket?: Socket;
    private input: Buffer = Buffer.alloc(0);
    private command: string = "";
    private heartbeatTimer?: ReturnType<typeof setTimeout>;
    private allocatingId = false;
    public status?: {
        running: boolean;
        voltage: number;
        current: number;
        error: number;
        remainingSeconds: number;
    };

    public device_info: DeviceInfo = {
        id: "unknown",
    };

    constructor(socket: Socket) {
        this.socket = socket;
        socket.write = new Proxy(socket.write, {
            apply(target, thisArg, args) {
                console.log("socket write:", args[0]?.toString());
                return Reflect.apply(target, thisArg, args);
            },
        });
        socket.on("data", (data: Buffer) => {
            this.command += data.toString();
            this.handle_command();
        });
        socket.on("close", () => {
            if (this.heartbeatTimer) {
                clearTimeout(this.heartbeatTimer);
                this.heartbeatTimer = undefined;
            }
            DeviceManager.instance.onDisconnect(this);
        });
        this.resetHeartbeatTimeout();
    }

    handle_command() {
        while (this.command.indexOf("#") >= 0) {
            const c = this.command.slice(0, this.command.indexOf("#"));
            this.command = this.command.slice(this.command.indexOf("#") + 1);

            console.log(c);
            const spl = c.split(",");
            switch (spl[0]) {
                case "i":
                    this.i(spl[1]);
                    break;
                case "b":
                    this.b();
                    break;
                case "s":
                    this.s(spl[1], spl[2], spl[3], spl[4], spl[5]);
                    break;
            }
        }
    }

    i(id: string) {
        if (id == "unknown") {
            if (/^[0-9]{8}$/.test(this.device_info.id)) {
                this.socket?.write(`i,${this.device_info.id}#`);
            } else if (!this.allocatingId) {
                this.allocatingId = true;
                void DeviceManager.instance.allocateDeviceId()
                    .then((newId) => {
                        if (this.socket && !this.socket.destroyed && this.socket.writable) {
                            this.device_info.id = newId;
                            this.socket.write(`i,${newId}#`);
                        }
                    })
                    .catch((error) => {
                        console.error("Device ID allocation failed:", error);
                        this.socket?.destroy();
                    })
                    .finally(() => {
                        this.allocatingId = false;
                    });
            }
        } else if (typeof id === "string" && /^[0-9]{8}$/.test(id)) {
            if (this.device_info.id !== "unknown" && this.device_info.id !== id) {
                console.error("Device reported a different ID:", id);
                this.socket?.destroy();
                return;
            }
            this.device_info.id = id;
            DeviceManager.instance.registerDevice(this);
        } else {
            console.error("Invalid device ID:", id);
            this.socket?.destroy();
        }
    }

    b() {
        this.resetHeartbeatTimeout();
    }

    s(
        status: string,
        volVariance: string,
        curVariance: string,
        error: string,
        remainingSeconds: string,
    ) {
        this.resetHeartbeatTimeout();
        const vol = Math.floor(
            (Math.floor(Math.sqrt(Number(volVariance) * 100)) * 1554) / 20470,
        );
        const cur = Math.floor(
            (Math.floor(Math.sqrt(Number(curVariance) * 100)) * 400) / 2047,
        );
        this.status = {
            running: status === "1",
            voltage: vol,
            current: cur,
            error: Number(error),
            remainingSeconds: Number(remainingSeconds),
        };
        DeviceManager.instance.emit("status", this);
        console.log(
            `status: ${status}, vol: ${vol}, cur: ${cur}, error: ${error}, remainingSeconds: ${remainingSeconds}`,
        );
    }

    private sendDetectCommand(command: string): boolean {
        if (!this.socket || this.socket.destroyed || !this.socket.writable) {
            return false;
        }
        this.socket.write(command);
        return true;
    }

    startDetect(): boolean {
        return this.sendDetectCommand("d,1,0#");
    }

    stopDetect(): boolean {
        return this.sendDetectCommand("d,0#");
    }

    startTimedDetect(minutes: number): boolean {
        if (!Number.isInteger(minutes) || minutes < 1 || minutes > 999) {
            throw new RangeError("minutes must be an integer from 1 to 999");
        }
        return this.sendDetectCommand(`d,1,${minutes}#`);
    }

    private resetHeartbeatTimeout() {
        if (this.heartbeatTimer) {
            this.heartbeatTimer.refresh();
        } else {
            this.heartbeatTimer = setTimeout(
                () => {
                    console.log(`heartbeat timeout: ${this.device_info.id}`);
                    this.socket?.destroy();

                    clearTimeout(this.heartbeatTimer);
                    this.heartbeatTimer = undefined;
                },
                30 * 1000,
            );
        }
    }
}

export class DeviceManager extends EventEmitter {
    private device_map: Map<string, Device> = new Map();
    private unregistered_devices: Set<Device> = new Set();
    private database?: Pool;
    public static instance = new DeviceManager();

    public onConnection(socket: Socket) {
        const device = new Device(socket);
        this.unregistered_devices.add(device);
    }

    public onDisconnect(device: Device) {
        this.unregistered_devices.delete(device);
        if (this.device_map.get(device.device_info.id) === device) {
            this.device_map.delete(device.device_info.id);
            this.emit("offline", device);
        }
    }

    private constructor() {
        super();
    }

    initDatabase(database: Pool): Promise<void> {
        return Promise.resolve()
            .then(() =>
                database.query(`CREATE TABLE IF NOT EXISTS devices (
          deviceId CHAR(8) CHARACTER SET ascii COLLATE ascii_bin NOT NULL PRIMARY KEY,
          ownerId CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NULL,
          name VARCHAR(64) NOT NULL,
          location VARCHAR(128) NOT NULL,
          pairingCode CHAR(4) CHARACTER SET ascii COLLATE ascii_bin NULL,
          pairingFailures INT UNSIGNED NOT NULL DEFAULT 0,
          pairingLockedUntil DATETIME(3) NULL,
          INDEX devices_owner_idx (ownerId),
          CONSTRAINT devices_owner_fk FOREIGN KEY (ownerId) REFERENCES users(id)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`),
            )
            .then(() =>
                database.query(
                    `SELECT IS_NULLABLE AS isNullable FROM information_schema.COLUMNS
                     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'devices' AND COLUMN_NAME = 'ownerId'`,
                ),
            )
            .then((columns: { isNullable: string }[]) => {
                if (columns.length !== 1)
                    throw new Error("Cannot determine devices.ownerId schema");
                if (columns[0].isNullable === "NO")
                    return database.query(
                        "ALTER TABLE devices MODIFY ownerId CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NULL",
                    );
                if (columns[0].isNullable !== "YES")
                    throw new Error("Unexpected devices.ownerId nullability");
            })
            .then(() =>
                database.query(
                    `SELECT CHARACTER_MAXIMUM_LENGTH AS maxLength FROM information_schema.COLUMNS
                     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'devices' AND COLUMN_NAME = 'deviceId'`,
                ),
            )
            .then(async (columns: { maxLength: number }[]) => {
                const maxLength = Number(columns[0]?.maxLength);
                if (columns.length !== 1 || !Number.isInteger(maxLength) || maxLength < 8)
                    throw new Error("Unexpected devices.deviceId schema");
                if (maxLength > 8) {
                    const result = await database.query(
                        "DELETE FROM devices WHERE deviceId NOT REGEXP '^[0-9]{8}$'",
                    );
                    console.log(`Removed ${result.affectedRows} legacy device records`);
                    await database.query(
                        "ALTER TABLE devices MODIFY deviceId CHAR(8) CHARACTER SET ascii COLLATE ascii_bin NOT NULL",
                    );
                }
            })
            .then(async () => {
                const columns: { columnName: string }[] = await database.query(
                    `SELECT COLUMN_NAME AS columnName FROM information_schema.COLUMNS
                     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'devices'
                       AND COLUMN_NAME IN ('pairingCode', 'pairingFailures', 'pairingLockedUntil')`,
                );
                const present = new Set(columns.map((column) => column.columnName));
                const additions = [
                    ["pairingCode", "CHAR(4) CHARACTER SET ascii COLLATE ascii_bin NULL"],
                    ["pairingFailures", "INT UNSIGNED NOT NULL DEFAULT 0"],
                    ["pairingLockedUntil", "DATETIME(3) NULL"],
                ] as const;
                for (const [name, definition] of additions) {
                    if (present.has(name)) continue;
                    try {
                        await database.query(`ALTER TABLE devices ADD COLUMN ${name} ${definition}`);
                    } catch (error) {
                        if (typeof error !== "object" || error === null ||
                            !("code" in error) || error.code !== "ER_DUP_FIELDNAME") throw error;
                    }
                }
                const records: { deviceId: string }[] = await database.query(
                    "SELECT deviceId FROM devices WHERE pairingCode IS NULL",
                );
                for (const record of records) {
                    await database.query(
                        "UPDATE devices SET pairingCode = ? WHERE deviceId = ? AND pairingCode IS NULL",
                        [newPairingCode(), record.deviceId],
                    );
                }
            })
            .then(() => {
                this.database = database;
            });
    }

    releaseDatabase(database: Pool): void {
        if (this.database === database) this.database = undefined;
    }

    private getDatabase(): Pool {
        if (!this.database)
            throw new Error("Device database is not initialized");
        return this.database;
    }

    findRecord(deviceId: string): Promise<DeviceRecord | undefined> {
        return Promise.resolve()
            .then(() =>
                this.getDatabase().query(
                    "SELECT deviceId, ownerId, name, location, pairingCode FROM devices WHERE deviceId = ?",
                    [deviceId],
                ),
            )
            .then((records: DeviceRecord[]) => records[0]);
    }

    findOwnedRecord(
        ownerId: string,
        deviceId: string,
    ): Promise<DeviceRecord | undefined> {
        return Promise.resolve()
            .then(() =>
                this.getDatabase().query(
                    "SELECT deviceId, ownerId, name, location, pairingCode FROM devices WHERE ownerId = ? AND deviceId = ?",
                    [ownerId, deviceId],
                ),
            )
            .then((records: DeviceRecord[]) => records[0]);
    }

    listRecords(ownerId: string, includeUnbound = false): Promise<DeviceRecord[]> {
        return Promise.resolve().then(() =>
            this.getDatabase().query(
                includeUnbound
                    ? "SELECT deviceId, ownerId, name, location, pairingCode FROM devices WHERE ownerId = ? OR ownerId IS NULL"
                    : "SELECT deviceId, ownerId, name, location, pairingCode FROM devices WHERE ownerId = ?",
                [ownerId],
            ),
        );
    }

    private ensureRecord(deviceId: string): Promise<void> {
        return Promise.resolve()
            .then(() =>
                this.getDatabase().query(
                    "INSERT INTO devices (deviceId, ownerId, name, location, pairingCode) VALUES (?, NULL, '', '', ?) ON DUPLICATE KEY UPDATE deviceId = VALUES(deviceId)",
                    [deviceId, newPairingCode()],
                ),
            )
            .then(() => undefined);
    }

    async allocateDeviceId(): Promise<string> {
        for (let attempt = 0; attempt < 100; attempt++) {
            const id = randomInt(100_000_000).toString().padStart(8, "0");
            try {
                await this.getDatabase().query(
                    "INSERT INTO devices (deviceId, ownerId, name, location, pairingCode) VALUES (?, NULL, '', '', ?)",
                    [id, newPairingCode()],
                );
                this.emit("recordAdded");
                return id;
            } catch (error) {
                if (
                    typeof error !== "object" || error === null ||
                    !("code" in error) || error.code !== "ER_DUP_ENTRY"
                ) throw error;
            }
        }
        throw new Error("Unable to allocate a unique device ID after 100 attempts");
    }

    async addRecord(
        record: Pick<DeviceRecord, "deviceId" | "name" | "location"> & { ownerId: string },
        code: string,
    ): Promise<"added" | "invalid" | "exists" | "locked"> {
        const connection = await this.getDatabase().getConnection();
        try {
            await connection.beginTransaction();
            const records: { ownerId: string | null; pairingCode: string; pairingFailures: number; locked: number; expired: number }[] =
                await connection.query(`SELECT ownerId, pairingCode, pairingFailures,
                    pairingLockedUntil > CURRENT_TIMESTAMP(3) AS locked,
                    pairingLockedUntil IS NOT NULL AND pairingLockedUntil <= CURRENT_TIMESTAMP(3) AS expired
                    FROM devices WHERE deviceId = ? FOR UPDATE`, [record.deviceId]);
            const existing = records[0];
            let result: "added" | "invalid" | "exists" | "locked";
            if (!existing) result = "invalid";
            else if (existing.ownerId !== null) result = "exists";
            else if (existing.locked) result = "locked";
            else if (!existing.pairingCode || !/^[0-9]{4}$/.test(existing.pairingCode) || !/^[0-9]{4}$/.test(code) ||
                !timingSafeEqual(Buffer.from(existing.pairingCode), Buffer.from(code))) {
                const failures = existing.expired ? 1 : Number(existing.pairingFailures) + 1;
                await connection.query(`UPDATE devices SET pairingFailures = ?,
                    pairingLockedUntil = CASE WHEN ? >= 5 THEN DATE_ADD(CURRENT_TIMESTAMP(3), INTERVAL 15 MINUTE) ELSE NULL END
                    WHERE deviceId = ?`, [failures, failures, record.deviceId]);
                result = "invalid";
            } else {
                await connection.query(`UPDATE devices SET name = ?, location = ?, ownerId = ?,
                    pairingFailures = 0, pairingLockedUntil = NULL WHERE deviceId = ?`,
                    [record.name, record.location, record.ownerId, record.deviceId]);
                result = "added";
            }
            await connection.commit();
            return result;
        } catch (error) {
            await connection.rollback();
            throw error;
        } finally {
            connection.release();
        }
    }

    updateRecord(
        ownerId: string,
        deviceId: string,
        name: string,
        location: string,
    ): Promise<boolean> {
        return Promise.resolve()
            .then(() =>
                this.getDatabase().query(
                    "UPDATE devices SET name = ?, location = ? WHERE ownerId = ? AND deviceId = ?",
                    [name, location, ownerId, deviceId],
                ),
            )
            .then((result) => !!result.affectedRows);
    }

    removeRecord(ownerId: string, deviceId: string): Promise<boolean> {
        return Promise.resolve()
            .then(() =>
                this.getDatabase().query(
                    "UPDATE devices SET ownerId = NULL, name = '', location = '' WHERE ownerId = ? AND deviceId = ?",
                    [ownerId, deviceId],
                ),
            )
            .then((result) => !!result.affectedRows);
    }

    getDevice(id: string): Device | undefined {
        return this.device_map.get(id);
    }

    registerDevice(device: Device) {
        this.unregistered_devices.delete(device);
        const existingDevice = this.device_map.get(device.device_info.id);
        if (existingDevice === device) return;
        if (existingDevice) {
            existingDevice.socket?.destroy();
            device.device_info = existingDevice.device_info;
        }
        this.device_map.set(device.device_info.id, device);
        void this.ensureRecord(device.device_info.id).then(
            () => {
                if (this.device_map.get(device.device_info.id) === device)
                    this.emit("online", device);
            },
            (error) => {
                console.error("Device registration failed:", error);
                device.socket?.destroy();
            },
        );
    }
}
