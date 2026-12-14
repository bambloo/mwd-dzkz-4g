import assert from "node:assert/strict";
import { test } from "node:test";
import type { Pool } from "mariadb";
import { DeviceManager, type DeviceRecord } from "./device.ts";

test("device database operations are scoped to the owner", () => {
  const records = new Map<string, DeviceRecord>();
  const database = {
    query(sql: string, values: string[] = []) {
      return Promise.resolve().then(() => {
      if (sql.startsWith("CREATE TABLE")) return;
      if (sql.startsWith("INSERT")) {
        const [deviceId, ownerId, name, location] = values;
        records.set(deviceId, { deviceId, ownerId, name, location });
        return;
      }
      if (sql.startsWith("SELECT")) {
        const ownerScoped = sql.includes("ownerId = ?");
        return [...records.values()].filter(record => ownerScoped
          ? record.ownerId === values[0] && (values.length === 1 || record.deviceId === values[1])
          : record.deviceId === values[0]);
      }
      if (sql.startsWith("UPDATE")) {
        const [name, location, ownerId, deviceId] = values;
        const record = records.get(deviceId);
        if (!record || record.ownerId !== ownerId) return { affectedRows: 0 };
        records.set(deviceId, { ...record, name, location });
        return { affectedRows: 1 };
      }
      if (sql.startsWith("DELETE")) {
        const [ownerId, deviceId] = values;
        const record = records.get(deviceId);
        if (!record || record.ownerId !== ownerId) return { affectedRows: 0 };
        records.delete(deviceId);
        return { affectedRows: 1 };
      }
      throw new Error("Unexpected query");
      });
    },
  } as unknown as Pool;
  const manager = DeviceManager.instance;
  const record = { deviceId: "0123456789abcdef", ownerId: "owner", name: "Pump", location: "A" };
  return manager.initDatabase(database)
    .then(() => manager.addRecord(record))
    .then(() => manager.findRecord(record.deviceId)).then(result => assert.deepEqual(result, record))
    .then(() => manager.listRecords("owner")).then(result => assert.deepEqual(result, [record]))
    .then(() => manager.listRecords("other")).then(result => assert.deepEqual(result, []))
    .then(() => manager.findOwnedRecord("other", record.deviceId)).then(result => assert.equal(result, undefined))
    .then(() => manager.updateRecord("other", record.deviceId, "Other", "B")).then(result => assert.equal(result, false))
    .then(() => manager.removeRecord("other", record.deviceId)).then(result => assert.equal(result, false))
    .then(() => manager.updateRecord("owner", record.deviceId, "Pump 2", "B")).then(result => assert.equal(result, true))
    .then(() => manager.findOwnedRecord("owner", record.deviceId)).then(result => assert.equal(result?.name, "Pump 2"))
    .then(() => manager.removeRecord("owner", record.deviceId)).then(result => assert.equal(result, true))
    .then(() => manager.findRecord(record.deviceId)).then(result => assert.equal(result, undefined))
    .finally(() => manager.releaseDatabase(database))
    .then(() => assert.rejects(manager.listRecords("owner"), /not initialized/));
});