# Mobile TCP Server

Mobile clients connect on port `19981`; devices continue to use port `19980`. Node.js 22.6 or later and MongoDB are required.

Start the server in PowerShell:

```powershell
npm.cmd --prefix server install
$env:DEVICE_CLAIM_CODE = '<device binding code of at least 12 characters>'
$env:TLS_CERT = '<path to server certificate chain PEM>'
$env:TLS_KEY = '<path to server private key PEM>'
# Optional; defaults to mongodb://127.0.0.1:27017
$env:MONGODB_URI = 'mongodb://127.0.0.1:27017'
node --experimental-strip-types server/main.ts
```

The database name is configurable with `MONGODB_DATABASE` and defaults to `mwd_dzkz`. The mobile server requires a TLS certificate and private key; it will not start without them. Android clients connect to `tls://host:19981`. The certificate must be trusted by the device and match the configured hostname or IP address. For the default IP, its IP Subject Alternative Name must include `47.107.28.40`. If a trusted certificate for that IP is unavailable, use a domain with a trusted certificate and configure that domain in the app. These settings do not affect device port `19980`.

For local debugging, the Android debug build also trusts the public certificate in `android/app/src/debug/res/raw/debug_server_ca.pem`. It must match the certificate configured on the server. If the debug certificate is regenerated, update that public certificate as well; never include the private key in the Android app. Release builds trust only system certificate authorities.

Each TCP message is a line of UTF-8 JSON terminated by a newline. Example request:

```json
{"id":1,"command":"login","data":{"username":"user","password":"password"}}
```

Successful responses contain the matching `id`, `ok: true`, and `data`; failures contain `ok: false`, `error`, and `message`. Authenticated requests must include a `token`. Commands include `register`, `login`, `logout`, `subscribe`, `deviceList`, `deviceAdd`, `deviceUpdate`, `deviceRemove`, and `deviceControl`. Device operations include `deviceId` in `data`; control commands also include `action` and `minutes`.

Responses, `device` events, and `ping` heartbeats every 15 seconds share the same TCP connection. Send `subscribe` after reconnecting to resume events. `MobileServer` manages the listener and clients; `MobileClient` handles framing, requests, and closure for each connection.