"""Builds tools/previews/peds.txt: for every ped of data/peds.txt, the parts its menu picture is drawn from.

A GTA VI ped is a MetaPed kit (packs/base/data/character_kits_streamed.rpf, one entry per model, named by the model)
that lists every part the character can wear: body pieces (feet, hands), the head, then every top, trousers, shoe,
hair, hat and accessory variant. The parts are drawable dictionaries in packs/base/models/metapeds_*.rpf, in the
same bind pose, so drawing one of each kind together gives the figure. This picks, in kit order, the body pieces,
the head (the kit names its eyes, `head_..._eyes_full`; the head mesh is the same name without `_eyes`), and the first
top, jacket or coat, bottom (or dress) and pair of shoes; accessories, hats, hair strands and face details are left out.

The output holds only archive paths and name hashes (no game content). It's made once by the maintainer:

    vicerpf extract <Game>/packs.rpf/f06b207fe115dd02.rpf -o kits     (character_kits_streamed.rpf)
    vicerpf ls --json --long <Game>/packs.rpf/packs/base/models/<each>.rpf > models.jsonl (prefixed "archive<TAB>")
    python tools/previews/make_ped_list.py <names list> <models.jsonl> <kits dir> data/peds.txt tools/previews/peds.txt

The names list is ViceViewerVI's public `src/names.txt.gz` (one name per line, extensions written `.#xx`).
"""
import json
import re
import struct
import sys
from pathlib import Path

import mmh3


def name64(s):
    return "%016x" % mmh3.hash64(s.lower().encode(), 0, signed=False)[0]


KIND = re.compile(r"([a-z]+)_[fm][a-z]?\d_")
BODY = {"feet", "hand", "basetops", "basebottoms", "fullbody", "body"}
OUTER = ("jacket", "coat", "blazer", "cardigan", "parka", "windbreaker", "overcoat", "trenchcoat", "poncho")
TOP = ("tshirt", "shirt", "top", "tank", "hoodie", "sweater", "blouse", "polo", "vest", "uniform", "jersey", "crop",
       "corset", "camisole", "suit")
BOTTOM = ("pants", "jeans", "shorts", "skirt", "leggings", "trousers", "joggers", "chinos", "slacks")
DRESS = ("dress", "gown", "robe", "jumpsuit", "overall", "swimsuit", "wetsuit", "coverall", "bodysuit")
SHOES = ("boots", "shoes", "sneakers", "sandals", "heels", "trainers", "flipflops", "loafers", "slippers", "pumps",
         "mules", "clogs", "flats", "oxfords", "brogues", "wedges")


def slot(kind):
    if kind in BODY:
        return "body"
    if kind == "head":
        return "head"
    if kind.startswith(DRESS):
        return "dress"
    if kind.startswith(SHOES):
        return "shoes"
    if kind.startswith(OUTER):
        return "outer"
    if kind.startswith(BOTTOM):
        return "bottom"
    if kind.startswith(TOP):
        return "top"
    return None


def main(names_path, models_path, kits_dir, peds_path, out_path):
    entries = {}  # name hash -> (archive, has type)
    for line in open(models_path, encoding="utf-8"):
        archive, js = line.rstrip("\n").split("\t", 1)
        d = json.loads(js)
        if d["type"] == "zdd":
            entries[d["hash"]] = archive
    stems = {}  # hash of a part (as kits name it) -> stem
    for raw in open(names_path, encoding="utf-8", errors="replace"):
        n = raw.strip().split("\t")[0]
        if not n:
            continue
        base = n.rsplit(".", 1)[0] if "." in n else n
        stem = base.split("+")[0]
        stems.setdefault(name64(stem), stem)
    def part(stem):
        for v in (stem + "+hi", stem):
            h = name64(v)
            if h in entries:
                return entries[h] + "/" + h
        return None

    kits = {p.name: p for p in Path(kits_dir).rglob("*") if p.is_file()}
    out, made = [], 0
    peds = [l.strip().split("|", 1)[1] for l in open(peds_path, encoding="utf-8") if "|" in l and not l.startswith("#")]
    for ped in peds:
        kit = kits.get(name64(ped))
        if not kit:
            continue
        data = kit.read_bytes()
        chosen, parts, skin, female, cover = {}, [], "base", False, None
        for off in range(0, len(data) - 7, 8):
            h = "%016x" % struct.unpack_from("<Q", data, off)[0]
            stem = stems.get(h)
            if not stem:
                continue
            m = KIND.search(stem)
            kind = m.group(1) if m else ""
            if cover is None and kind.startswith(("bra", "bikini", "swimsuit", "tankini", "bodysuit")) and not kind.startswith("bracelet"):
                cover = part(stem)  # for a woman with no top in her kit's first choices
            s = slot(kind)
            if not s:
                continue
            if s == "head":
                if "_eyes" not in stem or "head" in chosen:
                    continue
                stem = stem.replace("_eyes", "")
                female = re.match(r"head_f", stem) is not None
                tone = re.match(r"head_[fm][a-z]?\d_([a-z]+)_", stem)
                if tone:
                    skin = tone.group(1)
            if s == "body":
                key = kind
            elif s == "dress":
                if "top" in chosen or "bottom" in chosen:
                    continue
                key = "dress"
                chosen["top"] = chosen["bottom"] = True
            else:
                key = s
            if key in chosen:
                continue
            p = part(stem)
            if not p:
                continue
            chosen[key] = True
            parts.append(("skin" if s in ("body", "head") else key) + ":packs.rpf/" + p)
        if female and cover and not any(k in chosen for k in ("top", "outer", "dress")):
            parts.append("top:packs.rpf/" + cover)
        if len(parts) >= 3 and "head" in chosen:
            out.append(ped + "|tone:" + skin + ";" + ";".join(parts))
            made += 1
    header = ("# ped|tone:<skin>;<kind>:<archive/name hash>;... the menu picture is drawn from (kind: skin, top, bottom,\n"
              "# outer, dress, shoes); made by make_ped_list.py\n")
    Path(out_path).write_text(header + "\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(f"{made} of {len(peds)} peds")


if __name__ == "__main__":
    main(*sys.argv[1:6])
