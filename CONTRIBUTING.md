# Как помочь проекту / Contributing

Спасибо, что хотите помочь WorkshopVI Trainer. / Thanks for wanting to help WorkshopVI Trainer.

## Ошибки и идеи / Bugs and ideas

Используйте формы в [Issues](https://github.com/wqwda44/WorkshopVI-Trainer/issues/new/choose): версия трейнера, раннер,
версия игры, пункт меню и строки `ViceHook.log` без личных путей. Вопросы по установке — в [Telegram](https://t.me/WorkshopVI).

Use the issue forms: trainer version, runner, game build, the menu item and the `ViceHook.log` lines (no personal
paths). Install questions go to Telegram.

## Код / Code

- Windows x64, Visual Studio 2022 (C++), CMake 3.21+, Python 3 (for the translation check).

  ```powershell
  cmake -S . -B build -A x64
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  ```

- Все тесты должны проходить, включая `workshop-translations`. / Every test must pass, `workshop-translations` included.
- Функции, работающие с памятью игры, сначала сверяют сборку игры и байты кода и выполняются под SEH (см. существующие
  модули). / Anything touching game memory checks the game build and the code bytes first and runs under SEH, like the
  existing modules.
- Новая функция, ещё не проверенная в игре, получает пометку EXP (`.exp()`), пока её не проверят. / A feature not yet
  checked in game carries EXP (`.exp()`) until it is.
- Никаких игровых файлов, ассетов, скриншотов и извлечённых таблиц в репозитории. / No game files, assets, screenshots or
  extracted tables in the repository.

## Перевод / Translations

Меню пишется по-английски в коде; русский перевод — в `src/workshop_strings.inc`. **Новый текст меню или уведомление
добавляются в перевод в том же изменении.** Проверка:

Menu text is English in the code; the Russian is in `src/workshop_strings.inc`. **A new menu text or notification gets
its translation in the same change.** Check with:

```powershell
python tools/check_translations.py           # что не переведено / what's missing
python tools/check_translations.py --inc     # заготовки строк для .inc / ready-to-fill .inc lines
python tools/check_translations.py --strict  # как в CTest / as CTest runs it
```

Переводите смысл, а не слова, держите длину близкой к английской (меню узкое), сохраняйте `%d`, `%s` и их порядок.
Не подставляйте английские окончания множественного числа через `%s`: формулируйте «Удалено машин: %d».

Translate the meaning, keep about the English length, keep every `%d` / `%s` in order, and don't build plurals with
`%s` — write "Vehicles deleted: %d".

## Авторство / Credit

Проект распространяется под GPL-3.0-or-later. Части, перенесённые из **worldsmith by worldsmithh**, сохраняют указание
авторства в коде, меню и документации ([уведомление](licenses/WorldSmith-NOTICE.md)); то же для Kerosene и ViceHook
([NOTICE.md](NOTICE.md), [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)). Переносите чужой код только по его лицензии и
с указанием автора.

GPL-3.0-or-later. Parts ported from **worldsmith by worldsmithh** keep their credit in code, menu and docs; the same goes
for Kerosene and ViceHook. Port others' code only under its licence and with credit.
