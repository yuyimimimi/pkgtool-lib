#!/usr/bin/env bash
# Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
# Verifies that the HTTP capability library exports only the approved root API.
set -euo pipefail

library="${1:?manager static library path is required}"
actual="$(mktemp)"
expected="$(mktemp)"
trap 'rm -f "$actual" "$expected"' EXIT

nm -g --defined-only "$library" |
  awk '$2 == "T" { print $3 }' |
  grep '^pkgtool_http_' |
  LC_ALL=C sort >"$actual"

cat >"$expected" <<'SYMBOLS'
pkgtool_http_connection_config_init
pkgtool_http_connection_release
pkgtool_http_connection_request
pkgtool_http_connection_send
pkgtool_http_connection_set_callbacks
pkgtool_http_connection_start
pkgtool_http_connection_status
pkgtool_http_manager_init
pkgtool_http_manager_release
pkgtool_http_server_config_init
pkgtool_http_server_count
pkgtool_http_server_create
pkgtool_http_server_exists
pkgtool_http_server_register
pkgtool_http_server_remove
pkgtool_http_server_start
pkgtool_http_server_status
pkgtool_http_server_stop
pkgtool_http_server_stop_force
SYMBOLS

diff -u "$expected" "$actual"
