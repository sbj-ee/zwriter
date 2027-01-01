# Releasing zwriter

1. Make sure `project(zwriter VERSION x.y.z)` in `CMakeLists.txt` has the version to
   release, the README **Status** line shows the same version, and the `CHANGELOG.md` heading
   says the release date instead of "unreleased" (an untagged version folded into this release
   reads `DATE (not released separately; shipped in X.Y.Z)`).
   (Every pull request bumps the version and adds its changelog entry; change nothing else.)
   `tools/check_version.sh --release vX.Y.Z` checks all of this; CI runs it without `--release`
   on every pull request, and `release.yml` runs it with the tag before building, so a tag
   that doesn't match stops the release.
2. Merge to `main`, then tag and push: `git tag vX.Y.Z && git push origin vX.Y.Z`.
3. `.github/workflows/release.yml` builds and tests on Ubuntu 24.04, macOS 15 (arm64), and
   macOS 15 Intel (x86_64), packages `zwriter-X.Y.Z-Linux-amd64.deb`,
   `zwriter-X.Y.Z-Darwin.dmg`, and `zwriter-X.Y.Z-Darwin-x86_64.dmg`, verifies every package
   through `asset-gate` (`tools/release_asset_gate.sh`), writes `SHA256SUMS` covering all
   three packages, **signs it** with minisign (`SHA256SUMS.minisig`), verifies the signature
   against the public key in `src/UpdateSigningKey.cpp` (`tools/sign_sums.sh`), runs the
   final five-asset gate, and creates the GitHub Release.
   **Release asset gate:** a tag push refuses to publish unless all five expected assets
   exist and verify (Linux amd64 `.deb`, macOS arm64 `.dmg`, macOS Intel `.dmg`,
   `SHA256SUMS` covering all three, and `SHA256SUMS.minisig`). If a macOS runner is
   unavailable or fails, nothing is published; open the run and choose **Re-run failed
   jobs** (`gh run rerun <id> --failed`) to finish and publish.
   Without the signing secrets, or with no public key in the source, the publish job stops
   and nothing is released.
   Do not also create the release by hand: the workflow does it, and a release without
   `SHA256SUMS.minisig` can never be installed by the in-app updater.
   **Apple signing:** before building, make sure all six Apple repository secrets are set
   (see [Apple Developer ID signing (maintainers)](../README.md#apple-developer-id-signing-maintainers)).
   Both macOS jobs Developer ID sign and notarize their app and disk image; if any secret is
   missing, or signing, notarization, or verification fails, nothing is published. Manual
   backfills also sign and notarize the disk image, using the signing tools from the workflow's
   commit so that older tags can be rebuilt.
4. Intel Macs and manual backfills: `Build macOS Intel` runs on `macos-15-intel` using Qt's
   own prebuilt macOS binaries (Qt 6.12.1, the last release with Intel support) instead of
   Homebrew, which no longer provides Intel bottles.
   To add a macOS `.dmg` to a release that already exists (such as `v1.34.0`), open
   **Actions → Release → Run workflow**, choose branch `main`, enter the tag, and choose
   `intel-macos` or `arm64-macos`. The workflow from `main` checks out that tag, builds it,
   and attaches the `.dmg` to the existing release via `tools/release_add_package.sh`.
   The manual backfill jobs share one queue per release and rebuild `SHA256SUMS` from the
   packages on the release, so one cannot drop another's entry. A package already there is only
   signed again if it matches the release's validly signed `SHA256SUMS` or has a build attestation
   from `release.yml`. If the job says a package "may have been replaced", don't work around it:
   compare the package with the run that built it.
   The in-app updater picks the disk image for the Mac it runs on:
   `zwriter-<version>-Darwin.dmg` on Apple Silicon, `zwriter-<version>-Darwin-x86_64.dmg` on
   Intel. If a release has no Intel `.dmg` yet, an Intel Mac is told so and pointed to the
   release page; it never downloads the Apple Silicon image.

## Signing key

The in-app updater (Help → Check for Updates) installs only releases whose `SHA256SUMS`
verifies against the minisign public key compiled into the app, so a compromised GitHub
release alone cannot push malware to users.

zwriter has its **own release key**: key ID `DBC46B23C3AF0EF3` (public key below), generated
with `minisign -G` in October 2026. Its public half is in `src/UpdateSigningKey.cpp`. The secret
key lives only on the maintainer's machine (`~/.minisign/minisign.key`) and, with its password, in
the two secrets `MINISIGN_SECRET_KEY` and `MINISIGN_PASSWORD` that `release.yml`
uses; it is never committed or pasted into a chat. To set or replace the secrets (the owner only):

```sh
gh secret set MINISIGN_SECRET_KEY -R sbj-ee/zwriter --env release < ~/.minisign/minisign.key
gh secret set MINISIGN_PASSWORD   -R sbj-ee/zwriter --env release    # paste the password when asked
```

To change the key: generate one on your own machine (not in CI, not on a shared box),
`minisign -G -E -p zwriter-release.pub -s zwriter-release.key` (`-E`: an Ed25519 key, the only kind
zwriter accepts; minisign 2 makes another kind without it, and versions before 2 have no `-E` and
don't need it), set the two secrets from that key,
paste the second line of the `.pub` file (it starts with `RW`) into `kUpdateSigningPublicKey` in
`src/UpdateSigningKey.cpp`, update the key ID in this file, the README and
`tests/minisign_test.cpp` (`compiledReleaseKeyIsValid`), and release.
`tests/data/minisign/release-key/` is a real signature by a *different* key (zterminal's, whose
public key is a constant in the test); it only proves the verifier reads real minisign output
and does not need to change.

Keep the secret key and its password in a password manager plus an offline backup. If it is
lost, installed copies cannot verify later releases (install the next one by hand); if it
leaks, rotate it: new key pair, new secrets, new public key in the source, release, and tell
users to install that release by hand.

### The `release` environment

The jobs that sign (`publish`, `publish-macos`, `publish-macos-intel`) run in the GitHub
environment `release`. With the owner as required reviewer, each waits for approval in the
Actions run, so pushing a tag is not enough to use the key. That only helps once the secrets are
in the environment **and no longer in the repository**, where any workflow can read them:

```sh
gh secret set MINISIGN_SECRET_KEY -R sbj-ee/zwriter --env release < ~/.minisign/minisign.key
gh secret set MINISIGN_PASSWORD   -R sbj-ee/zwriter --env release    # paste the password when asked
gh secret delete MINISIGN_SECRET_KEY -R sbj-ee/zwriter
gh secret delete MINISIGN_PASSWORD   -R sbj-ee/zwriter
```

## Checking a release by hand

```sh
minisign -Vm SHA256SUMS -P RWTzDq/DI2vE2xMeF01QWTxP2lwwlxGL9M1UxQE4EFV5kVmTF84wwyi2
sha256sum -c --ignore-missing SHA256SUMS          # Linux
shasum -a 256 -c --ignore-missing SHA256SUMS      # macOS
```

The first command proves `SHA256SUMS` was signed by the release key; the second proves your
package matches it.

## Transition

Releases up to 1.2.1 have no `SHA256SUMS` or signature and the app before 1.3.1 cannot
install updates itself. Install the first signed release (1.3.1 or later) by hand, verifying it
with `minisign -Vm` as above; updates after that are checked in the app. A release that
lacks `SHA256SUMS.minisig` is never installed by the app: it says so and points at the
release page.

## Local checks

`ctest` runs the updater tests (`minisign_test`, `update_test`) against fixtures and a mock
GitHub on a local socket. A debug build (`-DCMAKE_BUILD_TYPE=Debug`, or
`-DZWRITER_DEV_OVERRIDES=ON`) also honours `$ZWRITER_UPDATE_URL` to point the update check at
a test server; release builds never read it.
