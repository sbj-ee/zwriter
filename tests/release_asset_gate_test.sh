#!/usr/bin/env bash
# Test tools/release_asset_gate.sh and tools/check_release_assets.sh.
# Needs minisign and sha256sum. Nothing leaves this machine.
set -euo pipefail

src="$(cd "$(dirname "$0")/.." && pwd)"
t="$(mktemp -d)"
trap 'rm -rf "$t"' EXIT

# 1. check_release_assets.sh passes on the real repository.
"$src/tools/check_release_assets.sh"
echo "PASS  check_release_assets.sh on repo"

# Set up an isolated repo copy with a throwaway minisign key for gate tests.
mkdir -p "$t/repo/tools" "$t/repo/src"
cp "$src/tools/release_asset_gate.sh" "$src/tools/sign_sums.sh" "$t/repo/tools/"
chmod +x "$t/repo/tools/release_asset_gate.sh" "$t/repo/tools/sign_sums.sh"

printf 'test\ntest\n' | minisign -G -E -p "$t/key.pub" -s "$t/key" >/dev/null 2>&1 ||
  printf 'test\ntest\n' | minisign -G -p "$t/key.pub" -s "$t/key" >/dev/null 2>&1
printf 'const char kUpdateSigningPublicKey[] = "%s";\n' "$(tail -1 "$t/key.pub")" > "$t/repo/src/UpdateSigningKey.cpp"

export MINISIGN_SECRET_KEY MINISIGN_PASSWORD=test
MINISIGN_SECRET_KEY="$(cat "$t/key")"

v="9.9.9"
tag="v9.9.9"
deb="zwriter-${v}-Linux-amd64.deb"
arm="zwriter-${v}-Darwin.dmg"
intel="zwriter-${v}-Darwin-x86_64.dmg"

make_dist() {
  local d="$1"
  rm -rf "$d"
  mkdir -p "$d/zwriter-release-linux" "$d/zwriter-release-macos" "$d/zwriter-release-macos-intel"
  echo "deb" > "$d/zwriter-release-linux/$deb"
  echo "arm" > "$d/zwriter-release-macos/$arm"
  echo "intel" > "$d/zwriter-release-macos-intel/$intel"
}

make_out() {
  local d="$1"
  local sign_tag="${2:-$tag}"
  rm -rf "$d"
  mkdir -p "$d"
  echo "deb" > "$d/$deb"
  echo "arm" > "$d/$arm"
  echo "intel" > "$d/$intel"
  (cd "$d" && sha256sum "$deb" "$arm" "$intel" > SHA256SUMS)
  "$t/repo/tools/sign_sums.sh" "$d" "$sign_tag" >/dev/null 2>&1
}

expect_fail() {
  local label="$1"
  shift
  if "$@" > "$t/log" 2>&1; then
    echo "FAIL  $label (unexpectedly succeeded)"
    cat "$t/log"
    exit 1
  fi
  echo "PASS  $label"
}

# 2. --dist mode tests
make_dist "$t/dist"
"$t/repo/tools/release_asset_gate.sh" --dist "$t/dist" "$v" >/dev/null
echo "PASS  --dist accepts all three packages"

make_dist "$t/dist"
rm "$t/dist/zwriter-release-macos/$arm"
expect_fail "--dist rejects missing arm64 DMG" "$t/repo/tools/release_asset_gate.sh" --dist "$t/dist" "$v"

make_dist "$t/dist"
rm "$t/dist/zwriter-release-macos-intel/$intel"
expect_fail "--dist rejects missing Intel DMG" "$t/repo/tools/release_asset_gate.sh" --dist "$t/dist" "$v"

make_dist "$t/dist"
rm "$t/dist/zwriter-release-linux/$deb"
expect_fail "--dist rejects missing Linux deb" "$t/repo/tools/release_asset_gate.sh" --dist "$t/dist" "$v"

make_dist "$t/dist"
echo "extra" > "$t/dist/zwriter-release-macos/extra.dmg"
expect_fail "--dist rejects unexpected extra package" "$t/repo/tools/release_asset_gate.sh" --dist "$t/dist" "$v"

# 3. --out mode tests
make_out "$t/out"
"$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag" >/dev/null
echo "PASS  --out accepts all five verified assets"

make_out "$t/out"
rm "$t/out/$arm"
expect_fail "--out rejects missing arm64 DMG" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

make_out "$t/out"
rm "$t/out/$intel"
expect_fail "--out rejects missing Intel DMG" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

make_out "$t/out"
rm "$t/out/SHA256SUMS.minisig"
expect_fail "--out rejects missing minisig" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

make_out "$t/out"
(cd "$t/out" && sha256sum "$deb" "$arm" > SHA256SUMS)
"$t/repo/tools/sign_sums.sh" "$t/out" "$tag" >/dev/null 2>&1
expect_fail "--out rejects SHA256SUMS missing Intel DMG" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

make_out "$t/out" "v9.9.8"
expect_fail "--out rejects signature for another tag" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

make_out "$t/out"
echo "stray" > "$t/out/extra.txt"
expect_fail "--out rejects unexpected extra file" "$t/repo/tools/release_asset_gate.sh" --out "$t/out" "$tag"

echo OK
