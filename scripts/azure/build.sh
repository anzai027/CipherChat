#!/usr/bin/env bash
set -euo pipefail
umask 022
cd -- "$(dirname -- "$0")/../.."
[[ $(uname -s) = Linux && $(uname -m) = x86_64 ]] || exit 1
out=${1:-build/linux}
jobs=${JOBS:-1}
[[ $jobs =~ ^[1-9][0-9]*$ ]] || { echo "Invalid JOBS" >&2; exit 1; }
export CARGO_BUILD_JOBS=$jobs
rustc --version
cmake -S . -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCIPHERCHAT_SERVER_ONLY=ON -DBUILD_TESTING=ON
cmake --build "$out" --parallel "$jobs"
ctest --test-dir "$out" --no-tests=error --output-on-failure
stage=$(mktemp -d "$out/package.XXXXXXXX")
cmake --install "$out" --prefix "$stage"
python3 tests/listener.py "$stage/bin/chat_server"
install -m 0644 scripts/azure/{install.sh,cipherchat.service,prepare.sh,firewall.sh} "$stage/bin/"
(
    cd "$stage/bin"
    sha256sum chat_server libcipherchat_crypto.so cipherchat.service install.sh > SHA256SUMS
    sha256sum --check --strict SHA256SUMS
)
printf 'Bundle: %s\n' "$(realpath "$stage/bin")"
