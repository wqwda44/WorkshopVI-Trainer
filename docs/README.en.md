<p align="center">
  <img src="images/screens/menu.jpg" alt="The WorkshopVI Trainer menu over GTA VI" width="100%">
</p>

<h1 align="center">WorkshopVI Trainer</h1>

<p align="center">
  <b>A story-mode trainer for GTA VI on Windows.</b><br>
  Chaos and challenges, TikTok stream mode, achievements, flying cars, ESP, garage, wardrobe and money —<br>
  in one menu with search, favorites and full controller support.
</p>

<p align="center">
  <a href="https://github.com/wqwda44/WorkshopVI-Trainer/releases"><b>⬇ Download</b></a> &nbsp;·&nbsp;
  <a href="https://t.me/WorkshopVI"><b>✈ Telegram</b></a> &nbsp;·&nbsp;
  <a href="../README.md"><b>Русский</b></a>
</p>

---

## New in 1.2

| | |
| --- | --- |
| 🏆 **Achievements** | 30 achievements with points for driving, stunts, the wanted level, challenges and streams; an Xbox-style popup and progress on every one |
| 🚗 **Flying Car** | Hold Shift while driving and the car takes off, then flies where the camera looks |
| 🧟 **Zombies** | A new Survival Waves enemy: unarmed, three times as tough, more of them and closer |
| 🚓 **Police Job** | Dispatch calls: robbers, car thieves, armed suspects. Arrest them at gunpoint or take them down; rise in rank |
| 🚑 **Paramedic Job** | Pick up a patient and race to the nearest hospital before it's too late |
| 🚕 **Taxi Job** | Fares wave you down and name a place: drive them there for the fare and a tip |
| 🎥 **OBS overlay** | The stream panel as a page for a Browser source: works with Game Capture |
| 🛡 **Bodyguards come back** | Your squad is back with you after a game restart |
| 🚨 **Silent Siren** | The lights flash, the siren stays quiet |
| 🟣 **Twitch** | Bits, subs, gifted subs, raids and chat votes — with TikTok or on their own |
| 📡 **TikTok stream mode** (1.1) | Gifts, likes and chat votes set off effects in your game |

<p align="center">
  <img src="images/screens/achievements.jpg" alt="Achievement unlocked: Fresh Wheels, after spawning a car" width="49%">
  <img src="images/screens/wanted.jpg" alt="Achievement unlocked: Most Wanted, at three stars" width="49%">
</p>

## What's inside

| Area | Highlights |
| --- | --- |
| **Chaos & Fun** | Hurricane, Florida Man, meteor shower, black hole, earthquake, force field, road rage, zero-G |
| **Challenges** | Survival Waves (gangs or zombies), Treasure Hunt, Speed Bomb, bounty contracts |
| **Stream Mode** | 26 effects from TikTok gifts and likes, Twitch bits, subs and raids, chat votes, Auto-Chaos, a stream panel |
| **Achievements** | 30 achievements, 630 points, popups, progress kept between sessions |
| **Weapons** | Every weapon and loadout, infinite ammo, bullet modes, silent aim, vehicle gun, gravity gun, airstrikes, kill cam |
| **Vehicles** | 327 models without trackers, My Garage, paint and tuning, nitro, car jump, Flying Car, autopilot, ejector seat, time trials |
| **Player** | God mode and protection, super jump, jetpack, noclip, time rewind, body editor, model changer, wardrobe, money |
| **World** | 165 weather types, time, traffic, NPCs, bodyguards, fan club, cutscene and mission-stage skip |
| **ESP & Camera** | People, vehicle and loot ESP, radar, free camera, first person, hide the game HUD |

<p align="center">
  <img src="images/screens/spawner.jpg" alt="Vehicle spawner by category with a preview" width="32%">
  <img src="images/screens/esp.jpg" alt="ESP: people and vehicles with distance and health" width="32%">
  <img src="images/screens/tricks.jpg" alt="Driving tricks: the ejector seat in a police chase" width="32%">
</p>

The full list is in the [CHANGELOG](../CHANGELOG.md).

## Install

1. [Download](https://github.com/wqwda44/WorkshopVI-Trainer/releases) `WorkshopVI-Trainer-<version>-windows-x64.zip` and extract it.
2. Close the game and run **`WorkshopVI-Setup.exe`**. It finds your runner's `mods` folder — **Vodka, CNF-Larp, Larp, LarpCity, Darner, VIctory, ReVIctory** — and installs the trainer.
3. Start the game, load story mode and press **F3** (**RB + ←** on a controller).

The trainer tells you when a new version is out; **Check for updates** in the installer gets it. **Uninstall** is there too.

<details>
<summary><b>Install with PowerShell</b></summary>

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Install.ps1 -ModsDirectory 'D:\MyRunner\mods' -InstallViceHook
```

Settings, favorites and routes are kept; replaced files are copied to `WorkshopTrainer-backups` next to `mods`.

</details>

## TikTok and Twitch stream mode

Your viewers play your game. Set your **TikTok Username** and/or **Twitch Channel** once in **Stream Mode (TikTok & Twitch)** and switch **Stream Mode** on: the trainer waits for you to go live and connects by itself. Streaming to both? Both work at once.

| What comes in | What happens |
|---|---|
| a 1–9 coin gift | cars thrown and bouncing, ped rain, night / day |
| 10–99 | meteors, car rain, Florida Man, +1 star, aggressive traffic |
| 100–999 | hurricane, enemies, road rage, zero-G, black hole |
| 1000+ | the chaos combo, Speed Bomb, ejector seat |
| every 500 likes, a follow, a share | a small effect |
| `!hurricane`, `!meteors`... in chat | a vote: the most named wins |

**Twitch:** bits count like TikTok coins (1–9, 10–99, 100–999, 1000+), a sub or gifted sub sets off a big effect, 10 gifted at once a huge one, a raid a big one (100+ viewers: huge).

Without a stream, **Auto-Chaos** sets off a random effect on a timer. **OBS Overlay**: switch it on in Stream Mode, press Copy Overlay Address and paste it into a Browser source (700 × 500): the panel shows with Game Capture too, on a transparent background. The connection only reads public stream events: no login, no keys, nothing is posted to chat.

## Achievements and challenges

**Achievements** count themselves while you play: kilometres driven and on foot, top speed, air time, wanted stars, teleports, survival waves, zombies, treasures and stream effects. Progress is kept in `WorkshopTrainer\achievements.ini`.

**Survival Waves** (**World → Challenges**): pick **gangs**, better armed every wave, or **zombies**, unarmed but tough and in crowds.

## Controls

| Action | Keyboard | Controller |
| --- | :---: | :---: |
| Open menu | **F3** | **RB + ←** |
| Move | ↑ / ↓ | d-pad |
| Open / run | Enter | A |
| Change a value | ← / → | d-pad ← / → |
| Back | Backspace | B |
| Add to favorites | **Tab** | **X** |

Feature keys are picked in the menu: nitro (Caps Lock), car jump (X), Flying Car lift (Left Shift), time rewind (B). Language: **Settings → Language**: Russian, Ukrainian, English and your own translations from `lang\*.json`.

## Building from source

Windows x64, Visual Studio 2022 (C++), Windows SDK, CMake 3.21+:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Community

**[WorkshopVI on Telegram →](https://t.me/WorkshopVI)** — news, ideas, support. With a bug report, give the trainer version and your runner and attach `ViceHook.log` (without personal paths).

## Credits and license

The trainer is **[GPL-3.0-or-later](../LICENSE)**.

- Built on **[Kerosene](https://github.com/ACDevkit/Kerosene)** and **[ViceHook](https://github.com/ACDevkit/vicehook)**.
- Money transactions, damage protection, HUD hiding, cutscene skip, paint and fuel come from **worldsmith by worldsmithh** (GPL-3.0-or-later): [WorldSmith notice](../licenses/WorldSmith-NOTICE.md), [NOTICE.md](../NOTICE.md).
- Third-party components: [THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md), [licenses](../licenses).

Screenshots are taken in game with the trainer. The package holds no game archives, saves or textures. WorkshopVI is an independent project, not affiliated with Rockstar Games, Take-Two or AmericasLauncher.
