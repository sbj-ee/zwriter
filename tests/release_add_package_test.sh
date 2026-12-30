#!/usr/bin/env bash
# tools/release_add_package.sh never signs a package it can't vouch for. Runs
# against a pretend release folder with a fake `gh` and a throwaway key.
# Needs minisign and sha256sum. Nothing leaves this machine. Each case gets a
# new folder under one temporary folder, which is left for the system to clear.
set -euo pipefail

src="$(cd "$(dirname "$0")/.." && pwd)"
t="$(mktemp -d)"
mkdir -p "$t/repo/tools" "$t/repo/src" "$t/bin" "$t/built"
cp "$src/tools/release_add_package.sh" "$src/tools/sign_sums.sh" "$t/repo/tools/"

# zwriter uses Ed25519 keys: minisign 2 needs -E for one, older versions make nothing else.
printf 'test\ntest\n' | minisign -G -E -p "$t/key.pub" -s "$t/key" >/dev/null 2>&1 ||
  printf 'test\ntest\n' | minisign -G -p "$t/key.pub" -s "$t/key" >/dev/null 2>&1
printf 'const char kUpdateSigningPublicKey[] = "%s";\n' "$(tail -1 "$t/key.pub")" > "$t/repo/src/UpdateSigningKey.cpp"

# gh release view|download|upload on a folder; an attestation is a line in $ATTESTED.
cat > "$t/bin/gh" <<'GH'
#!/usr/bin/env bash
set -euo pipefail
case "$1 $2" in
  "release view")
    if [[ " $* " == *" --json "* ]]; then ls "$RELEASE"; fi ;;
  "release download")
    shift 3
    dir=.
    pats=()
    while (( $# )); do
      case "$1" in
        --dir) dir="$2"; shift 2 ;;
        --pattern) pats+=("$2"); shift 2 ;;
        *) shift ;;
      esac
    done
    for p in "${pats[@]}"; do cp "$RELEASE/$p" "$dir/"; done ;;
  "release upload")
    shift 3
    while (( $# )); do
      case "$1" in
        --repo) shift 2 ;;
        --*) shift ;;
        *) cp "$1" "$RELEASE/"; shift ;;
      esac
    done ;;
  "attestation verify") grep -qxF "$(sha256sum "$3" | cut -d' ' -f1)" "$ATTESTED" ;;
  *) echo "fake gh: $*" >&2; exit 2 ;;
esac
GH
chmod +x "$t/bin/gh"

export PATH="$t/bin:$PATH" ATTESTED="$t/attested" GITHUB_REPOSITORY=o/r RELEASE
export MINISIGN_SECRET_KEY MINISIGN_PASSWORD=test
MINISIGN_SECRET_KEY="$(cat "$t/key")"
deb=zwriter-9.9.9-Linux-amd64.deb
dmg=zwriter-9.9.9-Darwin.dmg
echo "mac package" > "$t/built/$dmg"

fresh() { # a release as the publish job leaves it; $1: the tag its signature names
  RELEASE="$(mktemp -d "$t/release.XXXXXX")"
  : > "$ATTESTED"
  echo "linux package" > "$RELEASE/$deb"
  (cd "$RELEASE" && sha256sum "$deb" > SHA256SUMS)
  "$t/repo/tools/sign_sums.sh" "$RELEASE" "${1:-v9.9.9}" >/dev/null 2>&1
}
add() { "$t/repo/tools/release_add_package.sh" v9.9.9 "$t/built/$dmg" > "$t/log" 2>&1; }
fail() { echo "FAIL  $1"; cat "$t/log"; exit 1; }
refused() { # $1: what
  local before
  before="$(cat "$RELEASE/SHA256SUMS" "$RELEASE/SHA256SUMS.minisig")"
  if add; then fail "$1"; fi
  grep -q 'Nothing was signed' "$t/log" || fail "$1: stopped for another reason"
  [[ "$before" == "$(cat "$RELEASE/SHA256SUMS" "$RELEASE/SHA256SUMS.minisig")" && ! -e "$RELEASE/$dmg" ]] ||
    fail "$1: the release was changed"
  echo "PASS  $1"
}

fresh
add || fail "adds a package"
[[ "$(grep -c . "$RELEASE/SHA256SUMS")" -eq 2 ]] || fail "SHA256SUMS lists both"
(cd "$RELEASE" && sha256sum -c SHA256SUMS >/dev/null) || fail "hashes match"
echo "PASS  adds a package to a good release"
add || fail "runs again"
echo "PASS  can be run again"

fresh
echo "malware" > "$RELEASE/$deb"
refused "a replaced package is not signed"

fresh
echo "malware" > "$RELEASE/$deb"
(cd "$RELEASE" && sha256sum "$deb" > SHA256SUMS)
refused "nor with a matching but unsigned SHA256SUMS"

fresh v9.9.8
refused "nor with a signature made for another release"

fresh
echo "half" >> "$RELEASE/SHA256SUMS"
sha256sum "$RELEASE/$deb" | cut -d' ' -f1 > "$ATTESTED"
add || fail "attested package after an interrupted run"
echo "PASS  an attested package is accepted after an interrupted run"
echo OK
