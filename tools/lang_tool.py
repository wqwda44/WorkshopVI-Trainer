"""Language files for Workshop Trainer (mods/WorkshopTrainer/lang/*.json).

    python tools/lang_tool.py template          # writes data/lang/_template-en.json and _template-ru.json
    python tools/lang_tool.py check FILE...     # checks translation files: JSON, fields, %-placeholders, coverage
    python tools/lang_tool.py check-all         # every data/lang file, and that the templates are current (CTest)

A translation file is one JSON object:

    {
      "language": "Українська",          the name shown in Settings > Language
      "code": "uk",                      1-16 of a-z 0-9 - _ ; not ru or en
      "author": "your name",
      "trainer_version": "1.0.2",        the version the template came from (information only)
      "strings": { "God Mode": "Безсмертя", ... }
    }

A text left as it is in English (or empty) stays English in the menu. The rules for % placeholders are the trainer's own
(src/workshop_language.hpp): where the English can be a printf format, the translation must make printf read the same
arguments in the same order (%d, %s, %.1f...), or the trainer leaves that line out.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
LANG = ROOT / "data" / "lang"
PAIR = re.compile(r'\{"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}')
CODE = re.compile(r"^[a-z0-9_-]{1,16}$")


def version():
    m = re.search(r'#define KEROSENE_VERSION_STRING "([^"]+)"', (SRC / "version.h").read_text(encoding="utf-8"))
    return m.group(1) if m else "?"


def unescape(s):
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == "\\" and i + 1 < len(s):
            n = s[i + 1]
            out.append({"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"'}.get(n, "\\" + n))
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def russian_pairs():
    """English -> Russian from the built-in dictionary, in file order (first copy of a repeated text wins)."""
    text = (SRC / "workshop_strings.inc").read_text(encoding="utf-8") + (SRC / "workshop_language.hpp").read_text(encoding="utf-8")
    pairs = {}
    for a, b in PAIR.findall(text):
        pairs.setdefault(unescape(a), unescape(b))
    return pairs


# ---- the trainer's placeholder rules (src/workshop_language.hpp: formatTokens, usableAsFormat, safeTranslation) ----
LENGTHS = ("I64", "hh", "ll", "h", "l", "z", "j", "t", "L")


def tokens(s):
    out, i = [], 0
    while i < len(s):
        if s[i] != "%":
            i += 1
            continue
        j = i + 1
        if j < len(s) and s[j] == "%":
            out.append("%%")
            i = j + 1
            continue
        mark = ""
        while j < len(s) and s[j] in "-+ #0":
            j += 1
        if j < len(s) and s[j] == "*":
            mark += "*"
            j += 1
        while j < len(s) and s[j].isdigit():
            j += 1
        if j < len(s) and s[j] == "$":
            mark += "$"
            j += 1
        if j < len(s) and s[j] == ".":
            j += 1
            if j < len(s) and s[j] == "*":
                mark += "*"
                j += 1
            while j < len(s) and s[j].isdigit():
                j += 1
        length = ""
        for m in LENGTHS:
            if s.startswith(m, j):
                length, j = m, j + len(m)
                break
        # The C++ side reads bytes: a non-ASCII character after % is one "unknown" token either way.
        out.append(mark + length + (s[j] if j < len(s) else "<end>"))
        i = j + 1
    return out


def usable_as_format(english):
    for t in tokens(english):
        if t == "%%":
            continue
        v = t
        for m in ("I64", "ll", "l", "z", "hh", "h"):
            if v.startswith(m):
                v = v[len(m):]
                break
        if len(v) != 1 or v not in "diuoxXfFeEgGsc":
            return False
    return True


def safe(english, translated):
    if not usable_as_format(english):
        return True
    return tokens(english) == tokens(translated)


def make_template(values):
    pairs = russian_pairs()
    strings = {en: (ru if values == "ru" else en) for en, ru in pairs.items()}
    head = {
        "language": "Name of your language" if values == "en" else "Название языка",
        "code": "xx",
        "author": "",
        "trainer_version": version(),
        "strings": strings,
    }
    return json.dumps(head, ensure_ascii=False, indent=2) + "\n"


def write_templates():
    LANG.mkdir(parents=True, exist_ok=True)
    for v in ("en", "ru"):
        (LANG / f"_template-{v}.json").write_text(make_template(v), encoding="utf-8", newline="\n")
    print(f"templates written to {LANG} ({len(russian_pairs())} texts, version {version()})")


def check_file(path, quiet=False):
    """Problems that stop the file loading, then warnings. Prints a summary line."""
    errors, warnings = [], []
    raw = path.read_bytes()
    if len(raw) > 4 << 20:
        errors.append("larger than 4 MB")
    try:
        data = json.loads(raw.decode("utf-8-sig"))
    except UnicodeDecodeError:
        errors.append("not saved as UTF-8")
        data = None
    except json.JSONDecodeError as e:
        errors.append(f"line {e.lineno}, column {e.colno}: {e.msg}")
        data = None
    known = russian_pairs()
    done = 0
    if data is not None:
        if not isinstance(data, dict):
            errors.append("the file must be one { ... } object")
        else:
            name, code = data.get("language"), data.get("code")
            if not isinstance(name, str) or not name or len(name.encode("utf-8")) > 60:
                errors.append('"language" (the name shown in the menu) is missing or too long')
            if not isinstance(code, str) or not CODE.match(code.lower()):
                errors.append('"code" must be 1-16 letters, digits, - or _ (for example "uk" or "pt-br")')
            elif code.lower() in ("ru", "en"):
                errors.append(f'"code" "{code}" is the built-in language; pick another')
            strings = data.get("strings")
            if not isinstance(strings, dict):
                errors.append('"strings": { ... } is missing')
            else:
                for en, tr in strings.items():
                    if not isinstance(tr, str) or not tr or tr == en:
                        continue
                    if not safe(en, tr):
                        warnings.append(f"left out, the placeholders differ from the English: {en!r} -> {tr!r}")
                        continue
                    if en not in known:
                        warnings.append(f"not a text of this version (renamed or removed?): {en!r}")
                        continue
                    done += 1
    if not quiet or errors or warnings:
        if errors:
            print(f"{path.name}: CAN'T BE USED")
        else:
            print(f"{path.name}: {data.get('language')} ({data.get('code')}), {done}/{len(known)} texts translated "
                  f"({100 * done // max(1, len(known))}%)")
        for e in errors:
            print("   error:", e)
        for w in warnings[:40]:
            print("   warning:", w)
        if len(warnings) > 40:
            print(f"   ...and {len(warnings) - 40} more warnings")
    return errors, warnings


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if args[0] == "template":
        write_templates()
        return 0
    if args[0] == "check":
        bad = 0
        for f in args[1:]:
            errors, _ = check_file(Path(f))
            bad += bool(errors)
        return 1 if bad else 0
    if args[0] == "check-all":
        failed = False
        for v in ("en", "ru"):
            t = LANG / f"_template-{v}.json"
            if not t.exists() or t.read_text(encoding="utf-8") != make_template(v):
                print(f"{t.name} is out of date: run python tools/lang_tool.py template")
                failed = True
        for f in sorted(LANG.glob("*.json")):
            if f.name.startswith("_"):
                continue
            errors, warnings = check_file(f)
            failed |= bool(errors) or any(w.startswith("left out") for w in warnings)
        print("language files:", "problems found" if failed else "ok")
        return 1 if failed else 0
    print(__doc__)
    return 1


if __name__ == "__main__":
    sys.exit(main())
