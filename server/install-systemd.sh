#!/usr/bin/env bash
set -euo pipefail

generate_only=0
output_dir=""
if [[ $# -ne 0 ]]; then
    if [[ $# -ne 2 || "$1" != --generate || -z "$2" ]]; then
        printf 'Usage: %s [--generate OUTPUT_DIR]\n' "$0" >&2
        exit 1
    fi
    generate_only=1
    output_dir="$2"
fi

# Configure these defaults or override them before running the script.
APP_DIR="${APP_DIR:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)}"
NODE_BIN="${NODE_BIN:-$(command -v node || true)}"
SERVICE_USER="${SERVICE_USER:-${SUDO_USER:-}}"
MARIADB_HOST="${MARIADB_HOST:-127.0.0.1}"
MARIADB_PORT="${MARIADB_PORT:-3306}"
MARIADB_USER="${MARIADB_USER:-mwd}"
MARIADB_PASSWORD="${MARIADB_PASSWORD:-mwdhuang}"
MARIADB_DATABASE="${MARIADB_DATABASE:-mwd_dzkz}"
DEVICE_CLAIM_CODE="${DEVICE_CLAIM_CODE:-mwdhuang1234}"
TLS_CERT="${TLS_CERT:-}"
TLS_KEY="${TLS_KEY:-}"

service_name="mwd-dzkz-server"
unit_path="/etc/systemd/system/${service_name}.service"
env_path="/etc/${service_name}.env"

fail() {
    printf 'Error: %s\n' "$*" >&2
    exit 1
}

if (( ! generate_only )); then
    if [[ "$(id -u)" != 0 ]]; then
        fail "Run this script as root, for example with sudo."
    fi
    command -v systemctl >/dev/null || fail "systemctl is required."
fi
[[ -n "$SERVICE_USER" ]] || fail "Set SERVICE_USER to an existing non-root service account."
service_uid="$(id -u "$SERVICE_USER" 2>/dev/null)" || fail "SERVICE_USER does not exist: $SERVICE_USER"
[[ "$service_uid" != 0 ]] || fail "SERVICE_USER must not be root."
[[ "$APP_DIR" = /* && -f "$APP_DIR/main.ts" ]] || fail "APP_DIR must be an absolute path to the server directory."
[[ "$APP_DIR" != *' ' && "$APP_DIR" != *$'\t' && "$APP_DIR" != *\\ ]] \
    || fail "APP_DIR must not end in whitespace or a backslash."
[[ -d "$APP_DIR/node_modules/mariadb" ]] || fail "Install server dependencies before running this script."
[[ "$NODE_BIN" = /* && -x "$NODE_BIN" ]] || fail "NODE_BIN must be the absolute path to an executable Node.js."
"$NODE_BIN" --experimental-strip-types -e \
    'const [major, minor] = process.versions.node.split(".").map(Number); process.exit(major > 22 || (major === 22 && minor >= 6) ? 0 : 1)' \
    || fail "Node.js 22.6 or later with --experimental-strip-types is required."
[[ "$MARIADB_PORT" =~ ^[0-9]{1,5}$ ]] && (( 10#$MARIADB_PORT >= 1 && 10#$MARIADB_PORT <= 65535 )) \
    || fail "MARIADB_PORT must be between 1 and 65535."
if [[ -n "$TLS_CERT" ]]; then
    [[ "$TLS_CERT" = /* && -r "$TLS_CERT" ]] || fail "TLS_CERT must be an absolute, readable certificate path."
else
    [[ -r "$APP_DIR/development-cert.pem" ]] || fail "Default development certificate is not readable."
fi
if [[ -n "$TLS_KEY" ]]; then
    [[ "$TLS_KEY" = /* && -r "$TLS_KEY" ]] || fail "TLS_KEY must be an absolute, readable private key path."
else
    [[ -r "$APP_DIR/development-key.pem" ]] || fail "Default development private key is not readable."
fi
if [[ -z "$TLS_CERT" || -z "$TLS_KEY" ]]; then
    printf 'Warning: an empty TLS_CERT or TLS_KEY uses a bundled development credential; do not use it in production.\n' >&2
fi

if [[ -z "$MARIADB_PASSWORD" || -z "$DEVICE_CLAIM_CODE" ]]; then
    [[ -t 0 ]] || fail "Set MARIADB_PASSWORD and DEVICE_CLAIM_CODE when running non-interactively."
    if [[ -z "$MARIADB_PASSWORD" ]]; then
        read -r -s -p "MariaDB password: " MARIADB_PASSWORD
        printf '\n'
    fi
    if [[ -z "$DEVICE_CLAIM_CODE" ]]; then
        read -r -s -p "Device binding code (at least 12 characters): " DEVICE_CLAIM_CODE
        printf '\n'
    fi
fi
[[ -n "$MARIADB_PASSWORD" ]] || fail "MARIADB_PASSWORD must not be empty."
[[ ${#DEVICE_CLAIM_CODE} -ge 12 ]] || fail "DEVICE_CLAIM_CODE must be at least 12 characters."

for name in APP_DIR NODE_BIN SERVICE_USER MARIADB_HOST MARIADB_PORT MARIADB_USER \
    MARIADB_PASSWORD MARIADB_DATABASE DEVICE_CLAIM_CODE TLS_CERT TLS_KEY; do
    value="${!name}"
    [[ "$value" != *$'\n'* && "$value" != *$'\r'* ]] || fail "$name must not contain a newline."
done

umask 077
if (( generate_only )); then
    mkdir -p -- "$output_dir"
    output_unit="$output_dir/${service_name}.service"
    output_env="$output_dir/${service_name}.env"
    if [[ -e "$output_unit" || -L "$output_unit" || -e "$output_env" || -L "$output_env" ]]; then
        fail "Output files already exist; choose an empty output directory."
    fi
elif [[ -e "$unit_path" || -e "$env_path" ]]; then
    [[ -t 0 ]] || fail "Existing service files require interactive confirmation before replacement."
    read -r -p "Replace existing $service_name service files? [y/N] " answer
    [[ "$answer" = y || "$answer" = Y ]] || fail "Installation cancelled."
fi

temp_dir="$(mktemp -d)"
cleanup() {
    rm -f -- "$temp_dir/environment" "$temp_dir/service"
    rmdir -- "$temp_dir"
}
trap cleanup EXIT

env_value() {
    local value="$1"
    value="${value//\\/\\\\}"
    value="${value//\"/\\\"}"
    printf '"%s"' "$value"
}

unit_value() {
    local value="$1"
    value="${value//\\/\\\\}"
    value="${value//\"/\\\"}"
    value="${value//%/%%}"
    printf '"%s"' "$value"
}

unit_literal() {
    local value="${1//%/%%}"
    printf '%s' "$value"
}

exec_value() {
    local value="${1//\$/\$\$}"
    unit_value "$value"
}

{
    for name in MARIADB_HOST MARIADB_PORT MARIADB_USER MARIADB_PASSWORD \
        MARIADB_DATABASE DEVICE_CLAIM_CODE TLS_CERT TLS_KEY; do
        printf '%s=' "$name"
        env_value "${!name}"
        printf '\n'
    done
} > "$temp_dir/environment"

{
    printf '[Unit]\nDescription=MWD device server\nWants=network-online.target\nAfter=network-online.target\n\n'
    printf '[Service]\nType=simple\nUser='
    unit_literal "$SERVICE_USER"
    printf '\nWorkingDirectory='
    unit_literal "$APP_DIR"
    printf '\nEnvironmentFile=%s\nExecStart=' "$env_path"
    exec_value "$NODE_BIN"
    printf ' --experimental-strip-types '
    exec_value "$APP_DIR/main.ts"
    printf '\nRestart=on-failure\nRestartSec=5\n\n[Install]\nWantedBy=multi-user.target\n'
} > "$temp_dir/service"

if (( generate_only )); then
    install -m 600 -- "$temp_dir/environment" "$output_env"
    install -m 644 -- "$temp_dir/service" "$output_unit"
    printf 'Generated service: %s\n' "$output_unit"
    printf 'Generated environment: %s\n' "$output_env"
    printf 'Install the environment at %s and the service at %s before enabling it.\n' "$env_path" "$unit_path"
else
    install -m 600 -- "$temp_dir/environment" "$env_path"
    install -m 644 -- "$temp_dir/service" "$unit_path"
    systemctl daemon-reload
    systemctl enable "${service_name}.service"
    systemctl restart "${service_name}.service"
    printf 'Service installed. Check: systemctl status %s.service\n' "$service_name"
    printf 'Logs: journalctl -u %s.service -f\n' "$service_name"
fi
