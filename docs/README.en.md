![WorkshopVI Trainer cover](images/cover.png)

[Read in Russian](../README.md)

# WorkshopVI Trainer

A Windows x64 story-mode trainer based on [Kerosene](https://github.com/ACDevkit/Kerosene), using [ViceHook](https://github.com/ACDevkit/vicehook). Russian and English menus, command search and saved favorites.

**[Download the preview](https://github.com/wqwda44/WorkshopVI-Trainer/releases/tag/v0.11.0-preview)** · **[WorkshopVI Telegram — news, feedback and support](https://t.me/WorkshopVI)**



## 0.11.0 Preview

New Vice Night theme and reorganized Home: Search, Favorites, Quick Actions, Player, Weapons, Vehicles, World, Teleport & Map, ESP & Camera and Settings. Favorites follow commands moved to another section.

New features include movement/protection options, vehicle doors/lights/autopilot, fuel/paint, fun weapons, chaos effects, Speed Bomb and bounty challenges, time rewind and additional police/NPC controls. WorldSmith adaptations visibly credit **worldsmith by worldsmithh**; see [NOTICE](../NOTICE.md). Most new gameplay rows remain **EXP** and need in-game verification. Native availability can show **N/A**.

The local development changelog records user confirmation of DualSense isolation and purchases using credited cash/BuckMe since 0.10.1. This does not verify the new 0.11 features or compatibility with every runner.

## Features

- Player protection, movement, weapons, wardrobe, NPCs, bodyguards, world controls and teleport bookmarks inherited from Kerosene.
- Clear menu groups, bilingual command search and up to 32 favorites: **Tab / gamepad X**.
- Ped/vehicle ESP, radar, crosshair, health, speed and driver-seat labels; one-click people, hostile, police and vehicle presets.
- **Loot ESP** for 78 known prop models: 8 safes, 35 drug packages/containers and 35 cash props. Incremental spatial queries, category filters, distance and optional model names.
- Vehicle remote selection, repair, stop, freeze, hold, upward/forward throw and entry into a free driver seat. One-shot stop/repair for up to 24 nearby vehicles.
- Saved cheat presets, RU/EN settings and optional performance diagnostics.
- Wanted controls display the character's current level, law score and active witnesses separately. Never Wanted does not claim to erase all incidents or recognition history.

Loot ESP identifies **loaded object models**, not inventory contents or confirmed rewards. Decorative/empty props may match, and only the nearest object of each model is queried. It cannot reveal objects the game has not streamed in. Search is experimental and needs live-game validation.

Since **0.10.0**, cash and bank credits use game inventory transactions adapted from **[worldsmith by worldsmithh](https://github.com/worldsmithh/WorldSmithTrainerVI)**. Direct quantity writes have been removed. The cash operation can create a missing $0 wallet; the game enforces its own limits. **Add Cash** credits the selected amount; **Top Up Cash** and **Fill Wallet** credit only the difference to the target. BuckMe credits the first bank account found under BANKS, with its balance shown separately from the aggregate. Pending/unconfirmed transactions block resubmission. A balance receipt is not proof of spendability: **the local development notes record user-confirmed purchases since 0.10.1; broader gameplay testing remains pending**.

## Compatibility

Runner versions and game builds are different things. This trainer targets **Xbox Series game 1.0.2.1 / PE stamp 1794606036**. Unknown game builds are blocked before gameplay calls. This is not a promise of universal build support.

| Environment | Status |
| --- | --- |
| Windows CNF-Larp Community + bundled ViceHook ABI | Previous versions used locally; 0.9 changes still need live validation |
| Other Windows CNF/Larp variants | Portable installation available; runtime testing needed |
| Windows VIctory forks, Darner, FoxHound, ReVIctory | Candidate hosts when they load the compatible ViceHook ABI; unverified here |
| Linux / macOS | This Windows DLL is not a native build for these systems |
| Other game builds | Blocked; need native/build tables and validation |

The SDK describes the optional `getPadState` export; the trainer resolves it dynamically and falls back to XInput when absent. A differently named runner does not need a different trainer DLL if the game build, Windows ABI and hook match. A launcher that cannot load ViceHook needs an adapter; copying the file alone will not add that capability.

## Install

**Controller update in 0.9.1:** navigate with d-pad or left stick. Text fields have an EN/RU/numeric on-screen keyboard: **A type, X delete, Y/Start submit, B cancel, LB change page**. RB + d-pad left works in either press order. Rapid presses are no longer discarded by a 300 ms throttle. Noclip and free-camera movement pause while editing the menu. Keyboard-hotkey assignment still requires a keyboard; B cancels capture.

The bundled patched ViceHook isolates gamepad buttons and axes from gameplay while the menu is open. Install it with `-InstallViceHook -ReplaceViceHook` to upgrade an older hook; plugin-only updates retain old-hook compatibility but may not fully block game input. XInput and the runner's SDL3 controller paths are supported; no device drivers are installed. Real-device validation remains pending. Patch source and reproduction steps are in [patches](../patches/README.md).

1. Close the game. Extract the release ZIP.
2. Find the **actual mods directory used by your runner**. Do not copy into the game archive directory.
3. Run:

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\Install.ps1 -ModsDirectory 'D:\MyRunner\mods' -InstallViceHook
   ```

   Existing ViceHook installations are kept by default. To deliberately replace a different hook after checking compatibility, add `-ReplaceViceHook`. The installer backs up replaced binaries and preserves existing settings, favorites, routes and catalogues.
4. Start your runner normally. Open **F3** or **RB + d-pad left**.

The portable plugin is `WorkshopTrainer.asi`, loaded by ViceHook. An existing `WorkshopTrainer.dll` installation is updated in place; do not install both entry points. Install one trainer copy per mods folder. The ZIP does not configure or install your game or runner.

Use **Up/Down**, **Enter/A**, **Left/Right**, **Backspace/B**. Open **ESP & Radar → Loot ESP** for safe/drug/cash prop markers. **Settings → Language** selects Russian or English. **Settings → About** includes the WorkshopVI community link; the software never opens Telegram automatically.

## Build and tests

Requirements: Windows x64, Visual Studio 2022 C++ tools, a Windows SDK and CMake 3.21+.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The import library is generated from `sdk/vicehook/ViceHook.def`; no game executable or external SDK download is required to build the plugin. Supply `-DVICEHOOK_LIBRARY=...` to use your own import library. The runtime hook is separate; its pinned provenance is documented in [THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md).

Automated tests cover command navigation, remote/area lifecycle, loot scan budgets and filtering, wallet amount planning, translations, catalogues, preset persistence and performance calculations. They use game/native adapters and **do not substitute for testing the game**. See [docs/COMPATIBILITY.md](COMPATIBILITY.md).

## Assets and attribution

The combined trainer is **GPL-3.0-or-later**, with the WorldSmith attribution preservation term. Preserve **worldsmith by worldsmithh** in documentation and in-game credits, the full [WorldSmith notice](../licenses/WorldSmith-NOTICE.md), [NOTICE](../NOTICE.md), and component licences. Earlier Workshop releases and original MIT components retain their permissions. Public releases contain no game archives, saves, keys or extracted game preview PNGs. Preview rendering source is included for local use; missing pictures are handled by the menu. Catalogue and NativeDB attribution is retained in the notices. This is an independent project with no endorsement from Rockstar, Take-Two or AmericasLauncher.

Community: **https://t.me/WorkshopVI**. Report the runner version, game build, trainer version and relevant ViceHook log lines when describing a bug; remove personal paths before posting logs.

## Controller isolation 0.10.1

Direct HID bypassed the old XInput/SDL hook. The trainer now gates 18 game pad-ingestion calls: 14 buttons, two triggers and both sticks. Adapted from **worldsmith by worldsmithh** (`core/src/padmenu.rs`, pinned commit in NOTICE), extended with right-stick gating, ownership checks and executable-stub tests. All original call targets must match the supported game build before installation. Conflicting patches are left untouched and an in-game warning is shown. Menu input remains available from the original host sources. Blocking persists until buttons/triggers/sticks are released after closing, and expires after 500 ms without a UI heartbeat. This is build/test verified; live game input isolation still needs verification.
