# Compatibility and integration

## Runtime contract

- Windows x64 native PE plugin, using the exports in `sdk/vicehook/ViceHook.def`.
- The public release bundles the pinned ACDevkit larp-support build. `getPadState` is optional and dynamically resolved; XInput is used when it is absent.
- Game timestamp: `1794606036` (Xbox Series 1.0.2.1). Unknown timestamps exit the trainer UI script before settings, menus or gameplay natives run.
- The loader must load ViceHook from the selected runner's mods directory. ViceHook then loads `WorkshopTrainer.asi`. Existing CNF direct-DLL installations can keep `WorkshopTrainer.dll` instead. Do not use both.
- Persistent data lives next to the plugin in `WorkshopTrainer/`; no CNF installation path is hardcoded in trainer gameplay code.

## Evidence and limits

The existing ViceHook implementation searches mapped images for the game's own debug record or `victory-image-*`, `darner-image-*` and `larp-image-*` prefixes. This enables candidate compatibility with multiple Windows runners. It does not prove that every runner version supports its module loader, input blocking, fibers or overlay.

Version 1.0.0 was checked in game on CNF-Larp Community: the menu and theme, the main sections, the worldsmith ports, garage and tuning, DualSense and purchases. Not checked in game yet: Make Active Car, Call as Active Car, Apply Body, the game modes and the sixth batch. The current local installation has exercised earlier Workshop versions on CNF-Larp Community. The 0.9 loot ESP and wanted corrections are build/test verified, not live-game verified. No Darner, FoxHound or ReVIctory runtime test was performed for this release. Native Linux/macOS support requires a different hook and platform backend.

The game 1.0.2.1 native handlers were inspected for two corrections:

- `GET_PLAYER_WANTED_LEVEL` at RVA `0x3E885A0` reads both cells of the ped reference. The previous engine adapter incorrectly supplied a player index. The clear/raise/disable-wanted wrappers also consume a ped reference. Incident/search/witness systems are separate from the requested level.
- `GET_CLOSEST_OBJECT_OF_TYPE` at RVA `0x4C132F0` reads a vector at input offset 0, radius at `0x10`, a 64-bit model key at `0x18`, and a flag at `0x28`. The generated SDK prototype is inaccurate. Loot search supplies this layout and validates the returned object's model, existence, type and distance.

The loot catalogue contains 78 selected prop names found in a local archive name index: 8 robbery safes, 35 packaged drug/container models and 35 cash props. This is not a complete list of gameplay loot. Finds are nearest-per-model, capped at 64; two queries per 50 ms update, no catch-up burst after a stall. Filters/range/expiry remove stale markers. No contents or interaction state is inferred.

## Launcher integration proposal

Treat the trainer as an optional mod, not a runner. Install its versioned release into the selected runner's actual mods directory, preserve `WorkshopTrainer/` user state, avoid duplicate `.asi`/`.dll` entry points, and show the compatibility matrix. Keep or explicitly back up an existing hook rather than overwriting silently. A source build can be reviewed and reproduced with CMake and the CI workflow.

The user must supply the game and runner separately. The plugin does not fetch game files. Public packages exclude game-derived preview images and personal settings.

## Validation status

The clean local public-source build and 15/15 tests passed. Hosted CI has not completed a build; no hosted CI pass is claimed.

## Controller update 0.9.1

The controller state machine and EN/RU/numeric keyboard are covered by the tenth automated test. The bundled ViceHook has an optional full-pad input-isolation patch (see `../patches/README.md`); old hooks fall back to their original navigation block. XInput and SDL3 button/axis detours are build-checked, not validated on physical controllers in a live game.

## Money transactions 0.10.0

Adapted from **worldsmith by worldsmithh**, pinned commit `71842047586d8cefcdbc9472be070a5c6d844227`. Cash uses the inventory query transaction; bank uses a create-stack transaction attached to the first ACCOUNT under BANKS. Calls run on the ViceHook worker script fiber and are guarded by the known build and function signatures. No direct currency quantity writes remain. Game limits apply. Unconfirmed submissions block retries; receipts report observed changes only. Thirteen local tests passed, including production-code adapters; live purchases and runner/thread integration still require gameplay validation. See [NOTICE](../NOTICE.md) and the [GPL licence](../LICENSE).

## Controller isolation 0.10.1

Direct HID bypassed the old XInput/SDL hook. The trainer now gates 18 game pad-ingestion calls: 14 buttons, two triggers and both sticks. Adapted from **worldsmith by worldsmithh** (`core/src/padmenu.rs`, pinned commit in NOTICE), extended with right-stick gating, ownership checks and executable-stub tests. All original call targets must match the supported game build before installation. Conflicting patches are left untouched and an in-game warning is shown. Menu input remains available from the original host sources. Blocking persists until buttons/triggers/sticks are released after closing, and expires after 500 ms without a UI heartbeat. This is build/test verified; live game input isolation still needs verification.
