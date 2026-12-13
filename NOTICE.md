# WorkshopVI licensing and attribution

WorkshopVI 0.10.0 and later combines MIT-licensed Kerosene/Workshop code with transaction methods adapted from **worldsmith by worldsmithh** and the worldsmith contributors, under **GPL-3.0-or-later**, with the author-attribution preservation term in [WorldSmith-NOTICE.md](licenses/WorldSmith-NOTICE.md).

The corresponding transaction source is `src/workshop_money_transaction.cpp`, adapted from `core/src/spawn.rs::give_cash` and `core/src/garage.rs::create_stack`, commit `71842047586d8cefcdbc9472be070a5c6d844227` of https://github.com/worldsmithh/WorldSmithTrainerVI. Source modifications and verification logic are included. No WorldSmith art is used.

The combined trainer is distributed under GPL-3.0-or-later and that attribution term. Original MIT permissions on Kerosene, previously released Workshop code and ViceHook are preserved. See the original MIT notice under `licenses/Kerosene-and-Workshop-MIT-through-0.9.2.txt`, third-party notices and component licences. Earlier Workshop releases retain their original licences.

The documentation and in-game About page visibly credit **worldsmith by worldsmithh**. Preserve this credit and the complete WorldSmith attribution notice when redistributing or adapting the transaction work.

Controller isolation in `src/workshop_input_gate.*` is adapted from `core/src/padmenu.rs` of **worldsmith by worldsmithh**, at the same pinned commit. Workshop adds right-stick gating, separate code/data pages, guarded ownership, release handling and executable tests.

WorkshopVI 0.11.0 additionally adapts WorldSmith gameplay methods in `src/workshop_worldsmith_port.cpp` and `src/workshop_worldsmith_port2.cpp` from **worldsmith by worldsmithh**, at the same pinned commit. The source headers describe the adapted features; the full WorldSmith notice and GPL terms remain applicable.

WorkshopVI 1.1.0's TikTok LIVE reader (`src/workshop_tiktok_client.hpp`, `src/workshop_tiktok_proto.hpp`) follows the protocol as implemented by **TikTok-Live-Connector** 2.6 by zerodytrash and contributors (AGPL-3.0, https://github.com/zerodytrash/TikTok-Live-Connector) and the message schema of **tiktok-live-proto** 0.2.4: endpoints, parameters and field numbers only; no code was copied. The first fetch is signed by the **Euler Stream** service (https://www.eulerstream.com), used without an API key under its free terms.

WorkshopVI 1.0.0 adds adaptations in `workshop_garage.cpp`, `workshop_tuning.cpp`, `workshop_body.cpp` and `workshop_worldsmith_port3.cpp` from **worldsmith by worldsmithh**, at the same pinned commit. Source headers document the adapted methods. The full WorldSmith attribution notice and GPL terms remain applicable.
