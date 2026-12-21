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
exact results and `≈` for rounded ones. The command `/why` shows where a result stopped being exact (section 5.5).

| Topic | Decision |
|---|---|
| Digits per element | 9 decimal digits per `uint32_t` (base 1,000,000,000). Still decimal, so rounding and printing stay exact. 9x less memory than one digit per `int`, and multiplying is about 81x faster. |
| Significance N | Set by the user (default, and optionally per session: section 6.1). How many significant digits a decimal result has. |
| Guard digits G | Set like N, as a percentage of N. Extra hidden digits used while calculating, so rounding errors do not reach the N digits that are shown. Decimals are calculated with N + G digits; only N of them are trusted. At least 5 guard digits, so a small N still has some. |
| Defaults | N = 100, G = 20 % (so 20 guard digits), D = 10 |
| Output digits D | Set like N. How many digits are shown. See section 4.4. |
| Fraction to decimal | A fraction becomes a decimal (with N + G digits) when a function can not stay exact, or when its numerator or denominator gets longer than N + G digits. Then the exact flag becomes false. |
| Large integers | Use the same system: an integer with more than N + G digits is rounded like any other number (exact flag false). |
| Decimal to fraction | Never automatically. Once a value was rounded, it stays a decimal. |
| Exact special cases | Functions return a fraction when the result is exact: `Sqrt(16/9) = 4/3`, `Root(3, 27) = 3`, `Ln(1) = 0`, `Sin(0) = 0`. |
| Input | Numbers typed by the user are read as fractions: `0.1` is exactly `1/10`. So `0.1 + 0.2 == 0.3` is true. |
| Measured constants | Constants like `G` (gravitation) are measured values, so their exact flag is false. `C` (speed of light) is exact by definition. |
| Rounding | Half away from zero, like in school: `2.5 -> 3`, `-2.5 -> -3`. With this rule the first removed digit decides alone, so a division only needs one digit more than it keeps. |
| Exponent limit | The first digit of a decimal must be between `10^-(10^15)` and `10^(10^15)`. Beyond that: error "The number is too big" or "too small". |
| Setting limits | N and D at most 1,000,000, G at most 1000 %. A typo like 10000000000 digits must not make the program hang or run out of memory. |

### 4.2 Types

There are only **two number systems**: `Fraction` (exact) and `Decimal` (N + G digits, the old system). Both are
built from `BigInt`, an integer stored digit by digit, so the digit math (`+ - * /` on digits) is written and tested
only once. `Number` is the wrapper the rest of the program uses: it holds either a `Fraction` or a `Decimal`, plus
the exact flag.

```
            Number  (+ exact flag)
           /       \
   Fraction         Decimal
   2 BigInts        1 BigInt + exponent
           \       /
            BigInt  (digits, 9 per element)
```

The settings are plain data in `data_classes/data_number.hpp`:

```cpp
namespace dNumber {

// Precision of one calculation. Passed to every operation, never global.
struct Precision {
    int32_t significant_digits = 100;  // N: digits the user can trust
    int32_t guard_digits = 20;         // G: extra hidden digits (worked out from the percentage by Make_precision)
    int64_t Working_digits() const;    // N + G
};

enum class Notation { AUTO, PLAIN, SCIENTIFIC, COUNT };

struct Output_settings {
    int32_t output_digits = 10;        // D
    Notation notation = Notation::AUTO;
    int32_t scientific_from = 9;       // a
    int32_t scientific_below = 9;      // b
    bool show_fraction = true;
};

}
```

The number types are in `number/` (namespace `num`):

```cpp
namespace num {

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

// value = mantissa * 10^exponent, with at most Working_digits() digits in the mantissa.
// Normalized: no zeros at the end of the mantissa, so equal values look the same.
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

| File | What is in it |
|---|---|
| `number/big_int` | `BigInt`, `Divide` (like C++), `Divide_floor` (like Python), `Gcd`, `Power` |
| `number/fraction` | `Fraction`, `Make_fraction` (reduces), `+ - * /`, `Compare`, `Floor` |
| `number/decimal` | `Decimal`, `Make_decimal` (rounds), `+ - * /` with a number of digits, `Fraction_to_decimal`, `Decimal_to_fraction` |
| `number/number` | `Number`, `From_text`, `+ - * / %`, `Power` (whole exponents), `Compare` (exact, also fraction with decimal) |
| `number/number_text` | `To_text(number, output settings, precision)` |

A decimal like `1e1000` plus a tiny `1e-1000` would need 2000 digits when added digit by digit. `Add` sees that the
tiny one is far below the rounding position and replaces it with a single `1` far down, which rounds the same way.

### 4.3 Algorithms

| Operation | Plan |
|---|---|
| `+ -` | Digit by digit, limbs with carry |
| `*` | School method first. Karatsuba later, if the benchmark shows that big numbers are too slow. |
| `/` | Long division on limbs (Knuth's algorithm D) |
| Fractions | Reduce with gcd after each step. Euclid's gcd is slow for very long numbers (82 ms at 10000 digits); Lehmer's gcd would help if that matters. |
| Integer powers | Square and multiply |
| `Sqrt`, `Root` | Newton's method; first check whether the result is an exact fraction |
| `Exp`, `Ln` | Series with argument reduction |
| `Pi` | A fast series (Chudnovsky or Machin), cached per precision in the session |
| `Sin`, `Cos`, `Tan` | Reduce the argument with Pi (calculated with extra digits), then series |
| `Asin`, `Acos`, `Atan` | Series or Newton's method on the forward function |
| `x ^ y` with decimal y | `Exp(y * Ln(x))`, but exact when possible (`4 ^ 0.5 = 2`, `8 ^ (1/3) = 2`) |

The evaluator checks the cancel flag of the session at every node of the tree (section 6). A single huge
multiplication can not be stopped in the middle, but Cancel does not wait for it either (section 6). The series of
milestone 5 will check the flag in their loops.

Speed (`make benchmark`, school method, one core):

| Operation | 100 digits | 1000 digits | 10000 digits |
|---|---|---|---|
| `BigInt *` | 0.2 µs | 17 µs | 1.7 ms |
| `BigInt /` (2n by n digits) | 0.4 µs | 19 µs | 1.7 ms |
| `BigInt` gcd | 24 µs | 1 ms | 82 ms |
| `Number`: decimal `/` with N digits | 1.3 µs | 28 µs | 2.5 ms |

### 4.4 Text of numbers

How a result is shown is separate from how it is calculated. The user sets (as a default in `settings.json`, and
optionally per session, see section 6.1):

| Setting | Meaning |
|---|---|
| Output digits D | How many significant digits are shown. Independent of N, so you can calculate with 1000 digits and look at 20, or set D = 100 to check 100 digits by eye. |
| Notation | `Auto`, `Plain` or `Scientific` |
| Scientific from | In `Auto`: scientific when the number is at least `10^a` or smaller than `10^-b`. `a` and `b` are set by the user. Default: `a = b = 9`. |

Rules:

- **No fake zeros.** Trailing zeros are not shown when the number really ends there: `1/4` is `0.25`, even with
  D = 100. A number shows fewer than D digits when it has fewer. But when digits were cut off, zeros up to D are real
  digits and are shown: `2^100 = 1.267650600…e+30`, `99999999.999 = 100000000.0…`.
- **Rounded values never show more than N digits.** Digits after N are guard digits and not reliable. With D = 100
  and N = 50, a rounded decimal shows 50 digits.
- **Exact values can show more than N digits,** because every digit is right: `1/3` with D = 100 shows 100 threes,
  even when N = 50, and an exact decimal shows all the digits it has.
- **Two different marks:** `=` or `≈` says whether the *value* is exact. `…` at the end says that the *display* cut off
  digits. So `1/3` with D = 10 is `= 0.3333333333… (1/3)`: the value is exact, only the display is cut.
- Fractions that are not a short decimal also show the fraction, like `(1/3)` above. A setting can switch this off.
- In `Plain` notation a very big or small number can get long. It wraps in the console.
- When digits were cut off in front of the point, plain text would need zeros that are not known
  (`1267650600000…`), so such a number is always shown in scientific notation, also in `Plain`.
- Plain text never gets more than 1000 zeros; beyond that it is scientific too (an exact `1e1000000000000` would
  need a trillion zeros).
- Rounding for the display is half away from zero too: `2/3 = 0.6666666667…`.

Examples with the defaults (D = 10, `Auto`, `a = b = 9`):

```
> 2^10                 > 2^100                       > 1/8000000
= 1024                 = 1.267650600…e+30            = 0.000000125
> 1/3                  > Sqrt(2)                     > 1/8000000000
= 0.3333333333… (1/3)  ≈ 1.414213562…                = 1.25e-10
```

Results in the history are the past: they keep the text they were shown with. Changing D or the notation only
affects new results. Running an old input again (arrow up, Enter) uses the current settings.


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
| Numbers | `12`, `3.25`, and scientific input directly after digits: `1.5e10`, `2e-3`. No clash with a variable `e`, because `2e` alone is not allowed. |
| Lists | `x = [5, 1, 2, 8]`, index from 0: `x[0] = 5`. Negative indices count from the end, like Python: `x[-1] = 8`. |
| Power of zero | `0^0 = 1` |
| Modulo | Like Python: the result has the sign of the divisor b, so `a = q·b + r` with a whole q. `-7 % 3 = 2`, `7 % -3 = -2`, `-7 % -3 = -1`. With a positive b the result is always between 0 and b, so `x % 2 == 1` finds odd numbers also for negative x. Works for fractions and decimals too: `5.5 % 2 = 1.5`. `a % 0` is an error, like division by zero. |
| Booleans | Like C: `0` is false, everything else is true. Results of comparisons are `1` or `0`. |
| Boolean operators | `>  <  >=  <=  ==  !=  &  |  !`. `&` and `|` are logical, not bitwise. `!` is "not". |
| Factorial | Only `Fac(n)`. `!` always means "not". |
| If | `If(cond, a, b)` evaluates only the branch it needs. This makes recursive user functions possible. |
| Last result | `ans` |
| Names | Built-in functions and constants work in any case: `sqrt`, `Sqrt` and `SQRT` are the same. User names are case-sensitive. A user variable or function hides a built-in one with the same name in that session (like in Python), until it is deleted. |
| Chained comparisons | `1 < x < 3` is an error with a hint to write `(1 < x) & (x < 3)`. In C it would silently mean `(1 < x) < 3`. |
| Other spellings | `&&` and `||` work like `&` and `|`. `**` gives the hint "Use ^ for powers", `{ }` the hint to use `( )`. A unary `+` is allowed (`+5`). |
| `&` and `|` | Only calculate the right side when needed, like C: `0 & 1/0 = 0`. |
| Assignment | `x = 5` shows `= 5` and sets `ans` too. `ans` itself can not be assigned. `x = y = 3` sets both. |
| A line with an error | Changes nothing: no variable, no `ans`. Assignments are stored only after the whole line worked. |
| Limits | 200 brackets, signs or `^` inside each other, and 1000 levels in the tree (`1+1+...+1` with 1000 ones). Both keep the recursive parser and evaluator far away from a stack overflow. |
| Commands | Lines that start with `/` are commands, in any case. See the table below. The GUI also has menu buttons for some of them. |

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
| If with a list | Element by element, like numpy's `where`: `If([1, 0, 1], 5, 7) = [5, 7, 5]` |
| Lists in lists | Allowed: `[[1, 2], [3, 4]]`. Element-wise math goes into the inner lists. No matrix math for now, but the `Value` type leaves room for it later. |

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
| Random | `RandomInt(n)` (0 to n), `RandomInt(a, b)` (a to b), `Random()` (0 to 1 with N digits) |
| Constants | `Pi`, `E`, `G`, `C`, `U` |
| Lists | `Len`, `Sum`, `Avg`, `Median`, `Sort` |

**How the functions work (milestone 4):**

- **Where:** `functions/` (namespace `fn`). `builtins.cpp` holds the table: name, argument count, usage and
  description. `/func` lists it. Names work in any case (`fac(5)` = `Fac(5)`). A user variable with the same name
  hides the function: `fac = 3` and then `fac(5)` gives "fac is a variable, not a function".
- **Errors** point at the bad argument: `Choose(5, 1/2)` marks `1/2` ("Choose needs a whole number here"). A wrong
  number of arguments marks the whole call.
- **Exactness:** exact inputs give an exact result where the math allows it (`Fac`, `Gcd`, `Choose`, ...). A decimal
  input gives a decimal result. Where a result is rounded although the inputs were exact, `/why` marks the call.
  - `Round`, `Floor`, `Ceil` of a rounded value are rounded too: `Floor(2^70 / 3^40)` gives `≈ 97`, because the
    value might be just below or above a whole number. `Round(x, d)` rounds to d digits after the point.
  - `Min` and `Max` give the chosen argument, but only exact when *all* arguments are exact (with a rounded
    argument we can not be sure which is bigger). They need at least 2 arguments for now; lists come in milestone 7.
  - `If(cond, a, b)` only calculates the branch it takes. The result is exact only if the condition is exact.
- **Loops:** `Sum(i=a, b, f)` and `Prod(i=a, b, f)` with whole limits; `i` is only visible inside `f` and hides a
  variable `i`. `ans` can not be the loop variable. `a > b` gives 0 (Sum) or 1 (Prod). The same goes for the loops
  inside `Fac`, `Choose`, `Perm`: they calculate with W + (number of digits of the step count) + 2 digits and round
  to W at the end, so rounding errors from many steps do not reach the shown digits.
- **Limits** (for now, so a typo does not run for hours): `Fac(n)` and the k of `Choose`/`Perm` up to 10^7,
  `Nthprime(n)` up to 10^7, loops up to 10^9 steps, `Round(x, d)` with |d| up to 10^6. `Choose(n, k)` and
  `Perm(n, k)` with k > n give 0. All loops check Cancel, so a long calculation can always be stopped.
- **Random:** `Random()` gives m / 10^N with a random whole m, which is exact. Each session has its own generator
  (`std::mt19937_64`). A calculation works on a copy; the session takes the new state only when the line worked, so
  an error does not use up random numbers. Tests give the session a fixed seed.

### 5.5 Why is a result not exact?

The user can ask why the last result was rounded. It is not shown by default; the command `/why` (or a button next to
a `≈` result) shows it for the last calculation:

```
> 5 + 3 - G
≈ 7.99999999993325…
> /why
  5 + 3 - G
          ^ G is a measured constant (not exact)

> Sqrt(1+1) + 1
≈ 2.41421356237309…
> /why
  Sqrt(1+1) + 1
  ^^^^^^^^^ The square root of 2 is not a fraction, rounded to 60 digits
```

How it works: while evaluating, the evaluator watches every tree node. When a node gets only exact inputs but gives a
rounded result, it writes down the node's position in the input and a short reason. That is cheap, because it only
happens at the few places where exactness is lost. The list is kept with the last result of the session.

- Only the place where exactness is *lost* is marked, not everything that follows from it. In `Sqrt(2) * 3` only
  `Sqrt(2)` is marked.
- A node that loses exactness many times (inside `Sum`, a user function or a list) is marked once.
- Inside a user function, the mark points at the call (`f(2)`), with the place inside the function as extra line.
- A comparison or `!` of a rounded value is not exact either (a rounded `0.000…1` might really be 0), but it is
  not marked: the rounded value was already marked where it was rounded.
- Reasons: measured constant, irrational result (`Sqrt`, `Ln`, `Pi`, ...), fraction too long (more than N + G
  digits), and a rounded value from a variable (`x` was already rounded when it was stored).


## 6. Sessions and threads

A **session** belongs to one console tab. It owns:

- the variables, user functions and `ans`
- the history of inputs and results
- its own settings, if the user set any (section 6.1)
- caches (for example Pi with the current number of digits)
- its random number generator

### 6.1 Default settings and session settings

Precision and output settings exist on two levels:

| Level | Where it is set | Saved in |
|---|---|---|
| Default | Settings window, tab "Default" | `settings.json` |
| Session | Settings window, tab "This session", or commands like `/digits 100` | the session file (`/save`) |

Every session setting is empty at first, so the default is used. When the user sets it, the session setting wins for
that tab. All settings work this way: N, G, D, notation, `a` and `b`.

```cpp
namespace lang {
    // One setting of a session: empty means "use the default"
    struct Session_settings {
        std::optional<int32_t> significant_digits;  // N
        std::optional<int32_t> guard_percent;       // G, in percent of N
        std::optional<int32_t> output_digits;       // D
        std::optional<dNumber::Notation> notation;
        std::optional<int32_t> scientific_from;     // a
        std::optional<int32_t> scientific_below;    // b
    };

    // The values a calculation really uses: session setting if set, otherwise the default
    Effective_settings Get_effective_settings(const Default_settings& defaults, const Session_settings& session);
}
```

- Changing a default changes every tab that did not set that value itself.
- `/digits default` (or a "Reset" button next to the value) empties the session setting again, so the default is
  used again.
- The console shows which values come from the session, for example a small line `N = 100 (this tab)` at the top,
  or the value in another color in the settings window.
- A saved session stores only its own settings, not the defaults. Loaded on another computer, it keeps its own
  values and uses that computer's defaults for the rest.
- A calculation gets a copy of the effective settings when it starts. Changing a setting while it runs only
  affects the next calculation, so the worker thread never reads settings that change under it.

Every session has a **worker thread**. The UI thread sends it the input; the worker parses and calculates, and gives
the result back. While it runs, the window stays responsive and shows a **Cancel** button (or Escape).

- The worker gets a *snapshot* of the variables: a `shared_ptr` to variables that never change. A finished line makes
  a new copy with its assignments. So the worker never reads data that changes under it.
- Cancel sets an `std::atomic<bool>` that the evaluator checks at every node, and the console is free again at once.
  The cancelled thread ends at its next check (or after the big multiplication it is in) and its result is thrown
  away. When the program closes, it waits up to 2 seconds for such threads.
- Commands run at once in the UI thread; only calculations go to the worker. While a calculation runs, Enter does
  nothing (the typed text stays).
- A result is turned into text in the worker too, because that can be slow for very many digits.
- The console keeps at most 20000 lines.
- Typing always goes into the input line of the focused console (also after Escape or a click on the lines).
  Escape clears the input line, and cancels a running calculation.

Commands (milestone 3):

| Command | What it does |
|---|---|
| `/help`, `/func` | The commands, and what you can type |
| `/why` | Where the last result lost its exactness |
| `/vars` (`/get_all`) | All variables and `ans` |
| `/delete x y` (`/del`) | Deletes variables |
| `/reset` | Deletes all variables and `ans` |
| `/clear` | Clears the console |
| `/settings` | All settings of this tab, and where they come from |
| `/digits`, `/guard`, `/shown`, `/sci_from`, `/sci_below` | N, G (in %), D, a and b of this tab: no value shows it, a number sets it, `default` uses the default again |
| `/notation auto\|plain\|scientific`, `/fraction on\|off` | The same for the notation and the fraction behind a number |
| `/exit` (`/quit`) | Closes the program |
| `/save`, `/load`, `/graph` | Later milestones; for now they say so |

Sessions never share mutable data, so several tabs can calculate at the same time.


## 7. The app

- **Window:** GLFW + OpenGL + Dear ImGui (docking branch), like TurboGate.
- **Tabs:** every console and every graph is an ImGui tab. Tabs can be split side by side or dragged out into their
  own windows.
- **Console tab:** looks like the old console (see the screenshots of the old version): history above, input line at
  the bottom. Up and down arrows go through older inputs. Results can be copied. Long results wrap.
- **Syntax highlighting** in the input line and in the history. It uses the tokens of the tokenizer, so the colors
  always match how the calculator reads the input. Calm, with few colors, no rainbow:

  | Part | Look |
  |---|---|
  | Numbers | one soft color |
  | Built-in functions and constants | one second color |
  | User variables and functions | normal text color |
  | Operators and brackets | normal text color; the bracket that matches the one at the cursor is highlighted |
  | `/commands` | dimmed |
  | Errors | red underline at the position of the error |
  | Results | normal text, `≈` slightly dimmed |

  ImGui's input field can not color text, so the input line is our own small widget (or ImGui's field with the
  colored text drawn over it). Colors are in one place, so they can be changed later (and a light theme is possible).
- **Menu bar:** new tab, save and load, settings (N, G and output), help (the text of `/help` and `/func`).
- **Settings** are saved in `settings.json` next to the executable: default N and G, output digits D, notation and
  its limits `a` and `b`, font size, window size. A session can set its own N, G and output settings, which
  override the defaults for that tab (section 6.1).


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
| 0 | Setup (done) | Makefile, test framework, empty benchmark, this plan, README |
| 1 | Number core (done) | First `BigInt` (the digit math), then the two systems on top of it: `Fraction` and `Decimal`, and the wrapper `Number` with exact flag and precision. Read and print, compare, `+ - * / %`, integer `^`, rounding. Tests and benchmark. |
| 2 | Language (done) | Tokenizer, parser, tree, evaluator, variables, `ans`, booleans, error messages with position, the places where exactness was lost (for `/why`). All tested without a window. |
| 3 | App shell (done) | Window, console tab, several tabs with their own sessions, worker thread with Cancel, settings for N, G and the output, `settings.json`, `/commands` (including `/why`) and menu |
| 4 | Simple functions (done) | `Abs`, `Round`, `Floor`, `Ceil`, `Min`, `Max`, `Gcd`, `Lcm`, `Fac`, `Choose`, `Perm`, `Nthprime`, `Random…`, `If`, `Sum`, `Prod` |
| 5 | Hard functions | `Sqrt`, `Root`, `^` with decimal exponents, `Exp`, `Ln`, `Log`, `Pi` and `E` with N digits, trigonometry, other constants |
| 6 | User functions and saving | `f(x, y) := ...`, saving and loading sessions |
| 7 | Lists | `[...]`, indexing, element-wise math, list functions |
| 8 | Graphs | Graph tabs, background calculation, caching, zoom and move |
| 9 | Polish | Syntax highlighting (section 7), build and test on Linux, README, help window |

After milestones 2 and 3 there is a working calculator again. Everything after that adds features.


## 11. Tests

**Everything gets tests.** Own tiny framework like in TurboGate (`tests/test_tools.hpp`, `make tests`,
`./build/tests.exe Name` runs only matching tests). Three kinds:

1. **Edge cases**, written by hand: zero, negative zero, signs, carries over many limbs (`999999999 + 1`), very big and
   very small exponents, rounding exactly on `…5`, division by zero, `0^0`, empty lists, wrong input, deep brackets.
2. **Random tests against `double`:** for example 100 times two random numbers, added (subtracted, multiplied,
   divided, ...) with our numbers and with C++ `double`. The results must be the same within the accuracy of a
   `double` (relative error about 1e-12, `Check_near`). A random test is made with `Make_random_test` and gets a
   random generator from `tests/main.cpp`. When it fails, the seed is printed, and `./build/tests --seed 12345`
   gives the same numbers again.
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

None right now. New questions go here as a table: question and proposal.
