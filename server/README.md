# Mobile TCP Server

Mobile clients connect on port `19981`; devices continue to use port `19980`. Node.js 22.6 or later and MariaDB are required.

Start the server in PowerShell:

```powershell
npm.cmd --prefix server install
$env:DEVICE_CLAIM_CODE = '<device binding code of at least 12 characters>'
$env:TLS_CERT = 'server/development-cert.pem'
$env:TLS_KEY = 'server/development-key.pem'
# Set MARIADB_HOST, MARIADB_PORT, MARIADB_USER, MARIADB_PASSWORD and MARIADB_DATABASE as needed.
node --experimental-strip-types server/main.ts
```

The MariaDB database must exist before startup; `MARIADB_DATABASE` defaults to `mwd_dzkz`. Set `TLS_CERT` and `TLS_KEY` independently to the certificate chain and private key file paths. An unset or empty variable falls back to the corresponding bundled development file; custom files must form a matching pair. Android clients connect to `tls://host:19981`; the certificate must be trusted by the device and match the configured hostname or IP address. These settings do not affect device port `19980`.

Device IDs are exactly eight decimal digits, including leading zeroes. A new ID is reserved in the database before it is sent to the device; unbound devices are also saved. Unbinding retains the device record but clears its owner, name and location; unbound devices do not appear in users' device lists.

**Upgrade:** existing device records whose IDs are not eight digits are deleted, including their bindings. Devices using old firmware must be updated and registered and bound again. On startup the server migrates the device ID column to eight characters and allows a `NULL` owner, so the database account needs permission to alter the table.

The bundled `development-cert.pem` and `development-key.pem` are shared, self-signed development credentials. **Never use them in production or with real credentials:** anyone with the repository can impersonate the server. The VS Code launch configurations use these files by default. Android debug builds trust their public certificate as well as the existing local debug certificate; release builds trust only system certificate authorities. For production, configure a trusted certificate and a private key kept outside the repository. Never include a private key in the Android app.

Each TCP message is a line of UTF-8 JSON terminated by a newline. Example request:

```json
{"id":1,"command":"login","data":{"username":"user","password":"password"}}
```

Successful responses contain the matching `id`, `ok: true`, and `data`; failures contain `ok: false`, `error`, and `message`. Authenticated requests must include a `token`. Commands include `register`, `login`, `logout`, `subscribe`, `deviceList`, `deviceAdd`, `deviceUpdate`, `deviceRemove`, and `deviceControl`. Device operations include `deviceId` in `data`; control commands also include `action` and `minutes`.

Responses, `device` events, and `ping` heartbeats every 15 seconds share the same TCP connection. Send `subscribe` after reconnecting to resume events. `MobileServer` manages the listener and clients; `MobileClient` handles framing, requests, and closure for each connection.