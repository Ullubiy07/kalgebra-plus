# KAlgebra+

KAlgebra 26.08.3 с улучшениями интерфейса и визуальным вводом формул.

## Что изменилось

- Исправлено размытие 2D-графика при дробном масштабе экрана.
- График перемещается левой кнопкой мыши; Ctrl + левая выделяет область для приближения.
- Курсор руки при перемещении; скрыты перекрестие и касательная за курсором.
- При запуске открывается 2D Graph. Верхнее меню скрыто; Ctrl+M возвращает его.
- Grid переключает сетку, Axis Labels — числовые подписи на осях.
- Исправлены границы From/To: график ограничивается указанным диапазоном; неверные границы блокируют OK.
- Новый режим Formula: визуальные дроби, степени и корни, кнопки вставки и список Functions. Режим Text сохранён.
- Автономный Flatpak с собственной Analitza и локальными файлами редактора.

## Новый ввод Formula

Поддерживаются арифметика, скобки, дроби, степени, квадратные корни, модуль и факториал `!`.
Переменные: `x`, `y`, `t`, `a`, `b`, `c`. Константы: `e`, `π`.

| Группа | Функции |
|---|---|
| Тригонометрия | `sin`, `cos`, `tan`, `sec`, `csc`, `cot` |
| Гиперболические | `sinh`, `cosh`, `tanh`, `sech`, `csch`, `coth` |
| Обратные | `arcsin`, `arccos`, `arctan`, `arccot`, `arcsec`, `arccsc`, `arcsinh`, `arccosh`, `arctanh`, `arcsech`, `arccsch` |
| Степени и логарифмы | `sqrt`, `exp`, `ln`, `log` (по основанию 10) |
| Округление и модуль | `floor`, `ceiling`, `abs` |
| Другие | `factorial`, `min`, `max`, `gcd`, `lcm` |

Примеры: `1/(x^2+1)`, `e^(-x^2/2)`, `sqrt(x)`, `sin(x)`, `min(x,2)`, `max(x,2,3)`, `gcd(12,18)`, `5!`.
Аргументы функций пишутся в скобках и разделяются запятыми. Тригонометрические функции используют радианы.

Суммы, производные, векторы и матрицы в Formula пока не поддерживаются. Для штатного синтаксиса Analitza остаётся Text.

## Установка

Из готового файла:

```sh
flatpak install --user ./KAlgebraPlus-26.08.3.flatpak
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
