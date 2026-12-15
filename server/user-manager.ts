import { randomBytes, scrypt as scryptCallback, timingSafeEqual } from "crypto";
import { promisify } from "util";
import type { Pool } from "mariadb";

const scrypt = promisify(scryptCallback);
const sessionLifetime = 24 * 60 * 60 * 1000;

export type Session = { userId: string; expires: number; isAdmin: boolean };

export class UserManager {
    private readonly sessions = new Map<string, Session>();
    private readonly db: Pool;

    constructor(db: Pool) {
        this.db = db;
    }

    init(): Promise<void> {
        return Promise.resolve()
            .then(() =>
                this.db.query(`CREATE TABLE IF NOT EXISTS users (
                  id CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL PRIMARY KEY,
                  username VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL UNIQUE,
                  salt CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
                  hash CHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL
                ) ENGINE=InnoDB`),
            )
            .then(() => this.register("admin", "admin1234"))
            .then((result) => {
                if (result === "registered")
                    console.warn("Default admin account created; change its password immediately.");
                if (result === "invalid")
                    throw new Error("Invalid default admin credentials");
            });
    }

    private validCredentials(username: unknown, password: unknown): boolean {
        return (
            typeof username === "string" &&
            /^[a-zA-Z0-9_]{3,32}$/.test(username) &&
            typeof password === "string" &&
            password.length >= 8 &&
            password.length <= 128
        );
    }

    register(
        username: unknown,
        password: unknown,
    ): Promise<"registered" | "invalid" | "exists"> {
        return Promise.resolve().then(() => {
            if (!this.validCredentials(username, password))
                return "invalid" as const;
            const salt = randomBytes(16).toString("hex");
            return scrypt(password as string, salt, 64).then((hash) =>
                this.db
                    .query(
                        "INSERT INTO users (id, username, salt, hash) VALUES (?, ?, ?, ?)",
                        [
                            randomBytes(16).toString("hex"),
                            username,
                            salt,
                            (hash as Buffer).toString("hex"),
                        ],
                    )
                    .then(
                        () => "registered" as const,
                        (error: any) => {
                            if (error.code === "ER_DUP_ENTRY")
                                return "exists" as const;
                            throw error;
                        },
                    ),
            );
        });
    }

    login(username: unknown, password: unknown): Promise<string | null> {
        return Promise.resolve().then(() => {
            if (!this.validCredentials(username, password)) return null;
            return this.db
                .query("SELECT id, salt, hash FROM users WHERE username = ?", [
                    username,
                ])
                .then((users: { id: string; salt: string; hash: string }[]) => {
                    const user = users[0];
                    return scrypt(
                        password as string,
                        user?.salt || "00000000000000000000000000000000",
                        64,
                    ).then((actual) => {
                        if (
                            !user ||
                            !timingSafeEqual(
                                actual as Buffer,
                                Buffer.from(user.hash, "hex"),
                            )
                        )
                            return null;
                        const token = randomBytes(32).toString("hex");
                        this.sessions.set(token, {
                            userId: user.id,
                            expires: Date.now() + sessionLifetime,
                            isAdmin: username === "admin",
                        });
                        return token;
                    });
                });
        });
    }

    getUsername(userId: string): Promise<string | null> {
        return this.db.query("SELECT username FROM users WHERE id = ?", [userId])
            .then((users: { username: string }[]) => users[0]?.username ?? null);
    }

    changePassword(token: string, session: Session, current: unknown, next: unknown):
        Promise<"changed" | "invalid" | "incorrect"> {
        if (!this.validCredentials("user", current) || !this.validCredentials("user", next))
            return Promise.resolve("invalid");
        return this.db.query("SELECT salt, hash FROM users WHERE id = ?", [session.userId])
            .then((users: { salt: string; hash: string }[]) => {
                const user = users[0];
                if (!user) return "incorrect" as const;
                return scrypt(current as string, user.salt, 64).then((actual) => {
                    if (!timingSafeEqual(actual as Buffer, Buffer.from(user.hash, "hex")))
                        return "incorrect" as const;
                    const salt = randomBytes(16).toString("hex");
                    return scrypt(next as string, salt, 64).then((hash) =>
                        this.db.query(
                            "UPDATE users SET salt = ?, hash = ? WHERE id = ? AND salt = ? AND hash = ?",
                            [salt, (hash as Buffer).toString("hex"), session.userId, user.salt, user.hash],
                        ).then((result: { affectedRows: number }) => {
                            if (Number(result.affectedRows) !== 1) return "incorrect" as const;
                            for (const [otherToken, otherSession] of this.sessions) {
                                if (otherToken !== token && otherSession.userId === session.userId)
                                    this.sessions.delete(otherToken);
                            }
                            return "changed" as const;
                        }),
                    );
                });
            });
    }

    getSession(token: string | undefined): Session | undefined {
        const session = token ? this.sessions.get(token) : undefined;
        if (session && session.expires <= Date.now()) {
            this.sessions.delete(token!);
            return undefined;
        }
        return session;
    }

    logout(token: string): void {
        this.sessions.delete(token);
    }
}
