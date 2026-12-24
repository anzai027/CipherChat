#!/usr/bin/env bash
set -euo pipefail
umask 077
[[ $EUID = 0 ]] || { echo "Use sudo" >&2; exit 1; }
if ! id cipherchat >/dev/null 2>&1; then
    useradd --system --user-group --home-dir /var/lib/cipherchat --no-create-home --shell /usr/sbin/nologin cipherchat
fi
[[ $(id -u cipherchat) != 0 && $(id -gn cipherchat) = cipherchat &&
   $(getent passwd cipherchat | cut -d: -f7) = /usr/sbin/nologin ]]
install -d -m 0755 -o root -g root /opt/cipherchat /opt/cipherchat/releases
install -d -m 0750 -o root -g cipherchat /etc/cipherchat
install -d -m 0700 -o cipherchat -g cipherchat /var/lib/cipherchat /var/lib/cipherchat/attachments
cd /etc/cipherchat
if [[ ! -e server.key ]]; then
    [[ ! -e server.pem ]] || { echo "Missing original key" >&2; exit 1; }
    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out server.key.tmp
    mv server.key.tmp server.key
fi
chown root:cipherchat server.key
chmod 0640 server.key
openssl req -new -sha256 -key server.key -subj '/CN=CipherChat Server' -out server.csr
openssl req -in server.csr -verify -noout
chmod 0644 server.csr
sha256sum server.csr
