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
> **1.0.0** — the first stable release. Game **1.0.2.1**, Windows x64. Release build and **15/15 tests** pass; the main
> sections were checked in game. The menu is fully in Russian and English and your preferences are kept between
> sessions. Only *Make Active Car*, *Call as Active Car* and *Apply Body* still carry **EXP**: turn on
> **Settings → Experimental Options** and back up your save before trying them.

> **New-feature validation:** Fun Weapons, game modes and the sixth batch of effects were added in 1.0.0 and have not yet been checked in game. Absence of an EXP badge does not prove gameplay validation. See CHANGELOG.md.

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
