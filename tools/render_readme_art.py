"""Original documentation artwork; no game assets or gameplay screenshots.

Requires Pillow. Uses installed Segoe UI or DejaVu Sans fonts (not redistributed).
Run from any directory: python tools/render_readme_art.py
"""
from pathlib import Path
import math
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs/images"
OUT.mkdir(parents=True, exist_ok=True)
INK = "#F4F4FC"
MUTED = "#A4ADC7"
CYAN = "#69F2E0"
VIOLET = "#A695FF"
LINE = "#303A57"


def font(size, bold=False):
    paths = [
        Path("C:/Windows/Fonts") / ("segoeuib.ttf" if bold else "segoeui.ttf"),
        Path("/usr/share/fonts/truetype/dejavu") / ("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"),
    ]
    for p in paths:
        if p.exists():
            return ImageFont.truetype(str(p), size)
    raise RuntimeError("Install Segoe UI or DejaVu Sans to render the Cyrillic artwork")


def canvas(height):
    im = Image.new("RGB", (1600, height), "#0A1021")
    d = ImageDraw.Draw(im)
    for y in range(height):
        t = y / height
        d.line((0, y, 1600, y), fill=(10 + int(6 * t), 16 + int(5 * t), 33 + int(11 * t)))
    glow = Image.new("RGBA", im.size)
    gd = ImageDraw.Draw(glow)
    gd.ellipse((1020, -180, 1700, 560), fill=(108, 72, 230, 48))
    gd.ellipse((-380, height - 250, 400, height + 450), fill=(38, 182, 170, 23))
    im = Image.alpha_composite(im.convert("RGBA"), glow.filter(ImageFilter.GaussianBlur(130))).convert("RGB")
    d = ImageDraw.Draw(im)
    for x in range(60, 1600, 60):
        for y in range(60, height, 60):
            d.ellipse((x, y, x + 1, y + 1), fill="#26304A")
    return im, d


def text(d, xy, value, size=28, colour=INK, bold=False):
    d.text(xy, value, font=font(size, bold), fill=colour)


def card(d, box, fill="#131D33", radius=24):
    d.rounded_rectangle(box, radius=radius, fill=fill, outline=LINE, width=2)


def pill(d, x, y, value, colour=CYAN, size=20):
    w = d.textlength(value, font=font(size, True)) + 36
    d.rounded_rectangle((x, y, x + w, y + 42), radius=21, fill="#1C2940", outline=LINE)
    text(d, (x + 18, y + 6), value, size, colour, True)
    return x + w + 12


def footer(d, height, label="Документация проекта · оригинальная иллюстрация"):
    d.line((72, height - 76, 1528, height - 76), fill=LINE, width=2)
    text(d, (76, height - 53), label, 19, MUTED)
    text(d, (1260, height - 56), "t.me/WorkshopVI", 21, CYAN, True)


def safe(d, x, y, colour, scale=1):
    def b(a, c, e, f):
        return (x + a * scale, y + c * scale, x + e * scale, y + f * scale)
    d.rounded_rectangle(b(0, 0, 180, 156), radius=14, outline=colour, width=5)
    d.rounded_rectangle(b(18, 18, 162, 137), radius=7, outline=colour, width=3)
    d.ellipse(b(53, 46, 118, 111), outline=colour, width=4)
    d.line(b(85, 56, 85, 100), fill=colour, width=4)
    d.line(b(65, 78, 105, 78), fill=colour, width=4)
    d.rounded_rectangle(b(132, 43, 144, 76), radius=3, fill=colour)


def package(d, x, y, colour):
    points = [(x, y + 32), (x + 85, y), (x + 174, y + 32), (x + 174, y + 116), (x + 85, y + 151), (x, y + 116), (x, y + 32)]
    d.line(points, fill=colour, width=5, joint="curve")
    d.line([(x, y + 32), (x + 85, y + 66), (x + 174, y + 32)], fill=colour, width=4)
    d.line((x + 85, y + 66, x + 85, y + 151), fill=colour, width=4)
    d.line((x + 40, y + 17, x + 130, y + 51, x + 130, y + 94), fill=colour, width=4)


def money(d, x, y, colour):
    for dx, dy in [(0, 30), (10, 15), (20, 0)]:
        d.rounded_rectangle((x + dx, y + dy, x + dx + 175, y + dy + 105), radius=10, fill="#142132", outline=colour, width=4)
    d.ellipse((x + 91, y + 26, x + 124, y + 79), outline=colour, width=3)
    d.line((x + 53, y + 27, x + 53, y + 80), fill=colour, width=3)
    d.line((x + 163, y + 27, x + 163, y + 80), fill=colour, width=3)


def cover():
    im, d = canvas(800)
    text(d, (76, 65), "STORY MODE  /  WINDOWS x64", 21, CYAN, True)
    text(d, (70, 125), "WORKSHOP", 100, INK, True)
    text(d, (70, 245), "VI TRAINER", 100, INK, True)
    d.rounded_rectangle((76, 380, 160, 386), radius=3, fill=CYAN)
    text(d, (76, 417), "Больше контроля.", 42, INK, True)
    text(d, (76, 476), "Понятное меню. Твои правила.", 34, MUTED)
    x = pill(d, 76, 565, "RU / EN")
    x = pill(d, x, 565, "ESP + РАДАР", VIOLET)
    pill(d, x, 565, "ПОИСК + ИЗБРАННОЕ")
    text(d, (76, 650), "Открытый код · Kerosene + ViceHook", 24, MUTED)
    # Abstract radar illustration, intentionally not a game screenshot.
    cx, cy = 1255, 350
    for r in [70, 140, 210, 250]:
        d.ellipse((cx-r, cy-r, cx+r, cy+r), outline="#34425E", width=2)
    d.line((cx - 250, cy, cx + 250, cy), fill="#34425E", width=2)
    d.line((cx, cy - 250, cx, cy + 250), fill="#34425E", width=2)
    d.arc((cx-210, cy-210, cx+210, cy+210), 210, 300, fill=VIOLET, width=6)
    d.line((cx, cy, cx + 160, cy - 160), fill=CYAN, width=3)
    d.polygon([(cx, cy-13), (cx-10, cy+10), (cx+10, cy+10)], fill=INK)
    for dx, dy, c in [(-115,-90,CYAN),(130,100,VIOLET),(-60,160,"#FFE19C"),(180,-25,CYAN)]:
        d.ellipse((cx+dx-7, cy+dy-7, cx+dx+7, cy+dy+7), fill=c)
    card(d, (1030, 620, 1492, 682), "#17233A", 17)
    text(d, (1053, 632), "0.9 PREVIEW  /  ИГРА 1.0.2.1", 22, VIOLET, True)
    footer(d, 800, "WorkshopVI Trainer · сюжетный режим")
    im.save(OUT / "cover.png", optimize=True)
    im.resize((1280, 640), Image.Resampling.LANCZOS).save(OUT / "social-preview.png", optimize=True)


def navigation():
    im, d = canvas(1050)
    text(d, (76, 53), "НАВИГАЦИЯ", 20, CYAN, True)
    text(d, (72, 95), "Нужная функция — ближе", 58, INK, True)
    text(d, (76, 176), "Схема разделов  ·  не скриншот игрового интерфейса", 25, MUTED)
    card(d, (76, 245, 565, 914))
    text(d, (106, 269), "ГЛАВНОЕ МЕНЮ", 22, MUTED, True)
    rows = ["Поиск команд", "Избранное", "ESP и радар", "Быстрые действия", "Персонаж", "Транспорт", "Мир / карта", "Настройки"]
    for i, row in enumerate(rows):
        y = 325 + i * 68
        if i == 2:
            d.rounded_rectangle((94, y-4, 547, y+52), radius=12, fill="#284D55")
            d.rounded_rectangle((94, y-4, 100, y+52), radius=3, fill=CYAN)
        text(d, (119, y), row, 29, CYAN if i == 2 else INK, i == 2)
        text(d, (509, y), "›", 30, CYAN if i == 2 else MUTED)
    d.line([(565, 486), (605, 486), (605, 300), (640, 300)], fill=CYAN, width=3)
    card(d, (640, 245, 1524, 614))
    text(d, (675, 269), "ESP И РАДАР", 27, CYAN, True)
    text(d, (675, 327), "Быстрые режимы", 28, INK, True)
    text(d, (675, 371), "Люди и машины · враги · полиция", 27, MUTED)
    d.line((675, 424, 1487, 424), fill=LINE, width=2)
    text(d, (675, 454), "ESP лута", 31, INK, True)
    text(d, (675, 505), "Сейфы · наркотики · модели денег", 27, MUTED)
    text(d, (675, 553), "Радар · прицел · параметры отображения", 25, MUTED)
    card(d, (640, 641, 1524, 914))
    text(d, (675, 666), "ЕЩЁ ДВА ПОЛЕЗНЫХ ПУТИ", 21, VIOLET, True)
    text(d, (675, 714), "Персонаж → Деньги / Розыск и полиция", 28, INK, True)
    text(d, (675, 762), "Транспорт → Пульт машины", 28, INK, True)
    text(d, (675, 819), "Tab / X — закрепить выбранную команду", 25, MUTED)
    text(d, (675, 861), "F3 — открыть меню · Backspace / B — назад", 24, MUTED)
    footer(d, 1050)
    im.save(OUT / "menu-guide.png", optimize=True)


def loot():
    im, d = canvas(960)
    text(d, (76, 54), "ESP ЛУТА", 20, CYAN, True)
    text(d, (72, 95), "Видеть, что находится рядом", 58, INK, True)
    text(d, (76, 176), "78 моделей объектов · загруженная область игры", 27, MUTED)
    specs = [
        (76, "08", "Сейфы", "Модели сейфов", "для ограблений", "#FFE19C", safe),
        (572, "35", "Наркотики", "Упаковки, тюки", "и контейнеры", CYAN, package),
        (1068, "35", "Деньги", "Пачки, свёртки", "и сумки", VIOLET, money),
    ]
    for x, count, title, first, second, c, icon in specs:
        card(d, (x, 255, x+456, 709))
        text(d, (x+29, 277), count, 35, c, True)
        text(d, (x+111, 289), "МОДЕЛЕЙ", 18, MUTED, True)
        icon(d, x+129, 351, c)
        text(d, (x+30, 536), title, 36, INK, True)
        text(d, (x+30, 595), first, 25, MUTED)
        text(d, (x+30, 635), second, 25, MUTED)
    text(d, (78, 748), "Метка показывает модель объекта, а не содержимое.", 29, INK, True)
    text(d, (78, 796), "Возможны пустые или декоративные объекты. Поиск видит ближайший объект каждой модели.", 24, MUTED)
    footer(d, 960, "Схема возможностей · не кадр из игры")
    im.save(OUT / "loot-guide.png", optimize=True)


if __name__ == "__main__":
    cover()
    navigation()
    loot()
    for p in sorted(OUT.glob("*.png")):
        print(p.name, Image.open(p).size, p.stat().st_size)
