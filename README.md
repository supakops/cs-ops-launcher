# CS:OPS launcher

Launcher of [Counter-Strike: ONE POINT SIX (CS:OPS)](https://github.com/supakops/cs-ops), a free fan project that modernizes Counter-Strike 1.6 on the Xash3D FWGS engine. **Not affiliated with Valve.** You must own Counter-Strike on Steam.

`CSOPS.exe` is a single Windows program, without installer:

- the first time, it copies Half-Life with Counter-Strike from **your own Steam installation** into a `game` folder next to it (your Steam folder is never modified), then downloads the CS:OPS client files;
- at each start it checks for updates (game and launcher) and downloads only the changed files, checking each one against the SHA-256 of the update manifest;
- **PLAY** starts the game; other buttons: language (English / French), ranked rules, bug report logs (a `.zip` on your desktop), cleaning of downloaded server content, Discord and GitHub links.

## Download

Get `CSOPS.exe` from the [latest CS:OPS release](https://github.com/supakops/cs-ops/releases/latest) and put it in an empty folder (not inside your Steam folder). Requirements: Windows 10 or 11 (64-bit), Steam running and signed in, Counter-Strike in your Steam library.

**[Code signing policy](CODE_SIGNING.md)** — free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

## Uninstall

CS:OPS installs nothing outside its folder: no registry entries, no services, no shortcuts. Close the launcher and the game, then delete the folder that contains `CSOPS.exe` (with its `game` subfolder). Your Steam installation is not affected.

## Privacy

No personal data, statistics or telemetry: see the [privacy policy](PRIVACY.md).

## Build

```sh
sudo apt-get install gcc-mingw-w64-x86-64 binutils-mingw-w64-x86-64
./build.sh        # -> out/CSOPS.exe
```

Release builds are made by the public GitHub Actions workflow [`build.yml`](.github/workflows/build.yml).

## License

[MIT](LICENSE).
