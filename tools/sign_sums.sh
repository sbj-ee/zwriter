#!/usr/bin/env bash
# Sign DIR/SHA256SUMS with the release key and check the signature against the
# public key in src/UpdateSigningKey.cpp, so a release the app can't verify
# never goes out. Used by .github/workflows/release.yml; see docs/RELEASING.md.
#
#   MINISIGN_SECRET_KEY=… MINISIGN_PASSWORD=… tools/sign_sums.sh DIR TAG
#
# MINISIGN_SECRET_KEY is the whole minisign.key file. Needs minisign.
set -euo pipefail

dir="${1:?usage: $0 DIR TAG}"
tag="${2:?usage: $0 DIR TAG}"
root="$(cd "$(dirname "$0")/.." && pwd)"

(cd "$dir" && sha256sum -c SHA256SUMS)

if [[ -z "${MINISIGN_SECRET_KEY:-}" ]]; then
  echo "::error::Secret MINISIGN_SECRET_KEY is not set: refusing to publish an unsigned release (see docs/RELEASING.md)"
  exit 1
fi
pub="$(sed -n 's/.*kUpdateSigningPublicKey\[\] = "\(RW[A-Za-z0-9+/=]*\)".*/\1/p' "$root/src/UpdateSigningKey.cpp")"
if [[ -z "$pub" ]]; then
  echo "::error::src/UpdateSigningKey.cpp has no public key yet: paste the minisign public key first (docs/RELEASING.md)"
  exit 1
fi

key="$(mktemp)" # mode 0600
trap 'rm -f "$key"' EXIT
printf '%s\n' "$MINISIGN_SECRET_KEY" > "$key"
printf '%s\n' "${MINISIGN_PASSWORD:-}" \
  | minisign -S -s "$key" -m "$dir/SHA256SUMS" -t "zwriter $tag SHA256SUMS"
minisign -V -P "$pub" -m "$dir/SHA256SUMS" -x "$dir/SHA256SUMS.minisig"
