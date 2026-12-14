import assert from "node:assert/strict";
import { test } from "node:test";
import type { Pool } from "mariadb";
import { UserManager } from "./user-manager.ts";

test("user registration, authentication and session management", () => {
  const users = new Map<string, { id: string; salt: string; hash: string }>();
  let created = false;
  const db = {
    query(sql: string, values: string[] = []) {
      return Promise.resolve().then(() => {
      if (sql.startsWith("CREATE TABLE")) { created = true; return; }
      if (sql.startsWith("INSERT")) {
        const [id, username, salt, hash] = values;
        if (users.has(username)) throw Object.assign(new Error("duplicate"), { code: "ER_DUP_ENTRY" });
        users.set(username, { id, salt, hash });
        return;
      }
      if (sql.startsWith("SELECT")) {
        const user = users.get(values[0]);
        return user ? [user] : [];
      }
      throw new Error("Unexpected query");
      });
    },
  };
  const manager = new UserManager(db as unknown as Pool);
  return manager.init().then(() => assert.equal(created, true))
    .then(() => manager.register("ab", "password123")).then(result => assert.equal(result, "invalid"))
    .then(() => manager.register("alice", "short")).then(result => assert.equal(result, "invalid"))
    .then(() => manager.register("alice", "password123")).then(result => assert.equal(result, "registered"))
    .then(() => manager.register("alice", "password123")).then(result => assert.equal(result, "exists"))
    .then(() => manager.login("alice", "wrongpass")).then(result => assert.equal(result, null))
    .then(() => manager.login("missing", "password123")).then(result => assert.equal(result, null))
    .then(() => manager.login("alice", "password123")).then(token => {
      assert.ok(token);
      const session = manager.getSession(token);
      assert.ok(session);
      assert.equal(session.userId, users.get("alice")?.id);
      session.expires = Date.now() - 1;
      assert.equal(manager.getSession(token), undefined);
    })
    .then(() => manager.login("alice", "password123")).then(token => {
      assert.ok(token);
      manager.logout(token);
      assert.equal(manager.getSession(token), undefined);
    });
});