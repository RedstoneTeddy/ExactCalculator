# ExactCalculator

A calculator that works with as many digits as you want, and tells you when a result is exact.

You type a calculation like in a Python console and get the result. Numbers stay exact fractions as long as possible,
so `1/3 * 3` is exactly `1`. When a function can not give an exact result (`Sqrt(2)`, `Pi`, `Sin(1)`), it is
calculated with as many digits as you choose (for example 100 or 1000), and the result is marked with `≈`.
`/why` shows which part of the calculation was rounded.

> **Status:** being rewritten from scratch in C++ (Windows and Linux). The plan is in [docs/PLAN.md](docs/PLAN.md).
> The older version (Python with a C++ backend) is on the `main` branch.

## Using it

Type a calculation and press Enter. Up and Down go through older inputs; a double-click on an old input puts it into
the input line again. `/help` lists the commands. Click older lines to select them (Shift+click or drag for more),
`Ctrl+C` copies them. `Ctrl+T` opens a new console tab, `Ctrl+,` the settings (for all tabs, or only for one tab), `F1` the help and `F2` the list of functions. A long calculation can be stopped with
Cancel or Escape. The settings are saved in `settings.json` next to the program.

Functions that work already: `Sqrt`, `Root`, `Exp`, `Ln`, `Log`, `^` with every exponent, `Sin`, `Cos`, `Tan`,
`Asin`, `Acos`, `Atan` (in radians), `Abs`, `Round`, `Floor`, `Ceil`, `Min`, `Max`, `Gcd`, `Lcm`, `Fac`, `Choose`,
`Perm`, `Nthprime`, `RandomInt`, `Random`, `If`, `Sum` and `Prod`, and for lists `Len`, `Avg`, `Median`, `Sort` and
`Range`. Constants: `Pi`, `E`, `G` (measured, so never
exact), `C` (exact) and `U`. `Pi` works in any case; `E`, `G`, `C` and `U` only as capitals, so `e`, `g`, `c` and `u`
stay free for variables. `/func` lists everything by category with a short description, `/func Round` shows the details
of one. While you type a call, a small popup above the input line shows its arguments. Roots stay exact where they
can: `Sqrt(9/4) = 3/2`, `8^(2/3) = 4`.
The settings can also show behind every result how long the calculation took.

Lists: `x = [5, 1, 2, 8]`, then `x[0] = 5` and `x[-1] = 8`; `x[0] = 7` changes one item. Math goes item by item: `x * 2`, `Sqrt([4, 9]) = [2, 3]`,
`Range(1, 5)^2 = [1, 4, 9, 16, 25]`. `Sum(x)`, `Max(x)`, `Sort(x)` and the others work on the numbers of a list.

Own functions: `f(x, y) := x*y + 2`, then `f(3, 5)`. They can call themselves:
`fac(n) := If(n < 2, 1, n * fac(n - 1))`. `/save name` saves the tab (variables, functions, settings and lines) into
the folder `sessions` next to the program, `/load name` loads it again (also in the File menu, Ctrl+S and Ctrl+O).
A right-click on the tab of a console gives it a name, which is saved with the session.

## Planned features

- `+ - * / % ^`, roots, variables, `ans`
- Booleans like in C (`0` is false), comparisons, `& | !`, `If(cond, a, b)`
- Combinatorics, `Gcd`, `Lcm`, `Nthprime`, logarithms, trigonometry, rounding, random numbers, constants
- Loops: `Sum(i=1, 5, i^2)`, `Prod(i=1, 5, i)`
- Lists that work like numpy arrays: `[1, 2, 3] * 2 = [2, 4, 6]`, `Avg`, `Median`, ...
- Tabs like in VS Code: every console has its own variables; graphs open in their own tabs
- Settings for calculated digits, guard digits, shown digits and scientific notation, per tab or as default

## Building

ExactCalculator is built with `make` and g++ (C++23). Typing `make` alone only shows the help text.

```
make windows      # output/ExactCalculator.exe
make linux        # output/ExactCalculator
make tests        # build and run all tests (no window or graphics card needed)
make benchmark    # speed test of the number core and the functions
make clean        # delete build/ and output/
```

Compiling runs in parallel with one job per CPU core. Use `JOBS=4` to change that.

The test program can run only some tests, and repeat random tests with the same numbers:

```
./build/tests Framework          # only tests with "Framework" in their name
./build/tests --seed 12345       # random tests use this seed (printed when a random test fails)
```

### Windows (MSYS2 / MinGW-w64)

Install [MSYS2](https://www.msys2.org/) in `C:\msys64`. Then install the compiler, GLFW and FreeType in the MinGW64 shell:

```
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-glfw mingw-w64-x86_64-freetype mingw-w64-x86_64-make
```

Put `C:\msys64\mingw64\bin` first in your `PATH` (the VS Code settings of this project do that for the built-in
terminal). `make windows` copies the needed DLLs from `C:\msys64\mingw64\bin` into `output/`. If MSYS2 is installed
somewhere else, change `WIN_FT_CFLAGS`, `WIN_FT_LIBS` and `WINDOWS_RUNTIME_DLL_DIR` in the [Makefile](Makefile).

### Linux

```
sudo apt install g++ make pkg-config libglfw3-dev libgl-dev libfreetype-dev
make linux
```

g++ 13 or newer is needed (C++23, `std::format`).

## Third-party code

In `include/`: [Dear ImGui](https://github.com/ocornut/imgui) (docking branch), [glad](https://glad.dav1d.de/),
[nlohmann/json](https://github.com/nlohmann/json), [stb_image](https://github.com/nothings/stb) and
[miniaudio](https://miniaud.io/). Each has its own license.

The console font is [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) in `assets/fonts/`, under the SIL Open
Font License (see `assets/fonts/LICENSE.txt`). A monospace font keeps the `^` marks of errors under the right characters.
