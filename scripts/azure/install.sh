#!/usr/bin/env bash
set -euo pipefail
umask 027
cd -- "$(dirname -- "$0")"
[[ $EUID = 0 && ($# = 0 || $# = 2) ]] || { echo "sudo bash install.sh [PRIVATE_IP PUBLIC_IP]" >&2; exit 1; }
base=/opt/cipherchat
cfg=/etc/cipherchat
unit=/etc/systemd/system/cipherchat.service
[[ -d $base/releases && -s $cfg/server.key ]]
sha256sum --check --strict SHA256SUMS
if [[ $# = 2 ]]; then
    [[ ! -e $cfg/listen.env && ! -e $cfg/server.pem && ! -e $base/current ]] ||
        { echo "Use update mode on existing installations" >&2; exit 1; }
    ip -4 -o addr show scope global | awk '{split($4,a,"/");print a[1]}' | grep -Fxq "$1"
    openssl verify -CAfile ca.pem -purpose sslserver -verify_ip "$2" server.pem
    [[ $(openssl pkey -in "$cfg/server.key" -pubout) = "$(openssl x509 -in server.pem -pubkey -noout)" ]]
    install -m 0640 -o root -g cipherchat server.pem ca.pem "$cfg/"
    printf 'CIPHERCHAT_BIND=%s\n' "$1" > "$cfg/listen.env"
    chmod 0600 "$cfg/listen.env"
fi
[[ -s $cfg/listen.env && -s $cfg/server.pem ]]
version=$(sha256sum chat_server libcipherchat_crypto.so | sha256sum | cut -c1-20)
release=$base/releases/$version
if [[ ! -e $release ]]; then
    folder=$(mktemp -d "$base/releases/.incoming.XXXXXXXX")
    install -m 0755 chat_server "$folder/"
    install -m 0644 libcipherchat_crypto.so "$folder/"
    chmod 0755 "$folder"
    mv -T "$folder" "$release"
fi
cmp chat_server "$release/chat_server"
cmp libcipherchat_crypto.so "$release/libcipherchat_crypto.so"
libs=$(runuser -u cipherchat -- ldd "$release/chat_server")
if grep -Fq 'not found' <<<"$libs"; then echo "Missing dependency" >&2; exit 1; fi
previous=$(readlink "$base/current" || true)
switch() {
    ln -sfn "$1" "$base/current.new"
    mv -Tf "$base/current.new" "$base/current"
}
if [[ -f $unit ]]; then install -m 0644 "$unit" "$base/previous.service"; fi
install -m 0644 cipherchat.service "$unit"
switch "$release"
systemctl daemon-reload
systemctl enable cipherchat.service
if [[ $# = 2 ]]; then
    echo "Staged $version. Free port 18443 before starting cipherchat.service."
    exit 0
fi
healthy() {
    systemctl is-active --quiet cipherchat.service || return 1
    local ip pid
    ip=$(cut -d= -f2 "$cfg/listen.env")
    pid=$(systemctl show cipherchat.service -p MainPID --value)
    ss -H -lntp "sport = :18443" | grep -F "$ip:18443 " | grep -Fq "pid=$pid,"
}
if systemctl restart cipherchat.service; then
    for i in {1..30}; do
        if healthy; then echo "Running $version"; exit 0; fi
        sleep 0.25
    done
fi
echo "Update failed, restoring previous executable and service definition" >&2
if [[ -n $previous && -d $previous ]]; then
    switch "$previous"
    install -m 0644 "$base/previous.service" "$unit"
    systemctl daemon-reload
    systemctl restart cipherchat.service
fi
exit 1
