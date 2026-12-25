#!/usr/bin/env bash
set -euo pipefail
[[ $EUID = 0 && $# -ge 2 ]] || { echo "sudo bash firewall.sh ADMIN_IP PRIVATE_IP [TESTER_IP ...]" >&2; exit 1; }
admin=$1
nic=$2
shift 2
python3 - "$admin" "$nic" "$@" <<'PY'
import ipaddress
import sys
for n, raw in enumerate(sys.argv[1:]):
    ip = ipaddress.IPv4Address(raw)
    if not (ip.is_private if n == 1 else ip.is_global) or ip.is_multicast or ip.is_loopback or ip.is_unspecified:
        sys.exit("Expected individual public sources and the private NIC address")
PY
ip -4 -o addr show scope global | awk '{split($4,a,"/");print a[1]}' | grep -Fxq "$nic"
[[ ${SSH_CONNECTION%% *} = "$admin" ]] || { echo "Current SSH source differs" >&2; exit 1; }
# 仅用于全新专用主机，不清空现有规则。
export LC_ALL=C
ufw show added | grep -Fq '(None)' || { echo "Review existing rules manually" >&2; exit 1; }
ufw allow proto tcp from "$admin" to "$nic" port 22
for source in "$admin" "$@"; do
    ufw allow proto tcp from "$source" to "$nic" port 18443
done
ufw default deny incoming
ufw --force enable
ufw status verbose
