#!/usr/bin/env bash
# Check that the version in CMakeLists.txt (the only source of truth) is what
# README.md and CHANGELOG.md say.
#
#   tools/check_version.sh              # CI on every push / pull request
#   tools/check_version.sh --release v1.2.3   # release.yml, on a tag push
#
# Always:
#   - README "## Status" line starts with **X.Y.Z**
#   - README's `project(zwriter VERSION X.Y.Z …)` example matches
#   - the first CHANGELOG.md heading is ## [X.Y.Z]
# With --release TAG, also:
#   - TAG is vX.Y.Z
#   - no CHANGELOG heading still says "unreleased" (date it first; a version
#     that was never tagged reads "DATE (not released separately; shipped in …)")
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

tag=""
if [[ "${1:-}" == "--release" ]]; then
  tag="${2:?--release needs a tag, e.g. v1.2.3}"
elif [[ $# -gt 0 ]]; then
  echo "usage: $0 [--release vX.Y.Z]" >&2
  exit 2
fi

fail=0
err() { echo "::error::$*"; fail=1; }

version="$(sed -nE 's/^project\(zwriter VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt | head -1)"
if [[ -z "$version" ]]; then
  echo "::error file=CMakeLists.txt::no project(zwriter VERSION X.Y.Z …) line"
  exit 1
fi
echo "CMakeLists.txt version: $version"

# README: the Status line (first **X.Y.Z** after "## Status").
status="$(awk '/^## Status/{s=1; next} s && /^\*\*[0-9]+\.[0-9]+\.[0-9]+\*\*/{print; exit}' README.md \
          | sed -nE 's/^\*\*([0-9.]+)\*\*.*/\1/p')"
[[ "$status" == "$version" ]] ||
  err "README.md Status says '${status:-nothing}', CMakeLists.txt says $version"

example="$(sed -nE 's/^project\(zwriter VERSION ([0-9.]+).*/\1/p' README.md | head -1)"
[[ -z "$example" || "$example" == "$version" ]] ||
  err "README.md project(zwriter VERSION …) example says $example, CMakeLists.txt says $version"

# CHANGELOG: the newest entry is the current version.
top="$(sed -nE 's/^## \[([0-9]+\.[0-9]+\.[0-9]+)\].*/\1/p' CHANGELOG.md | head -1)"
[[ "$top" == "$version" ]] ||
  err "CHANGELOG.md first heading is [${top:-none}], CMakeLists.txt says $version (add an entry)"

if [[ -n "$tag" ]]; then
  [[ "$tag" == "v$version" ]] ||
    err "tag $tag does not match CMakeLists.txt version $version (expected v$version)"
  while IFS= read -r line; do
    err "CHANGELOG.md still says unreleased: $line (give it the release date)"
  done < <(grep -E '^## \[.*\].*unreleased' CHANGELOG.md || true)
fi

if [[ $fail -ne 0 ]]; then
  exit 1
fi
echo "Version check passed${tag:+ for $tag}."
