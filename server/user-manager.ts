import { randomBytes, scrypt as scryptCallback, timingSafeEqual } from "crypto";
import { promisify } from "util";
import type { Pool } from "mariadb";

const scrypt = promisify(scryptCallback);
const sessionLifetime = 24 * 60 * 60 * 1000;

export type Session = { userId: string; expires: number };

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
            .then(() => undefined);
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
                        });
                        return token;
                    });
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
