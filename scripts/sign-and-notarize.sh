#!/usr/bin/env bash
# Signs and notarizes Chordsmith bundles when the Developer ID secrets are present.
# Unsigned builds skip this script entirely.
set -euo pipefail

: "${MACOS_CERT_P12_BASE64:?}"
: "${MACOS_CERT_PASSWORD:?}"
: "${APPLE_API_KEY_P8_BASE64:?}"
: "${APPLE_API_KEY_ID:?}"
: "${APPLE_API_ISSUER_ID:?}"
: "${APPLE_TEAM_ID:?}"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "$MACOS_CERT_P12_BASE64" | base64 --decode > "$WORK/cert.p12"
echo "$APPLE_API_KEY_P8_BASE64" | base64 --decode > "$WORK/AuthKey.p8"
chmod 600 "$WORK/cert.p12" "$WORK/AuthKey.p8"

KEYCHAIN="$WORK/chordsmith.keychain-db"
KEYCHAIN_PASS="$(openssl rand -base64 24)"
security create-keychain -p "$KEYCHAIN_PASS" "$KEYCHAIN"
security set-keychain-settings -lut 21600 "$KEYCHAIN"
security unlock-keychain -p "$KEYCHAIN_PASS" "$KEYCHAIN"
security import "$WORK/cert.p12" -k "$KEYCHAIN" -P "$MACOS_CERT_PASSWORD" -T /usr/bin/codesign -T /usr/bin/security
security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$KEYCHAIN_PASS" "$KEYCHAIN" >/dev/null
security list-keychains -d user -s "$KEYCHAIN" $(security list-keychains -d user | tr -d '"')

IDENTITY="$(security find-identity -v -p codesigning "$KEYCHAIN" | sed -n 's/.*"\(Developer ID Application:[^"]*\)"/\1/p' | head -n 1)"
if [ -z "$IDENTITY" ]; then
    echo "No Developer ID Application identity was found in the imported certificate." >&2
    exit 1
fi
echo "Signing with: $IDENTITY"

sign_bundle() {
    local bundle="$1"
    if [ ! -e "$bundle" ]; then
        echo "Missing bundle: $bundle" >&2
        exit 1
    fi
    # Sign nested Mach-O files first, then the bundle.
    while IFS= read -r -d '' bin; do
        codesign --force --options runtime --timestamp --sign "$IDENTITY" "$bin"
    done < <(find "$bundle" -type f -perm +111 -print0)
    codesign --force --options runtime --timestamp --sign "$IDENTITY" "$bundle"
    codesign --verify --verbose=2 "$bundle"
}

DIST="$ROOT/dist"
sign_bundle "$DIST/Chordsmith.vst3"
sign_bundle "$DIST/Chordsmith.component"
sign_bundle "$DIST/Chordsmith.app"

submit_and_staple() {
    local bundle="$1"
    local zip="$2"
    ditto -c -k --keepParent "$bundle" "$zip"
    xcrun notarytool submit "$zip" \
        --key "$WORK/AuthKey.p8" \
        --key-id "$APPLE_API_KEY_ID" \
        --issuer "$APPLE_API_ISSUER_ID" \
        --wait
    xcrun stapler staple "$bundle"
    xcrun stapler validate "$bundle"
}

submit_and_staple "$DIST/Chordsmith.vst3" "$WORK/Chordsmith.vst3.zip"
submit_and_staple "$DIST/Chordsmith.component" "$WORK/Chordsmith.component.zip"
submit_and_staple "$DIST/Chordsmith.app" "$WORK/Chordsmith.app.zip"

security delete-keychain "$KEYCHAIN" || true
echo "Signed, notarized, and stapled."
