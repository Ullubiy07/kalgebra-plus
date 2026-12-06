# KAlgebra+

English | [Русский](README.ru.md)

KAlgebra 26.08.3 with an updated interface and visual formula input.

![2D functions with parameter sliders and ranges](docs/screenshots/functions-2d.png)

![A parody Tux drawing built from 2D formulas](docs/screenshots/tux-2d.png)

![A seated Tux built from 3D surfaces](docs/screenshots/tux-3d.png)

Example files: [functions and parameters](examples/functions-2d.kalgebra), [2D Tux parody](examples/tux-2d.kalgebra), [3D Tux](examples/tux-3d.kalgebra).
Tux mascot: Larry Ewing, created with GIMP. Microsoft and Windows marks belong to Microsoft.

## Changes

- Visual formula input for 2D and 3D, alongside the original Text mode.
- Edit formulas directly in the list: colors, visibility, ranges, draggable rows and keyboard navigation.
- Separate Open/Save for 2D and 3D: `.kalgebra` files preserve formulas, colors, ranges and the view.
- Fill 2D shapes from the color circle's context menu.
- Shared parameter values and bounds; separate slider steps: 1 in 2D, 0.01 in 3D by default. Only dependent graphs rebuild.
- Smooth lighting and highlights on 3D surfaces.
- Select a 2D curve, trace coordinates and see intersections, with refined crossings and tangencies for scalar functions.
- Mouse and touchpad navigation, cached implicit curves, pinch zoom and an adaptive grid with axis labels.
- Sharp rendering at fractional display scales; fixes for function domains, invalid input and crashes.
- Start in 2D; a compact Dictionary information overlay and sorted functions.
- One web editor per formula list; a Flatpak with its own Analitza and local editor assets.

## Formula input

Supports arithmetic, parentheses, fractions, powers, square roots, absolute values and factorials (`!`).
Coordinates: `x`, `y`, `z`. Parameters use single Latin letters; `e`, `i` and coordinate names are reserved. Example: `a=1`. Constants: `e`, `π`.

| Group | Functions |
|---|---|
| Trigonometric | `sin`, `cos`, `tan`, `sec`, `csc`, `cot` |
| Hyperbolic | `sinh`, `cosh`, `tanh`, `sech`, `csch`, `coth` |
| Inverse | `arcsin`, `arccos`, `arctan`, `arccot`, `arcsec`, `arccsc`, `arcsinh`, `arccosh`, `arctanh`, `arcsech`, `arccsch` |
| Powers and logarithms | `sqrt`, `exp`, `ln`, `log` (base 10), `log2` (base 2) |
| Rounding and absolute value | `floor`, `ceiling`, `abs` |
| Other | `factorial`, `min`, `max`, `gcd`, `lcm` |

Examples: `1/(x^2+1)`, `e^(-x^2/2)`, `sqrt(x)`, `sin(x)`, `log2(x)`, `min(x,2)`, `max(x,2,3)`, `gcd(12,18)`, `5!`.
Function arguments use parentheses and commas. Trigonometric functions use radians.

Sums, derivatives, vectors and matrices are not supported in Formula mode. Text mode retains Analitza syntax.
For a parametric curve, try `t->vector {cos(t),sin(t)}` in Text mode with Range `0` to `2*pi`.

Open/Save buttons sit next to the fullscreen button. Shortcuts: **Ctrl+O**, **Ctrl+S**, **Ctrl+Shift+S**.
**Home/End** move to the beginning/end of a formula; **Shift** extends the selection.
Parameter values and bounds remain shared between 2D and 3D; each tab has its own slider step.

## Installation

From a release file:

```sh
flatpak install --user ./KAlgebraPlus-1.0.0.flatpak
```

From source:

```sh
flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user flathub org.kde.Sdk//6.11 io.qt.qtwebengine.BaseApp//6.11 org.flatpak.Builder
./build-local.sh --force-clean
flatpak install --user ./repo org.kde.kalgebra.Local
```

Launch **KAlgebra+** from the application menu or run:

```sh
flatpak run org.kde.kalgebra.Local
```

Based on KDE's KAlgebra and Analitza. Original licenses are retained; third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
