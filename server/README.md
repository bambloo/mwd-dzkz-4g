# Mobile TCP Server

Mobile clients connect on port `19981`; devices continue to use port `19980`. Node.js 22.6 or later and MariaDB are required.

Start the server in PowerShell:

```powershell
npm.cmd --prefix server install
$env:TLS_CERT = 'server/development-cert.pem'
$env:TLS_KEY = 'server/development-key.pem'
# Set MARIADB_HOST, MARIADB_PORT, MARIADB_USER, MARIADB_PASSWORD and MARIADB_DATABASE as needed.
node --experimental-strip-types server/main.ts
```

The MariaDB database must exist before startup; `MARIADB_DATABASE` defaults to `mwd_dzkz`. Set `TLS_CERT` and `TLS_KEY` independently to the certificate chain and private key file paths. An unset or empty variable falls back to the corresponding bundled development file; custom files must form a matching pair. Android clients connect to `tls://host:19981`; the certificate must be trusted by the device and match the configured hostname or IP address. These settings do not affect device port `19980`.

On startup, a missing `admin` account is created with initial password `admin1234`. Existing accounts are not modified. This publicly known password is insecure: restrict access during initialization and change it immediately using the app. Deleting the account causes it to be recreated on the next startup.

Device IDs are exactly eight decimal digits, including leading zeroes. A new ID is reserved in the database before it is sent to the device; unbound devices are also saved. Unbinding retains the device record but clears its owner, name and location. Ordinary users see and control only their own devices. The `admin` account sees and can control unbound devices and its own legacy bindings, but cannot bind devices or access devices bound to other users. Existing admin-owned devices can still be edited or unbound. Administrators receive a `deviceListChanged` event when a device is bound or unbound and should refresh the list.

Each device has a randomly generated four-digit pairing code, stored only on the server. An administrator can see the code for devices visible to them and provide it to a user for binding; ordinary users never receive it in device snapshots or events. The server requires the code for that existing device, not the former shared `DEVICE_CLAIM_CODE`. Five consecutive incorrect attempts lock binding for that device for 15 minutes; the database persists the lock across restarts. Unbinding does not change the code.

**Upgrade:** existing eight-digit IDs and bindings are retained and receive pairing codes on startup. Existing device records whose IDs are not eight digits are deleted, including their bindings. Devices using old firmware must be updated and registered and bound again. On startup the server migrates the device ID column to eight characters, allows a `NULL` owner, and adds pairing columns, so the database account needs permission to alter the table. The account also needs `REFERENCES` permission for the device ownership foreign key. The obsolete `DEVICE_CLAIM_CODE` environment variable is ignored.

The bundled `development-cert.pem` and `development-key.pem` are shared, self-signed development credentials. **Never use them in production or with real credentials:** anyone with the repository can impersonate the server. The VS Code launch configurations use these files by default. Android debug builds trust their public certificate as well as the existing local debug certificate; release builds trust only system certificate authorities. For production, configure a trusted certificate and a private key kept outside the repository. Never include a private key in the Android app.

## Linux systemd service

Install Node.js 22.6 or later and run `npm ci --omit=dev` in the server directory. Create the MariaDB database and a dedicated service account, and ensure the account can read the application, Node.js executable, TLS certificate, and private key. The database user needs the permissions described above. Copy the application to its permanent location before installing the service.

Edit the non-secret defaults at the top of `install-systemd.sh`, including `SERVICE_USER`, and set `TLS_CERT` and `TLS_KEY` to production credentials when available, then run:

```bash
sudo bash server/install-systemd.sh
```

If `MARIADB_PASSWORD` is unset in both the script and its environment, the script prompts for it without echoing. Review the configured defaults before use, and do not put real secrets in a tracked script. The installer writes `/etc/mwd-dzkz-server.env` with mode `0600`, installs `/etc/systemd/system/mwd-dzkz-server.service`, and enables and restarts the service. Existing files require interactive confirmation before replacement. The environment file is readable by root and its values are passed to the service process; protect the host and service account accordingly.

`TLS_CERT` and `TLS_KEY` may each be empty; the corresponding bundled development file is used. The resulting certificate and key must match, and the service account must be able to read both. The bundled credentials are for development only.

All server environment variables (`MARIADB_HOST`, `MARIADB_PORT`, `MARIADB_USER`, `MARIADB_PASSWORD`, `MARIADB_DATABASE`, `TLS_CERT`, and `TLS_KEY`) are defined in the script and can also be supplied in its environment. `APP_DIR`, `NODE_BIN`, and `SERVICE_USER` control installation; set `NODE_BIN` explicitly if Node.js is not on root's `PATH`. If running as root without `sudo`, `SERVICE_USER` must be set explicitly. Check startup and logs with `systemctl status mwd-dzkz-server` and `journalctl -u mwd-dzkz-server -f`. The service has no interactive console; use the mobile API for control.

Run `bash server/install-systemd.test.sh` on Linux to test the installer without changing system services. To run the tests and then generate deployment files using the real configuration rather than the test fixtures, use:

```bash
SERVICE_USER="$(id -un)" bash server/install-systemd.test.sh --generate "$HOME/mwd-dzkz-systemd"
```

The output directory must not already contain `mwd-dzkz-server.service` or `mwd-dzkz-server.env`. The service references the current application and Node.js paths and expects the environment file at `/etc/mwd-dzkz-server.env`. Copy the generated environment file there with mode `0600` and the service file to `/etc/systemd/system/mwd-dzkz-server.service` with mode `0644`; then run `systemctl daemon-reload` and enable or start the service when ready. Generation does not install or start anything. The environment file contains credentials and must be kept out of version control.

Each TCP message is a line of UTF-8 JSON terminated by a newline. Example request:

```json
{"id":1,"command":"login","data":{"username":"user","password":"password"}}
```

Successful responses contain the matching `id`, `ok: true`, and `data`; failures contain `ok: false`, `error`, and `message`. Authenticated requests must include a `token`. `login` returns `token` and `isAdmin`. Commands include `register`, `login`, `logout`, `subscribe`, `userInfo`, `changePassword`, `deviceList`, `deviceAdd`, `deviceUpdate`, `deviceRemove`, and `deviceControl`. `userInfo` returns `username`; `changePassword` accepts `currentPassword` and `newPassword` (8–128 characters), retains the current session, and invalidates the user's other sessions. Device snapshots include `canManage`, which indicates whether the caller can edit or unbind the device; only administrator snapshots include `pairingCode`. `deviceAdd` accepts the four-digit code as a string in `data.code`. Device operations include `deviceId` in `data`; control commands also include `action` and `minutes`.

Responses, `device` events, and `ping` heartbeats every 15 seconds share the same TCP connection. Send `subscribe` after reconnecting to resume events. `MobileServer` manages the listener and clients; `MobileClient` handles framing, requests, and closure for each connection.