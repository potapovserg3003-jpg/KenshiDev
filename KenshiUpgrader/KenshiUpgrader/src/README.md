# KenshiUpgrader

Плагин RE_Kenshi: улучшение предметов с шансом (рулетка).

## Механика

- F1 — открыть/закрыть окно улучшения.
- Слева — предметы из инвентаря отряда игрока (с качеством и ценой).
- Справа — все предметы игры, **дороже выбранного**, с фильтром по имени.
- Шанс = price1 / price2, кап 75%. Зелёная зона на круге = шанс.
- Кнопка «УЛУЧШИТЬ» крутит стрелку 2.5 сек (ease-out, 5 оборотов + доводка).
- Победа: предмет 1 заменяется на предмет 2 с тем же качеством.
- Поражение: предмет 1 уничтожается.

## Требования

- Kenshi 1.0.65 (установщик RE_Kenshi даунгрейдит 1.0.68 -> 1.0.65)
- Установленный RE_Kenshi: https://github.com/BFrizzleFoShizzle/RE_Kenshi
- Visual Studio 2010 toolset (v100) — обязательно, KenshiLib собран им же
- Boost 1.60 (только заголовки)
- Рядом с решением (на уровень выше проекта):
- KenshiLib: https://github.com/BFrizzleFoShizzle/KenshiLib
- KenshiLib_Examples: https://github.com/BFrizzleFoShizzle/KenshiLib_Examples

## Сборка

1. Открой KenshiUpgrader.sln, конфигурация Release x64.
2. В свойствах проекта (если пути отличаются от дефолтных):

- C/C++ -> General -> Additional Include Directories:
`..\KenshiLib\Include;C:\boost_1_60_0`
- Linker -> Input -> Additional Dependencies: `KenshiLib.lib;OgreMain.lib`
- Linker -> General -> Additional Library Directories:
`..\KenshiLib\lib;<папка Kenshi>\x64\` (там лежит OgreMain.lib)
- C/C++ -> Code Generation -> Runtime Library: /MT (как у KenshiLib)

3. Собери — получишь Release\KenshiUpgrader.dll.

## Установка

Скопируй KenshiUpgrader.dll в папку плагинов RE_Kenshi
(`Kenshi\mods\RE_Kenshi\plugins\` — если нет, создай; точный путь см. в README RE_Kenshi).

## Первый запуск — порядок отладки

1. Сначала собери и запусти пример **KillButton** из KenshiLib_Examples —
проверь тулчейн end-to-end.
2. Из KillButton сверь: имена скинов MyGUI и способ создания UI (хук конструктора TitleScreen).
3. Запускай KenshiUpgrader. Если краш — смотри лог (kenshi.log / окно отладки) и иди по TODO в коде.

## TODO-места (проверяются только на живой игре)

1. **Хук PlayerInterface::update** — виртуальный метод. Если нестабильно/краш:
хукай `RootObjectFactory::mainThreadUpdate` (не виртуальный).
2. **RootObjectFactory::createItem(def, NULL_HAND, ...)** — семантика handle
и корректность удаления предмета-зонда через removeItemAutoDestroy.
Если в логе мусор/краш — меняй способ получения цены определения.
3. **Пороги качества** в Quality.h — сверить с отображением в игре.
4. **Скины MyGUI** ("WindowCX", "ListBox", "Button", "EditBox", "ImageBox",
"StaticText") — если окно без рамки/стиля, возьми имена из KillButton-примера.
5. **PlayerInterface::getAllPlayerCharacters / Inventory::getAllItems** —
сигнатуры сверить с актуальным KenshiLib.h в твоей версии репозитория.