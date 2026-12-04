# KAlgebra+

Локальная версия KAlgebra 26.08.3 с улучшениями интерфейса и автономной сборкой Flatpak.

## Изменения

- Чёткий 2D-график при дробном HiDPI.
- Перемещение графика левой кнопкой, выделение области через Ctrl + левую кнопку.
- Курсоры руки при перемещении и крестика при выделении.
- Скрытые направляющие курсора и касательная.
- Запуск с вкладки 2D; верхнее меню скрыто и переключается Ctrl+M.
- Независимые переключатели Grid и Axis Labels в контекстном меню графика.
- Базовый визуальный ввод формул MathLive с переключением Formula / Text.

Визуальный ввод — прототип: арифметика, дроби, степени, квадратные корни,
sin/cos/tan, exp/ln, модуль, константы e/π и переменные x/y/t/a/b/c.
Неподдерживаемые выражения можно вводить в Text. Редактор и шрифты локальные;
для ввода не требуется CDN или подключение к интернету.

## Сборка

Требуются Flatpak, KDE SDK 6.11, QtWebEngine BaseApp 6.11 и Flatpak Builder:

```sh
flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user flathub org.kde.Sdk//6.11 io.qt.qtwebengine.BaseApp//6.11 org.flatpak.Builder
./build-local.sh --force-clean
flatpak install --user ./repo org.kde.kalgebra.Local
```

Запуск:

```sh
flatpak run org.kde.kalgebra.Local
```

Установщик для переноса:

```sh
flatpak build-bundle repo KAlgebraPlus.flatpak org.kde.kalgebra.Local master --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo
```

Среда org.kde.Platform//6.11 устанавливается отдельно. Системные библиотеки
Manjaro не используются. Внутренний ID сохранён для совместимости настроек;
название в меню — KAlgebra+.

## Проверки

```sh
node tests/formula-adapter.test.mjs
```

Во время Flatpak-сборки также выполняются проверки настоящих переключателей
Grid/Axis Labels, отрисовки, действий мыши и связи MathLive → WebChannel → Analitza.

## Структура

- `sources/kalgebra/` — приложение и визуальный редактор.
- `sources/analitza/` — математическая библиотека и исправление HiDPI.
- `sources/eigen-3.4.0/` — зависимость для математических операций.
- `org.kde.kalgebra.Local.json` — рецепт Flatpak.
- `tests/` — проверки преобразования формул.

Основано на KAlgebra и Analitza проекта KDE. Исходные лицензии сохранены.
MathLive 0.111.4 поставляется со своей MIT-лицензией в каталоге `formula-assets`.
