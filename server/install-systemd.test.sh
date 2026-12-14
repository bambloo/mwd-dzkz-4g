#!/usr/bin/env bash
set -euo pipefail

script="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)/install-systemd.sh"
if [[ $# -ne 0 && ( $# -ne 2 || "$1" != --generate || -z "$2" ) ]]; then
    printf 'Usage: %s [--generate OUTPUT_DIR]\n' "$0" >&2
    exit 1
fi

(
temp_dir="$(mktemp -d)"
app_dir="$temp_dir/"'app dir%$"'
cleanup() {
    rm -f -- "$temp_dir/bin/id" "$temp_dir/bin/systemctl" "$temp_dir/bin/install" \
        "$temp_dir/bin/node" "$temp_dir/cert" "$temp_dir/key" \
        "$temp_dir/output/environment" "$temp_dir/output/service" "$temp_dir/output/mwd-dzkz-server.service" \
        "$temp_dir/config/mwd-dzkz-server.env" "$temp_dir/systemd/mwd-dzkz-server.service" \
        "$temp_dir/generated/mwd-dzkz-server.env" "$temp_dir/generated/mwd-dzkz-server.service" \
        "$temp_dir/systemctl.log" "$temp_dir/result.log" "$temp_dir/installer.sh" \
        "$app_dir/main.ts" "$app_dir/development-cert.pem" "$app_dir/development-key.pem"
    rmdir -- "$app_dir/node_modules/mariadb" "$app_dir/node_modules" "$app_dir" \
        "$temp_dir/bin" "$temp_dir/output" "$temp_dir/config" "$temp_dir/systemd" "$temp_dir/generated" "$temp_dir"
}
trap cleanup EXIT

mkdir -p -- "$temp_dir/bin" "$temp_dir/output" "$temp_dir/config" "$temp_dir/systemd" "$temp_dir/generated" "$app_dir/node_modules/mariadb"
sed -e "s@/etc/systemd/system/@$temp_dir/systemd/@g" \
    -e "s@/etc/\\\${service_name}.env@$temp_dir/config/\\\${service_name}.env@g" \
    "$script" > "$temp_dir/installer.sh"
script="$temp_dir/installer.sh"
: > "$app_dir/main.ts"
: > "$app_dir/development-cert.pem"
: > "$app_dir/development-key.pem"
: > "$temp_dir/cert"
: > "$temp_dir/key"

cat > "$temp_dir/bin/id" <<'EOF'
#!/usr/bin/env bash
if [[ $# == 1 && "$1" == -u ]]; then
    if [[ "${FAKE_NONROOT:-0}" == 1 ]]; then printf '1000\n'; else printf '0\n'; fi
elif [[ $# == 2 && "$1" == -u && "$2" == serviceuser ]]; then
    printf '1000\n'
elif [[ $# == 2 && "$1" == -u && "$2" == root ]]; then
    printf '0\n'
else
    exit 1
fi
EOF
cat > "$temp_dir/bin/node" <<'EOF'
#!/usr/bin/env bash
[[ "$1" == --experimental-strip-types && "$2" == -e ]]
EOF
cat > "$temp_dir/bin/systemctl" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$*" >> "$FAKE_OUTPUT/systemctl.log"
if [[ "${FAIL_RESTART:-0}" == 1 && "$1" == restart ]]; then exit 1; fi
EOF
cat > "$temp_dir/bin/install" <<'EOF'
#!/usr/bin/env bash
[[ "$1" == -m && "$3" == -- && $# == 5 ]]
case "$5" in
    "$FAKE_OUTPUT/config/mwd-dzkz-server.env") target="$FAKE_OUTPUT/output/environment" ;;
    "$FAKE_OUTPUT/systemd/mwd-dzkz-server.service") target="$FAKE_OUTPUT/output/service" ;;
    "$FAKE_OUTPUT/generated/mwd-dzkz-server.env" | "$FAKE_OUTPUT/generated/mwd-dzkz-server.service") target="$5" ;;
    *) exit 1 ;;
esac
cp -- "$4" "$target"
chmod "$2" "$target"
EOF
chmod +x -- "$temp_dir/bin/id" "$temp_dir/bin/node" "$temp_dir/bin/systemctl" "$temp_dir/bin/install"

export PATH="$temp_dir/bin:$PATH" FAKE_OUTPUT="$temp_dir"
export APP_DIR="$app_dir" NODE_BIN="$temp_dir/bin/node" SERVICE_USER=serviceuser
export TLS_CERT="$temp_dir/cert" TLS_KEY="$temp_dir/key"
export MARIADB_HOST=127.0.0.1 MARIADB_PORT=3306 MARIADB_USER=mwd MARIADB_DATABASE=mwd_dzkz
export MARIADB_PASSWORD='q"u\o$te%#' DEVICE_CLAIM_CODE='binding code 123'

bash "$script" > "$temp_dir/result.log" 2>&1
grep -Fqx 'MARIADB_PASSWORD="q\"u\\o$te%#"' "$temp_dir/output/environment"
grep -Fqx 'DEVICE_CLAIM_CODE="binding code 123"' "$temp_dir/output/environment"
grep -Fqx 'MARIADB_HOST="127.0.0.1"' "$temp_dir/output/environment"
grep -Fqx 'MARIADB_PORT="3306"' "$temp_dir/output/environment"
grep -Fqx 'MARIADB_USER="mwd"' "$temp_dir/output/environment"
grep -Fqx 'MARIADB_DATABASE="mwd_dzkz"' "$temp_dir/output/environment"
grep -Fqx "TLS_CERT=\"$temp_dir/cert\"" "$temp_dir/output/environment"
grep -Fqx "TLS_KEY=\"$temp_dir/key\"" "$temp_dir/output/environment"
grep -Fq 'app dir%%$"' "$temp_dir/output/service"
grep -Fq 'app dir%%$$\"/main.ts' "$temp_dir/output/service"
[[ "$(stat -c '%a' "$temp_dir/output/environment")" == 600 ]]
[[ "$(stat -c '%a' "$temp_dir/output/service")" == 644 ]]
[[ "$(cat "$temp_dir/systemctl.log")" == $'daemon-reload\nenable mwd-dzkz-server.service\nrestart mwd-dzkz-server.service' ]]
if command -v systemd-analyze >/dev/null; then
    cp -- "$temp_dir/output/service" "$temp_dir/output/mwd-dzkz-server.service"
    systemd-analyze verify "$temp_dir/output/mwd-dzkz-server.service"
fi

before="$(cat "$temp_dir/systemctl.log")"
FAKE_NONROOT=1 bash "$script" --generate "$temp_dir/generated" > "$temp_dir/result.log" 2>&1
[[ "$(cat "$temp_dir/systemctl.log")" == "$before" ]]
grep -Fqx 'User=serviceuser' "$temp_dir/generated/mwd-dzkz-server.service"
grep -Fqx "EnvironmentFile=$temp_dir/config/mwd-dzkz-server.env" "$temp_dir/generated/mwd-dzkz-server.service"
grep -Fqx 'MARIADB_PASSWORD="q\"u\\o$te%#"' "$temp_dir/generated/mwd-dzkz-server.env"
[[ "$(stat -c '%a' "$temp_dir/generated/mwd-dzkz-server.env")" == 600 ]]
[[ "$(stat -c '%a' "$temp_dir/generated/mwd-dzkz-server.service")" == 644 ]]
if FAKE_NONROOT=1 bash "$script" --generate "$temp_dir/generated" > "$temp_dir/result.log" 2>&1; then
    printf 'Generated files were overwritten\n' >&2
    exit 1
fi
grep -Fq 'Output files already exist' "$temp_dir/result.log"

TLS_CERT='' TLS_KEY='' bash "$script" > "$temp_dir/result.log" 2>&1
grep -Fqx 'TLS_CERT=""' "$temp_dir/output/environment"
grep -Fqx 'TLS_KEY=""' "$temp_dir/output/environment"
grep -Fq 'bundled development credential' "$temp_dir/result.log"
TLS_CERT='' bash "$script" > "$temp_dir/result.log" 2>&1
grep -Fqx 'TLS_CERT=""' "$temp_dir/output/environment"
grep -Fqx "TLS_KEY=\"$temp_dir/key\"" "$temp_dir/output/environment"
TLS_KEY='' bash "$script" > "$temp_dir/result.log" 2>&1
grep -Fqx "TLS_CERT=\"$temp_dir/cert\"" "$temp_dir/output/environment"
grep -Fqx 'TLS_KEY=""' "$temp_dir/output/environment"

if TLS_CERT="$temp_dir/missing" bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Missing configured TLS certificate was accepted\n' >&2
    exit 1
fi
grep -Fq 'TLS_CERT must be an absolute, readable certificate path' "$temp_dir/result.log"

if MARIADB_PORT=65536 bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Invalid port was accepted\n' >&2
    exit 1
fi
grep -Fq 'MARIADB_PORT must be between 1 and 65535' "$temp_dir/result.log"

if DEVICE_CLAIM_CODE=short bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Short binding code was accepted\n' >&2
    exit 1
fi
grep -Fq 'DEVICE_CLAIM_CODE must be at least 12 characters' "$temp_dir/result.log"

if SERVICE_USER=root bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Root service account was accepted\n' >&2
    exit 1
fi
grep -Fq 'SERVICE_USER must not be root' "$temp_dir/result.log"

if MARIADB_HOST=$'bad\nhost' bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Multiline environment variable was accepted\n' >&2
    exit 1
fi
grep -Fq 'MARIADB_HOST must not contain a newline' "$temp_dir/result.log"

if FAIL_RESTART=1 bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'systemctl failure was ignored\n' >&2
    exit 1
fi
if grep -Fq 'Service installed.' "$temp_dir/result.log"; then
    printf 'Failed installation reported success\n' >&2
    exit 1
fi

printf 'existing configuration' > "$temp_dir/config/mwd-dzkz-server.env"
if bash "$script" > "$temp_dir/result.log" 2>&1; then
    printf 'Existing configuration was replaced without confirmation\n' >&2
    exit 1
fi
grep -Fq 'Existing service files require interactive confirmation' "$temp_dir/result.log"
[[ "$(cat "$temp_dir/config/mwd-dzkz-server.env")" == 'existing configuration' ]]

printf 'Systemd installer tests passed\n'
)

if [[ $# -eq 2 ]]; then
    bash "$script" --generate "$2"
fi
