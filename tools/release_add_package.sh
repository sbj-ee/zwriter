#!/usr/bin/env bash
# Add one built package (.dmg) to an existing GitHub Release, then rebuild
# SHA256SUMS from the packages that are on the release and re-sign it.
# Used by .github/workflows/release.yml (publish-macos, publish-macos-intel).
# See docs/RELEASING.md.
#
#   GH_TOKEN=… MINISIGN_SECRET_KEY=… MINISIGN_PASSWORD=… \
#     tools/release_add_package.sh TAG PACKAGE_FILE
#
# The packages already on the release are never trusted just for being there:
# anyone who can edit the release could have swapped one, and signing it here
# would turn that into an update the app installs. Each must either match the
# release's current SHA256SUMS, itself validly signed for this tag, or carry a
# build-provenance attestation from this repository's release.yml. Anything
# else stops the job with nothing signed.
#
# Re-running a job is safe: if an earlier run stopped between uploading
# SHA256SUMS and its signature, the attestations still vouch for the packages.
# The caller must hold the "release-assets-<tag>" concurrency group so two jobs
# never rebuild SHA256SUMS at the same time.
#
# Order: check the existing packages; upload the new one, so SHA256SUMS never
# lists a file that isn't there; then SHA256SUMS and its signature. Signing uses
# tools/sign_sums.sh from this checkout (the workflow's own commit).
set -euo pipefail

tag="${1:?usage: $0 TAG PACKAGE_FILE}"
pkg="${2:?usage: $0 TAG PACKAGE_FILE}"
root="$(cd "$(dirname "$0")/.." && pwd)"
repo="${GITHUB_REPOSITORY:?GITHUB_REPOSITORY is not set}"

if [[ ! "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "::error::Not a release tag: $tag"
  exit 1
fi
[[ -f "$pkg" ]] || { echo "::error::No such package: $pkg"; exit 1; }
name="$(basename "$pkg")"

if ! gh release view "$tag" --repo "$repo" >/dev/null 2>&1; then
  echo "::error::Release $tag does not exist; nothing to add $name to."
  exit 1
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

version="${tag#v}"
packages=("zwriter-$version-Linux-amd64.deb" "zwriter-$version-Darwin.dmg" "zwriter-$version-Darwin-x86_64.dmg")
known=false
for p in "${packages[@]}"; do
  [[ "$p" == "$name" ]] && known=true
done
if [[ "$known" != true ]]; then
  echo "::error::$name is not a package of release $tag."
  exit 1
fi

mkdir -p "$work/assets" "$work/old"
present="$(gh release view "$tag" --repo "$repo" --json assets --jq '.assets[].name')"
on_release() { grep -qxF -- "$1" <<<"$present"; }

# The current SHA256SUMS counts only with a valid signature made for this tag
# (the trusted comment is signed too), not one copied from another release.
trusted_sums=""
if on_release SHA256SUMS && on_release SHA256SUMS.minisig; then
  gh release download "$tag" --repo "$repo" --dir "$work/old" \
    --pattern SHA256SUMS --pattern SHA256SUMS.minisig
  pub="$(sed -n 's/.*kUpdateSigningPublicKey\[\] = "\(RW[A-Za-z0-9+/=]*\)".*/\1/p' "$root/src/UpdateSigningKey.cpp")"
  if comment="$(minisign -V -Q -P "$pub" -m "$work/old/SHA256SUMS" -x "$work/old/SHA256SUMS.minisig")" \
     && [[ "$comment" == "zwriter $tag SHA256SUMS" ]]; then
    trusted_sums="$work/old/SHA256SUMS"
  else
    echo "::warning::The SHA256SUMS on $tag has no valid signature for this tag; relying on build attestations."
  fi
fi

for p in "${packages[@]}"; do
  if [[ "$p" == "$name" ]] || ! on_release "$p"; then
    continue
  fi
  gh release download "$tag" --repo "$repo" --dir "$work/assets" --pattern "$p"
  sum="$(sha256sum "$work/assets/$p" | cut -d' ' -f1)"
  if [[ -n "$trusted_sums" ]] && grep -qxF -- "$sum  $p" "$trusted_sums"; then
    echo "$p matches the signed SHA256SUMS."
  elif gh attestation verify "$work/assets/$p" --repo "$repo" \
         --signer-workflow "$repo/.github/workflows/release.yml" >/dev/null; then
    echo "$p has a build attestation from release.yml."
  else
    echo "::error::$p on release $tag is neither in a validly signed SHA256SUMS nor attested by release.yml. It may have been replaced. Nothing was signed."
    exit 1
  fi
done

cp "$pkg" "$work/assets/$name"
gh release upload "$tag" "$pkg" --repo "$repo" --clobber

# Hashes of the files checked above and of the package just built, never of
# something downloaded again.
(
  cd "$work/assets"
  sha256sum zwriter-* > SHA256SUMS
  cat SHA256SUMS
)

"$root/tools/sign_sums.sh" "$work/assets" "$tag"

gh release upload "$tag" "$work/assets/SHA256SUMS" "$work/assets/SHA256SUMS.minisig" \
  --repo "$repo" --clobber
echo "Added $name to release $tag and updated the signed SHA256SUMS."
