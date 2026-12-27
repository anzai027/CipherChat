#!/bin/bash
set -euo pipefail
base="$PWD/build/apple"
source="$base/downloads"
out="$base/qt"
case "${1:-all}" in prepare|simulator|device|project|all) ;; *) exit 2 ;; esac
mkdir -p "$out" evidence
prepare() {
if command -v 7zz >/dev/null; then seven=7zz; else seven=7z; fi
while read -r kit digest archive; do
    [[ $archive == *qtbase-* ]] || continue
    "$seven" x -y -o"$out/$kit" "$source/$archive" >/dev/null
done <scripts/apple/qt.lock
tar -xJf "$source/qtbase-everywhere-src-6.12.1.tar.xz" -C "$base" qtbase-everywhere-src-6.12.1/src/plugins/tls
assets="$base/Assets.xcassets/AppIcon.appiconset"
mkdir -p "$assets"
echo '{"info":{"author":"xcode","version":1}}' >"$base/Assets.xcassets/Contents.json"
echo '{"images":[{"filename":"Icon.png","idiom":"universal","platform":"ios","size":"1024x1024"}],"info":{"author":"xcode","version":1}}' >"$assets/Contents.json"
xcrun swift scripts/apple/icons.swift "$assets/Icon.png"
}
if [[ ${1:-all} == prepare || ${1:-all} == all ]]; then prepare; fi
if [[ ${1:-all} == prepare ]]; then exit 0; fi
host=$(find "$out/mac" -name Qt6Config.cmake -print -quit)
host=${host%/lib/cmake/Qt6/Qt6Config.cmake}
test -x "$host/libexec/moc"
echo "Host tools: $host"

compile() {
    local sdk=$1 kit=$2 signing=NO personal=OFF
    local build="$base/$sdk"
    local qt
    if [[ $sdk == iphonesimulator ]]; then signing=YES; fi
    if [[ ${3:-} == project ]]; then
        test -z "${GITHUB_ACTIONS:-}"
        signing=YES
        personal=ON
        build="$base/personal"
    fi
    qt=$(find "$out/$kit" -name qt.toolchain.cmake -print -quit)
    test -f "$qt"
    echo "Configuring $sdk from $qt"
    cmake -S . -B "$build" -G Xcode -DCMAKE_TOOLCHAIN_FILE="$qt" \
        -DQT_HOST_PATH="$host" -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED="$signing" \
        -DCMAKE_OSX_SYSROOT="$sdk" -DAPPLE_SDK="$sdk" -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO \
        -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED="$signing" -DCIPHERCHAT_XCODE_PERSONAL="$personal"
    if [[ $personal == ON ]]; then return; fi
    cmake --build "$build" --config Release --target cipherchat --parallel 3 -- \
        -sdk "$sdk" CODE_SIGNING_ALLOWED="$signing" CODE_SIGNING_REQUIRED="$signing" \
        CURRENT_PROJECT_VERSION="${GITHUB_RUN_NUMBER:-1}" -quiet
    app=$(find "$build" -name CipherChat.app -type d -print -quit)
    test -n "$app"
    plutil -lint "$app/Info.plist"
    xcrun vtool -show-build "$app/CipherChat" | tee "evidence/$sdk-platform.log"
    otool -L "$app/CipherChat" | tee "evidence/$sdk-link.log"
    python3 scripts/apple/links.py "evidence/$sdk-link.log"
    xcrun lipo "$app/CipherChat" -verify_arch arm64
    xcrun nm -j "$app/CipherChat" > "$build/symbols.txt"
    if grep -E 'QQmlEngine|QQuickWindow|QGuiApplication|QQuickItem|_qt_main' "$build/symbols.txt"; then
        echo "Unexpected Qt UI runtime" >&2
        exit 1
    fi
    grep -q 'SwiftUI' "evidence/$sdk-link.log"
    grep -q 'UIKit' "evidence/$sdk-link.log"
    echo "PASS native UIKit + SwiftUI, no Qt UI symbols"
}
if [[ ${1:-all} == project ]]; then
    compile iphoneos device project
    exit 0
fi
if [[ ${1:-all} == simulator || ${1:-all} == all ]]; then
compile iphonesimulator simulator_arm64
sim="$app"
grep -Eq 'platform +IOSSIMULATOR' evidence/iphonesimulator-platform.log
codesign --verify --strict --verbose "$sim"
codesign --display --verbose=2 "$sim" 2>&1 | tee evidence/simulator-signature.log
plutil -p "$sim/Info.plist" >evidence/iphonesimulator-info.log
echo "$sim" > "$base/simulator.path"
fi
if [[ ${1:-all} == device || ${1:-all} == all ]]; then
compile iphoneos device
grep -Eq 'platform +IOS$' evidence/iphoneos-platform.log
if codesign -d "$app/CipherChat" 2>/dev/null; then codesign --remove-signature "$app/CipherChat"; fi
plutil -p "$app/Info.plist" >evidence/iphoneos-info.log
python3 scripts/apple/package.py "$app" evidence/CipherChat-unsigned-arm64.ipa
fi
