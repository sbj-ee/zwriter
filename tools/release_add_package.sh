#!/usr/bin/env bash
# Add one built package (.dmg) to an existing GitHub Release, then rebuild
# SHA256SUMS from the packages that are on the release and re-sign it.
# Used by .github/workflows/release.yml (publish-macos, publish-macos-intel).
# See docs/RELEASING.md.
#
#   GH_TOKEN=… MINISIGN_SECRET_KEY=… MINISIGN_PASSWORD=… \
#     tools/release_add_package.sh TAG PACKAGE_FILE
#
# SHA256SUMS is rebuilt from the release's own assets (every .deb and .dmg),
# not from this run's artifacts, so a package another job attached earlier
# (for example the Intel .dmg) is kept, and re-running a job is safe. The
# caller must hold the "release-assets-<tag>" concurrency group so two jobs
# never rebuild SHA256SUMS at the same time.
#
# Order: the package first, so SHA256SUMS never lists a file that isn't there;
# then SHA256SUMS and its signature. Signing uses tools/sign_sums.sh from this
# checkout (the workflow's own commit), which checks the signature against the
# public key in src/UpdateSigningKey.cpp.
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

# The package first.
gh release upload "$tag" "$pkg" --repo "$repo" --clobber

# Everything installable that is on the release now, including the upload above.
mkdir -p "$work/assets"
gh release download "$tag" --repo "$repo" --dir "$work/assets" \
  --pattern '*.deb' --pattern '*.dmg'

# The uploaded package must be byte-identical to what was built.
if ! cmp -s "$pkg" "$work/assets/$name"; then
  echo "::error::$name on release $tag differs from the package just built."
  exit 1
fi

(
  cd "$work/assets"
  shopt -s nullglob
  files=(zwriter-*-Linux-amd64.deb zwriter-*-Darwin.dmg zwriter-*-Darwin-x86_64.dmg)
  if (( ${#files[@]} == 0 )); then
    echo "::error::Release $tag has no packages to list in SHA256SUMS."
    exit 1
  fi
  sha256sum "${files[@]}" > SHA256SUMS
  cat SHA256SUMS
)

"$root/tools/sign_sums.sh" "$work/assets" "$tag"

gh release upload "$tag" "$work/assets/SHA256SUMS" "$work/assets/SHA256SUMS.minisig" \
  --repo "$repo" --clobber
echo "Added $name to release $tag and updated the signed SHA256SUMS."
