# ExactCalculator: Plan

This plan covers the architecture, the important decisions and the build order. The code blocks are sketches of the
intended headers. Details may change once we build them.

Contents: [1 Overview](#1-overview) · [2 Folders](#2-folders) · [3 Code style](#3-code-style) ·
[4 Numbers](#4-numbers) · [5 The language](#5-the-language) · [6 Sessions and threads](#6-sessions-and-threads) ·
[7 The app](#7-the-app) · [8 Graphs](#8-graphs) · [9 Files](#9-files) · [10 Milestones](#10-milestones) ·
[11 Tests](#11-tests) · [12 Open questions](#12-open-questions)


## 1. Overview

ExactCalculator is a calculator that works with as many digits as the user wants. It looks like a Python console:
type a calculation, press Enter, get the result. Like VS Code, it has tabs: every console tab has its own variables,
and graphs open in their own tabs.

```
 what the user types         LANGUAGE                         NUMBERS
 "x = 2 + 3 * f(4)"  ---->  tokens -> tree -> evaluate  ---->  exact fractions,
                                     ^                         or decimals with N digits
                                     |
 APP (ImGui tabs) ---- one worker thread per session, with a Cancel button
```

Three parts, built and tested one after another:

| Part | Job | Graphics? |
|---|---|---|
| Numbers | Big integers, fractions, decimals with N digits, all math functions | No |
| Language | Read the input, build a tree, evaluate it, variables, functions, lists | No |
| App | Window, console tabs, graph tabs, menus, settings | Yes |

The old Python + C++ version is in `old_project/`. It is only there to look things up (function list, help texts,
commands, constants). Nothing of it is compiled.


## 2. Folders

```
main.cpp            Window, main loop
data_classes/       Plain data: enums and structs, almost no logic
number/             Big integers, fractions, decimals, the Number type, rounding, text of numbers
functions/          Built-in functions: Sqrt, Ln, Sin, Fac, Gcd, Nthprime, ... and the constants
language/           Tokenizer, parser, tree, evaluator, values (number or list), sessions, /commands
engine/             Window (GLFW and OpenGL), fonts
ui/                 ImGui: console tabs, graph tabs, menu bar, settings window
utilities/          Log, files, JSON helpers
benchmark/          Own program: measures the speed of the number core (make benchmark)
tests/              Own program: checks everything (make tests)
assets/             Fonts, icon
```

**The most important rule:** `number/`, `functions/` and `language/` never include OpenGL, GLFW or ImGui. Only then can
the tests and the benchmark run without a window. The Makefile already builds them that way: everything outside
`engine/`, `renderer/`, `ui/`, `include/` and `main.cpp` goes into the tests.


## 3. Code style

The same as in TurboGate:

- `PascalCase` types, `Upper_snake` functions, `snake_case` variables, always `this->` for members
- one namespace per folder (`num`, `fn`, `lang`, `engine`, `ui`, `util`), plain-data namespaces with a `d` prefix
- an `enum class` that we loop over ends with `COUNT`; enums in files are saved by name
- file-local helpers in an anonymous namespace marked `// "Library-private" functions`
- no global mutable state: objects are owned by `main.cpp` or by a session and passed as parameters
- errors: `throw` a `std::runtime_error` (or a class derived from it), never strings
- comments are short, plain English and explain *why*


## 4. Numbers

### 4.1 The idea

The core idea of the old project stays: numbers are stored digit by digit, so they are exact. Two things are new:

1. **Fractions first.** As long as a calculation only uses `+ - * / %`, integer powers and similar exact
   functions, a number is an exact fraction of two big integers. Then `1/3*3` really is `1`, and `1/3*3 == 1` is true.
2. **Decimals as fallback.** When a function can not give an exact fraction (`Sqrt(2)`, `Pi`, `Sin(1)`, `Ln(2)`), the
   result is a decimal number with N significant digits, like in the old project.

Every number carries an **exact flag**. It is true when nothing was rounded on the way. The console shows `=` for
exact results and `≈` for rounded ones.

| Topic | Decision |
|---|---|
| Digits per element | 9 decimal digits per `uint32_t` (base 1,000,000,000). Still decimal, so rounding and printing stay exact. 9x less memory than one digit per `int`, and multiplying is about 81x faster. |
| Significance N | Set by the user (per session). How many significant digits a decimal result has. |
| Guard digits G | Set by the user (per session). Extra hidden digits used while calculating, so rounding errors do not reach the N digits that are shown. Decimals are calculated with N + G digits and rounded to N for display. |
| Fraction to decimal | A fraction becomes a decimal (with N + G digits) when a function can not stay exact, or when its numerator or denominator gets longer than N + G digits. Then the exact flag becomes false. |
| Large integers | Use the same system: an integer with more than N + G digits is rounded like any other number (exact flag false). |
| Decimal to fraction | Never automatically. Once a value was rounded, it stays a decimal. |
| Exact special cases | Functions return a fraction when the result is exact: `Sqrt(16/9) = 4/3`, `Root(3, 27) = 3`, `Ln(1) = 0`, `Sin(0) = 0`. |
| Input | Numbers typed by the user are read as fractions: `0.1` is exactly `1/10`. So `0.1 + 0.2 == 0.3` is true. |
| Measured constants | Constants like `G` (gravitation) are measured values, so their exact flag is false. `C` (speed of light) is exact by definition. |

### 4.2 Types

```cpp
namespace num {

// Precision of one calculation. Passed to every operation, never global.
struct Precision {
    int32_t significant_digits;  // N: what the user sees
    int32_t guard_digits;        // G: extra hidden digits
    int32_t Working_digits() const { return this->significant_digits + this->guard_digits; }
};

// Integer of any size. Sign and magnitude, base 10^9, lowest limb first.
class BigInt {
    bool negative;
    std::vector<uint32_t> limbs;
};

// Always reduced (gcd of numerator and denominator is 1), denominator > 0.
struct Fraction {
    BigInt numerator;
    BigInt denominator;
};

// value = mantissa * 10^exponent, with at most Working_digits() digits in the mantissa
struct Decimal {
    BigInt mantissa;
    int64_t exponent;
};

// What the calculator works with
class Number {
    std::variant<Fraction, Decimal> value;
    bool exact;
};

}
```

Rules for mixing: `Fraction op Fraction` stays a fraction (if it fits). As soon as one side is a decimal, the result is
a decimal.

### 4.3 Algorithms

| Operation | Plan |
|---|---|
| `+ -` | Digit by digit, limbs with carry |
| `*` | School method first. Karatsuba later, if the benchmark shows that big numbers are too slow. |
| `/` | Long division on limbs (Knuth's algorithm D) |
| Fractions | Reduce with gcd after each step |
| Integer powers | Square and multiply |
| `Sqrt`, `Root` | Newton's method; first check whether the result is an exact fraction |
| `Exp`, `Ln` | Series with argument reduction |
| `Pi` | A fast series (Chudnovsky or Machin), cached per precision in the session |
| `Sin`, `Cos`, `Tan` | Reduce the argument with Pi (calculated with extra digits), then series |
| `Asin`, `Acos`, `Atan` | Series or Newton's method on the forward function |
| `x ^ y` with decimal y | `Exp(y * Ln(x))`, but exact when possible (`4 ^ 0.5 = 2`, `8 ^ (1/3) = 2`) |

Long loops (multiplying huge numbers, series) check the cancel flag of the session (section 6).

### 4.4 Text of numbers

- Plain text when the number is not too big or too small: `123.456`, `0.000123`.
- Scientific otherwise: `1.2345…e+150`.
- A rounded result ends with `…` if digits were cut off.
- Fractions are shown as decimals. When a fraction is not a short decimal (like `1/3`), the fraction is shown too:
  `≈ 0.3333333333 (= 1/3)`. See open questions.


## 5. The language

### 5.1 From text to result

1. **Tokenizer:** splits the text into tokens (numbers, names, operators, brackets). Every token knows its position.
2. **Parser:** builds a tree from the tokens. `x = 2 + 3 * f(4)` becomes `Assign(x, Add(2, Mul(3, Call(f, [4]))))`.
3. **Evaluator:** walks the tree and calculates the value.

The tree is parsed once and can be evaluated many times. That matters for user functions, `Sum`, `Prod` and graphs.
Every tree node knows its position in the input, so an error can point at the exact spot:

```
> 5 + * 3
      ^ Expected a number here
```

### 5.2 Syntax

| Topic | Decision |
|---|---|
| Brackets | `( )` for both function calls and grouping. `{ }` are not used; they stay free for later ideas. |
| Multiplication | Only with `*`. `x(3)` is a function call, never "x times 3". `2x` is an error. |
| Power | `^`, right to left: `2^3^2 = 2^9`. `-2^2 = -4` (like in math). |
| Variables | `x = 5^3` |
| User functions | `f(x, y) := x*y + 2`, then `f(3, 5)` |
| Lists | `x = [5, 1, 2, 8]`, index from 0: `x[0] = 5` |
| Booleans | Like C: `0` is false, everything else is true. Results of comparisons are `1` or `0`. |
| Boolean operators | `>  <  >=  <=  ==  !=  &  |  !`. `&` and `|` are logical, not bitwise. `!` is "not". |
| Factorial | Only `Fac(n)`. `!` always means "not". |
| If | `If(cond, a, b)` evaluates only the branch it needs. This makes recursive user functions possible. |
| Last result | `ans` |
| Names | Built-in functions and constants work in any case: `sqrt`, `Sqrt` and `SQRT` are the same. User names are case-sensitive. A user variable or function hides a built-in one with the same name in that session (like in Python), until it is deleted. |
| Commands | Lines that start with `/` are commands: `/help`, `/func`, `/clear`, `/save`, `/load`, ... The GUI also has menu buttons for them. |

Order of operators, from strongest to weakest: `( ) [ ]` and calls → `^` → unary `-` and `!` → `* / %` → `+ -` →
`< > <= >=` → `== !=` → `&` → `|` → `=` and `:=`.

### 5.3 Values and lists

A value is either a number or a list. Lists work like numpy arrays:

| Topic | Decision |
|---|---|
| List and number | Works on every element: `[1, 2, 3] * 2 = [2, 4, 6]` |
| List and list | Element by element, both must have the same length: `[1, 2] + [3, 4] = [4, 6]` |
| Functions | Work on every element: `Sqrt([4, 9]) = [2, 3]` |
| Comparisons | Element by element, give a list of 0 and 1 |
| List functions | `Len`, `Sum`, `Avg`, `Median`, `Min`, `Max`, `Sort` |
| Same name, other use | Functions can have several versions with a different number of arguments: `Sum(list)` adds a list, `Sum(i=1, 5, i^2)` is the loop. |

```cpp
namespace lang {
    struct List;
    using Value = std::variant<num::Number, List>;
    struct List { std::vector<Value> items; };
}
```

### 5.4 Built-in functions

The full list from the old project, now with `( )`:

| Group | Functions |
|---|---|
| Basic | `+ - * / % ^`, `Sqrt`, `Root(n, x)`, `Abs` |
| Boolean | `> < >= <= == != & | !`, `If(cond, a, b)` |
| Combinatorics | `Fac`, `Choose(n, k)`, `Perm(n, k)` |
| Number theory | `Gcd`, `Lcm`, `Nthprime` |
| Logarithms | `Exp`, `Ln`, `Log(b, n)` |
| Trigonometry | `Sin`, `Cos`, `Tan`, `Asin`, `Acos`, `Atan` |
| Rounding | `Round`, `Floor`, `Ceil` |
| Min and max | `Min`, `Max` (two numbers or a list) |
| Loops | `Sum(i=a, b, f)`, `Prod(i=a, b, f)` |
| Random | `RandomInt(n)` and more (see open questions) |
| Constants | `Pi`, `E`, `G`, `C`, `U` |
| Lists | `Len`, `Sum`, `Avg`, `Median`, `Sort` |


## 6. Sessions and threads

A **session** belongs to one console tab. It owns:

- the variables, user functions and `ans`
- the history of inputs and results
- its precision (N and G)
- caches (for example Pi with the current number of digits)
- its random number generator

Every session has a **worker thread**. The UI thread sends it the input; the worker parses and calculates, and gives
the result back. While it runs, the window stays responsive and shows a **Cancel** button. Cancel sets an
`std::atomic<bool>` that long loops check; they then stop with an error "Cancelled".

Sessions never share mutable data, so several tabs can calculate at the same time.


## 7. The app

- **Window:** GLFW + OpenGL + Dear ImGui (docking branch), like TurboGate.
- **Tabs:** every console and every graph is an ImGui tab. Tabs can be split side by side or dragged out into their
  own windows.
- **Console tab:** looks like the old console (see the screenshots of the old version): history above, input line at
  the bottom. Up and down arrows go through older inputs. Results can be copied. Long results wrap.
- **Menu bar:** new tab, save and load, settings (N and G), help (the text of `/help` and `/func`).
- **Settings** are saved in `settings.json` next to the executable: default N and G, font size, window size.


## 8. Graphs

- `/graph f(x)` or a menu button opens a graph tab.
- The graph uses **the same number system** as the console, just with fewer digits (for example N = 8). There is no
  separate `double` path, so a graph shows exactly what the calculator calculates.
- The expression is parsed once; then the tree is evaluated for every x.
- Points are calculated in a background thread, in pieces. The pieces are cached, so moving the view only calculates
  the new part. Zooming calculates again.
- Drawn with ImGui's draw lists, so no own OpenGL code is needed for it.


## 9. Files

- **Sessions** (variables, user functions, history, N and G) are saved as JSON with `/save file` and loaded with
  `/load file`. User functions are saved as their text and parsed again when loaded.
- Files have a version number. Old versions keep loading.
- Saving is safe: write a new file, then replace the old one.


## 10. Milestones

| # | Milestone | Result |
|---|---|---|
| 0 | Setup | Makefile, test framework, this plan, README |
| 1 | Number core | `BigInt`, `Fraction`, `Decimal`, `Number` with exact flag and precision: read and print, compare, `+ - * / %`, integer `^`, rounding. Tests and benchmark. |
| 2 | Language | Tokenizer, parser, tree, evaluator, variables, `ans`, booleans, error messages with position. All tested without a window. |
| 3 | App shell | Window, console tab, several tabs with their own sessions, worker thread with Cancel, settings for N and G, `settings.json`, `/commands` and menu |
| 4 | Simple functions | `Abs`, `Round`, `Floor`, `Ceil`, `Min`, `Max`, `Gcd`, `Lcm`, `Fac`, `Choose`, `Perm`, `Nthprime`, `Random…`, `If`, `Sum`, `Prod` |
| 5 | Hard functions | `Sqrt`, `Root`, `^` with decimal exponents, `Exp`, `Ln`, `Log`, `Pi` and `E` with N digits, trigonometry, other constants |
| 6 | User functions and saving | `f(x, y) := ...`, saving and loading sessions |
| 7 | Lists | `[...]`, indexing, element-wise math, list functions |
| 8 | Graphs | Graph tabs, background calculation, caching, zoom and move |
| 9 | Polish | Build and test on Linux, README, help window, maybe colored input text |

After milestones 2 and 3 there is a working calculator again. Everything after that adds features.


## 11. Tests

**Everything gets tests.** Own tiny framework like in TurboGate (`tests/test_tools.hpp`, `make tests`,
`./build/tests.exe Name` runs only matching tests). Three kinds:

1. **Edge cases**, written by hand: zero, negative zero, signs, carries over many limbs (`999999999 + 1`), very big and
   very small exponents, rounding exactly on `…5`, division by zero, `0^0`, empty lists, wrong input, deep brackets.
2. **Random tests against `double`:** for example 100 times two random numbers, added (subtracted, multiplied,
   divided, ...) with our numbers and with C++ `double`. The results must be the same within the accuracy of a
   `double` (relative error about 1e-12). The random seed is printed, so a failing test can be repeated.
3. **Exact checks:** results that are known to every digit: `1/3*3 == 1`, `Fac(25)`, `2^200`, the first 1000 digits
   of Pi and E, `Sqrt(2)^2 ≈ 2` to N digits, `Sin(x)^2 + Cos(x)^2 = 1` to N digits, reading and printing a number gives
   the same text.

Rules:

- Bug fixes: first a test that fails because of the bug, then the fix.
- Never wait a fixed time for another thread; wait for a condition with a timeout.
- UI and OpenGL code are not tested automatically; say so when they changed.
- `make benchmark` measures `*`, `/`, `Sqrt`, `Pi` and more with 100, 1000 and 10000 digits, so we see when a faster
  algorithm (like Karatsuba) is needed.


## 12. Open questions

| Question | Proposal |
|---|---|
| Default N and G? | N = 50, G = 10 |
| How to show fractions like `1/3`? | `≈ 0.3333333333 (= 1/3)`, with a setting to switch the fraction display off |
| When to switch to scientific display? | When the plain number would need more than N digits |
| Sign of `%` with negative numbers? | Like Python: the result has the sign of the divisor (`-7 % 3 = 2`). C does it the other way (`-7 % 3 = -1`). |
| `0^0`? | `1`, like most calculators |
| Can the user type `1.5e10`? | Yes, directly after digits. This does not clash with a variable `e`, because `2e` alone is not allowed. |
| Negative list indices (`x[-1]` = last)? | Yes, like Python |
| Which random functions? | `RandomInt(n)` (0 to n), `Random()` (0 to 1 with N digits), `RandomInt(a, b)` |
| Is `If` with a list as condition element-wise? | Yes, like numpy's `where` |
| Lists inside lists? | Allowed by the `Value` type, but no matrix math for now |
