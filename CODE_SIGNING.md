# Code signing policy

The builds are **not code-signed yet**. This policy describes how they will be signed once a certificate is available (for example through the [SignPath Foundation](https://signpath.org) program).

## What is signed

Only `CSOPS.exe`, the CS:OPS launcher, built from this repository by the public GitHub Actions workflow [`.github/workflows/build.yml`](.github/workflows/build.yml) for a version tag (`v*`). Nothing built elsewhere or by hand is signed with this certificate.

The game files the launcher downloads (the CS:OPS client, from the [cs-ops](https://github.com/supakops/cs-ops) repository) and the Half-Life / Counter-Strike files it copies from the player's own Steam installation are **not** signed with this certificate.

## Team roles

| Role | Members |
|---|---|
| Authors (committers) | [supakops](https://github.com/supakops) |
| Reviewers | [supakops](https://github.com/supakops) — every change from someone outside the team (pull request) is reviewed before it is merged |
| Approvers | [supakops](https://github.com/supakops) — every signing request is approved manually |

All team members use multi-factor authentication on GitHub and SignPath.

## Privacy

See the [privacy policy](PRIVACY.md): the launcher sends no personal data and collects no statistics. It only downloads the CS:OPS update files from GitHub, and opens web pages (Discord, GitHub) when the user clicks the matching button.
