# ViceHook: изоляция геймпада в меню

В релизе WorkshopVI 0.9.1 используется ViceHook с изменением input-слоя относительно MIT-исходников ACDevkit, commit `1f455cf52d5d4e4d722792cc6cebd95b3d009377`.

Патч добавляет отдельный флаг `4` для `blockGameInput`: он обнуляет кнопки, стики и триггеры в ответах игре через XInput и SDL3. Чтение исходного состояния геймпада для плагинов остаётся доступным через `getPadState`. Старые флаги `VH_BLOCK_KEYBOARD` и `VH_BLOCK_PAD_NAV` сохраняют прежнее поведение. Блокировка, как и раньше, истекает через 500 мс без обновления.

Дополнительный экспорт `workshopInputCapabilities` сообщает о поддержке нового флага. Трейнер получает его через `GetProcAddress`; со старым ViceHook доступны меню и экранная клавиатура, но полная изоляция ввода игры не гарантируется. Если SDL detour установить не удалось, ViceHook пишет об этом в журнал.

## Воспроизвести сборку

В Windows с Visual Studio C++ tools и CMake:

```powershell
git clone https://github.com/ACDevkit/vicehook.git vicehook-workshop
cd vicehook-workshop
git checkout 1f455cf52d5d4e4d722792cc6cebd95b3d009377
git apply 'D:\WorkshopVI-Trainer\patches\vicehook-controller-isolation.patch'
cmake -S . -B build -A x64
cmake --build build --config Release --target ViceHook
```

Замени путь к патчу фактическим. CMake загружает MinHook v1.3.3; для этого нужен доступ к сети. Готовый файл — `build/Release/ViceHook.dll`. Лицензии ViceHook, MinHook и NativeDB сохранены в `licenses/`.

Изменение не устанавливает драйвер и не добавляет поддержку контроллера, которого не видят XInput или SDL3 самого раннера. Требуется проверка на реальном устройстве; автоматические тесты клавиатуры и переходов кнопок не подтверждают совместимость всех геймпадов.
