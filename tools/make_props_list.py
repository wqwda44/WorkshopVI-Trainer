"""Builds data/props.txt (category|model name) for the Object Editor from a GTA VI file name list.

The game's spawnable props are its `prop_am_*` archetypes (map pieces are not). Their names come from the public
ViceViewerVI name list (src/names.txt.gz, one name per line, extensions written `.#xx`); level-of-detail, batch and
damage variants are left out. Categories are picked from words in the name, first rule that matches.

    python tools/make_props_list.py names.txt data/props.txt
"""
import re
import sys

RULES = [
    ("Ramps & Racing", ("ramp", "racing", "kicker", "jump", "halfpipe", "quarterpipe")),
    ("Barriers & Cones", ("barrier", "barricade", "cone", "bollard", "roadblock", "trafficbarrel", "roadworks", "sandbag")),
    ("Containers & Crates", ("container", "crate", "pallet", "barrel", "dumpster", "skip", "bin_", "_bin", "box")),
    ("Furniture", ("chair", "sofa", "table", "bench", "bed", "shelf", "cabinet", "desk", "stool", "couch", "wardrobe",
                   "drawer", "armchair", "lounger")),
    ("Lights", ("light", "lamp", "lantern", "spotlight", "neon")),
    ("Signs & Flags", ("sign", "flag", "billboard", "banner", "poster")),
    ("Fences, Gates & Doors", ("fence", "gate", "door", "railing", "wall")),
    ("Food & Drink", ("food", "beer", "drink", "soda", "snack", "wine", "cup", "coke", "grocery", "produce", "bottle",
                      "pizza", "burger", "coffee", "juice", "fruit", "liquor")),
    ("Money & Valuables", ("cash", "money", "jewel", "gold", "safe", "trophy", "diamond", "watch")),
    ("Weapons & Targets", ("ammo", "weapon", "gun", "explosive", "target", "bomb")),
    ("Tools & Industrial", ("tool", "scrap", "electricbox", "utilitypole", "conv", "generator", "pipe", "tank", "excon",
                            "crane", "ladder", "scaffold", "drum", "machine")),
    ("Beach & Garden", ("beach", "garden", "bbq", "umbrella", "palm", "pool", "surf", "plant", "flower", "tree", "hedge")),
    ("Statues & Decor", ("statue", "orn", "decor", "art", "sculpture", "vase", "painting", "mannequin")),
    ("Mission & Story", ("_ld_", "mission", "_cs_", "_rob_", "heist")),
]
SKIP = re.compile(r"(lod|slod|_children|_dtl|_damaged|_debris|_frag|_hi|_mid|_lo|_cln|_end|_start|_place|_proxy)$")


def category(name):
    for cat, words in RULES:
        if any(w in name for w in words):
            return cat
    return "Other"


def main(names_path, out_path):
    names = set()
    for raw in open(names_path, encoding="utf-8", errors="replace"):
        n = raw.strip().split("\t")[0]
        m = re.match(r"^(prop_am_[a-z0-9_]+)\.#(dr|ft)$", n)
        if not m or SKIP.search(m.group(1)) or "batch" in m.group(1):
            continue
        names.add(m.group(1))
    rows = sorted((category(n), n) for n in names)
    header = ("# Workshop Trainer object list: category|model name. The game's prop_am_* archetypes from the public\n"
              "# ViceViewerVI name list (tools/make_props_list.py); a model this game build rejects says so when spawned.\n")
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(header + "".join(f"{c}|{n}\n" for c, n in rows))
    from collections import Counter
    print(len(rows), Counter(c for c, _ in rows).most_common())


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
