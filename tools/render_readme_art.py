"""Original documentation artwork in the Vice Night style; no game assets or gameplay screenshots.

Requires Pillow. Uses installed Segoe UI or DejaVu Sans fonts (not redistributed).
Run from any directory: python tools/render_readme_art.py
"""
from pathlib import Path
import hashlib
import json
import math
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs/images"
OUT.mkdir(parents=True, exist_ok=True)

INK = "#F5EFFF"
MUTED = "#B3A4D6"
PINK = "#FF4FA3"
CYAN = "#35E8F0"
VIOLET = "#A98BFF"
GOLD = "#FFC46B"
ORANGE = "#FF8A4A"
LINE = "#3A2A5C"
CARD = "#170F2C"
CARD2 = "#1F1438"
VERSION = "1.0.0"


def font(size, bold=False):
    paths = [
        Path("C:/Windows/Fonts") / ("segoeuib.ttf" if bold else "segoeui.ttf"),
        Path("/usr/share/fonts/truetype/dejavu") / ("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"),
    ]
    for p in paths:
        if p.exists():
            return ImageFont.truetype(str(p), size)
    raise RuntimeError("Install Segoe UI or DejaVu Sans to render the Cyrillic artwork")


def hexrgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def canvas(w, h, sun=None):
    """Night sky gradient, a blurred sunset glow, faint stars and a neon perspective grid at the bottom."""
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    top, mid, bottom = hexrgb("#0B0620"), hexrgb("#1A0B33"), hexrgb("#2A0E3D")
    for y in range(h):
        t = y / h
        c = lerp(top, mid, t / 0.6) if t < 0.6 else lerp(mid, bottom, (t - 0.6) / 0.4)
        d.line((0, y, w, y), fill=c)
    glow = Image.new("RGBA", (w, h))
    g = ImageDraw.Draw(glow)
    g.ellipse((w * 0.45, h * 0.25, w * 1.25, h * 1.3), fill=(255, 79, 143, 70))
    g.ellipse((-w * 0.25, h * 0.55, w * 0.35, h * 1.4), fill=(53, 232, 240, 28))
    g.ellipse((w * 0.55, -h * 0.4, w * 1.1, h * 0.3), fill=(169, 139, 255, 40))
    im = Image.alpha_composite(im.convert("RGBA"), glow.filter(ImageFilter.GaussianBlur(140)))
    d = ImageDraw.Draw(im)
    seed = 7
    for _ in range(140):
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        x = seed % w
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        y = seed % int(h * 0.55)
        a = 60 + seed % 120
        d.ellipse((x, y, x + 2, y + 2), fill=(245, 239, 255, a))
    if sun:
        draw_sun(im, *sun)
        d = ImageDraw.Draw(im)
    grid(im, w, h)
    return im, ImageDraw.Draw(im)


def draw_sun(im, cx, cy, r):
    """Synthwave sun: a yellow-to-pink disc with horizontal gaps in its lower half."""
    sun = Image.new("RGBA", im.size)
    s = ImageDraw.Draw(sun)
    a, b = hexrgb(GOLD), hexrgb(PINK)
    for y in range(cy - r, cy + r):
        t = (y - (cy - r)) / (2 * r)
        half = math.sqrt(max(0, r * r - (y - cy) ** 2))
        lower = y - cy
        if lower > 0:
            band = 10 + lower * 0.18
            if (lower % band) > band * (0.72 - lower / (r * 2.2)):
                continue
        s.line((cx - half, y, cx + half, y), fill=lerp(a, b, t) + (255,))
    halo = Image.new("RGBA", im.size)
    ImageDraw.Draw(halo).ellipse((cx - r * 1.5, cy - r * 1.5, cx + r * 1.5, cy + r * 1.5), fill=(255, 100, 150, 60))
    im.alpha_composite(halo.filter(ImageFilter.GaussianBlur(60)))
    im.alpha_composite(sun)


def grid(im, w, h):
    """A neon floor grid fading into the horizon."""
    layer = Image.new("RGBA", im.size)
    g = ImageDraw.Draw(layer)
    horizon = int(h * 0.80)
    for i in range(-14, 15):
        x0 = w / 2 + i * 38
        x1 = w / 2 + i * 260
        g.line((x0, horizon, x1, h), fill=(255, 79, 163, 70), width=2)
    for k in range(1, 9):
        y = horizon + (h - horizon) * (k / 8) ** 1.8
        g.line((0, y, w, y), fill=(255, 79, 163, 40 + k * 8), width=2)
    fade = Image.new("L", im.size, 0)
    ImageDraw.Draw(fade).rectangle((0, horizon, w, h), fill=255)
    im.alpha_composite(Image.composite(layer, Image.new("RGBA", im.size), fade))


def palm(im, x, y, scale=1.0, colour=(16, 6, 30, 255)):
    """A palm-tree silhouette rooted at (x, y)."""
    d = ImageDraw.Draw(im)
    pts = []
    for k in range(13):
        t = k / 12
        pts.append((x + math.sin(t * 1.6) * 38 * scale, y - t * 300 * scale))
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        d.line((x0, y0, x1, y1), fill=colour, width=int(16 * scale * (1.2 - 0.5 * (y - y0) / (300 * scale))))
    tx, ty = pts[-1]
    for ang, ln in [(-160, 170), (-130, 190), (-95, 150), (-60, 190), (-25, 170), (10, 140), (180, 140), (150, 160)]:
        a = math.radians(ang)
        poly = []
        for k in range(9):
            t = k / 8
            px = tx + math.cos(a) * ln * scale * t
            py = ty + math.sin(a) * ln * scale * t + (t * t) * 60 * scale
            poly.append((px, py))
        upper = [(px, py - 12 * scale * math.sin(math.pi * i / 8)) for i, (px, py) in enumerate(poly)]
        d.polygon(upper + poly[::-1], fill=colour)


def text(d, xy, value, size=28, colour=INK, bold=False, anchor="la"):
    d.text(xy, value, font=font(size, bold), fill=colour, anchor=anchor)


def card(d, box, fill=CARD, radius=24, outline=LINE):
    d.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=2)


def pill(d, x, y, value, colour=CYAN, size=20):
    w = d.textlength(value, font=font(size, True)) + 36
    d.rounded_rectangle((x, y, x + w, y + 42), radius=21, fill="#211542", outline=colour, width=2)
    text(d, (x + 18, y + 7), value, size, colour, True)
    return x + w + 12


def neon_title(im, xy, value, size, colour):
    glow = Image.new("RGBA", im.size)
    ImageDraw.Draw(glow).text(xy, value, font=font(size, True), fill=hexrgb(colour) + (180,))
    im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(14)))
    ImageDraw.Draw(im).text(xy, value, font=font(size, True), fill=INK)


def footer(d, w, h, label="Оригинальная иллюстрация · не скриншот игры"):
    d.line((72, h - 76, w - 72, h - 76), fill=LINE, width=2)
    text(d, (76, h - 53), label, 19, MUTED)
    text(d, (w - 76, h - 56), "t.me/WorkshopVI", 21, CYAN, True, "ra")


def menu_mock(im, x, y, w, rows, selected, title="WORKSHOP VI"):
    """A schematic of the in-game menu in the Vice Night theme (not a screenshot)."""
    d = ImageDraw.Draw(im)
    row_h = 50
    total = 86 + 44 + len(rows) * row_h + 40
    glow = Image.new("RGBA", im.size)
    ImageDraw.Draw(glow).rounded_rectangle((x - 6, y - 6, x + w + 6, y + total + 6), radius=18, fill=(255, 79, 163, 90))
    im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(18)))
    d = ImageDraw.Draw(im)
    banner = Image.new("RGBA", (w, 86))
    bd = ImageDraw.Draw(banner)
    for yy in range(86):
        bd.line((0, yy, w, yy), fill=lerp(hexrgb("#FF4F8F"), hexrgb("#5B2BC9"), yy / 86) + (255,))
    for k in range(4):
        bd.line((0, 64 + k * 6, w, 64 + k * 6), fill=(255, 255, 255, 26), width=2)
    mask = Image.new("L", (w, 86), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w, 120), radius=14, fill=255)
    im.paste(banner, (x, y), mask)
    d = ImageDraw.Draw(im)
    text(d, (x + w / 2, y + 34), title, 32, INK, True, "mm")
    d.rectangle((x, y + 86, x + w, y + 130), fill="#1B1030")
    text(d, (x + 20, y + 108), "ГЛАВНАЯ", 18, MUTED, True, "lm")
    text(d, (x + w - 20, y + 108), f"{selected + 1} / {len(rows)}", 18, MUTED, False, "rm")
    top = y + 130
    d.rectangle((x, top, x + w, top + len(rows) * row_h + 40), fill="#0F0A1C")
    for i, row in enumerate(rows):
        ry = top + i * row_h
        if i % 2:
            d.rectangle((x, ry, x + w, ry + row_h), fill="#130D22")
        if i == selected:
            sel = Image.new("RGBA", (w, row_h))
            sd = ImageDraw.Draw(sel)
            for xx in range(w):
                sd.line((xx, 0, xx, row_h), fill=lerp(hexrgb(PINK), hexrgb("#7A3BD9"), xx / w) + (235,))
            im.paste(sel, (x, ry), sel)
            d = ImageDraw.Draw(im)
        text(d, (x + 24, ry + row_h / 2), row, 24, INK if i == selected else "#E3D9FA", i == selected, "lm")
        text(d, (x + w - 24, ry + row_h / 2), "›", 28, INK if i == selected else MUTED, False, "rm")
    fy = top + len(rows) * row_h
    d.rectangle((x, fy, x + w, fy + 40), fill="#0C0716")
    text(d, (x + 20, fy + 20), "F3 меню  ·  Tab в избранное", 17, MUTED, False, "lm")
    d.rounded_rectangle((x, y, x + w, fy + 40), radius=14, outline=(255, 79, 163), width=2)


HOME = ["Поиск команд", "Избранное", "Быстрые действия", "Игрок", "Оружие", "Транспорт", "Мир", "Телепорт и карта", "ESP и камера", "Настройки"]


def cover(w=1600, h=800, name="cover.png"):
    im, d = canvas(w, h, sun=(1230, 560, 210))
    palm(im, 1000, h - 120, 1.05)
    palm(im, 1520, h - 100, 1.25)
    d = ImageDraw.Draw(im)
    text(d, (76, 62), "GTA VI  ·  СЮЖЕТНЫЙ РЕЖИМ  ·  WINDOWS x64", 21, CYAN, True)
    neon_title(im, (68, 108), "WORKSHOP VI", 104, PINK)
    neon_title(im, (70, 226), "TRAINER", 104, CYAN)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((76, 362, 186, 368), radius=3, fill=PINK)
    text(d, (76, 396), "Сотни функций. Одно понятное меню.", 40, INK, True)
    text(d, (76, 452), "Хаос, испытания, ESP, транспорт, гардероб — всё под рукой.", 28, MUTED)
    x = pill(d, 76, 520, "RU / EN", CYAN)
    x = pill(d, x, 520, "ESP + РАДАР", VIOLET)
    pill(d, x, 520, "ХАОС И ИСПЫТАНИЯ", PINK)
    x = pill(d, 76, 574, "ПОИСК + ИЗБРАННОЕ", GOLD)
    pill(d, x, 574, "ГЕЙМПАД", CYAN)
    card(d, (76, 640, 520, 700), "#211542", 18, PINK)
    text(d, (98, 670), f"{VERSION}  ·  ИГРА 1.0.2.1", 22, INK, True, "lm")
    menu_mock(im, 1120, 70, 400, HOME[:8], 6)
    d = ImageDraw.Draw(im)
    footer(d, w, h, "WorkshopVI Trainer · оригинальная иллюстрация, схема меню")
    im.convert("RGB").save(OUT / name, optimize=True)
    im.convert("RGB").resize((1280, 640), Image.Resampling.LANCZOS).save(OUT / "social-preview.png", optimize=True)


def navigation():
    w, h = 1600, 1080
    im, d = canvas(w, h)
    text(d, (76, 53), "НАВИГАЦИЯ", 20, CYAN, True)
    neon_title(im, (70, 90), "Всё на своих местах", 60, PINK)
    d = ImageDraw.Draw(im)
    text(d, (76, 178), "Каждый раздел открывается из одного места  ·  схема, не скриншот", 25, MUTED)
    menu_mock(im, 76, 240, 430, HOME, 6)
    d = ImageDraw.Draw(im)
    d.line([(506, 240 + 130 + 6 * 50 + 25), (560, 240 + 130 + 6 * 50 + 25), (560, 330), (600, 330)], fill=PINK, width=3)
    groups = [
        ("ИГРОК", CYAN, ["Здоровье и защита", "Движение и способности", "Розыск и полиция", "Деньги", "Внешность и модель"]),
        ("ТРАНСПОРТ", GOLD, ["Вызвать транспорт", "Ремонт и защита", "Мощность и скорость", "Топливо, покраска и вид", "Трюки · Автопилот · Пульт"]),
        ("МИР", PINK, ["Время и погода", "Трафик и прохожие", "Люди и NPC", "Хаос и веселье", "Испытания · Миссия"]),
    ]
    for gi, (title, colour, rows) in enumerate(groups):
        x0 = 600 + gi * 312
        card(d, (x0, 290, x0 + 292, 760), CARD, 20, colour)
        text(d, (x0 + 24, 318), title, 24, colour, True)
        for i, r in enumerate(rows):
            yy = 378 + i * 74
            d.ellipse((x0 + 24, yy + 10, x0 + 34, yy + 20), fill=colour)
            for k, part in enumerate(wrap(d, r, 22, 220)):
                text(d, (x0 + 46, yy + k * 28), part, 22, INK)
    card(d, (600, 790, 1524, 990), CARD2, 20)
    text(d, (630, 812), "БЫСТРЫЕ ПУТИ", 21, VIOLET, True)
    text(d, (630, 856), "Поиск команд — на русском или английском, по названию и описанию", 25, INK)
    text(d, (630, 898), "Tab / X на геймпаде — закрепить команду в «Избранном»", 25, INK)
    text(d, (630, 940), "F3 — меню  ·  Backspace / B — назад  ·  RB + ← на геймпаде", 23, MUTED)
    footer(d, w, h)
    im.convert("RGB").save(OUT / "menu-guide.png", optimize=True)


def wrap(d, s, size, width):
    words, lines, cur = s.split(" "), [], ""
    for wd in words:
        t = (cur + " " + wd).strip()
        if d.textlength(t, font=font(size)) <= width:
            cur = t
        else:
            lines.append(cur)
            cur = wd
    lines.append(cur)
    return lines


def features():
    w, h = 1600, 1180
    im, d = canvas(w, h)
    text(d, (76, 53), "ЧТО ВНУТРИ", 20, CYAN, True)
    neon_title(im, (70, 90), "Не просто трейнер", 60, PINK)
    d = ImageDraw.Draw(im)
    text(d, (76, 178), f"Главное в версии {VERSION}  ·  оригинальная иллюстрация", 25, MUTED)
    cards = [
        ("Хаос и веселье", PINK, ["Ураган и «Флорида-мэн»", "Метеоритный дождь", "Чёрная дыра, силовое поле", "Дорожная ярость"]),
        ("Испытания", GOLD, ["Волны выживания", "Охота за сокровищами", "Бомба на скорости", "Охота за головами"]),
        ("Весёлое оружие", CYAN, ["Тихий аим", "Машиномёт и гравипушка", "Авиаудар по метке", "Замедление при прицеле"]),
        ("Транспорт", VIOLET, ["327 моделей, без трекеров", "Покраска и покрытие", "Нитро, прыжок, автопилот", "Бесконечное топливо"]),
        ("Игрок", PINK, ["Защита от пуль и огня", "Без урона от падения", "Супер-прыжок", "Скрытие интерфейса игры"]),
        ("ESP и мир", CYAN, ["ESP людей, машин и лута", "Радар и прицел", "165 типов погоды", "Пропуск катсцен"]),
    ]
    for i, (title, colour, rows) in enumerate(cards):
        cx = 76 + (i % 3) * 490
        cy = 250 + (i // 3) * 420
        card(d, (cx, cy, cx + 460, cy + 390), CARD, 22, colour)
        d.rounded_rectangle((cx + 28, cy + 30, cx + 94, cy + 36), radius=3, fill=colour)
        text(d, (cx + 28, cy + 56), title, 34, INK, True)
        for k, r in enumerate(rows):
            text(d, (cx + 28, cy + 132 + k * 56), "›  " + r, 25, "#E3D9FA")
    footer(d, w, h, "Часть функций перенесена из worldsmith by worldsmithh (GPL-3.0)")
    im.convert("RGB").save(OUT / "features.png", optimize=True)


def safe(d, x, y, colour):
    d.rounded_rectangle((x, y, x + 180, y + 156), radius=14, outline=colour, width=5)
    d.rounded_rectangle((x + 18, y + 18, x + 162, y + 137), radius=7, outline=colour, width=3)
    d.ellipse((x + 53, y + 46, x + 118, y + 111), outline=colour, width=4)
    d.line((x + 85, y + 56, x + 85, y + 100), fill=colour, width=4)
    d.line((x + 65, y + 78, x + 105, y + 78), fill=colour, width=4)
    d.rounded_rectangle((x + 132, y + 43, x + 144, y + 76), radius=3, fill=colour)


def package(d, x, y, colour):
    points = [(x, y + 32), (x + 85, y), (x + 174, y + 32), (x + 174, y + 116), (x + 85, y + 151), (x, y + 116), (x, y + 32)]
    d.line(points, fill=colour, width=5, joint="curve")
    d.line([(x, y + 32), (x + 85, y + 66), (x + 174, y + 32)], fill=colour, width=4)
    d.line((x + 85, y + 66, x + 85, y + 151), fill=colour, width=4)
    d.line((x + 40, y + 17, x + 130, y + 51, x + 130, y + 94), fill=colour, width=4)


def money(d, x, y, colour):
    for dx, dy in [(0, 30), (10, 15), (20, 0)]:
        d.rounded_rectangle((x + dx, y + dy, x + dx + 175, y + dy + 105), radius=10, fill="#211542", outline=colour, width=4)
    d.ellipse((x + 91, y + 26, x + 124, y + 79), outline=colour, width=3)
    d.line((x + 53, y + 27, x + 53, y + 80), fill=colour, width=3)
    d.line((x + 163, y + 27, x + 163, y + 80), fill=colour, width=3)


def loot():
    w, h = 1600, 960
    im, d = canvas(w, h)
    text(d, (76, 54), "ESP ЛУТА", 20, CYAN, True)
    neon_title(im, (70, 90), "Видеть, что рядом", 60, PINK)
    d = ImageDraw.Draw(im)
    text(d, (76, 178), "78 моделей объектов · загруженная область игры", 27, MUTED)
    specs = [
        (76, "08", "Сейфы", "Модели сейфов", "для ограблений", GOLD, safe),
        (572, "35", "Наркотики", "Упаковки, тюки", "и контейнеры", CYAN, package),
        (1068, "35", "Деньги", "Пачки, свёртки", "и сумки", PINK, money),
    ]
    for x, count, title, first, second, c, icon in specs:
        card(d, (x, 255, x + 456, 709), CARD, 24, c)
        text(d, (x + 29, 277), count, 35, c, True)
        text(d, (x + 111, 289), "МОДЕЛЕЙ", 18, MUTED, True)
        icon(d, x + 129, 351, c)
        text(d, (x + 30, 536), title, 36, INK, True)
        text(d, (x + 30, 595), first, 25, MUTED)
        text(d, (x + 30, 635), second, 25, MUTED)
    text(d, (78, 748), "Метка показывает модель объекта, а не содержимое.", 29, INK, True)
    text(d, (78, 796), "Возможны пустые или декоративные объекты. Поиск видит ближайший объект каждой модели.", 24, MUTED)
    footer(d, w, h)
    im.convert("RGB").save(OUT / "loot-guide.png", optimize=True)


def manifest():
    images = []
    for p in sorted(OUT.glob("*.png")):
        with Image.open(p) as im:
            size = im.size
        images.append({"file": p.name, "width": size[0], "height": size[1], "sha256": hashlib.sha256(p.read_bytes()).hexdigest()})
    data = {
        "generator": "tools/render_readme_art.py",
        "provenance": "Original documentation illustrations. No game assets or gameplay screenshots.",
        "license": "MIT",
        "images": images,
    }
    (OUT / "manifest.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    cover()
    navigation()
    features()
    loot()
    manifest()
    for p in sorted(OUT.glob("*.png")):
        print(p.name, Image.open(p).size, p.stat().st_size)
