"""Lists menu texts and notifications that have no Russian translation.

Reads every src/*.cpp, finds the label and description of each menu row (.action / .toggle / .list / .real / .integer
/ .info / .link, adjacent string literals joined the way C++ joins them) and the format string of util::notify, and
checks them against src/workshop_strings.inc and src/workshop_language.hpp.

    python tools/check_translations.py           # summary and the missing texts
    python tools/check_translations.py --inc     # the missing texts as ready-to-fill .inc lines
    python tools/check_translations.py --strict  # exit 1 on anything missing or a broken format (CTest)
    python tools/check_translations.py --formats # only the printf check
"""
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"
SKIP_FILES = {"lab.cpp", "selftest.cpp"}
SPEC = re.compile(r"%[-+ #0]*[0-9]*(?:[.][0-9]+)?(?:hh|h|ll|l|z)?[diouxXfFeEgGcsp%]")
PROPER = {"FPS", "GTA VI NativeDB", "Kerosene", "ViceHook", "Workshop Trainer", "worldsmith by worldsmithh", "BuckMe"}


def known():
    text = (SRC / "workshop_strings.inc").read_text(encoding="utf-8") + (SRC / "workshop_language.hpp").read_text(encoding="utf-8")
    return set(re.findall(r'\{"((?:[^"\\]|\\.)*)",\s*"', text))


def args_of(text, i):
    """Arguments of the call whose '(' is at text[i]. Each argument is a list of texts: adjacent string literals joined
    the way C++ joins them, each ternary branch separate, and fragments glued to a variable with + left out."""
    depth, j, out, cur = 0, i, [], []
    group, glued, last_tok = None, False, ""
    def close():
        nonlocal group, glued
        if group is not None and not glued:
            cur.append(group)
        group, glued = None, False
    while j < len(text):
        ch = text[j]
        if ch == '"':
            k = j + 1
            while text[k] != '"':
                k += 2 if text[k] == "\\" else 1
            if depth == 1:
                if group is None:
                    group, glued = "", last_tok == "+"
                group += text[j + 1:k]
            j = k + 1
            last_tok = '"'
            continue
        if ch.isspace():
            j += 1
            continue
        if ch == "/" and text[j:j + 2] == "//":
            j = text.find(chr(10), j)
            continue
        if ch == "'":
            k = j + 1
            while text[k] != "'":
                k += 2 if text[k] == "\\" else 1
            close()
            j = k + 1
            last_tok = "'"
            continue
        if ch == "+" and group is not None:
            glued = True
        close()
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
            if depth == 0:
                out.append(cur)
                return out
        elif ch == "," and depth == 1:
            out.append(cur)
            cur = []
        last_tok = ch
        j += 1
    return out


def texts():
    found = {}
    call = re.compile(r"\.(action|toggle|list|real|integer|info|link)\(|util::notify\(")
    for f in sorted(SRC.glob("*.cpp")):
        if f.name in SKIP_FILES:
            continue
        text = f.read_text(encoding="utf-8", errors="replace")
        for m in call.finditer(text):
            args = args_of(text, m.end() - 1)
            if not args:
                continue
            picks = list(args[0])
            if m.group(1):  # menu row: the description is the first later argument with texts in it
                for a in args[1:]:
                    if a:
                        picks += a
                        break
            for s in picks:
                words = re.sub(r"[^A-Za-z]", "", SPEC.sub("", re.sub(r"\\x[0-9A-Fa-f]{2}", " ", s)))
                if s and len(words) > 2 and s not in PROPER and not s.endswith(" "):
                    found.setdefault(s, f.name)
    return found


def format_mismatches(text):
    """Translations whose printf conversions differ from the English (count or order): they would print garbage."""
    pairs = re.findall(r'\{"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}', text)
    return [(a, b) for a, b in pairs if SPEC.findall(a) != SPEC.findall(b)]


def main():
    if "--formats" in sys.argv:
        files = [Path(a) for a in sys.argv[1:] if not a.startswith("--")] or [SRC / "workshop_strings.inc", SRC / "workshop_language.hpp"]
        bad = []
        for f in files:
            bad += format_mismatches(f.read_text(encoding="utf-8"))
        print(f"format mismatches: {len(bad)}")
        for a, b in bad:
            print("   ", a, "|", b)
        sys.exit(1 if bad else 0)
    have = known()
    missing = {s: f for s, f in texts().items() if s not in have}
    if "--strict" in sys.argv:  # CTest: fail on any untranslated text or broken format
        text = (SRC / "workshop_strings.inc").read_text(encoding="utf-8") + (SRC / "workshop_language.hpp").read_text(encoding="utf-8")
        bad = format_mismatches(text)
        for s, f in sorted(missing.items()):
            print(f"untranslated ({f}): {s}")
        for a, b in bad:
            print(f"format mismatch: {a} | {b}")
        print(f"translations: {len(missing)} missing, {len(bad)} format mismatches")
        sys.exit(1 if missing or bad else 0)
    if "--inc" in sys.argv:
        for s in sorted(missing):
            print('{"%s", ""},' % s)
        return
    print(f"missing: {len(missing)}")
    by = {}
    for s, f in missing.items():
        by.setdefault(f, []).append(s)
    for f in sorted(by):
        print(f"== {f} ({len(by[f])})")
        for s in sorted(by[f]):
            print("   ", s)


if __name__ == "__main__":
    main()
