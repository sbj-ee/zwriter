#!/usr/bin/env python3
# Test tools/macos/check-bundle.sh, missing Apple secret handling, and the
# release workflow wiring. Uses stub macOS commands; nothing leaves this machine.
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent.parent
secrets = [
    "MACOS_CERT_P12_BASE64",
    "MACOS_CERT_PASSWORD",
    "APPLE_TEAM_ID",
    "ASC_KEY_ID",
    "ASC_ISSUER_ID",
    "ASC_KEY_P8_BASE64",
]

def run(args, env):
    return subprocess.run([str(a) for a in args], cwd=root, env=env,
                          text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

def check(condition, message, result=None):
    if not condition:
        if result is not None:
            print(result.stdout)
        raise SystemExit("FAIL  " + message)
    print("PASS  " + message)

with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    bind = t / "bin"
    bind.mkdir()
    stubs = {
        "file": """#!/usr/bin/env bash
if grep -q '^MACHO' "$2" 2>/dev/null; then
  echo 'Mach-O 64-bit executable arm64'
else
  echo data
fi
""",
        "otool": """#!/usr/bin/env bash
if [[ "$1" == -L ]]; then
  echo "$2:"
  if grep -q BADLINK "$2"; then
    printf '\t/opt/homebrew/lib/libbad.dylib (compatibility version 1.0.0)\n'
  else
    printf '\t/usr/lib/libSystem.B.dylib (compatibility version 1.0.0)\n'
  fi
fi
""",
    }
    for name, content in stubs.items():
        p = bind / name
        p.write_text(content)
        p.chmod(0o755)

    env = os.environ.copy()
    for name in secrets:
        env.pop(name, None)
    env["PATH"] = str(bind) + os.pathsep + env["PATH"]

    app = t / "zwriter.app"
    contents = app / "Contents"

    def reset():
        shutil.rmtree(app, ignore_errors=True)
        files = [
            "MacOS/zwriter",
            "Resources/zwriter.icns",
            "Resources/hunspell/en_US.aff",
            "Resources/hunspell/en_US.dic",
            "Resources/qt.conf",
            "PlugIns/platforms/libqcocoa.dylib",
            "Frameworks/libsodium.26.dylib",
        ]
        for f in files:
            p = contents / f
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text("MACHO\n" if f.startswith(("MacOS/", "PlugIns/", "Frameworks/")) else "data\n")
        (contents / "MacOS/zwriter").chmod(0o755)

    def bundle():
        return run(["bash", root / "tools/macos/check-bundle.sh", app], env)

    def signed():
        (contents / "_CodeSignature").mkdir()
        (contents / "_CodeSignature/CodeResources").write_text("<?xml version='1.0'?><plist/>")

    reset()
    r = bundle()
    check(r.returncode == 0, "bundle without signing metadata passes", r)

    reset()
    signed()
    r = bundle()
    check(r.returncode == 0, "_CodeSignature is accepted", r)

    (contents / "CodeResources").write_bytes(b"stapled ticket")
    r = bundle()
    check(r.returncode == 0, "stapled Contents/CodeResources regular file is accepted", r)

    (contents / "MacOS/zwriter").write_text("MACHO BADLINK\n")
    r = bundle()
    check(r.returncode != 0 and "LINK" in r.stdout,
          "stapled bundle with a Homebrew link still fails", r)

    reset()
    (contents / "CodeResources").mkdir()
    r = bundle()
    check(r.returncode != 0 and "Contents/CodeResources must be a regular file" in r.stdout,
          "Contents/CodeResources directory is rejected", r)

    reset()
    target = t / "ticket"
    target.write_text("ticket")
    (contents / "CodeResources").symlink_to(target)
    r = bundle()
    check(r.returncode != 0 and "Contents/CodeResources must be a regular file" in r.stdout,
          "Contents/CodeResources symlink is rejected", r)

    (contents / "CodeResources").unlink()
    (contents / "CodeResources").symlink_to(t / "missing")
    r = bundle()
    check(r.returncode != 0 and "Contents/CodeResources must be a regular file" in r.stdout,
          "Contents/CodeResources dangling symlink is rejected", r)

    reset()
    (contents / "_CodeSignature").write_text("not a directory")
    r = bundle()
    check(r.returncode != 0 and "Contents/_CodeSignature" in r.stdout,
          "_CodeSignature that is not a directory is rejected", r)

    reset()
    other = t / "other-signature"
    other.mkdir()
    (other / "CodeResources").write_text("signature")
    (contents / "_CodeSignature").symlink_to(other)
    r = bundle()
    check(r.returncode != 0 and "Contents/_CodeSignature" in r.stdout,
          "_CodeSignature symlink is rejected", r)

    reset()
    (contents / "_CodeSignature").mkdir()
    r = bundle()
    check(r.returncode != 0 and "Contents/_CodeSignature" in r.stdout,
          "_CodeSignature without CodeResources is rejected", r)

    script = root / "tools/macos_sign_notarize.sh"
    env["RUNNER_TEMP"] = str(t / "runner")
    Path(env["RUNNER_TEMP"]).mkdir()

    for command in ("require-secrets", "setup-keychain"):
        r = run([script, command], env)
        check(r.returncode != 0 and "::error::" in r.stdout and all(n in r.stdout for n in secrets),
              command + " fails and names all missing secrets", r)

    full = env.copy()
    for name in secrets:
        full[name] = "test-value-" + name.lower()
    r = run([script, "require-secrets"], full)
    check(r.returncode == 0 and "test-value-" not in r.stdout,
          "all six secrets pass without printing values", r)

    for name in secrets:
        partial = full.copy()
        partial[name] = ""
        r = run([script, "require-secrets"], partial)
        others = [n for n in secrets if n != name]
        check(r.returncode != 0 and "::error::" in r.stdout and name in r.stdout
              and not any(n in r.stdout for n in others) and "test-value-" not in r.stdout,
              "missing " + name + " fails", r)

    check(not any(Path(env["RUNNER_TEMP"]).iterdir()),
          "missing secrets do not create signing files")

try:
    import yaml
except ImportError:
    print("PyYAML not installed; skipping workflow wiring checks")
    sys.exit(0)

release = yaml.safe_load((root / ".github/workflows/release.yml").read_text())
jobs = release["jobs"]

def index(steps, predicate):
    found = [i for i, s in enumerate(steps) if predicate(s)]
    if len(found) != 1:
        return -1
    return found[0]

for job, suffix in (("macos", ""), ("macos-intel", "-x86_64")):
    data = jobs[job]
    steps = data["steps"]
    check("environment" not in data, job + " has no GitHub environment")
    required = index(steps, lambda s: s.get("run") == "tools/macos_sign_notarize.sh require-secrets")
    setup = index(steps, lambda s: s.get("run") == "tools/macos_sign_notarize.sh setup-keychain")
    package = index(steps, lambda s: s.get("name") == "Package .dmg")
    notarize = index(steps, lambda s: "macos_sign_notarize.sh notarize-dmg" in s.get("run", ""))
    attest = index(steps, lambda s: "attest-build-provenance" in s.get("uses", ""))
    upload = index(steps, lambda s: "upload-artifact" in s.get("uses", ""))
    check(0 <= required < package < setup < notarize < attest < upload,
          job + " signs and notarizes before attestation and upload")
    check(steps[notarize]["run"].endswith("Darwin" + suffix + '.dmg"'),
          job + " notarizes the correct DMG")
    for i in (required, setup):
        check(all(n in steps[i].get("env", {}) for n in secrets),
              job + " step passes all six Apple secrets")
    check(any(s.get("if") == "always()" and "macos_sign_notarize.sh cleanup" in s.get("run", "")
              for s in steps), job + " always cleans up")
    if job == "macos":
        checksum = index(steps, lambda s: "SHA256SUMS.macos" in s.get("run", ""))
        check(notarize < checksum < upload, "arm64 checksum is computed after notarization")

check(all(n in next(s for s in jobs["gate"]["steps"]
                    if s.get("run") == "tools/macos_sign_notarize.sh require-secrets").get("env", {})
          for n in secrets), "tag release gate checks all six Apple secrets")

for name, data in jobs.items():
    if "environment" in data:
        check(not any("secrets." + n in str(data) for n in secrets),
              name + " environment job does not use Apple secrets")

check(jobs["asset-gate"]["needs"] == ["linux", "macos", "macos-intel"],
      "asset gate waits for Linux and both macOS jobs")
check(jobs["publish"]["needs"] == ["linux", "macos", "macos-intel", "asset-gate"],
      "publish waits for Linux, both macOS jobs, and the asset gate")

ci = (root / ".github/workflows/ci.yml").read_text()
check(not any(n in ci for n in secrets) and "secrets." not in ci,
      "normal CI uses no Apple secrets")
