# ExactCalculator

A calculator that works with as many digits as you want, and tells you when a result is exact.

You type a calculation like in a Python console and get the result. Numbers stay exact fractions as long as possible,
so `1/3 * 3` is exactly `1`. Roots and Pi stay exact too: `Sqrt(8) = 2*Sqrt(2)`, `Sin(Pi/6) = 1/2` and
`Sqrt(2)^2 = 2`. When a result can not be written exactly (`Ln(2)`, `E`, `Sin(1)`), it is calculated with as many
digits as you choose (for example 100 or 1000), and the result is marked with `≈`. `/why` shows which part of the
calculation was rounded.

> **Status:** rewritten from scratch in C++ for Windows and Linux; all planned milestones are done. How it works
> inside is in [docs/PLAN.md](docs/PLAN.md). The older version (Python with a C++ backend) is on the `main` branch.

## Using it

Type a calculation and press Enter. The input line is colored while you type: numbers, built-in functions and
constants each have their own soft color, the bracket at the cursor and its partner are marked, and text that can not
be read (like `2x`) is underlined in red. While the cursor is inside a call, a small box above the input line shows
its arguments. `Tab` completes names of functions, variables and commands. Typing `*`, `+`, `^` or `%` into an empty
line starts it with `ans`, so `* 2` doubles the last result.

| What | Example |
|---|---|
| Math | `+ - * / % ^`, brackets, `ans` for the last result |
| Variables | `a = 2.5`, then `a * 4` |
| Exact where possible | `1/3 * 3 = 1`, `Sqrt(9/4) = 3/2`, `8^(2/3) = 4` |
| Exact roots and Pi | `Sqrt(12) = 2*Sqrt(3)`, `Sqrt(2)^2 = 2`, `1/(Sqrt(3) - Sqrt(2)) = Sqrt(2) + Sqrt(3)`, `Cos(Pi/12) = (Sqrt(2) + Sqrt(6))/4`, `Asin(1/2) = Pi/6`, `Roots(x^2 - 2) = [-Sqrt(2), Sqrt(2)]` |
| Conditions (like in C, `0` is false) | `a < 3`, `a == b & !c`, `If(a > 0, a, -a)` |
| Loops | `Sum(k=1, 100, k^2)`, `Prod(k=1, 5, k)` (any name except `i`, which is the imaginary unit) |
| Solve, derive, integrate, limits | `Solve(x=1, 2, x^2 - 2)`, `Derivative(x=3, x^3) = 27`, `Integral(x=0, 1, x^2) = 1/3`, `Integral(x=0, Inf, Exp(-x)) ≈ 1`, `Limit(x=0, Sin(x)/x) = 1` |
| Equations and polynomials | `Solve(x + y = 3, x - y = 1) = [2, 1]`, `Solve(3*x = 2) = 2/3`, `Roots(x^2 + 4) = [-2i, 2i]`, `Roots(x^3 - x^2) = [0, 0, 1]` |
| Own functions (also recursive) | `f(x, y) := x*y + 2`, `fac(n) := If(n < 2, 1, n * fac(n - 1))` |
| Lists, math goes item by item | `x = [5, 1, 2, 8]`, `x[0]`, `x[-1]`, `x[0] = 7`, `x * 2`, `Sqrt([4, 9])`, `Range(1, 5)^2` |
| Complex numbers | `(3 + 4i) * (1 - 2i) = 11 - 2i`, `(1 + i)^2 = 2i`, `Sqrt(3 + 4i) = 2 + i`, `Abs(3 + 4i) = 5`, `Exp(Pi*i) = -1` |
| Matrices (lists of rows) | `[[1, 2], [3, 4]] @ [[5, 6], [7, 8]]`, `Det([[1, 2], [3, 4]]) = -2`, `Inv(A)`, `Linsolve(A, b)`, `Mpow([[1, 1], [1, 0]], 10)` |
| Graphs | `/graph x^2; Sin(x); a*Cos(x)`, curves like `/graph (Cos(t), Sin(t))`, relations like `/graph x^2 + y^2 = 4; y < x^2`, points like `/graph [1, 2, 3], [2, 4, 5]` |
| 3D graphs | `/graph3d x^2 - y^2; Sin(x)*Cos(y)`, curves like `/graph3d (Cos(t), Sin(t), t/5)`, surfaces like `/graph3d (Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v))` or `/graph3d x^2 + y^2 + z^2 = 16` |

**Functions** (93 in all):

| Group | Functions |
|---|---|
| Powers, roots, logarithms | `Sqrt`, `Cbrt`, `Root`, `Exp`, `Ln`, `Log`, `Hypot` |
| Angles (in radians) | `Sin`, `Cos`, `Tan`, `Sec`, `Csc`, `Cot`, `Asin`, `Acos`, `Atan`, `Atan2`, `Deg`, `Rad`, and `Sinh`, `Cosh`, `Tanh`, `Asinh`, `Acosh`, `Atanh` |
| Complex numbers | `Re`, `Im`, `Conj`, `Arg` (and most functions above take complex numbers too) |
| Rounding and parts | `Abs`, `Sign`, `Round`, `Floor`, `Ceil`, `Trunc`, `Frac`, `Num`, `Den`, `Fraction`, `Min`, `Max` |
| Whole numbers | `Gcd`, `Lcm`, `Isprime`, `Nthprime`, `Factor`, `Divisors`, `Phi`, `Fib`, `Fac`, `Choose`, `Perm` |
| Random | `RandomInt`, `Random` |
| Conditions and loops | `If`, `Sum`, `Prod` |
| Lists | `Len`, `Sort`, `Reverse`, `Unique`, `Count`, `Find`, `Slice`, `Concat`, `Cumsum`, `Range`, `Dot`, `Norm`, `Cross` |
| Matrices and vectors | `Det`, `Inv`, `Transpose`, `Trace`, `Rank`, `Rref`, `Linsolve`, `Identity`, `Mpow`, `Shape`, and `@` for the matrix product (`*` stays item by item) |
| Statistics | `Avg`, `Median`, `Mode`, `Var`, `Stdev`, `Varp`, `Stdevp`, `Quantile` |
| Calculus | `Solve`, `Roots`, `Derivative`, `Integral`, `Limit` |

`Sum`, `Prod`, `Min`, `Max`, `Gcd`, `Lcm` and the statistics also take a single list. `Derivative` works with the
formula, so `Derivative(x=2, 1/x) = -1/4` is exact. `Integral` is exact for polynomials and otherwise calculated
numerically to all N digits, also to `Inf`. `Limit` is exact where it can be (`Limit(x=0, (1 - Cos(x))/x^2) = 0.5`),
otherwise calculated numerically (`Limit(x=Inf, (1 + 1/x)^x) ≈ 2.718281828…`), also from one side: `Limit(x=0, Abs(x)/x, 1) ≈ 1`. `Solve` finds a zero to all N digits, and is exact when the zero is a simple fraction. With equations it finds the names without a value: linear equations exactly (and it says when they contradict each other or do not fix every name), others with Newton's method. `Roots` gives every root of a polynomial, also the complex ones, exact where they are fractions or square roots. Constants: `Pi`, `E`, `G` (measured, so never exact), `C` (exact), `U` and the imaginary unit `i` (also `4i`, `0.5i`). `Pi` works
in any case; `E`, `G`, `C` and `U` only as capitals, so `e`, `g`, `c` and `u` stay free for variables. `Inf` is no number: it is
only an end of `Integral` or the point of `Limit`.
`/func` lists everything by category, `/func Round` shows the details of one function.

**Exact or rounded:** a result that is exact is shown with `=`, a rounded one with `≈`. `/why` shows which part of
the calculation was rounded and why. How many digits are calculated (N, plus G guard digits) and shown is set in the
settings (`Ctrl+,`), for all tabs or only for one tab; the buttons Fast (16 digits), Normal (100) and Precise (1000)
set it in one click. With the setting "Complex results" on, `Sqrt(-4) = 2i` and `Ln(-1) ≈ 3.14…i` instead of an
error (with `i` in the input, complex numbers always work). The settings can also show how long each calculation took, put long numbers into groups
(`1 234 567`), and switch to a light theme. `Ctrl` + mouse wheel makes the font bigger or smaller (over a graph it
zooms y instead).

**Results:** a double-click on a result puts it into the input line. A right-click on a result can copy all its
digits (or its exact fraction) and show all digits on the screen.

**Tabs:** every console tab has its own variables. `Ctrl+T` opens a new one, `Ctrl+W` (or "Close tab" in the File menu) closes the focused tab (also a graph), a right-click on a tab gives it a name. A tab closed by mistake comes back with `Ctrl+Shift+T` or "Reopen closed tab" in the File menu, with everything it had.
Tabs can be put side by side or dragged out as floating panels inside the window. A long calculation can be stopped with Cancel or Escape.

**Older lines:** Up and Down go through older inputs; a double-click puts an old input into the input line again.
Click older lines to select them (Shift+click or drag for more), `Ctrl+C` copies them. `/undo` brings back what the
last `/clear`, `/reset` or `/delete` took away.

**Variables:** `F3` opens a panel with all variables and functions of the console. It stays up to date, and a click
puts a name into the input line.

**Graphs:** `/graph x^2; Sin(x); a*Cos(x)` opens a graph tab (`/graph` alone an empty one). It uses the variables and functions of its console and
draws again when they change (`a = 3`). On the left you can change, add, hide and remove functions and pick their
colors. Drag or the arrow keys to move; the mouse wheel zooms (with Shift only x, with Ctrl only y), and so do E and Q.
With the mouse over the graph,
every curve shows its y at the mouse. The fields "x from", "y from" and their "to" show the visible area and can be
written in; "Equal scale" makes circles round. Every variable of the console that the functions use gets a
**slider**: dragging it sets the variable (like typing `a = 2.4`), and the play button moves it back and forth. Zeros and crossings are marked with small rings; with the mouse on one, its
place is shown more exactly, exact where possible (`x = 1/3`). Minima and maxima are marked with small triangles,
the same way. A curve with a parameter is written like a point, `(Cos(t), Sin(t))`; its range of t (0 to 2*Pi at
first) is set below it. Points can come from lists: `[1, 2, 3], [2, 4, 5]` (or with brackets around it) draws the
points (1, 2), (2, 4) and (3, 5). A right-click on a curve draws its **tangent** at that x, with its equation
(`y = 3*x - 2.25`, exact where possible) and a button to add it as a function; a right-click on a mark calculates
that zero, crossing, minimum or maximum with all digits in the console (`Solve(...)`). "Undo" and "Redo" (or
`Ctrl+Z`, `Ctrl+Y`) take back changes of the list of functions. An entry with `=`, like `x^2 + y^2 = 4`, draws the points where both sides are equal (an
implicit curve; `y = x^2` is the same as `x^2`), and one with `<`, `<=`, `>` or `>=`, like `y < Sin(x)` or
`x^2 + y^2 <= 4`, shades the region where it holds. The checkbox "Area" below a function of x shades the area
between it and the x axis from one x to another, and shows the integral there and in the sidebar, exact where the
console is exact (`Integral = 4/3`). A legend shows the functions and their colors.
"Export PNG" saves the current view (with the legend, if it is on) as a picture in the folder `graphs` next to the
program.

**3D graphs:** `/graph3d x^2 - y^2; Sin(x)*Cos(y)` (or `/graph3`) opens a 3D graph tab with surfaces z = f(x, y),
shaded with a grid on them, in a box with numbers along its edges. A curve in space is written like a point with
three parts, `(Cos(t), Sin(t), t/5)`. A point that uses u or v is a parametric surface, like the ball
`(Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v))`, with the ranges of u (0 to 2*Pi at first) and v (0 to Pi) below it. An
equation with x, y and z is an implicit surface: `x^2 + y^2 + z^2 = 16` is a ball, `x^2 + y^2 - z^2 = 4` a
hyperboloid (`z = f(x, y)` is the usual surface). The list on the left works like in 2D. Drag or W A S D to turn, Shift + drag to move;
the arrow keys move along x (Left, Right) and y (Up, Down), Shift + Up and Down along z. The mouse wheel or E and Q
show more or less of x and y, Ctrl + wheel or Shift + E and Q make the picture bigger. The fields "x from", "y from"
and their "to" show the visible area and can be written in, so x and y can also show different lengths. The z range
follows the values, or is set in the fields "z from" and "to". Where surfaces cross, the graphics card draws them right pixel by pixel.
"Color by height" colors surfaces from blue (low) to red (high), "Contours" adds contour lines like on a map. With the mouse over a surface or curve, its x, y and z there are shown.
"Export PNG" and the legend work like in 2D, and 3D graphs are saved with the session too.

**Saving:** `/save name` saves the tab (variables, functions, settings, lines and graphs) into the folder `sessions`
next to the program, `/load name` loads it again (also in the File menu, `Ctrl+S` and `Ctrl+O`). The File menu also
lists the recent sessions, and a session file can be dropped onto the window. Closing a tab with unsaved changes asks
first. When the program closes, all tabs are kept and open again at the next start (a setting; with it off, closing
asks about unsaved tabs).

**Export:** `/export notes.md` writes the lines of the tab as Markdown, `/export notes.tex` as a LaTeX document
(also "Export as Markdown or LaTeX" in the File menu). Inputs stay text so they can be typed in again, and each
result becomes a formula: `$$\sqrt{8} = 2.828427125\ldots \left(2\sqrt{2}\right)$$`. A right-click on a result
gives "Copy as LaTeX": `2\sqrt{2}` for `2*Sqrt(2)`, `\frac{1}{3}` for `1/3`.

**Textbook math:** older inputs and results show fractions stacked, powers raised, roots with a root sign and Pi as
π. The line you type in stays text. A setting switches it off.

**Exact roots and Pi:** a result is shown with its exact form after the digits, like a fraction:
`Sqrt(8) = 2.828427125… (2*Sqrt(2))`. Sums of roots and powers of Pi stay exact through `+ - * /`, powers,
comparisons (`Sqrt(2) < 99/70` is exactly true), `Floor`, `Round` and matrices. Angles that are multiples of 15 or
36 degrees give exact values: `Cos(Pi/5) = (1 + Sqrt(5))/4`, `Tan(Pi/12) = 2 - Sqrt(3)`. What does not fit, like
`1/(1 + Pi)` or `Sin(Pi/5)` (a root inside a root), is rounded and `/why` says so.

**Speed with many digits:** big numbers are multiplied with Karatsuba's method and, from about 13500 digits, with a
number-theoretic transform (an FFT without rounding); big divisions use Newton's method. At 10000 digits a product
takes 0.2 ms, `Exp(2)` 0.1 s and `Pi` 12 ms (`make benchmark` measures it).

**Help:** `/help` lists the commands, `/syntax` what you can type. `F1` opens the help window with the same and the
keys, `F2` the list of functions with a search field. The settings are saved in `settings.json` next to the program.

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
sudo apt install g++ make pkg-config libglfw3-dev libgl-dev
make linux
```

g++ 13 or newer is needed (C++23, `std::format`). Tested with g++ 13.3 on Ubuntu 24.04. `make tests` and
`make benchmark` need no graphics libraries at all. FreeType is linked if `pkg-config` finds it, but the program does
not need it (ImGui draws the font itself).

## Third-party code

In `include/`: [Dear ImGui](https://github.com/ocornut/imgui) (docking branch), [glad](https://glad.dav1d.de/),
[nlohmann/json](https://github.com/nlohmann/json), [stb_image](https://github.com/nothings/stb) and
[miniaudio](https://miniaud.io/). Each has its own license.

The console font is [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) in `assets/fonts/`, under the SIL Open
Font License (see `assets/fonts/LICENSE.txt`). A monospace font keeps the `^` marks of errors under the right characters.
