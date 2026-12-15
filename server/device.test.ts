import assert from "node:assert/strict";
import { EventEmitter, once } from "node:events";
import type { Socket } from "node:net";
import { test } from "node:test";
import type { Pool } from "mariadb";
import { DeviceManager, type DeviceRecord } from "./device.ts";

class FakeSocket extends EventEmitter {
    writable = true;
    destroyed = false;
    messages: string[] = [];

    write(message: string) {
        this.messages.push(message);
        this.emit("write", message);
        return true;
    }

    destroy() {
        if (!this.destroyed) {
            this.destroyed = true;
            this.emit("close");
        }
    }
}

test("unbound devices are persisted, claimed atomically and retained on removal", async () => {
    const records = new Map<string, DeviceRecord>();
    records.set("abcdef0123456789", {
        deviceId: "abcdef0123456789", ownerId: "old-owner", name: "Old", location: "Old",
    });
    let nullable = false;
    let idLength = 16;
    let migrations = 0;
    let collisions = 1;
    let failInsert = false;
    const database = {
        async query(sql: string, values: string[] = []) {
            if (sql.startsWith("CREATE TABLE")) return;
            if (sql.includes("information_schema.COLUMNS"))
                return sql.includes("ownerId")
                    ? [{ isNullable: nullable ? "YES" : "NO" }]
                    : [{ maxLength: idLength }];
            if (sql.startsWith("ALTER TABLE")) {
                if (sql.includes("ownerId")) {
                    nullable = true;
                    migrations++;
                } else idLength = 8;
                return;
            }
            if (sql.startsWith("DELETE FROM devices")) {
                let affectedRows = 0;
                for (const id of records.keys()) {
                    if (!/^[0-9]{8}$/.test(id)) {
                        records.delete(id);
                        affectedRows++;
                    }
                }
                return { affectedRows };
            }
            if (sql.startsWith("INSERT")) {
                if (failInsert) throw new Error("database unavailable");
                const [deviceId] = values;
                if (!sql.includes("ON DUPLICATE KEY UPDATE")) {
                    if (collisions > 0) {
                        collisions--;
                        throw Object.assign(new Error("collision"), { code: "ER_DUP_ENTRY" });
                    }
                    if (records.has(deviceId))
                        throw Object.assign(new Error("collision"), { code: "ER_DUP_ENTRY" });
                }
                if (!records.has(deviceId))
                    records.set(deviceId, { deviceId, ownerId: null, name: "", location: "" });
                return;
            }
            if (sql.startsWith("SELECT")) {
                const ownerScoped = sql.includes("ownerId = ?");
                return [...records.values()].filter(record => ownerScoped
                    ? (record.ownerId === values[0] || (sql.includes("OR ownerId IS NULL") && record.ownerId === null)) &&
                        (values.length === 1 || record.deviceId === values[1])
                    : record.deviceId === values[0]);
            }
            if (sql.includes("AND ownerId IS NULL")) {
                const [name, location, ownerId, deviceId] = values;
                const record = records.get(deviceId);
                if (!record || record.ownerId !== null) return { affectedRows: 0 };
                records.set(deviceId, { deviceId, ownerId, name, location });
                return { affectedRows: 1 };
            }
            if (sql.startsWith("UPDATE devices SET ownerId = NULL")) {
                const [ownerId, deviceId] = values;
                const record = records.get(deviceId);
                if (!record || record.ownerId !== ownerId) return { affectedRows: 0 };
                records.set(deviceId, { deviceId, ownerId: null, name: "", location: "" });
                return { affectedRows: 1 };
            }
            if (sql.startsWith("UPDATE")) {
                const [name, location, ownerId, deviceId] = values;
                const record = records.get(deviceId);
                if (!record || record.ownerId !== ownerId) return { affectedRows: 0 };
                records.set(deviceId, { ...record, name, location });
                return { affectedRows: 1 };
            }
            throw new Error(`Unexpected query: ${sql}`);
        },
    } as unknown as Pool;
    const manager = DeviceManager.instance;
    const socket = new FakeSocket();

    try {
        await manager.initDatabase(database);
        assert.equal(migrations, 1);
        assert.equal(idLength, 8);
        assert.equal(records.has("abcdef0123456789"), false);
        await manager.initDatabase(database);
        assert.equal(migrations, 1);

        manager.onConnection(socket as unknown as Socket);
        const assigned = once(socket, "write");
        socket.emit("data", Buffer.from("i,unknown#"));
        socket.emit("data", Buffer.from("i,unknown#"));
        await assigned;
        assert.equal(collisions, 0);
        assert.equal(socket.messages.length, 1);
        assert.match(socket.messages[0], /^i,[0-9]{8}#$/);
        const id = socket.messages[0].slice(2, -1);
        socket.emit("data", Buffer.from("i,unknown#"));
        assert.equal(socket.messages[1], socket.messages[0]);
        assert.deepEqual(await manager.findRecord(id), {
            deviceId: id, ownerId: null, name: "", location: "",
        });
        const online = once(manager, "online");
        socket.emit("data", Buffer.from(`i,${id}#`));
        await online;
        assert.deepEqual(await manager.findRecord(id), {
            deviceId: id, ownerId: null, name: "", location: "",
        });
        assert.deepEqual(await manager.listRecords("owner"), []);
        assert.deepEqual(await manager.listRecords("owner", true), [{ deviceId: id, ownerId: null, name: "", location: "" }]);

        const record = { deviceId: id, ownerId: "owner", name: "Pump", location: "A" };
        const other = { ...record, ownerId: "other", name: "Other" };
        assert.deepEqual(await Promise.all([manager.addRecord(record), manager.addRecord(other)]), [true, false]);
        assert.deepEqual(await manager.findRecord(id), record);
        assert.deepEqual(await manager.listRecords("owner"), [record]);
        assert.deepEqual(await manager.listRecords("other"), []);
        assert.deepEqual(await manager.listRecords("other", true), []);
        assert.equal(await manager.findOwnedRecord("other", id), undefined);
        assert.equal(await manager.updateRecord("other", id, "Other", "B"), false);
        assert.equal(await manager.removeRecord("other", id), false);
        assert.equal(await manager.updateRecord("owner", id, "Pump 2", "B"), true);
        assert.equal((await manager.findOwnedRecord("owner", id))?.name, "Pump 2");
        assert.equal(await manager.removeRecord("owner", id), true);
        assert.deepEqual(await manager.findRecord(id), {
            deviceId: id, ownerId: null, name: "", location: "",
        });
        assert.equal(await manager.addRecord(other), true);
        assert.deepEqual(await manager.findRecord(id), other);

        socket.destroy();
        const reconnect = new FakeSocket();
        manager.onConnection(reconnect as unknown as Socket);
        const reconnected = once(manager, "online");
        reconnect.emit("data", Buffer.from(`i,${id}#`));
        await reconnected;
        assert.deepEqual(await manager.findRecord(id), other);
        reconnect.destroy();

        collisions = 100;
        await assert.rejects(manager.allocateDeviceId(), /after 100 attempts/);

        const invalid = new FakeSocket();
        manager.onConnection(invalid as unknown as Socket);
        invalid.emit("data", Buffer.from("i,invalid#"));
        assert.equal(invalid.destroyed, true);

        failInsert = true;
        const failed = new FakeSocket();
        manager.onConnection(failed as unknown as Socket);
        const closed = once(failed, "close");
        failed.emit("data", Buffer.from("i,12345678#"));
        await closed;
        assert.equal(failed.destroyed, true);
        assert.equal(manager.getDevice("12345678"), undefined);

        const allocationFailed = new FakeSocket();
        manager.onConnection(allocationFailed as unknown as Socket);
        const allocationClosed = once(allocationFailed, "close");
        allocationFailed.emit("data", Buffer.from("i,unknown#"));
        await allocationClosed;
        assert.equal(allocationFailed.destroyed, true);
    } finally {
        socket.destroy();
        manager.releaseDatabase(database);
    }
    await assert.rejects(manager.listRecords("owner"), /not initialized/);
});
