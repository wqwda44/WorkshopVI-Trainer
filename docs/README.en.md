<p align="center">
  <img src="images/cover.png" alt="WorkshopVI Trainer 1.0 — hundreds of features in one clear menu, Vice Night theme" width="100%">
</p>

<h1 align="center">WorkshopVI Trainer</h1>

<p align="center">
  <b>A story-mode trainer for GTA VI on Windows.</b><br>
  Chaos and challenges, ESP and radar, vehicles and garages, wardrobe and body, money through the game's own
  transactions — in one menu with search, favorites and full controller support.
</p>

<p align="center">
  <a href="https://github.com/wqwda44/WorkshopVI-Trainer/releases"><b>⬇ Download</b></a> &nbsp;·&nbsp;
  <a href="https://t.me/WorkshopVI"><b>✈ Telegram</b></a> &nbsp;·&nbsp;
  <a href="../README.md"><b>Русский</b></a>
</p>

> [!NOTE]
> **1.1.0** — game **1.0.2.1**, Windows x64. Release build and every automated test pass; every section was
> checked in game. The menu is fully in Russian and English and your preferences and presets are kept between
> sessions. Back up your save before using My Garage, the active car or the body editor: they change records in it.
> The easiest install is `WorkshopVI-Setup.exe` in the archive.

## What's inside

<p align="center"><img src="images/features.png" alt="Features overview" width="100%"></p>

| Area | Highlights |
| --- | --- |
| **Chaos & Fun** | Hurricane, Florida Man random events with headlines, meteor shower, black hole, earthquake, force field, road rage, zero-G zone |
| **Challenges** | Survival Waves, Treasure Hunt, Speed Bomb, bounty contracts, records |
| **Weapons** | Every weapon and loadout, infinite ammo, bullet modes, silent aim, vehicle gun, gravity / freeze / levitation guns, sticky bombs, airstrikes, kill cam |
| **Vehicles** | 327 models without trackers, My Garage and active car, paint and random tuning, fuel, the game's nitrous, stunt tracker, autopilot, ejector seat, time trials |
| **Player** | God mode, bullet / fire / explosion proof, armour vest, super jump, jetpack, time rewind, body editor, Jason & Lucia's relationship and temper, wanted level and heat, money, wardrobe |
| **World** | 165 weather types, weather roulette, time-lapse, traffic, NPCs, enemies and bodyguards, fan club, cutscene and mission-stage skip |
| **ESP & Camera** | People, vehicle and loot ESP, radar, crosshair, free camera, first person, hide the game HUD, no black bars |

The full list is in the [CHANGELOG](../CHANGELOG.md).

## A menu you don't get lost in

<p align="center"><img src="images/menu-guide.png" alt="Menu map" width="100%"></p>

Every section is reached from one place. **Search Commands** finds anything by name in English or Russian; **Tab**
(or **X** on a controller) pins a command to **Favorites**. The default **Vice Night** theme can be changed in
**Settings → Appearance**.

## Quick start

**Easiest:** close the game, extract the archive and run **`WorkshopVI-Setup.exe`**. It finds your runner's `mods` folder (CNF-Larp, Larp, Darner, VIctory, ReVIctory), backs up what it replaces and installs the trainer; pick the folder yourself if your runner lives somewhere else.

> [!TIP]
> **"Windows protected your PC"?** That's SmartScreen reacting to any new program without a paid code-signing
> certificate, not a detected virus. Click **More info → Run anyway**. The installer's source is open
> (`tools/setup/setup.cpp`), and you can check the archive against the release's SHA256SUMS:
> `Get-FileHash WorkshopVI-Trainer-*.zip` must match.

The installer also has **Uninstall**: the plugin goes to a backup, ViceHook and your settings only if you choose so.

**Updates.** Once per game start the trainer asks GitHub whether a newer version is out and tells you in game (switch it off in *Settings > Updates*; nothing about you is sent). To update, close the game, run `WorkshopVI-Setup.exe` from `mods\WorkshopTrainer` (the installer leaves a copy there) and press **Check for updates**: it downloads the archive from GitHub, checks its SHA256 against the release's SHA256SUMS and starts the new version's installer.

**Your language.** Besides Russian and English, the menu reads translations from `mods\WorkshopTrainer\lang\*.json`; Ukrainian ships with it. The templates and instructions are in that folder (`README.txt`); check a file with `python tools/lang_tool.py check es.json`. Send a finished translation to [WorkshopVI](https://t.me/WorkshopVI) or as a pull request and it ships with the trainer.

By hand, with PowerShell:

1. **Close the game** and [download the release ZIP](https://github.com/wqwda44/WorkshopVI-Trainer/releases)
   (`WorkshopVI-Trainer-<version>-windows-x64.zip`, not *Source code*).
2. **Extract** it to its own folder.
3. Find your runner's **`mods` folder**.
4. In PowerShell, in the extracted folder:

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\Install.ps1 -ModsDirectory 'D:\MyRunner\mods' -InstallViceHook
   ```

5. Start the game, load story mode and press **F3** (or **RB + ←** on a controller).

The installer keeps your settings, favorites, routes and catalogues, and backs up replaced files to
`WorkshopTrainer-backups` next to `mods`. Don't install `WorkshopTrainer.asi` and `WorkshopTrainer.dll` side by side.

## TikTok stream mode

Your TikTok LIVE viewers control the game. Set **Stream Mode (TikTok) > TikTok Username** once and switch **Stream Mode** on: the trainer waits for you to go live and connects by itself. Gifts set off an effect by their price (1-9 / 10-99 / 100-999 / 1000+ coins), every 500 likes, follows and shares a small one, and `!hurricane`, `!rain`, `!meteor`... in chat are votes. **Auto-Chaos** works without a stream. The panel on the right shows who set off what (also in `WorkshopTrainer\live_panel.txt` for an OBS text source). Read-only: no login, no keys.

## Controls

| Action | Keyboard | Controller |
| --- | :---: | :---: |
| Open menu | **F3** | **RB + ←** |
| Move | ↑ / ↓ | D-pad or left stick |
| Open / run | Enter | A |
| Change value | ← / → | D-pad ← / → |
| Back | Backspace | B |
| Pin to Favorites | **Tab** | **X** |

Keys for the new features are picked in the menu: nitro (Caps Lock), car jump (X), time rewind (B). While the menu
is open the game doesn't receive your buttons or sticks, DualSense over direct HID included.

## Compatibility

Game: Xbox Series **1.0.2.1** (PE timestamp `1794606036`). Unknown builds are blocked before any game feature runs,
and everything that touches the game's memory checks the code bytes first. Main environment: CNF-Larp Community on
Windows; other ViceHook-compatible runners may work but aren't tested. See [COMPATIBILITY.md](COMPATIBILITY.md).

## Build from source

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Credits and licence

**[GPL-3.0-or-later](../LICENSE).** Based on **[Kerosene](https://github.com/ACDevkit/Kerosene)** with
**[ViceHook](https://github.com/ACDevkit/vicehook)**. Money transactions, controller isolation, damage proofs, HUD
hiding, cutscene skip, paint, fuel, garages, random tuning, wanted heat, relationships, body editor and more are
ported from **worldsmith by worldsmithh** (GPL-3.0-or-later) with credit: see
[the WorldSmith notice](../licenses/WorldSmith-NOTICE.md) and [NOTICE.md](../NOTICE.md).

README art is original, drawn by [a script](../tools/render_readme_art.py), not game screenshots. WorkshopVI is an
independent project, not affiliated with Rockstar Games, Take-Two or AmericasLauncher.
