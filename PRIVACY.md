# Privacy policy

CS:OPS (the launcher `CSOPS.exe` and the game it installs) collects **no personal data, no statistics and no telemetry**, and has no account system of its own.

## Network connections of the launcher

- **Updates**: at each start the launcher downloads the update manifest and the changed files of the game from GitHub (`raw.githubusercontent.com/supakops/cs-ops`). These are plain file downloads: no data about you or your computer is sent, apart from what any HTTPS request contains (IP address, user agent `CSOPSLauncher/<version>`), which GitHub handles under the [GitHub Privacy Statement](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement).
- **Buttons**: *Discord*, *GitHub* and similar buttons open the page in your web browser only when you click them.
- **Bug report logs**: this button creates a `.zip` file of the launcher and game logs **on your desktop**. Nothing is sent anywhere; you decide whether to post it.

## Local data

The launcher copies Half-Life / Counter-Strike from your own Steam installation into its own `game` folder (your Steam folder is never modified) and keeps its settings in `csops_settings.txt` and logs in `launcher.log`, next to `CSOPS.exe`.

## The game

When you play, the game connects to the services you use: Steam (sign-in tickets for Steam servers, lobbies of the ranked matchmaking), the game servers you join, the server lists (Valve / Xash3D master servers) and the Discord app on your computer for the Rich Presence status (`discord_rpc 0` in the console turns it off). Ranked results are stored only on your computer.

## Contact

Questions: open an [issue](https://github.com/supakops/cs-ops/issues) or ask on the [Discord](https://discord.gg/crHBr2Bgfw).
