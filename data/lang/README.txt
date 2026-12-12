Workshop Trainer - language files
=================================

Русский - ниже. English first.

Every *.json file in this folder is a language: it shows up in Settings > Language next to Russian and English.
Files whose name starts with _ are templates and are not loaded. Bundled: uk.json (Ukrainian).

Make a translation
------------------
1. Copy _template-en.json (English texts) or _template-ru.json (Russian texts, handy for Ukrainian or Belarusian)
   and name the copy after your language code, for example uk.json, es.json, pt-br.json.
2. At the top, fill in:
     "language": the name shown in the menu, in your language ("Українська", "Español")
     "code":     the same code as the file name: 1-16 of a-z 0-9 - _ (not ru or en)
     "author":   your name or nickname
3. In "strings", replace the text on the right of each line. Leave the left side exactly as it is.
   A line you leave unchanged (or empty) stays English in the menu, so you can translate a bit at a time.
4. Keep every placeholder: %d, %s, %.0f, %.1f, %llu, %% ... the same ones in the same order. They are where the
   trainer puts numbers and names. A line whose placeholders differ is left out (shown in English) - the trainer
   checks this, so a mistake can't crash the game. You may move words around them, not reorder them.
5. Inside the quotes write \" for a quote, \\ for a backslash and \n for a new line. Save as UTF-8.
6. In game: Settings > Reload Languages, then pick it in Settings > Language. If the file has an error, the
   trainer's lines in mods\ViceHook.log name the line and column.

Check it on a PC with Python: python tools/lang_tool.py check uk.json (in the source archive) - it shows the
errors, the lines left out and how much is translated.

New versions add texts: new lines simply show in English until you translate them; the templates of each release
have them all. Send a finished translation to t.me/WorkshopVI or as a pull request on GitHub, and it can ship with
the trainer (with your name).

The menu font is known to show Latin and Cyrillic letters; check other alphabets in game.


По-русски
---------
Каждый *.json в этой папке - отдельный язык: он появляется в Настройки > Язык рядом с русским и английским.
Файлы, имя которых начинается с _, - шаблоны, они не загружаются. В комплекте: uk.json (украинский).

Как сделать перевод:
1. Скопируй _template-en.json (английские тексты) или _template-ru.json (русские - удобно для украинского или
   белорусского) и назови копию кодом языка: uk.json, be.json, es.json.
2. Вверху заполни "language" (название языка, как его показать в меню: "Українська"), "code" (тот же код, что в
   имени файла: 1-16 символов a-z 0-9 - _, не ru и не en) и "author" (твоё имя или ник).
3. В "strings" меняй только текст справа. Левую часть не трогай. Строка, оставленная как есть (или пустая),
   в меню будет на английском - переводить можно по частям.
4. Сохраняй все подстановки: %d, %s, %.0f, %.1f, %llu, %% ... те же и в том же порядке. Строку с другими
   подстановками трейнер не возьмёт (покажет английскую) - так ошибка в файле не уронит игру.
5. Внутри кавычек: \" - кавычка, \\ - обратная косая черта, \n - новая строка. Сохраняй в UTF-8.
6. В игре: Настройки > Перечитать языки, затем выбери язык в Настройки > Язык. Если в файле ошибка, строки трейнера в mods\ViceHook.log
   назовут строку и столбец.

Проверить на ПК с Python: python tools/lang_tool.py check uk.json (в архиве исходников).

В новых версиях появляются новые тексты: они просто будут на английском, пока их не переведёшь. Готовый перевод
присылай в t.me/WorkshopVI или пулл-реквестом на GitHub - он войдёт в трейнер (с твоим именем).
