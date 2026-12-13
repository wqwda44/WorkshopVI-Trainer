# Third-party notices

Workshop Trainer 0.10.1 is a modified build of **Kerosene 0.9.2-alpha** by ACDevkit and the Kerosene contributors, under the MIT license. It uses commit [2e42fa0f37b07615b4dbbd3ec2dfececab369ea4](https://github.com/ACDevkit/Kerosene/tree/2e42fa0f37b07615b4dbbd3ec2dfececab369ea4). Workshop changes include menu structure and appearance, Russian navigation, the route editor, split timing, personal records, trip telemetry, Russian/English language selection, named routes, CSV export, extended performance measurements, catalogue indexing, effect reset controls, vehicle remote control, saved cheat presets, bilingual command search, saved favorites, focused menu groups and vehicle effect cleanup fixes, ESP presets and labels, nearby-vehicle actions and wallet verification. See `licenses/Kerosene-and-Workshop-MIT-through-0.9.2.txt` and `licenses/Kerosene-third-party.txt`.

The archive includes **ViceHook** built from the ACDevkit LARP support branch at commit [1f455cf52d5d4e4d722792cc6cebd95b3d009377](https://github.com/ACDevkit/vicehook/tree/1f455cf52d5d4e4d722792cc6cebd95b3d009377), its MIT license and SDK notices, the MinHook BSD-2-Clause license, and the attribution for GTA VI NativeDB from ScriptHook VI under CC BY 4.0.

The location catalog uses **GTA VI Landmarks Data**, copyright 2025–2026 GTADB.ORG and contributors, under CC BY 4.0. Kerosene reformatted positions and added regions and categories. The other included plain-text catalogs retain Kerosene's attribution. [GTADB map](https://map.gtadb.org) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

GTA VI and Grand Theft Auto are trademarks of Take-Two Interactive. Workshop Trainer is an independent story-mode mod.

Local preview PNGs were derived from the user's installed game: 327 geometry renders and 95 inventory icons. These images are game-derived content, not covered by the MIT licence for trainer source code. vicerpf (MIT, https://github.com/0x000NULL/vicerpf) was used offline for extraction and conversion; no vicerpf executable is shipped in this package. The offline render script uses NumPy, Pillow and trimesh, none of which is loaded by the game plugin.

Public distribution: the public source repository and public release ZIP exclude the game-derived preview PNGs described above. Existing local preview images remain local. The selected loot model-name catalogue contains names only, with no extracted geometry, textures, game archive data or gameplay locations.

WorkshopVI 0.9.1 bundles a modified ViceHook input layer: opt-in full-pad isolation for XInput and SDL gamepad buttons/axes. The changes from the pinned MIT source are supplied in `patches/vicehook-controller-isolation.patch`; see `patches/README.md` for reproduction. Existing block flags retain their original behavior.

DualSense HID fallback: original WorkshopVI implementation of shared, read-only Windows HID polling. USB/basic Bluetooth/enhanced Bluetooth report layouts were checked against the public protocol handling in SDL `src/joystick/hidapi/SDL_hidapi_ps5.c` (https://github.com/libsdl-org/SDL, zlib licence). No SDL source code, binary or driver is bundled by this fallback. No output/feature reports are sent.

Money transaction methods are adapted from **worldsmith by worldsmithh** and the worldsmith contributors, WorldSmithTrainerVI commit `71842047586d8cefcdbc9472be070a5c6d844227` (https://github.com/worldsmithh/WorldSmithTrainerVI). Cash: `core/src/spawn.rs::give_cash`; bank: `core/src/garage.rs::create_stack`. The combined trainer is GPL-3.0-or-later, with the attribution preservation term in `licenses/WorldSmith-NOTICE.md`. That full notice and the original MIT notice are included; see root `NOTICE.md` and `LICENSE`. No WorldSmith art is included.

The game pad-ingestion gate is also adapted from **worldsmith by worldsmithh**, `core/src/padmenu.rs` at the pinned WorldSmith commit. Right-stick call validation and integration/lease/ownership tests were added in Workshop. See `NOTICE.md` and the full WorldSmith notice.

## vicerpf (menu pictures)

`tools\previews\vicerpf.exe` in the release package is vicerpf 0.2.1 by Ethan Aldrich (https://github.com/0x000NULL/vicerpf),
MIT License, built with WorkshopVI's `thumbs` command (`patches/vicerpf-thumbs.patch`). WorkshopVI-Setup runs it on the
player's PC to draw the menu's vehicle and weapon pictures from the player's own game files; no game content is shipped.

    MIT License

    Copyright (c) 2026 Ethan Aldrich

    Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
    documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
    rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
    persons to whom the Software is furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
    Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
    WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
    COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
    OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
