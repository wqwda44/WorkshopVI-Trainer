#pragma once
#include "workshop_json.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace workshop {
// 0 Russian (built in), 1 English (the texts in the code), 2 and up: languageFiles()[language - 2]. Saved by
// settings.cpp as the language's code, so adding or removing a file doesn't change which one you picked.
inline int language = 0;

// ---- language files: <mods>\WorkshopTrainer\lang\*.json, read by settings.cpp (format: lang\README.txt) ----
struct LanguageFile {
    std::string code, name, author, file;
    std::unordered_map<std::string, std::string> words;  // English text -> translation
    int refused = 0;  // translations left out because they'd change what a printf format reads
};
inline std::vector<LanguageFile>& languageFiles() {
    static std::vector<LanguageFile> files;
    return files;
}

// What each '%' in `s` makes printf read, as the C runtime sees it: "%%", or the length modifier and conversion
// ("d", "lld", "s", "f"...) with "*" / "$" in front for a star width or a positional argument. Flags, width and
// precision are left out: "%.1f" and "%.0f" read the same argument.
inline std::vector<std::string> formatTokens(std::string_view s) {
    std::vector<std::string> out;
    auto digit = [&](size_t j) { return j < s.size() && s[j] >= '0' && s[j] <= '9'; };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') continue;
        size_t j = i + 1;
        if (j < s.size() && s[j] == '%') { out.push_back("%%"); i = j; continue; }
        std::string mark;
        while (j < s.size() && std::string_view("-+ #0").find(s[j]) != std::string_view::npos) ++j;
        if (j < s.size() && s[j] == '*') { mark += '*'; ++j; }
        while (digit(j)) ++j;
        if (j < s.size() && s[j] == '$') { mark += '$'; ++j; }
        if (j < s.size() && s[j] == '.') {
            ++j;
            if (j < s.size() && s[j] == '*') { mark += '*'; ++j; }
            while (digit(j)) ++j;
        }
        std::string length;
        for (std::string_view m : {"I64", "hh", "ll", "h", "l", "z", "j", "t", "L"})
            if (s.substr(j, m.size()) == m) { length = std::string(m); j += m.size(); break; }
        out.push_back(mark + length + (j < s.size() ? std::string(1, s[j]) : std::string("<end>")));
        i = j < s.size() ? j : s.size();
    }
    return out;
}

// The English text works as a printf format: every '%' is "%%" or a conversion the trainer uses.
inline bool usableAsFormat(std::string_view english) {
    for (const std::string& t : formatTokens(english)) {
        if (t == "%%") continue;
        std::string_view v(t);
        for (std::string_view m : {"I64", "ll", "l", "z", "hh", "h"})
            if (v.substr(0, m.size()) == m) { v.remove_prefix(m.size()); break; }
        if (v.size() != 1 || std::string_view("diuoxXfFeEgGsc").find(v[0]) == std::string_view::npos) return false;
    }
    return true;
}

// A translation may replace `english` only if printf would read the same arguments from it: notifications translate
// their format before formatting, and a %s where the code passes a number would crash the game. English text with a
// literal % ("5% a second") is never a format, so its translation is free.
inline bool safeTranslation(std::string_view english, std::string_view translated) {
    if (!usableAsFormat(english)) return true;
    return formatTokens(english) == formatTokens(translated);
}

// Reads a language file. false with the reason in *why when it can't be used at all; unsafe lines are only counted.
inline bool parseLanguageFile(std::string_view text, LanguageFile* out, std::string* why) {
    *out = LanguageFile{};
    why->clear();
    json::Value root;
    if (!json::parse(text, &root, why)) return false;
    if (!root.isObject()) { *why = "the file must be one { ... } object"; return false; }
    out->name = root.str("language");
    out->author = root.str("author");
    out->code = root.str("code");
    std::transform(out->code.begin(), out->code.end(), out->code.begin(), [](char c) { return char(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (out->name.empty() || out->name.size() > 60) { *why = "\"language\" (the name shown in the menu) is missing or too long"; return false; }
    if (out->code.empty() || out->code.size() > 16 ||
        out->code.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
        *why = "\"code\" must be 1-16 letters, digits, - or _ (for example \"uk\" or \"pt-br\")";
        return false;
    }
    if (out->code == "ru" || out->code == "en") { *why = "\"code\" \"" + out->code + "\" is the built-in language; pick another"; return false; }
    const json::Value* strings = root.get("strings");
    if (!strings || !strings->isObject()) { *why = "\"strings\": { ... } is missing"; return false; }
    for (const auto& kv : strings->o) {
        if (!kv.second.isString() || kv.second.s.empty() || kv.second.s == kv.first) continue;  // not translated yet
        if (!safeTranslation(kv.first, kv.second.s)) { ++out->refused; continue; }
        out->words.emplace(kv.first, kv.second.s);
    }
    return true;
}

inline int languageCount() { return 2 + int(languageFiles().size()); }
inline std::vector<std::string> languageNames() {  // each in its own language, for Settings > Language
    std::vector<std::string> names = {"Русский", "English"};
    for (const LanguageFile& f : languageFiles()) names.push_back(f.name);
    return names;
}
inline std::string languageCode(int index) {
    if (index == 1) return "en";
    if (index >= 2 && size_t(index - 2) < languageFiles().size()) return languageFiles()[size_t(index - 2)].code;
    return "ru";
}
inline int languageIndex(const std::string& code) {  // Russian for a code no file has (any more)
    if (code == "en") return 1;
    for (size_t i = 0; i < languageFiles().size(); ++i)
        if (languageFiles()[i].code == code) return int(i) + 2;
    return 0;
}
// Presentation only: action lookups, catalogue names and file formats stay stable.
inline std::string translateRussian(const std::string& text) {
    static const std::unordered_map<std::string_view, std::string_view> words = {
#include "workshop_strings.inc"
        {"God Mode", "Неуязвимость"}, {"Invisible", "Невидимость"},
        {"Freeze Player", "Заморозить персонажа"}, {"Police Ignore You", "Полиция игнорирует"},
        {"Everyone Ignores You", "Прохожие игнорируют"}, {"Never Wanted", "Отключить розыск"},
        {"Clear Wanted Level", "Снять розыск"}, {"Wanted Level", "Уровень розыска"},
        {"Set Wanted Level", "Применить уровень розыска"}, {"Cash", "Наличные"},
        {"Cash Amount", "Сумма наличных"}, {"Add Cash", "Добавить наличные"},
        {"Set Cash", "Установить наличные"}, {"BuckMe Amount", "Сумма на счёте"},
        {"Add BuckMe", "Добавить на счёт BuckMe"}, {"Set BuckMe", "Установить баланс BuckMe"},
        {"Heal & Restore Vitals", "Восстановить здоровье"}, {"Run Speed", "Скорость бега"},
        {"No Ragdoll", "Не падать от ударов"}, {"Unlimited Stamina", "Бесконечная выносливость"},
        {"Bring Other Protagonist", "Позвать второго героя"},
        {"Loadouts", "Комплекты оружия"}, {"Give Weapons", "Выдать оружие"},
        {"Ammo", "Боеприпасы"}, {"Bullets & Gun Modes", "Эффекты стрельбы"},
        {"Drop Current Weapon", "Бросить оружие в руках"}, {"Current Weapon", "Оружие в руках"},
        {"Weapons Found", "Найдено оружия"}, {"Refill All Ammo", "Пополнить все боеприпасы"},
        {"Infinite Ammo", "Бесконечные боеприпасы"}, {"No Reload", "Без перезарядки"},
        {"Remove All Ammo", "Убрать все боеприпасы"}, {"Impact Effect", "Эффект попадания"},
        {"Explosion Type", "Тип взрыва"}, {"Explosion Size", "Сила взрыва"},
        {"Explosion Sound", "Звук взрыва"}, {"One-Hit Kills", "Убийство с одного попадания"},
        {"Pistols", "Пистолеты"}, {"Revolvers", "Револьверы"}, {"SMGs", "Пистолеты-пулемёты"},
        {"Assault Rifles", "Штурмовые винтовки"}, {"Rifles", "Винтовки"},
        {"Machine Guns", "Пулемёты"}, {"Shotguns", "Дробовики"}, {"Sniper Rifles", "Снайперские винтовки"},
        {"Heavy & Launchers", "Тяжёлое оружие"}, {"Throwables", "Метательное оружие"},
        {"Melee", "Ближний бой"}, {"Tools & Other", "Инструменты и прочее"}, {"Unarmed", "Без оружия"},
        {"Off", "Выкл."}, {"On", "Вкл."}, {"Explosive", "Взрывные"}, {"Incendiary", "Зажигательные"},
        {"Teleport Gun", "Телепорт выстрелом"}, {"Delete Gun", "Удаление выстрелом"}, {"Force Gun", "Толчок выстрелом"},
        {"Category", "Категория"}, {"Search Vehicles", "Поиск транспорта"},
        {"Spawn Inside", "Сразу сесть за руль"}, {"Despawn Previous", "Убирать предыдущую машину"},
        {"Placement", "Место появления"}, {"Beside You", "Рядом"}, {"On the Road", "На дороге"},
        {"No Trackers", "Без трекеров"}, {"Delete Last Spawned", "Убрать последнюю созданную"},
        {"Delete All Spawned", "Убрать весь созданный транспорт"},
        {"Search All Vehicles", "Поиск по всему транспорту"}, {"Search...", "Найти по названию…"},
        {"Clear Search", "Сбросить поиск"}, {"Spawn by Model Name...", "Вызвать по имени модели…"},
        {"Add Current Vehicle to List", "Сохранить текущую машину в каталог"},
        {"Show Rejected Models", "Показать неподдерживаемые модели"}, {"Models Checked", "Проверено моделей"},
        {"Speedometer", "Спидометр"}, {"Show Speedometer", "Показывать спидометр"},
        {"Next Preset", "Следующий заводской вариант"}, {"Previous Preset", "Предыдущий заводской вариант"},
        {"Remove Tracker", "Снять трекер"}, {"Instant Repair", "Починить и помыть"},
        {"Fix Tyres", "Починить шины"}, {"Auto Repair", "Автоматический ремонт"},
        {"Indestructible", "Неуязвимость машины"}, {"Engine Power", "Мощность двигателя"},
        {"Top Speed Boost", "Прибавка к максимальной скорости"}, {"Max Performance", "Максимальные характеристики"},
        {"Speed Boost", "Резко ускориться"}, {"Stop", "Остановить"},
        {"Flip Upright", "Поставить на колёса"}, {"Delete Current Vehicle", "Удалить текущую машину"},
        {"Apply Custom Paint", "Применить свой цвет"},
        {"Upgrade Parts (Engine, Brakes, Gearbox)", "Двигатель, тормоза и коробка"},
        {"Bottom Right", "Справа внизу"}, {"Bottom Centre", "По центру внизу"}, {"Top Right", "Справа вверху"},
        {"Units", "Единицы"}, {"Position", "Положение"}, {"Reset Peak", "Сбросить максимум"},
        {"Peak Speed", "Максимальная скорость"}, {"Speed Check", "Проверка скорости"},
        {"Saved Locations", "Сохранённые места"}, {"Wardrobe (Jason & Lucia)", "Одежда Джейсона и Лусии"},
        {"Animations", "Анимации"}, {"Noclip", "Полёт сквозь объекты"}, {"First Person", "Вид от первого лица"},
        {"Position X", "Положение по горизонтали"}, {"Position Y", "Положение по вертикали"},
        {"Menu Width", "Ширина меню"}, {"Accent Color", "Тема оформления"}, {"Reload Themes", "Обновить список тем"},
        {"Show Logo Banner", "Показывать логотип"}, {"Snow", "Снег"},
        {"Footer Key Hints", "Подсказки управления"}, {"Pricedown Headings", "Шрифт GTA в заголовках"},
        {"Text Vertical Nudge", "Смещение текста в строках"}, {"Clean Recording Mode", "Чистый экран для записи"},
        {"Reload Data Files", "Перечитать каталоги и закладки"}, {"Turn Everything Off", "Выключить все режимы"},
        {"Reset UI", "Сбросить оформление"}, {"Reset Hotkeys", "Сбросить горячие клавиши"},
        {"Pad", "Геймпад"}, {"Emulator", "Эмулятор"}, {"Game Build", "Версия игры"},
        {"One Copy Check", "Проверка второго трейнера"}, {"Vehicle Models", "Модели транспорта"},
        {"Ped Models", "Модели персонажей"}, {"Camera Rotation Units", "Углы камеры"},
        {"Background Job", "Текущее действие"}, {"Weapon Carry Classes", "Классы оружия"},
        {"idle", "нет"}, {"degrees", "градусы"}, {"radians", "радианы"},
        {"Nothing here yet.", "Здесь пока нет пунктов."},
        {"Hides your character.", "Делает персонажа невидимым."},
        {"Locks your character in place.", "Персонаж остаётся на месте."},
        {"Police won't react to you.", "Полиция перестаёт реагировать на персонажа."},
        {"No ped reacts to you.", "Прохожие перестают реагировать на персонажа."},
        {"Keeps your wanted level at zero and the cap at 0 stars.", "Удерживает розыск на нуле."},
        {"Clears your current wanted level.", "Снимает текущий розыск."},
        {"Pick a level, then use Set Wanted Level.", "Выбери число звёзд и нажми «Применить уровень розыска»."},
        {"Clears, then raises your wanted level to the value above.", "Устанавливает выбранное выше число звёзд."},
        {"Full health and all six vitals.", "Восстанавливает здоровье и все основные показатели."},
        {"You don't fall over when hit.", "Персонаж не падает при ударах."},
        {"Sprint forever.", "Позволяет бежать без расхода выносливости."},
        {"Refill, infinite ammo, no reload.", "Пополнение боеприпасов и стрельба без перезарядки."},
        {"Max ammo for every weapon.", "Пополняет боеприпасы ко всему оружию."},
        {"Bottomless magazine.", "Позволяет стрелять без перезарядки магазина."},
        {"Any ped you shoot dies at once.", "Одного попадания достаточно, чтобы убить NPC."},
        {"Fix engine, body and fuel tank, and wash it.", "Чинит двигатель, кузов, бак и моет машину."},
        {"Repair every tyre.", "Чинит все шины текущей машины."},
        {"Keep the vehicle you're in fully repaired.", "Постоянно ремонтирует машину, в которой ты находишься."},
        {"Your vehicle can't be damaged and its tyres can't burst.", "Защищает машину от повреждений и проколов шин."},
        {"Default position, size and colours.", "Возвращает исходное положение, размер и цвета меню."},
        {"Show the controls under the menu.", "Показывает клавиши навигации под меню."},
    };
    const auto found = words.find(text);
    return found == words.end() ? text : std::string(found->second);
}
// The text in the menu's language. (Named when Russian was the only translation; every caller means "translated".)
// A language file without this text shows the English.
inline std::string russian(const std::string& text) {
    if (language == 1) return text;
    if (language >= 2 && size_t(language - 2) < languageFiles().size()) {
        const auto& words = languageFiles()[size_t(language - 2)].words;
        const auto found = words.find(text);
        return found == words.end() ? text : found->second;
    }
    return translateRussian(text);
}
}  // namespace workshop
