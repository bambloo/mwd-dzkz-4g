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
      if (sql.startsWith("SELECT") && sql.includes("WHERE username")) {
        const user = users.get(values[0]);
        return user ? [user] : [];
      }
      if (sql.startsWith("SELECT") && sql.includes("WHERE id")) {
        const entry = [...users.entries()].find(([, user]) => user.id === values[0]);
        return entry ? [{ ...entry[1], username: entry[0] }] : [];
      }
      if (sql.startsWith("UPDATE")) {
        const [salt, hash, id, oldSalt, oldHash] = values;
        const user = [...users.values()].find(user => user.id === id);
        if (!user || user.salt !== oldSalt || user.hash !== oldHash) return { affectedRows: 0 };
        user.salt = salt;
        user.hash = hash;
        return { affectedRows: 1 };
      }
      throw new Error("Unexpected query");
      });
    },
  };
  const manager = new UserManager(db as unknown as Pool);
  return manager.init().then(() => assert.equal(created, true))
    .then(() => manager.register("Admin", "password123")).then(result => assert.equal(result, "registered"))
    .then(() => manager.login("Admin", "password123")).then(token => {
      assert.ok(token);
      assert.equal(manager.getSession(token)?.isAdmin, false);
    })
    .then(() => manager.login("admin", "admin1234")).then(token => {
      assert.ok(token);
      const session = manager.getSession(token)!;
      assert.equal(session.isAdmin, true);
      return manager.getUsername(session.userId)
        .then(username => assert.equal(username, "admin"))
        .then(() => manager.changePassword(token, session, "incorrect", "newpassword"))
        .then(result => assert.equal(result, "incorrect"))
        .then(() => manager.changePassword(token, session, "admin1234", "short"))
        .then(result => assert.equal(result, "invalid"))
        .then(() => manager.login("admin", "admin1234"))
        .then(otherToken => {
          assert.ok(otherToken);
          return manager.changePassword(token, session, "admin1234", "newpassword")
            .then(result => {
              assert.equal(result, "changed");
              assert.ok(manager.getSession(token));
              assert.equal(manager.getSession(otherToken), undefined);
            });
        });
    })
    .then(() => manager.init())
    .then(() => manager.login("admin", "admin1234")).then(token => assert.equal(token, null))
    .then(() => manager.login("admin", "newpassword")).then(token => assert.ok(token))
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