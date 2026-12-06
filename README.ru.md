# KAlgebra+

[English](README.md) | Русский

KAlgebra 26.08.3 с улучшениями интерфейса и визуальным вводом формул.

![2D-функции с параметрами и диапазонами](docs/screenshots/functions-2d.png)

![Пародийный рисунок Tux из 2D-формул](docs/screenshots/tux-2d.png)

![Сидящий Tux из 3D-поверхностей](docs/screenshots/tux-3d.png)

Файлы примеров: [функции и параметры](examples/functions-2d.kalgebra), [пародийный 2D-Tux](examples/tux-2d.kalgebra), [3D-Tux](examples/tux-3d.kalgebra).
Маскот Tux: Ларри Юинг, создан в GIMP. Обозначения Microsoft и Windows принадлежат Microsoft.

## Что изменилось

- Визуальный ввод формул в 2D и 3D с сохранением режима Text.
- Редактирование строк: цвета, диапазоны, заливка 2D и ползунки параметров.
- Отдельные Open/Save для 2D и 3D с сохранением формул, параметров и настроек вида.
- Точки на 2D-кривых и пересечения, плавная навигация и адаптивная сетка.
- Освещение 3D, чёткая отрисовка при дробном масштабе и исправления ошибок.

## Новый ввод Formula

Поддерживаются арифметика, скобки, дроби, степени, квадратные корни, модуль и факториал `!`.
Координаты: `x`, `y`, `z`. Параметры — одиночные латинские буквы; `e`, `i` и координаты зарезервированы. Пример определения: `a=1`. Константы: `e`, `π`.

| Группа | Функции |
|---|---|
| Тригонометрия | `sin`, `cos`, `tan`, `sec`, `csc`, `cot` |
| Гиперболические | `sinh`, `cosh`, `tanh`, `sech`, `csch`, `coth` |
| Обратные | `arcsin`, `arccos`, `arctan`, `arccot`, `arcsec`, `arccsc`, `arcsinh`, `arccosh`, `arctanh`, `arcsech`, `arccsch` |
| Степени и логарифмы | `sqrt`, `exp`, `ln`, `log` (по основанию 10), `log2` (по основанию 2) |
| Округление и модуль | `floor`, `ceiling`, `abs` |
| Другие | `factorial`, `min`, `max`, `gcd`, `lcm` |

Примеры: `1/(x^2+1)`, `e^(-x^2/2)`, `sqrt(x)`, `sin(x)`, `log2(x)`, `min(x,2)`, `max(x,2,3)`, `gcd(12,18)`, `5!`.
Аргументы функций пишутся в скобках и разделяются запятыми. Тригонометрические функции используют радианы.

Суммы, производные, векторы и матрицы в Formula пока не поддерживаются. Для штатного синтаксиса Analitza остаётся Text.

Кнопки Open/Save находятся рядом с кнопкой полноэкранного режима. Сочетания: **Ctrl+O**, **Ctrl+S**, **Ctrl+Shift+S**.
**Home/End** переходят в начало/конец формулы; **Shift** расширяет выделение.
Значения и границы параметров общие для 2D и 3D, шаги ползунков отдельные. Для параметрических кривых используй Text, например `t->vector {cos(t),sin(t)}` с Range от `0` до `2*pi`.

## Установка

Из готового файла:

```sh
flatpak install --user ./KAlgebraPlus-1.0.0.flatpak
```

Из исходников:

```sh
flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user flathub org.kde.Sdk//6.11 io.qt.qtwebengine.BaseApp//6.11 org.flatpak.Builder
./build-local.sh --force-clean
flatpak install --user ./repo org.kde.kalgebra.Local
```

Запуск: **KAlgebra+** в меню приложений или:

```sh
flatpak run org.kde.kalgebra.Local
```

Основано на KAlgebra и Analitza проекта KDE. Исходные лицензии сохранены; сторонние компоненты перечислены в [THIRD_PARTY.md](THIRD_PARTY.md).
