#!/usr/bin/env bash
# Release asset gate for zwriter, modeled on zledger's release-asset-gate.sh.
# Refuses to publish unless all expected packages and signatures exist and verify:
#   - zwriter-<version>-Linux-amd64.deb
#   - zwriter-<version>-Darwin.dmg
#   - zwriter-<version>-Darwin-x86_64.dmg
#   - SHA256SUMS (covering all three packages)
#   - SHA256SUMS.minisig (valid minisign signature for this tag)
#
# Usage:
#   tools/release_asset_gate.sh --dist DIST VERSION
#   tools/release_asset_gate.sh --out  OUT_DIR TAG
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"

mode="${1:-}"
dir="${2:-}"
arg="${3:-}"

if [[ -z "$mode" || -z "$dir" || -z "$arg" ]]; then
  echo "usage: $0 --dist DIST VERSION | --out OUT_DIR TAG" >&2
  exit 2
fi

case "$mode" in
  --dist)
    version="$arg"
    linux="zwriter-release-linux/zwriter-${version}-Linux-amd64.deb"
    mac_arm="zwriter-release-macos/zwriter-${version}-Darwin.dmg"
    mac_intel="zwriter-release-macos-intel/zwriter-${version}-Darwin-x86_64.dmg"

    fail=0
    for f in "$linux" "$mac_arm" "$mac_intel"; do
      if [[ ! -s "$dir/$f" ]]; then
        echo "::error::Missing or empty expected release package: $dir/$f" >&2
        fail=1
      fi
    done

    if [[ -d "$dir" ]]; then
      while IFS= read -r -d '' f; do
        rel="${f#"$dir"/}"
        case "$rel" in
          "$linux"|"$mac_arm"|"$mac_intel") ;;
          *)
            echo "::error::Unexpected release package: $rel" >&2
            fail=1
            ;;
        esac
      done < <(find "$dir" -type f \( -name '*.deb' -o -name '*.dmg' \) -print0)
    fi

    if [[ -f "$here/check_release_assets.sh" ]]; then
      "$here/check_release_assets.sh" || fail=1
    fi

    if [[ "$fail" -ne 0 ]]; then
      exit 1
    fi
    echo "release_asset_gate (--dist): OK (all three packages present for ${version})"
    ;;

  --out)
    tag="$arg"
    if [[ ! "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
      echo "::error::Not a release tag: $tag" >&2
      exit 1
    fi
    version="${tag#v}"
    deb="zwriter-${version}-Linux-amd64.deb"
    arm="zwriter-${version}-Darwin.dmg"
    intel="zwriter-${version}-Darwin-x86_64.dmg"

    fail=0
    for f in "$deb" "$arm" "$intel" SHA256SUMS SHA256SUMS.minisig; do
      if [[ ! -s "$dir/$f" ]]; then
        echo "::error::Missing or empty expected release asset: $dir/$f" >&2
        fail=1
      fi
    done

    actual="$(cd "$dir" && find . -maxdepth 1 -type f -exec basename {} \; | LC_ALL=C sort)"
    expected="$(printf '%s\n' "$deb" "$arm" "$intel" SHA256SUMS SHA256SUMS.minisig | LC_ALL=C sort)"
    if [[ "$actual" != "$expected" ]]; then
      echo "::error::Release assets in $dir differ from the expected five:" >&2
      printf '%s\n' "$actual" >&2
      fail=1
    fi

    if [[ "$fail" -ne 0 ]]; then
      exit 1
    fi

    # SHA256SUMS must list all three packages and nothing else, and hashes must match.
    listed="$(awk '{print $2}' "$dir/SHA256SUMS" | LC_ALL=C sort)"
    expected_pkgs="$(printf '%s\n' "$deb" "$arm" "$intel" | LC_ALL=C sort)"
    if [[ "$listed" != "$expected_pkgs" ]]; then
      echo "::error::SHA256SUMS does not cover all three expected packages:" >&2
      cat "$dir/SHA256SUMS" >&2
      exit 1
    fi
    (cd "$dir" && sha256sum -c SHA256SUMS)

    # Signature must verify against the compiled public key for this exact tag.
    pub="$(sed -n 's/.*kUpdateSigningPublicKey\[\] = "\(RW[A-Za-z0-9+/=]*\)".*/\1/p' "$root/src/UpdateSigningKey.cpp")"
    if [[ -z "$pub" ]]; then
      echo "::error::src/UpdateSigningKey.cpp has no public key" >&2
      exit 1
    fi
    comment="$(minisign -V -Q -P "$pub" -m "$dir/SHA256SUMS" -x "$dir/SHA256SUMS.minisig")"
    if [[ "$comment" != "zwriter $tag SHA256SUMS" ]]; then
      echo "::error::SHA256SUMS.minisig trusted comment mismatch: got '$comment', expected 'zwriter $tag SHA256SUMS'" >&2
      exit 1
    fi

    echo "release_asset_gate (--out): OK (all five assets verified for ${tag})"
    ;;

  *)
    echo "usage: $0 --dist DIST VERSION | --out OUT_DIR TAG" >&2
    exit 2
    ;;
esac
