#!/bin/bash
set -euo pipefail
original=0ec0d4f30f8f0f8c03484fe181034888c7ba30ab
base="$PWD/build/apple"
checkout="$PWD/build/legacy"
test "$(git -C "$checkout" rev-parse HEAD)" = "$original"
test -z "$(git -C "$checkout" status --porcelain --untracked-files=no)"
for dependency in scripts/apple/qt.lock scripts/apple/fetch.py scripts/apple/native.sh src/crypto/rust; do
    diff -qr "$checkout/$dependency" "$dependency"
done
(
    cd "$checkout"
    mkdir -p build/apple
    ln -s "$base/downloads" build/apple/downloads
    ln -s "$base/native" build/apple/native
    export GITHUB_RUN_NUMBER=17
    bash scripts/apple/build.sh simulator
    app=$(cat build/apple/simulator.path)
    test "$(plutil -extract CFBundleVersion raw "$app/Info.plist")" = 17
    test "$(plutil -extract CFBundleIdentifier raw "$app/Info.plist")" = org.cipherchat.mobile
    mkdir "$base/products"
    ditto "$app" "$base/products/CipherChat.app"
    codesign --verify --strict "$base/products/CipherChat.app"
    printf '%s\n' "$original" > "$base/products/source.txt"
    printf 'rebuilt-from-source\n' > "$base/products/source-rebuild.txt"
)
echo "PASS v17 simulator rebuilt from original source, original binary NOT cached"
