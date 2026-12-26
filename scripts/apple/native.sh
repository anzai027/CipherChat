#!/bin/bash
set -euo pipefail
base="$PWD/build/apple"
source="$base/downloads"
export IPHONEOS_DEPLOYMENT_TARGET=18.0
mkdir -p "$base/tools"
unzip -oq "$source/protoc-33.5-osx-aarch_64.zip" -d "$base/tools"
export PROTOC="$base/tools/bin/protoc"
"$PROTOC" --version
rustup toolchain install 1.98.1 --profile minimal --target aarch64-apple-ios --target aarch64-apple-ios-sim
manifest="$PWD/src/crypto/rust/Cargo.toml"
export CARGO_TARGET_DIR="$base/cargo"
cargo +1.98.1 test --lib --locked --release --manifest-path "$manifest"

build() {
    local sdk=$1 rust=$2 openssl=$3 flags=$4
    local dest="$base/native/$sdk" tmp="$base/work/$sdk"
    mkdir -p "$dest/lib" "$tmp"
    cargo +1.98.1 rustc --lib --release --locked --manifest-path "$manifest" \
        --target "$rust" --crate-type staticlib
    cp "$CARGO_TARGET_DIR/$rust/release/libcipherchat_crypto.a" "$dest/lib/"
    (
        cd "$tmp"
        tar xzf "$source/libsodium-1.0.22.tar.gz"
        cd libsodium-1.0.22
        export CC="$(xcrun --sdk "$sdk" --find clang)"
        export CFLAGS="-O2 -arch arm64 -isysroot $(xcrun --sdk "$sdk" --show-sdk-path) $flags"
        export LDFLAGS="$CFLAGS"
        ./configure --host=aarch64-apple-darwin23 --disable-shared --enable-static \
            --disable-dependency-tracking --prefix="$dest"
        make -j3 install
    )
    (
        cd "$tmp"
        tar xzf "$source/openssl-3.5.10.tar.gz"
        cd openssl-3.5.10
        ./Configure "$openssl" "$flags" no-shared no-tests no-module no-apps \
            --prefix="$dest" --openssldir="$dest/ssl" --libdir=lib
        make -j3 build_libs
        make install_dev
    )
    unzip -oq "$source/v2.3.0.zip" -d "$tmp"
    cmake -S "$tmp/zxing-cpp-2.3.0" -B "$tmp/qr" -G Ninja \
        -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_INSTALL_PREFIX="$dest" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=OFF -DZXING_EXAMPLES=OFF -DZXING_WRITERS=OLD -DZXING_READERS=ON
    cmake --build "$tmp/qr" --parallel 3 --target install
    for lib in crypto ssl sodium cipherchat_crypto ZXing; do
        xcrun lipo -verify_arch arm64 "$dest/lib/lib$lib.a"
    done
}

build iphonesimulator aarch64-apple-ios-sim iossimulator-arm64-xcrun -mios-simulator-version-min=18.0
build iphoneos aarch64-apple-ios ios64-xcrun -mios-version-min=18.0
du -sh "$base/native"/*
