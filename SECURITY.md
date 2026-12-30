# Security

## Reporting a problem

Please report security problems privately: on GitHub, open the repository's **Security** tab and
choose **Report a vulnerability**. Don't open a public issue for one.

Say which version you use, on which system, and how to reproduce it. A sample file helps.

## Supported versions

Fixes go into the latest release. Use **Help > Check for Updates** to get it.

## What counts

- A document (ODT, RTF, Markdown, a book folder) that crashes or hangs zwriter, fills the memory,
  runs code, or makes it read or write files it shouldn't.
- Any way to make the updater install something that the release key didn't sign.
- A problem in how releases are built or signed (`.github/workflows/`, `tools/`).

How to check a downloaded package yourself: [docs/RELEASING.md](docs/RELEASING.md#checking-a-release-by-hand).
