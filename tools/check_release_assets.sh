#!/usr/bin/env bash
# Check that release.yml gates publishing on every package the updater selects:
#   - zwriter-<version>-Linux-amd64.deb
#   - zwriter-<version>-Darwin.dmg
#   - zwriter-<version>-Darwin-x86_64.dmg
#   - SHA256SUMS
#   - SHA256SUMS.minisig
set -euo pipefail
cd "$(dirname "$0")/.."

version="$(sed -nE 's/^project\(zwriter VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt | head -n1)"
workflow=.github/workflows/release.yml

fail=0
need() {
  if ! grep -Fq "$1" "$workflow"; then
    echo "::error::check_release_assets: $workflow does not mention $1" >&2
    fail=1
  fi
}

need 'zwriter-${version}-Linux-amd64.deb'
need 'zwriter-${version}-Darwin.dmg'
need 'zwriter-${version}-Darwin-x86_64.dmg'
need 'SHA256SUMS'
need 'SHA256SUMS.minisig'
need 'tools/release_asset_gate.sh'

if ! grep -q '^  asset-gate:' "$workflow"; then
  echo "::error::check_release_assets: $workflow has no asset-gate job" >&2
  fail=1
fi

if ! grep -qE '^    needs: \[linux, macos, macos-intel, asset-gate\]' "$workflow"; then
  echo "::error::check_release_assets: publish job must need [linux, macos, macos-intel, asset-gate]" >&2
  fail=1
fi

if [ "$fail" -ne 0 ]; then
  exit 1
fi
echo "check_release_assets: OK (zwriter-${version}-Linux-amd64.deb, zwriter-${version}-Darwin.dmg, zwriter-${version}-Darwin-x86_64.dmg, SHA256SUMS, SHA256SUMS.minisig)"
