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
    let nullable = false;
    let migrations = 0;
    let failInsert = false;
    const database = {
        async query(sql: string, values: string[] = []) {
            if (sql.startsWith("CREATE TABLE")) return;
            if (sql.includes("information_schema.COLUMNS"))
                return [{ isNullable: nullable ? "YES" : "NO" }];
            if (sql.startsWith("ALTER TABLE")) {
                nullable = true;
                migrations++;
                return;
            }
            if (sql.startsWith("INSERT")) {
                if (failInsert) throw new Error("database unavailable");
                const [deviceId] = values;
                if (!records.has(deviceId))
                    records.set(deviceId, { deviceId, ownerId: null, name: "", location: "" });
                return;
            }
            if (sql.startsWith("SELECT")) {
                const ownerScoped = sql.includes("ownerId = ?");
                return [...records.values()].filter(record => ownerScoped
                    ? record.ownerId === values[0] && (values.length === 1 || record.deviceId === values[1])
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
        await manager.initDatabase(database);
        assert.equal(migrations, 1);

        manager.onConnection(socket as unknown as Socket);
        socket.emit("data", Buffer.from("i,unknown#"));
        assert.match(socket.messages[0], /^i,[0-9a-f]{16}#$/);
        const id = socket.messages[0].slice(2, -1);
        assert.equal(await manager.findRecord(id), undefined);
        const online = once(manager, "online");
        socket.emit("data", Buffer.from(`i,${id}#`));
        await online;
        assert.deepEqual(await manager.findRecord(id), {
            deviceId: id, ownerId: null, name: "", location: "",
        });
        assert.deepEqual(await manager.listRecords("owner"), []);

        const record = { deviceId: id, ownerId: "owner", name: "Pump", location: "A" };
        const other = { ...record, ownerId: "other", name: "Other" };
        assert.deepEqual(await Promise.all([manager.addRecord(record), manager.addRecord(other)]), [true, false]);
        assert.deepEqual(await manager.findRecord(id), record);
        assert.deepEqual(await manager.listRecords("owner"), [record]);
        assert.deepEqual(await manager.listRecords("other"), []);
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
        reconnect.emit("data", Buffer.from(`i,${id.toUpperCase()}#`));
        await reconnected;
        assert.deepEqual(await manager.findRecord(id), other);
        reconnect.destroy();

        const invalid = new FakeSocket();
        manager.onConnection(invalid as unknown as Socket);
        invalid.emit("data", Buffer.from("i,invalid#"));
        assert.equal(invalid.destroyed, true);

        failInsert = true;
        const failed = new FakeSocket();
        manager.onConnection(failed as unknown as Socket);
        const closed = once(failed, "close");
        failed.emit("data", Buffer.from("i,1234567890abcdef#"));
        await closed;
        assert.equal(failed.destroyed, true);
        assert.equal(manager.getDevice("1234567890abcdef"), undefined);
    } finally {
        socket.destroy();
        manager.releaseDatabase(database);
    }
    await assert.rejects(manager.listRecords("owner"), /not initialized/);
});
