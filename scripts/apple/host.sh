#!/bin/bash
# 只供双机测试，模拟器轮流关机时让同一台回环测试服务保留待投递密文。
set -euo pipefail
base="$PWD/build/apple"
dest="$base/macos"
source="$base/downloads"
work="$base/host-work"
mkdir -p "$work" "$dest/lib" "$base/tools"
case "${1:-}" in
    deps)
        unzip -oq "$source/protoc-33.5-osx-aarch_64.zip" -d "$base/tools"
        export PROTOC="$base/tools/bin/protoc"
        export CARGO_TARGET_DIR="$base/cargo"
        rustup toolchain install 1.98.1 --profile minimal
        cargo +1.98.1 rustc --locked --manifest-path src/crypto/rust/Cargo.toml --release --lib \
            --target aarch64-apple-darwin --crate-type staticlib
        cp "$CARGO_TARGET_DIR/aarch64-apple-darwin/release/libcipherchat_crypto.a" "$dest/lib/"
        (
            cd "$work"
            tar xzf "$source/libsodium-1.0.22.tar.gz"
            cd libsodium-1.0.22
            ./configure --disable-shared --enable-static --disable-dependency-tracking --prefix="$dest"
            make -j3
            make install
        )
        (
            cd "$work"
            tar xzf "$source/openssl-3.5.10.tar.gz"
            cd openssl-3.5.10
            ./Configure darwin64-arm64-cc no-shared no-tests no-module no-apps \
                --prefix="$dest" --openssldir="$dest/ssl" --libdir=lib
            make -j3 build_libs
            make install_dev
        )
        ;;
    server)
        for library in crypto ssl sodium cipherchat_crypto; do
            xcrun lipo "$dest/lib/lib$library.a" -verify_arch arm64
        done
        qt=$(find "$base/qt/mac" -name Qt6Config.cmake -print -quit)
        qt=${qt%/lib/cmake/Qt6/Qt6Config.cmake}
        test -f "$qt/plugins/sqldrivers/libqsqlite.dylib"
        cmake -S scripts/apple/host -B "$base/host" -G Ninja -DCMAKE_PREFIX_PATH="$qt" \
            -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
        cmake --build "$base/host" -j3
        xcrun vtool -show-build "$base/host/sandbox" | tee evidence/host-service.log
        grep -E 'platform +MACOS$' evidence/host-service.log
        printf '%s\n' "$qt/plugins" >"$base/host/plugins"
        ;;
    *) exit 2 ;;
esac
