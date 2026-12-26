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
graph/              Graphs without drawing: the visible area, grid, points in a background thread, curves, 3D scenes
engine/             Window (GLFW and OpenGL), fonts
ui/                 ImGui: console tabs, graph tabs, menu bar, settings window
utilities/          Log, files, JSON helpers, PNG writer
benchmark/          Own program: measures the speed of the number core (make benchmark)
tests/              Own program: checks everything (make tests)
assets/             Fonts, icon
```

**The most important rule:** `number/`, `functions/`, `language/` and `graph/` never include OpenGL, GLFW or ImGui. Only then can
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

The core idea of the old project stays: numbers are stored digit by digit, so they are exact. Three things are new:

1. **Fractions first.** As long as a calculation only uses `+ - * / %`, integer powers and similar exact
   functions, a number is an exact fraction of two big integers. Then `1/3*3` really is `1`, and `1/3*3 == 1` is true.
2. **Exact roots and Pi.** Many results that are no fraction are still kept exactly, as sums of fractions times roots
   and powers of Pi: `Sqrt(8) = 2*Sqrt(2)`, `Sin(Pi/6) = 1/2`, `Sqrt(2)^2 = 2` (section 4.5).
3. **Decimals as fallback.** When a result can not be written in these ways (`Sin(1)`, `Ln(2)`, `E`), it is a
   decimal number with N significant digits, like in the old project.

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
| `*` | `number/limb_math.hpp`: the school method (column by column; the carries of 18 products at once) while the shorter factor has fewer than 128 limbs (1152 digits), Karatsuba up to 1500 limbs, then a number-theoretic transform (NTT): an FFT modulo the primes 998244353, 167772161 and 469762049, put together with the Chinese remainder theorem, so nothing is rounded. Very unequal lengths are cut into pieces. |
| `/` | Long division on limbs (Knuth's algorithm D). When the divisor and the quotient both have 120 limbs or more: Newton's method for 1/v (the precision doubles each step, and each step only multiplies), then the quotient from u * (1/v) and at most a few corrections; the remainder shows which way. |
| Fractions | Reduce with gcd after each step. Euclid's gcd is slow for very long numbers (82 ms at 10000 digits); Lehmer's gcd would help if that matters. |
| Integer powers | Square and multiply |
| `Sqrt`, `Root` | Newton's method; first check whether the result is an exact fraction |
| `Exp`, `Ln` | Series with argument reduction |
| `Pi`, `E` | Machin's formula and the series of 1/n!, summed exactly by binary splitting (section 5.4). Once per line; no session cache is needed (0.5 ms at 1000 digits). |
| `Sin`, `Cos`, `Tan` | Reduce the argument with Pi (calculated with extra digits), then halving and a series (section 5.4) |
| `Asin`, `Acos`, `Atan` | Through `Atan`: halving and a series (section 5.4) |
| `x ^ y` with decimal y | `Exp(y * Ln(x))`, but exact when possible (`4 ^ 0.5 = 2`, `8 ^ (1/3) = 2`) |

The evaluator checks the cancel flag of the session at every node of the tree (section 6). A single huge
multiplication can not be stopped in the middle, but Cancel does not wait for it either (section 6). The series of
milestone 5 check the flag in their loops.

Speed (`make benchmark`, one core). Before the fast methods (school method and long division only) and now:

| Operation | 100 digits | 1000 digits | 10000 digits, before | 10000 digits, now |
|---|---|---|---|---|
| `BigInt *` | 0.14 µs | 4.6 µs | 1.7 ms | 0.2 ms |
| `BigInt /` (2n by n digits) | 0.4 µs | 19 µs | 1.7 ms | 0.7 ms |
| `BigInt` gcd | 24 µs | 1 ms | 82 ms | 82 ms (still Euclid) |
| `Number`: decimal `/` with N digits | 1.3 µs | 18 µs | 2.5 ms | 0.18 ms |

The benchmark also measures each method alone, up to 100000 digits; this chose the limits above. At 100000 digits
a product takes 4.7 ms with the NTT and 6.5 ms with Karatsuba (the school method would take about 40 ms), and a
division 20 ms. The tests compare Karatsuba and the NTT with the school method, and Newton's division with long
division, at random sizes around every limit (also with all limbs 999999999).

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
> 1/3                  > Ln(2)                       > 1/8000000000
= 0.3333333333… (1/3)  ≈ 0.6931471806…               = 1.25e-10
> Sqrt(8)
= 2.828427125… (2*Sqrt(2))
```

Results in the history are the past: they keep the text they were shown with. Changing D or the notation only
affects new results. Running an old input again (arrow up, Enter) uses the current settings.


### 4.5 Exact roots and Pi

A fraction can not hold `Sqrt(2)` or `Pi`. So a number can also keep an **exact form**: a sum of terms
`c * Pi^k * r`, with a fraction `c`, a whole number `k` and a radical `r`. A radical is a product of primes, each to a
power between 0 and 1: `Sqrt(12)` is `2 * 3^(1/2)`, and `Root(4, 72)` is `2^(3/4) * 3^(1/2)`. The primes are sorted,
so every value has only one form, equal values have equal forms, and like terms always come together.

```
> Sqrt(8)                    > Sin(Pi/6)                > Sqrt(2)^2
= 2.828427125… (2*Sqrt(2))   = 0.5                      = 2
> 1/(Sqrt(3) - Sqrt(2))
= 3.146264370… (Sqrt(2) + Sqrt(3))
> Cos(Pi/12)
= 0.9659258263… ((Sqrt(2) + Sqrt(6))/4)
```

- **Where it lives.** `num::Exact_form` (`number/exact_form.*`) only knows the math of forms. `num::Number` keeps a
  form next to its digits: the digits are rounded to N + G as before (so every function that reads digits still
  works), and the form says what the exact value is. `Is_exact()` still means "the digits are exact";
  `Is_exact_value()` means "the value is exact", by digits or by form. The `=` sign, comparisons, `/why` and
  `Value::Is_exact` use the second.
- **Math.** `+ - *` of forms, `/` by a single term, and `/` by a sum of square roots with one Pi power (it multiplies by
  the conjugates: `1/(1 + Sqrt(2)) = Sqrt(2) - 1`). Whole powers, roots of a single term (`Sqrt(Pi^2) = Pi`,
  `Root(3, 16) = 2*Cbrt(2)`), and `^` with a fraction exponent through both. A result that is only a fraction becomes
  a plain fraction again.
- **Splitting into primes.** A number under a root is split into primes: trial division up to 1000, then Miller-Rabin
  and Pollard's rho. That works for numbers below 2^63 (about 9.2 * 10^18). A bigger number under a root is rounded
  like before.
- **Limits.** At most 16 terms, roots up to the 1000th, `Pi^-1000` to `Pi^1000`, and coefficients with at most N + G
  digits. Beyond that, the result is rounded, and `/why` says: "The exact result can not be written with fractions,
  roots and Pi (or it would be too long)". The same happens for results a form can not hold at all: `1/(1 + Pi)`,
  `Sqrt(1 + Sqrt(2))`, `Ln(2)`.
- **Angles.** `Pi` has its form. `Sin`, `Cos`, `Tan`, `Sec`, `Csc` and `Cot` of a fraction times Pi are exact when the
  angle (moved into 0 to 90 degrees) is 0, 15, 30, 36, 45, 60, 72, 75 or 90 degrees: `Cos(Pi/5) = (1 + Sqrt(5))/4`.
  18 and 54 degrees have a root inside a root, so `Sin(Pi/5)` is rounded, with the reason "Sin of this number can not
  be written with fractions, roots and Pi". The way back is exact too: `Asin(1/2) = Pi/6`, `Atan(Sqrt(3)) = Pi/3`,
  `Acos(-Sqrt(2)/2) = 3*Pi/4`, `Atan2`, and `Deg(Pi/3) = 60`, `Rad(45) = Pi/4`.
- **Digits.** The digits of a form are calculated from the form, not from the rounded parts: `Evaluate` gets each
  root by Newton's method and Pi by binary splitting, with more digits when the terms cancel
  (`10^20*Sqrt(2) - 141421356237309504880`). So `(1 - Sqrt(2))^40` has all its digits right, although it is about
  `5e-16` and made of two numbers near `10^15`.
- **Comparing.** `Sqrt(2) < 99/70` is exact: the sign of the difference comes from its form. `Floor`, `Ceil`,
  `Round`, `Trunc` and `Sign` of a form are exact in the same way: `Floor(10*Sqrt(2)) = 14`.
- **Text.** The form is shown in brackets after the digits, like a fraction (and switched off with the same
  setting). The text can be typed in again: `Sqrt(m)`, `Cbrt(m)`, `Root(q, m)`, `Pi^k`, one common denominator for
  a sum (`(Sqrt(6) - Sqrt(2))/4`), and a negative Pi power below the line (`1/(2*Pi)`). Terms are sorted by the Pi
  power, then by the root. In complex numbers the parts keep their forms: `Sqrt(-8) = 2*Sqrt(2)*i` with complex
  results on, and `Sqrt(i) = Sqrt(2)/2 + Sqrt(2)/2*i`.
- **Not a fraction.** Functions that need a fraction (`Num`, `Den`, `Gcd`, `Isprime`, ...) say so:
  "... needs a fraction, but Sqrt(2) is not one". `Fraction(x)` finds a close fraction, as for any decimal.
- **Session files.** A value with a form saves it as a list of terms
  (`"form": [{"coefficient": "1/2", "pi": 0, "roots": [[2, 1, 2]]}]`) next to its digits, and loading checks it.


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
| Multiplication | Only with `*`. `x(3)` is a function call, never "x times 3". `2x` is an error (but `2i` is an imaginary number, section 5.9). `@` is the matrix product (section 5.10). |
| Power | `^`, right to left: `2^3^2 = 2^9`. `-2^2 = -4` (like in math). |
| Variables | `x = 5^3` |
| User functions | `f(x, y) := x*y + 2`, then `f(3, 5)`. Details in section 5.6. |
| Numbers | `12`, `3.25`, and scientific input directly after digits: `1.5e10`, `2e-3`. No clash with a variable `e`, because `2e` alone is not allowed. An `i` directly behind a number makes it imaginary: `4i`, `0.5i`, `1e3i`. |
| Lists | `x = [5, 1, 2, 8]`, index from 0: `x[0] = 5`. Negative indices count from the end, like Python: `x[-1] = 8`. |
| Power of zero | `0^0 = 1` |
| Modulo | Like Python: the result has the sign of the divisor b, so `a = q·b + r` with a whole q. `-7 % 3 = 2`, `7 % -3 = -2`, `-7 % -3 = -1`. With a positive b the result is always between 0 and b, so `x % 2 == 1` finds odd numbers also for negative x. Works for fractions and decimals too: `5.5 % 2 = 1.5`. `a % 0` is an error, like division by zero. |
| Booleans | Like C: `0` is false, everything else is true. Results of comparisons are `1` or `0`. |
| Boolean operators | `>  <  >=  <=  ==  !=  &  |  !`. `&` and `|` are logical, not bitwise. `!` is "not". |
| Factorial | Only `Fac(n)`. `!` always means "not". |
| If | `If(cond, a, b)` evaluates only the branch it needs. This makes recursive user functions possible. |
| Last result | `ans` |
| Names | Built-in functions and `Pi` work in any case: `sqrt`, `Sqrt` and `SQRT` are the same. The one-letter constants `E`, `G`, `C` and `U` only work as capitals, so `e`, `g`, `c` and `u` stay free for variables. User names are case-sensitive. A user variable or function hides a built-in one with the same name in that session (like in Python), until it is deleted. |
| Chained comparisons | `1 < x < 3` is an error with a hint to write `(1 < x) & (x < 3)`. In C it would silently mean `(1 < x) < 3`. |
| Other spellings | `&&` and `||` work like `&` and `|`. `**` gives the hint "Use ^ for powers", `{ }` the hint to use `( )`. A unary `+` is allowed (`+5`). |
| `&` and `|` | Only calculate the right side when needed, like C: `0 & 1/0 = 0`. |
| Assignment | `x = 5` shows `= 5` and sets `ans` too. `ans` itself can not be assigned. `x = y = 3` sets both. |
| A line with an error | Changes nothing: no variable, no `ans`. Assignments are stored only after the whole line worked. |
| Limits | 200 brackets, signs or `^` inside each other, and 1000 levels in the tree (`1+1+...+1` with 1000 ones). Both keep the recursive parser and evaluator far away from a stack overflow. |
| Commands | Lines that start with `/` are commands, in any case. See the table below. The GUI also has menu buttons for some of them. |

Order of operators, from strongest to weakest: `( ) [ ]` and calls → `^` → unary `-` and `!` → `* / % @` → `+ -` →
`< > <= >=` → `== !=` → `&` → `|` → `=` and `:=`.

### 5.3 Values and lists

A value is a real number, a complex number (section 5.9) or a list. Lists work like numpy arrays:

| Topic | Decision |
|---|---|
| List and number | Works on every element: `[1, 2, 3] * 2 = [2, 4, 6]` |
| List and list | Element by element, both must have the same length: `[1, 2] + [3, 4] = [4, 6]` |
| Functions | Work on every element: `Sqrt([4, 9]) = [2, 3]` |
| Comparisons | Element by element, give a list of 0 and 1 |
| List functions | `Len`, `Sum`, `Avg`, `Median`, `Min`, `Max`, `Sort` |
| Same name, other use | Functions can have several versions with a different number of arguments: `Sum(list)` adds a list, `Sum(k=1, 5, k^2)` is the loop. |
| If with a list | Element by element, like numpy's `where`: `If([1, 0, 1], 5, 7) = [5, 7, 5]` |
| Lists in lists | Allowed: `[[1, 2], [3, 4]]`. Element-wise math goes into the inner lists. A list of rows of the same length is also a matrix: `@`, `Det`, `Inv`, ... (section 5.10). `*` stays item by item. |

**How lists work (milestone 7):**

- **`lang::Value`** (`language/value.hpp`) is a number or a list. A list is shared and never changed
  (`shared_ptr<const List>`), so copying a value costs nothing (the worker thread gets copies of the variables).
  The list knows if all its numbers are exact, and how deep it is. At most 1000000 items and 100 levels.
- **Item by item:** `lang::Element_wise` calls a number function for every item. A number is used for every item,
  lists of one level must have the same length ("The lists do not have the same length: 2 items and 3 items", which
  marks the list that does not fit). Every operator works this way, and every function of numbers:
  `Sqrt([4, 9]) = [2, 3]`, `Round([1.25, 5.678], [1, 2]) = [1.3, 5.68]`, `Range(1, 5)^2 = [1, 4, 9, 16, 25]`.
  `&` and `|` still skip the right side when a *number* on the left decides it: `0 & [1, 1/0] = 0`.
- **Index:** `x[0]`, `x[-1]`, `x[1][0]` in lists in lists, and a list of indices: `x[[0, 2]]` gives those items. An
  index must be whole. A rounded index gives a rounded item, because it could be another item.
- **Changing one item:** `x[0] = 1`, `x[-1] = 9`, `x[1][0] = 5` in lists in lists, also `x[1] = [3, 4]`. The parser
  keeps the indices in the ASSIGN node: `Assign(x, value, 1, 0)`. The value is calculated first, then the indices.
  The result of the line (and `ans`) is the whole changed list. Only a variable can be changed (not a loop variable,
  a parameter, `ans`, or `[1, 2][0]`), one item at a time (`x[[0, 1]] = 1` is an error). Other variables that got
  the old list keep it (`y = x`, then `x[0] = 9` leaves `y` as it was). Like every assignment, it is stored only
  when the whole line worked, and a function can not do it.
- **List functions** (category "Lists"): `Len(list)`, `Avg`, `Median`, `Sort` and, for the numbers of a list,
  `Sum(list)` and `Prod(list)`. `Min`, `Max`, `Gcd`, `Lcm`, `Avg`, `Median` and `Sort` take numbers *or* one list:
  `Max(4, 7)` = `Max([4, 7])`. A list next to other arguments, or lists in the list, are errors with a hint. Errors
  of an item mark the whole list. `Range(a, b)` and `Range(a, b, step)` make lists, also with fractions:
  `Range(0, 1, 1/4) = [0, 1/4, 1/2, 3/4, 1]`. The numbers-only parts are in `functions/list_functions`.
- **If** with a list as condition chooses item by item (then both branches are calculated). With a number as
  condition it stays lazy, so recursion works as before.
- **Loops:** `f` of `Sum(k=a, b, f)` may be a list: `Sum(k=1, 3, [k, k^2]) = [6, 14]`. The limits must be numbers.
- **Output:** `= [1, 0.5, [2]]`, with `≈` when any number in it was rounded (`/why` marks where). A result text
  shows at most 1000 numbers, then `… (2000 items)`.
- **Files:** a list is saved as `{"list": [values]}`.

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
| Min and max | `Min`, `Max` (numbers or one list) |
| Loops | `Sum(k=a, b, f)`, `Prod(k=a, b, f)` |
| Random | `RandomInt(n)` (0 to n), `RandomInt(a, b)` (a to b), `Random()` (0 to 1 with N digits) |
| Constants | `Pi`, `E`, `G`, `C`, `U` |
| Lists | `Len`, `Sum(list)`, `Prod(list)`, `Avg`, `Median`, `Sort`, `Range` |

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
    argument we can not be sure which is bigger). They need at least 2 numbers, or one list (milestone 7).
  - `If(cond, a, b)` only calculates the branch it takes. The result is exact only if the condition is exact.
- **Loops:** `Sum(k=a, b, f)` and `Prod(k=a, b, f)` with whole limits; `k` is only visible inside `f` and hides a
  variable `k`. `ans` can not be the loop variable, and neither can `i` (see milestone 11). `a > b` gives 0 (Sum) or 1 (Prod). The same goes for the loops
  inside `Fac`, `Choose`, `Perm`: they calculate with W + (number of digits of the step count) + 2 digits and round
  to W at the end, so rounding errors from many steps do not reach the shown digits.
- **Limits** (for now, so a typo does not run for hours): `Fac(n)` and the k of `Choose`/`Perm` up to 10^7,
  `Nthprime(n)` up to 10^7, loops up to 10^9 steps, `Round(x, d)` with |d| up to 10^6. `Choose(n, k)` and
  `Perm(n, k)` with k > n give 0. All loops check Cancel, so a long calculation can always be stopped.
- **Random:** `Random()` gives m / 10^N with a random whole m, which is exact. Each session has its own generator
  (`std::mt19937_64`). A calculation works on a copy; the session takes the new state only when the line worked, so
  an error does not use up random numbers. Tests give the session a fixed seed.

**Powers, roots and logarithms (milestone 5, first part):**

- **Exact first.** `x^(p/q)` is exact when x = a/b and both a and b are q-th powers (a reduced fraction can only have
  a fractional root that way): `Sqrt(9/4) = 3/2`, `8^(2/3) = 4`, `(-8)^(1/3) = -2`, `Sqrt(4e-300) = 2e-150`. The check
  uses `fn::Integer_root` (Newton on whole numbers) and `Power` to compare. `Log(b, x)` is exact when `b^p = x^q`
  for a p/q with q up to 1000: a `double` guesses p/q, the check is exact, so a wrong guess can only miss an exact
  result, never give a wrong one. `Ln(1) = 0`, `Exp(0) = 1`, all others are rounded.
- **Otherwise one of three ways** (`functions/real_math.hpp`), all for x > 0:

  | Way | How | Used for |
  |---|---|---|
  | Newton root | `y <- ((q-1)*y + x/y^(q-1)) / q`, start from a `double`, the digits double in every step; then `^p` | Exponents p/q with q up to 10000 and \|p\| up to 10^6 |
  | Exp and Ln | `x^y = e^(y*ln(x))` | Every other exponent: rounded ones (`2^Sqrt(2)`), long fractions, huge q |
  | Square roots (bit method of the old project) | The exponent in binary, one square root per bit: `x^0.75 = x^(1/2) * x^(1/4)` | Not used by the calculator; tests and benchmark compare the other two with it |

  `make benchmark` decided this (5^(p/q), times per call):

  | Digits | Newton root | Exp and Ln | Square roots |
  |---|---|---|---|
  | 100 | 0.02 - 0.06 ms | 0.2 ms | 2.6 ms |
  | 1000 | 0.2 - 1.5 ms | 8 - 15 ms | 170 - 360 ms |
  | 10000 | 7 - 115 ms | 1.9 s | (too slow to measure) |

  With the fast `*` and `/` of section 4.3 all of them got faster (at 10000 digits: Newton root 2 - 15 ms, Exp and
  Ln 0.27 s), and the order is the same, so the choice stays.

  Above q = 10000 Newton needs more steps, and the start guess of a `double` is not good enough any more.
- **Exp:** `e^x = 10^k * e^r` with `r = x - k*ln(10)` (the power of ten only changes the exponent), then
  `e^r = (e^(r/2^h))^(2^h)` with about `1.8*sqrt(digits)` halvings and the series `1 + t + t^2/2! + ...`.
  `ln(10) = 6*atanh(1/3) + 2*atanh(1/9)`, a series summed by binary splitting (section 5.4, the constants).
- **Ln:** `x = y * 10^k` with y from 0.32 to 3.16, so `ln(x) = ln(y) + k*ln(10)`; `ln(y)` by Newton with Exp
  (`L <- L + y*e^-L - 1`). Close to 1 the result is close to 0: every 0 after the point in `x - 1` gets one more
  digit, so `Ln(1 + 10^-50)` still has all its digits.
- **Guard digits:** every way calculates with a few more digits than N + G (more for a big `p`, a big `y*ln(x)` or
  many digits before the point) and rounds at the end.
- **Negative base:** `x^(p/q)` with an odd q is real: `(-8)^(2/3) = 4`. An even q, or an exponent that is no
  fraction, gives "A negative number to this power has no real result". `Sqrt(-4)`, `Root(2, -4)`, `Ln(0)`,
  `Log(1, 5)` mark the argument that is wrong.
- **/why** names the reason: "This square root is not a fraction, so it was rounded to 120 (N + G) digits" (also
  "This power", "This root", "Exp of a number other than 0", "Ln of a number other than 1", "This logarithm").
- **Limits:** results beyond 10^(10^18) give "The number is too big" (or too small); `Exp(10^19)` does.
- **Speed:** at 10000 digits Exp(2) takes 0.1 s and Ln(2) 0.16 s (before the fast `*` and `/` of section 4.3:
  0.7 s and 1.2 s).

**Trigonometry and constants (milestone 5, second part):**

- **Radians**, like the old project: `Sin(Pi/2) = 1`, `Atan(1) = Pi/4`.
- **Exact only at the obvious places:** `Sin(0) = Tan(0) = Asin(0) = Atan(0) = 0`, `Cos(0) = 1`, `Acos(1) = 0`.
  Everything else is rounded, with the /why reason "Sin of a number other than 0 is not a fraction, …" (and the same
  for the others; Acos: "other than 1").
- **Pi:** Machin's formula `pi = 16*atan(1/5) - 4*atan(1/239)`. **E:** `1 + 1/1! + 1/2! + …`. **Ln(2), Ln(10):**
  `atanh(1/3)` and `atanh(1/9)`. All these series are summed exactly by binary splitting (`fn::Sum_by_splitting`):
  neighbouring terms are put together in a tree as one fraction, so the work is a few big products (the fast `*`)
  instead of thousands of divisions; one division at the end gives the digits. The tests compare them with other
  ways to the same number (Pi with 4 * (Atan(1/2) + Atan(1/3)), Ln(2) with Newton's method, E with Exp(1)).
- **Sin and Cos** (`fn::Sin_cos_of_decimal`, both at once): `x = k*pi/2 + r` with the whole number k closest to
  `x/(pi/2)`. Pi gets as many extra digits as x has before the point. Close to a multiple of pi/2 the first digits
  of r cancel out; then r is calculated again with that many more digits of Pi. Then `t = r/2^h` with about
  `0.9*sqrt(digits)` halvings, the series for `m = cos(t) - 1` (keeps its digits where cos itself would be 0.9999…),
  h times `m <- 2m(m+2)` (doubling the angle), `cos = 1 + m`, `sin = ±sqrt(-m(2+m))`. k mod 4 picks the quadrant.
- **Exact x close to a multiple of pi/2**, like `Sin(355/113) ≈ -2.67e-7`: x as a decimal needs more digits too.
  When the result is small, x is turned into a decimal again with that many more digits, so all N digits are right.
- **Noise rule for a rounded x:** a rounded x is only known to N + G digits. `Sin(Pi)` with the rounded Pi would be
  about 10^-120, which is only the rounding error of Pi. So when the result is smaller than `|x| * 10^-N`, it becomes
  a rounded 0: `Sin(Pi) ≈ 0`, `Cos(Pi/2) ≈ 0`. `Tan(Pi/2)` gives "Tan is not defined here: Cos of this number is 0".
  An exact x never needs the rule: its Sin is never 0 (except for x = 0).
- **Limits:** x with 100000 or more digits before the point gives "This number is too big for Sin" (or Cos, Tan, ...)
  (Pi would need that many digits). `Asin` and `Acos` need -1 to 1 ("Asin needs a number from -1 to 1").
- **Atan:** `atan(a) = pi/2 - atan(1/a)` for a > 1, then halvings `a <- a/(1 + sqrt(1 + a^2))` and the series
  `t - t^3/3 + t^5/5 - …`. **Asin** = `2*atan(x/(1 + sqrt((1-x)(1+x))))`, **Acos** = `2*atan(sqrt((1-x)/(1+x)))`:
  no digits cancel anywhere from -1 to 1. A fraction close to ±1 gets more digits, so `Acos(1 - 10^-50)` is right.
- **Constants** (`functions/constants.hpp`):

  | Name | Value | Exact? |
  |---|---|---|
  | `Pi` | 3.14159265… | No, not a fraction ("Pi is not a fraction, so it was rounded to 120 (N + G) digits") |
  | `E` | 2.71828182… | No, not a fraction |
  | `G` | 6.67430e-11 m^3/(kg s^2) (CODATA 2018 and 2022) | No, measured ("G is a measured constant (not exact)") |
  | `C` | 299792458 m/s | Yes, the metre is defined by it |
  | `U` | 1.66053906892e-27 kg, atomic mass constant (CODATA 2022) | No, measured |

  `Pi` works in any case (`pi`, `PI`). The one-letter names only work as capitals, so `e`, `g`, `c` and `u` stay free
  for variables (the first plan said "any case"; that would take four common variable names). A variable with the
  same name hides a constant (`E = 5`), like for functions. `Pi(2)` gives "Pi is a constant, not a function". The
  evaluator calculates each constant once per line and number of digits, so `Sum(k=1, 1000, Pi)` is fast.
- **Speed** (`make benchmark`, time per call):

  | Digits | Pi | E | Sin and Cos of 2 | Atan(2) | Asin(0.3) |
  |---|---|---|---|---|---|
  | 100 | 0.02 ms | 0.01 ms | 0.1 ms | 0.13 ms | 0.1 ms |
  | 1000 | 0.5 ms | 0.15 ms | 1.7 ms | 3.8 ms | 3.3 ms |
  | 10000 | 12 ms | 2 ms | 0.08 s | 0.35 s | 0.34 s |

  (Before the fast `*` and `/` at 10000 digits: 43 ms, 10 ms, 0.54 s, 0.98 s and 0.93 s.)

### 5.5 Why is a result not exact?

The user can ask why the last result was rounded. It is not shown by default; the command `/why` (or a button next to
a `≈` result) shows it for the last calculation:

```
> 5 + 3 - G
≈ 7.99999999993325…
> /why
  5 + 3 - G
          ^ G is a measured constant (not exact)

> Ln(1+1) + 1
≈ 1.693147181…
> /why
  Ln(1+1) + 1
  ^^^^^^^ Ln of a number other than 1 is not a fraction, so it was rounded to 120 (N + G) digits
```

How it works: while evaluating, the evaluator watches every tree node. When a node gets only exact inputs but gives a
rounded result, it writes down the node's position in the input and a short reason. That is cheap, because it only
happens at the few places where exactness is lost. The list is kept with the last result of the session.

- Only the place where exactness is *lost* is marked, not everything that follows from it. In `Ln(2) * 3` only
  `Ln(2)` is marked.
- A node that loses exactness many times (inside `Sum`, a user function or a list) is marked once.
- Inside a user function, the mark points at the call (`f(2)`), with the place inside the function as extra line.
- A comparison or `!` of a rounded value is not exact either (a rounded `0.000…1` might really be 0), but it is
  not marked: the rounded value was already marked where it was rounded.
- Reasons: measured constant, irrational result (`Ln`, `E`, `Sin(1)`, ...), fraction too long (more than N + G
  digits), a result that can not be written with fractions, roots and Pi (`1/(1 + Pi)`, section 4.5), and a rounded
  value from a variable (`x` was already rounded when it was stored).

### 5.6 User functions

```
> f(x, y) := x*y + 2
Defined f(x, y)
> f(3, 5)
= 17
> fac(n) := If(n < 2, 1, n * fac(n - 1))
Defined fac(n)
```

| Topic | Decision |
|---|---|
| Definition | `name(parameters) := body`, only at the start of a line. No parameters is allowed: `seven() := 7`. The definition is not calculated, only checked; it does not change `ans` or `/why`. The console says "Defined f(x, y)", or "Changed f(x, y)" for a new version. |
| Names | A name is a variable or a function, never both: defining `f` deletes a variable `f`, and `f = 3` deletes the function `f`. User names are case-sensitive and hide built-in functions and constants of the same spelling (`Sqrt(x) := 5` hides `Sqrt`, but `sqrt` is still the built-in one); the console says so when it happens. `ans` can not be a function or a parameter. |
| Variables in the body | Looked up when the function is called, like in Python: `a = 2`, `f(x) := a*x`, `a = 5`, then `f(3) = 15`. Parameters hide variables and constants. A function does not see the parameters or `Sum` variables of its caller. |
| Assignments | Not allowed in a body ("A function can not change variables, it only calculates a value"), except the `k=1` of `Sum`, `Prod`, `Solve`, `Derivative` and `Integral`. So a call never changes anything. |
| Recursion | Works, with `If` to stop it: `fac(n) := If(n < 2, 1, n * fac(n - 1))`. At most 5000 calls inside each other ("Too many function calls inside each other. Does the recursion have an end?"). Every call needs about 4 KB of stack, so the evaluator also stops 256 KB before the end of the stack of its thread (`utilities/stack_info.hpp` asks the operating system where it ends). Windows threads only get 2 MB, so the Makefile gives them 64 MB (only reserved, not used); on Linux threads have 8 MB, which is about 2000 calls. |
| Errors | The mark is at the call in the line, and two more lines show the function with the place inside it. For a call inside a call, the innermost function is shown: |

```
> f(x) := 1/x
> f(0) + 1
  ^^^^ Division by zero, inside f:
  f(x) := 1/x
          ^^^
```

`/why` works the same way: the call in the line is marked, and the place in the function is shown below it. A rounded
argument is marked where it is in the line, not again inside the function:

```
> r(x) := Sqrt(x) + 1
> 3 * r(2)
≈ 7.242640687…
> /why
  3 * r(2)
      ^^^^ Rounded inside r:
  r(x) := Sqrt(x) + 1
          ^^^^^^^ This square root is not a fraction, so it was rounded to 120 (N + G) digits
```

How it is stored: a `lang::User_function` keeps the text as typed and its parsed tree (shared and never changed, so
the worker thread can use it while the session goes on). `/vars` lists the functions as their text, `/delete f`
deletes one, `/reset` deletes all of them.


### 5.7 More functions (milestone 11)

`/func` lists them all by category; `functions/function_help.cpp` has the details of each. How they work:

- **Parts and rounding:** `Sign`, `Trunc` (toward 0), `Frac` (`x - Trunc(x)`, keeps the sign), `Num` and `Den` (of
  the reduced fraction; a rounded decimal has none, that is an error). All exact when x is.
- **`Fraction(x, m)`:** the closest fraction with a denominator up to m (10^6 by default), from the continued
  fraction like Python's `limit_denominator` (`fn::Best_fraction`). For a rounded x it is still exact when x − |x|
  10^-N and x + |x| 10^-N give the same answer: then it is also the answer for the true value. So
  `Fraction(Ln(8)/Ln(2)) = 3` is exact.
- **Roots and angles:** `Cbrt` and `Hypot` (the squares with 10 more guard digits) go through the same exact roots
  as `^`. `Deg`, `Rad` and `Atan2(y, x)` use Pi; `Atan2(0, x)` for x >= 0 is exactly 0.
- **Hyperbolic functions** (`functions/hyperbolic_functions.cpp`) come from `Exp` and `Ln` of decimals. Close to 0,
  `e^x - e^-x` and `Ln(1 + ...)` lose as many digits as x has zeros after the point, so they calculate with that many
  more. `Acosh` works with `t = x - 1`, `Atanh` with the exact `(1 + x) / (1 - x)`. `Tanh` of a big x is ±1, rounded.
- **Primes** (`functions/number_theory.cpp`): Miller-Rabin. Below 2^64 with 12 bases and `unsigned __int128`, which
  is a proof. Up to 3.3 · 10^24 the first 13 primes as bases are a proof too; above it 40 bases, and a "prime" is
  then not marked exact (/why says why). A "not prime" is always a proof. `Factor` divides by 2 to 1000, then uses
  Pollard's rho (Brent), in 64 bits when it fits; it can be cancelled. `Divisors` and `Phi` come from the factors.
- **`Fib(n)`:** fast doubling with whole numbers up to |n| = 100000, above that (up to 10^15) `Phi^n / Sqrt(5)`
  with the digits of n more for Phi, because the result has far more than N + G digits anyway.
- **Statistics:** `Var` and `Stdev` of a sample (n − 1), `Varp` and `Stdevp` of a population (n), with loop
  precision; `Mode` (the smallest of a tie), `Quantile(list, p)` in a straight line between two numbers like Excel's
  `PERCENTILE.INC`.
- **List functions** of the new kind `VALUES` get the values as they are (lists in lists too) and live in
  `language/list_builtins.cpp`, because `functions/` does not know `lang::Value`: `Reverse`, `Unique` (the first of
  equal items stays), `Count`, `Find` (−1 if not there), `Slice` (like Python, indices outside stop at the end),
  `Concat`, `Dot`, `Norm`, `Cross`, `Quantile`. Comparisons of rounded numbers make the result not exact.
  `Cumsum` and `Sort` are `LIST_RESULT` (numbers in, a list out), `Factor` and `Divisors` `NUMBER_TO_LIST`.
- **`i` is kept for complex numbers** (since milestone 13 it is the imaginary unit, section 5.9): it can not be a
  variable, a list item, a function, a parameter or the variable of `Sum`, `Prod`, `Solve`, `Derivative`, `Integral`
  or `Limit`. Files with a variable or function `i` load without it. Only the small `i`; `I` is a normal name.

**Derivative, Integral and Solve** (`language/calculus.cpp`) are written like `Sum`: `Derivative(x=a, f)`,
`Integral(x=a, b, f)`, `Solve(x=a, b, f)`. x only exists inside f.

- **`Derivative`** builds the tree of f' from the tree of f with the usual rules (sum, product, quotient, chain rule,
  every built-in function), and calculates it at x = a. So it is as exact as any calculation:
  `Derivative(x=2, 1/x) = -1/4` exactly, and rounded results have all N digits. f itself is calculated first, so an
  error of f is shown as such. For a power u^c with a typed 0 or 1 as c the derivative is 0 or u', not
  c * u^(c - 1), so `Derivative(x=0, x^0) = 0` and `Derivative(x=0, x^1) = 1` need no 0^(-1). An exponent that is
  not a typed number (`x^n`) gets `If(n == 0, 0, n * x^(n - 1))`, so `n = 0` then `Derivative(x=0, x^n) = 0` too. A user function f gets a derivative function `f'` (by each parameter: `g'1`, `g'2`),
  made once per line, also for recursion. `Derivative` inside f (second derivatives), `Sum(k=a, b, f)`, `If`, `Min`
  and `Max` work; for an `Integral` whose limits depend on x the derivative uses the internal `'At(x=p, e)` (e with
  x = p). Functions that only jump (`Round`, `Floor`, `Sign`, ...) have the derivative 0; functions of whole numbers
  (`Fac`, `Gcd`, ...) give an error when they depend on x. The trees are kept per line, so a loop does not build
  them again.
- **`Integral`:** when f is a polynomial in x as written (degree up to 200, `Polynomial_degree`) and the limits are
  exact, f is calculated at degree + 1 exact points and the polynomial through them is integrated exactly. Otherwise
  the tanh-sinh method with N + G + 15 digits: the points come closer to the ends double exponentially, so a function
  that is infinite at an end (`1/Sqrt(x)`, `Ln(x)`) works too. Points near an end that is not 0 get as many more
  digits as they need to keep their distance from the end (otherwise `1 - x` would become 0). Each level halves the
  step and about doubles the correct digits; the change to the level before shows how many digits that level had.
  It stops when they are more than N + 2, or when the doubling was seen and so this level has enough. It gives up
  after level 12 (fewer for small N). Errors: f grows too fast at an end (the outermost points
  still matter), or no convergence (a jump or kink inside: split the integral). The result is not exact, and /why
  says "calculated numerically". Speed: about 0.05 to 0.2 s with N = 100, about 12 s with N = 1000.
- **`Solve`:** f must have different signs at a and b. The Illinois method (the secant through the two ends, where
  an end that stays twice gets half its value, with a bisection step when the interval does not shrink fast enough)
  with N + G + 15 digits, until the interval is below 10^-(N + G + 3) of x (or, for a zero at 0, tiny against b - a). A point where f is exactly 0 ends it.
  Then exactness: when the found x, or the simplest fraction close to it (denominator up to 10^50), makes f exactly
  0, that is the exact result (`Solve(x=0, 1, 3*x - 1) = 1/3`). Errors: the same sign at both ends; a sign change
  where f does not get small (a pole or a jump).
  An end where f has no real value (`Solve(x=-10, 10, Ln(x) - 1)`): 64 steps from a to b are checked, steps without a
  value left out, and the first two neighbors with different signs are the new ends, so this finds e. Both ends with
  values work as before, also the error for the same sign (else `x^2 - 1` from -2 to 2 would pick one of two zeros
  quietly). Without such neighbors: "f has no value at x = -10 (Ln needs a number > 0), and Solve found no place
  between a and b where f changes its sign", marked where f fails; with no value at all, f's own error. Both without
  the hint to "Complex results": complex values do not help Solve.
- **`Solve` with equations:** `Solve(x + y = 3, x - y = 1) = [2, 1]`. Inside `Solve` and `Roots` a `=` whose left
  side is no plain name is an equation (the parser makes `left = right` an EQUAL node; `x = 3` stays an ASSIGN node
  and means the equation x = 3 there). The unknowns are the names without a value, in the order of the alphabet; one
  unknown gives a number, more give a list. Each equation is left − right = 0.
  - *Linear* (`lang::Total_degree` at most 1 in the unknowns): the coefficients come from the residuals at 0 and at
    each unit point, exactly, then `Rref` of [A | b]. A row 0 = c with c ≠ 0 is the error "These equations have no
    solution: they contradict each other"; a missing pivot "These equations have many solutions: they do not fix y".
  - *Not linear*: as many equations as unknowns, else an error. Newton's method in N + G digits: the Jacobian is the
    matrix of derivative trees (`lang::Differentiate`), each step is `Inv(J) @ -f`, halved while it does not make the
    residuals smaller; it starts from 8 start values (1, -1, 0.5, 2, ...) until one settles (a whole step that
    changes nothing in N digits). Then the simplest fractions close to it are checked exactly. A rounded result says
    in /why "found numerically (Newton's method) ... There can be other solutions".
- **`Roots(f)`, `Roots(x, f)`** (`language/polynomials.cpp`): every root of a polynomial in x, also the complex ones,
  as a list, each as often as it counts: `Roots(x^3 - x^2) = [0, 0, 1]`. The real roots come first, sorted, then the
  complex ones by real and imaginary part. An equation works too: `Roots(x^3 = 8)`. The variable is the first
  argument, or the only name without a value (x when there is none); other names need values.
  - The coefficients come exactly from f at x = 0 to d (d = `Polynomial_degree`, at most 200), by Newton's divided
    differences.
  - With exact coefficients (fractions, also Gaussian ones a + bi) the polynomial is split into its squarefree parts
    with Yun's algorithm over Q(i), so each part has simple roots and the multiplicity is known.
  - Each part: Aberth's method, first with doubles (start values on a circle of the Fujiwara bound), then with all
    N + G + 20 digits in the number system of the console (`num::Complex`), at most 200 rounds.
  - Each root is checked against the simplest fraction close to it (denominator up to 10^min(50, N/2 - 5)): if it
    makes the polynomial exactly 0, the root is that exact fraction. A complex root with an imaginary part below the
    precision is real.
  - A part of degree 2 with real fractions, or the two roots left after dividing out the fraction roots, uses
    `(-b ± Sqrt(b^2 - 4ac))/(2a)` with an exact form (section 4.5): `Roots(x^3 - 2*x) = [-Sqrt(2), 0, Sqrt(2)]`,
    `Roots(x^2 + x + 1) = [-1/2 - Sqrt(3)/2*i, -1/2 + Sqrt(3)/2*i]`. Cube roots and two quadratic factors in one part
    (`x^4 - 5*x^2 + 6`) stay numerical.
  - Errors: "Every number is a root of 0"; f is no polynomial in x ("Roots needs a polynomial in x, like
    x^3 - 2*x + 1"); several names without a value ("Which one is the variable? a and x have no value. Write it first,
    like Roots(a, f)").

### 5.8 Limit, Inf and more trigonometry (milestone 12)

- **`Sec`, `Csc`, `Cot`** are `1/Cos`, `1/Sin`, `Cos/Sin`, with the same exact values and the same reduction as
  `Sin` (`functions/trig_functions.cpp`). Where the Sin or Cos below is 0 they give an error that says so:
  "Csc is not defined at 0: Sin(0) is 0". Their derivatives are `Sec·Tan`, `−Csc·Cot` and `−1/Sin²`.
- **`Inf`** (any case) is a constant that is no number: reading it says "Inf is no number. It can only be an end of
  Integral or the point of Limit". The evaluator recognizes `Inf` and `-Inf` there (`Infinity_sign`), unless the
  user has a variable called `Inf`.
- **`Integral` to `Inf`:** `Integral(x=0, Inf, Exp(-x))`, also from `-Inf` and over all of it. The interval is
  mapped to a finite one with x = a ± u/(1 − u) (both directions for −Inf to Inf), then tanh-sinh as before, with 2
  more levels allowed (`MORE_LEVELS_TO_INFINITY`). Far out, f may be too big or too small for a number (`Exp(x)` in
  `x^3/(Exp(x) - 1)`): such points count as 0 after the last good point, but only if that point added almost
  nothing; otherwise it is the error "f grows too fast". A point close to an end whose value has no digits left
  (`Exp(x) - 1` near 0) is calculated once more with more digits (`Value_near_end`). When after level 6 fewer than 4
  digits are correct, it stops early with: "Towards Inf, f must get small fast and smoothly (like Exp(-x) or 1/x^2),
  not keep swinging (like Sin(x)/x)". Speed with N = 100: 0.1 to 0.8 s.
- **`Limit(x=a, f)`**, and `Limit(x=a, f, s)` from one side (s = 1: x > a, s = −1: x < a). a can be `Inf` or `-Inf`.
  Three steps, the first that works gives the result:
  1. **Continuous:** f at a, compared with f at a ± 10^-(W + 10) and a ± 10^-(W + 30) (with N raised by W + 60,
     so the noise rule of Sin does not hide small values). When all agree to N digits, f(a) is the limit, and it is
     exact when f(a) is: `Limit(x=2, x^2) = 4`.
  2. **L'Hôpital:** when f is a quotient p/q with p(a) = q(a) = 0, the limit of p'/q' (from `Derivative`'s trees),
     at most 8 times: `Limit(x=0, Sin(x)/x) = 1` and `Limit(x=0, (1 - Cos(x))/x^2) = 1/2` exactly.
  3. **Numerically:** f at a ± 10^-m for m = 4, 8, 16, ... (at Inf at 10^m for m = 1, 2, 4, ...), with more digits
     per point until the value is stable, until two of them agree to N digits. Then the result is rounded and /why
     says "This limit was calculated numerically". `Limit(x=Inf, (1 + 1/x)^x) ≈ 2.718281828…` this way.

  The answer is a number, 0, "f grows without end, the limit is Inf (that is no number)", "f has no value close to
  this point", "The limits from both sides are different: 1 from below (x < a), -1 from above (x > a)", or
  "This limit could not be found: close to the point f does not settle down". Losses of the trial calculations are
  not kept. Known limits: `Limit(x=0, Ln(x))` is not found (it grows too slowly), and `Exp(-1/x^2)/x^5`
  neither. Speed with N = 100: up to 50 ms.
- **Powers with huge whole exponents:** `(1 + 10^-20)^(10^20)` used to be "too big", because x^n with a whole n
  multiplies; for n with 17 or more digits it now goes through `Exp(n · Ln(x))` (`Huge_whole_power`), with
  `x − 1` for `Ln` when x is close to 1.

### 5.9 Complex numbers (milestone 13)

```
> (3 + 4i) * (1 - 2i)          > Sqrt(3 + 4i)          > Exp(Pi*i)
= 11 - 2i                      = 2 + i                 ≈ -1
```

- **Type:** `num::Complex` (`number/complex.hpp`) is two `Number`s, the real and the imaginary part, each a fraction
  or a decimal with its own exact flag. It is exact when both parts are. `lang::Value` is a real number, a complex
  number or a list. A complex result whose imaginary part is 0 becomes a real number; when that 0 was rounded, the
  real part is marked as rounded (`Exp(Pi*i) ≈ -1`).
- **Input:** `i` is the imaginary unit (only the small `i`, see section 5.7), and a number with an `i` directly behind it is
  imaginary: `4i`, `0.5i`, `1e3i` (the tokenizer reads it as one number). `2x` stays an error.
- **Exact 0 stays exact:** in a product, an exact 0 part gives an exact 0, also next to a rounded number:
  `(2 + 0i) * (1 + Pi*i)` has the exact real part 2. (For real numbers `0 * Pi` is a rounded 0, but there both
  sides come from the same calculation; the parts of a complex number do not.) `num::Multiply_parts` and the others
  do this for all of the complex math.
- **Math:** `+ - * /` with the usual formulas (`Divide` by a real number divides the parts). `==` and `!=` compare
  both parts exactly. `< > <= >=` and `%` give "Complex numbers can not be compared with < (only with == and !=)" and
  "% needs real numbers". As a condition (`If`, `&`, `|`, `!`) a complex number is never 0, so it is true.
- **Powers:** a whole exponent up to 10^6 multiplies by squaring, with loop precision, so `(1 + i)^2 = 2i` is exact.
  The exponent 1/2 is `Sqrt`. Every other power is `Exp(y · Ln(x))` with the principal `Ln`, and with more digits
  when `y · Ln(x)` is big (`fn::Complex_power`).
- **Functions** (`functions/complex_functions.cpp`, category "Complex numbers"): the new `Re`, `Im`, `Conj` and `Arg`,
  and complex versions of `Sqrt`, `Root`, `Cbrt`, `Exp`, `Ln`, `Log`, `Abs`, `Sign`, the trigonometric and the
  hyperbolic functions and their inverses (27 in the table `fn::Find_complex_version`). They are built from the real
  functions of the parts, so they are exact where the math allows it: `Sqrt(-4) = 2i` (with the setting below),
  `Sqrt(3 + 4i) = 2 + i`, `Abs(3 + 4i) = 5`, `Sign(3 + 4i) = 0.6 + 0.8i`. They calculate with 10 more digits, and with
  as many more as cancel near 0 or 1 (`Ln` close to 1, `Asinh` and `Atanh` close to 0, `Acos` close to 1). Functions
  without a complex version give "Floor needs real numbers, not complex numbers", at the argument.
- **Branch cuts:** the principal values of DLMF (chapter 4), the same as Python's `cmath`: `Ln(z)` has its angle in
  (−Pi, Pi], `Sqrt(z)` a real part >= 0, `Asin(2) = Pi/2 − 1.3169…i`, `Atanh(2) = 0.5493… + Pi/2 i`,
  `Atan(2i) = Pi/2 + 0.5493…i`. `Atan(±i)` and `Ln(0)` are errors.
- **The setting "Complex results"** (off by default, for all tabs or one, `dNumber::Precision::complex_results`,
  because it has to reach every calculation): it decides what happens with *real* numbers that have no real result.
  Off: `Sqrt(-4)`, `Ln(-1)`, `Asin(2)`, `Acosh(0)`, `Log(-1, 2)` and `(-4)^0.5` stay errors, like on most
  calculators, and the error names the setting: "Sqrt of a negative number has no real result. Turn on "Complex
  results" in the settings (Ctrl+,) for a complex result". On: they give complex results (`Sqrt(-4) = 2i`,
  `Ln(-1) ≈ 3.14…i`). Each complex version says which real arguments need it (`needs_complex`); `lang::Element_wise`
  uses that for both, so the hint comes exactly where the setting would help, and not for `Ln(0)`, `Atanh(1)` or
  `Log(1, 5)`, which have no complex result either. Odd roots stay real: `Cbrt(-8)` and `Root(3, -8)` are always −2.
  But `(-8)^(1/3)` is −2 with the setting off and the principal value `1 + 1.732…i` with it on, like `cmath`. With
  `i` in the input, complex numbers always work, also with the setting off.
- **Where only real numbers make sense** a complex number is a marked error: comparisons, `%`, rounding, whole numbers,
  `Min`/`Max`, `Sort`, statistics, list indices, `Range`, the limits of loops, and the f of `Integral`, `Solve` and
  `Limit` ("Solve needs f to be a real number, not a complex number"). `Derivative` works: `Derivative(x=1, i*x^2) = 2i`.
  In a graph a complex value leaves a gap, like an error.
- **Lists:** item by item as always (`[1 + i, 2] * i = [-1 + i, 2i]`). `Sum(list)` and `Prod(list)` add and multiply
  complex numbers too. `lang::Element_wise` takes a `Scalar_functions`: the real function, the complex one (or null)
  and the error for a complex number.
- **Text:** `3 - 4i`, `2i`, `-i`, `i`; each part like a real number. The fraction behind it only when both parts are
  short fractions and one is cut: `0.3333333333… + 0.5i (1/3 + i/2)`. As input text (copy, double-click)
  `1/3 + i/2`, so it can be typed in again.
- **/why:** "Sqrt of this number is not a fraction, …", "This power is not a fraction, …", at the call or the `^`.
- **Files:** a complex value is saved as `{"complex": [<real part>, <imaginary part>]}`, each part like a number
  (`{"fraction": "1/3", "exact": true}`); the setting as `"complex_results"` (section 9).
- **Stack:** the complex math made the frame of the recursive `Evaluate_node` bigger, so recursion 1000 deep no
  longer fit into the 8 MB of Linux. The math of an operation is now in its own function, outside the path of the
  recursion: the frame went from 1616 to 752 bytes.

### 5.10 Matrices (milestone 13)

```
> [[1, 2], [3, 4]] @ [[5, 6], [7, 8]]      > Inv([[1, 2], [3, 4]])          > Mpow([[1, 1], [1, 0]], 10)
= [[19, 22], [43, 50]]                     = [[-2, 1], [1.5, -0.5]]         = [[89, 55], [55, 34]]
```

- **No new type:** a matrix is a list of rows of the same length, `[[1, 2], [3, 4]]` (2 x 2), a vector a list of
  numbers. The numbers may be complex. `language/matrix.cpp` reads them into a plain `Matrix` (rows, columns, the
  numbers row after row) and gives a list back. Rows of different lengths are an error that marks the matrix.
- **`@`** is the matrix product, as strong as `*`: matrix @ matrix, matrix @ vector (the vector is a column, the
  result a vector), vector @ matrix (a row), and vector @ vector (the dot product, a number). `*` stays item by item,
  like numpy. Errors: "@ multiplies matrices and vectors, for numbers use *", "The matrices do not fit: 2 x 2 and 1 x 3
  (the columns of the first must match the rows of the second)", marked at the side that does not fit.
- **Functions** (category "Matrices and vectors", kind `VALUES`): `Det`, `Inv`, `Transpose` (a vector becomes a column;
  no conjugate), `Trace`, `Rank`, `Rref`, `Linsolve(A, b)` (b a vector or a matrix of several right sides),
  `Identity(n)`, `Mpow(A, n)` (by squaring, `Inv` for n < 0, |n| up to 10^9) and `Shape`. `Dot` and `Norm` of
  section 5.7 take complex numbers too; `Dot` does not conjugate, so `Dot([1, i], [1, i]) = 0`.
- **Exact:** Gauss-Jordan elimination with fractions, so exact matrices give exact results: `Det` of the 3 x 3 Hilbert
  matrix is exactly 1/2160, `Inv(A) @ A == Identity(n)` is exactly true. Roots and Pi stay exact too (section 4.5):
  `Det([[Sqrt(2), 1], [1, Sqrt(3)]]) = Sqrt(6) - 1`. The pivot is the biggest number of its
  column, which keeps rounding errors small for rounded matrices. They calculate with one more digit per factor of 10
  in the n^3 steps (`fn::Loop_precision`) and round at the end.
- **Rounded and singular:** a rounded number smaller than the biggest number of the matrix times 10^-N counts as 0, its
  digits are only rounding errors. So `Det([[E, 2*E], [1, 2]]) ≈ 0` (rounded, not exact), and `Inv` of it
  says "This matrix has no inverse: its determinant is 0". `Linsolve` says "This system has no single solution".
- **Limits:** `Det`, `Inv`, `Rref`, `Linsolve` and `Mpow` take at most 1000 x 1000 (`MAX_MATRIX_SIZE`, n^3 steps), and
  they check Cancel.
- **Derivatives** go through `@`, `Transpose` and `Trace` (`Derivative(x=2, [[x, 1], [0, x]] @ [x, 1]) = [4, 1]`), not
  through `Det`, `Inv`, ... when they depend on x ("A derivative can not go through Det when it depends on x").

## 6. Sessions and threads

A **session** belongs to one console tab. It owns:

- the variables, user functions and `ans`
- the history of inputs and results
- its own settings, if the user set any (section 6.1)
- no caches so far: Pi is fast enough to calculate again for every line
- its random number generator

### 6.1 Default settings and session settings

Precision and output settings exist on two levels:

| Level | Where it is set | Saved in |
|---|---|---|
| Default | Settings window, tab "Default" | `settings.json` |
| Session | Settings window, the tab of that console | the session file (`/save`) |

Every session setting is empty at first, so the default is used. When the user sets it, the session setting wins for
that tab. All settings work this way: N, G, D, notation, `a` and `b`, the fraction behind a number, the time
behind a result and "Complex results" (section 5.9).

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
        std::optional<bool> complex_results;        // Sqrt(-4) = 2i instead of an error (section 5.9)
    };

    // The values a calculation really uses: session setting if set, otherwise the default
    Effective_settings Get_effective_settings(const Default_settings& defaults, const Session_settings& session);
}
```

- Changing a default changes every tab that did not set that value itself.
- A "Reset" button next to the value empties the session setting again, so the default is used again.
- Settings are only changed in the settings window (Ctrl+,). The commands `/digits`, `/time`, ... of milestone 3 were
  removed again: one place to change them is simpler. `/settings` still shows them all.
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
| `/help`, `/syntax` | The commands; what you can type (numbers, operators, variables) |
| `/func [name]` | All functions by category; with a name the details of one: its forms, a few sentences with examples, and every parameter (`functions/function_help`) |
| `/why` | Where the last result lost its exactness |
| `/vars` (`/get_all`) | All variables, the user functions and `ans` |
| `/delete x f` (`/del`) | Deletes variables and functions |
| `/reset` | Deletes all variables, functions and `ans` |
| `/clear` | Clears the console |
| `/settings` | All settings of this tab, and where they come from. They are changed in the settings window (Ctrl+,), not with commands. |
| `/exit` (`/quit`) | Closes the program |
| `/save [name]`, `/load [name]` | Save this tab to a session file, load one into this tab (section 9). `/save` alone uses the file of the tab, `/load` alone lists the saved sessions. |
| `/graph f(x); g(x)` | Opens a graph tab with these functions of x (section 8) |
| `/graph3d f(x, y); ...` (`/graph3`) | Opens a 3D graph tab with surfaces z = f(x, y), curves (x(t), y(t), z(t)) and parametric surfaces (x(u, v), y(u, v), z(u, v)) (section 8.1) |

Sessions never share mutable data, so several tabs can calculate at the same time.


## 7. The app

- **Window:** GLFW + OpenGL + Dear ImGui (docking branch), like TurboGate.
- **Tabs:** every console and every graph is an ImGui tab. Tabs can be split side by side or dragged out into their
  own windows.
- **Console tab:** looks like the old console (see the screenshots of the old version): history above, input line at
  the bottom. Up and down arrows go through older inputs. Long results wrap. Enter on an empty input adds an empty
  line (`> `), like in a terminal; it is not kept for the arrows, and an export leaves it out.
  - **Copying:** a click selects an older line, Shift+click or dragging selects more (dragging above or below
    scrolls). `Ctrl+C` copies them: one line as its bare text (so an input can be pasted again), several lines as on
    the screen with `> ` and the `^` marks, without the times (`lang::Lines_to_text`). Typing, Escape, a click below
    the lines or new lines end the selection. Text selected in the input line is copied from there instead.
    Right-click also copies. `Ctrl+V` pastes into the input line (several lines become one).
  - **Time behind a result** (a setting, off by default): like `= 3  (0.012 ms)`. Only the calculation is measured,
    not the waiting or making the text. Copying leaves it out. Without it, a calculation that takes 1 second or
    more still gets a line "(took 2.5 s)".
  - **Arguments while typing:** like in a code editor, when the cursor is inside a call, a small box above the input
    line shows its forms (`Round(x)`, `Round(x, d)`) with the argument being typed highlighted, a few words about
    that argument, and the short description. For a user function it shows its definition. Brackets without a name
    and lists are skipped, so `Max((1 + |` is in `Max`. `lang::Get_signature_help` (`language/input_help`) finds
    it without the tokenizer, because the input is unfinished. The box is drawn in front of everything and takes no
    clicks or focus.
- **Syntax highlighting** in the input line, in the older inputs and in the function fields of a graph tab
  (`lang::Get_highlights` in `language/highlight`, drawn by `ui/highlighted_text`). The input is often unfinished
  (`Round(Sqrt(2), `), so it does not use the tokenizer, which would throw, but it follows the same rules (numbers like
  `1.5e-3`, names). Calm, with few colors, no rainbow:

  | Part | Look |
  |---|---|
  | Numbers | one soft color |
  | Built-in functions and constants | one second color |
  | User variables and functions | normal text color |
  | Operators and brackets | normal text color; the bracket right after the cursor (or else right before it) and its partner get a light box |
  | `/commands` | dimmed, with their words; the functions after `/graph` are colored like a calculation |
  | Errors | red underline under text that can never be read (`2x`, `@`, `1.2.3`; `lang::Find_token_error`). Unfinished input like `2 +` is normal while typing, so it is not marked; after Enter the error line shows it with `^` |
  | Results | normal text; a rounded result (`≈`) slightly dimmed |

  A built-in name is colored only if the user has no variable or function with that name (`E = 5` makes `E` plain).
  ImGui's input field can not color text, so it draws its text invisible, and the colored text is drawn at the same
  place, moved by the field's own sideways scroll (`ImGuiInputTextState::Scroll`). Older inputs are wrapped with
  ImGui's own word wrap, so they look like before.
- **Themes:** dark (the default) and light, a setting. All colors are in `ui/colors.hpp` as two `ui::Palette`s with
  the same roles; `ui::Colors()` gives the one in use. It is kept in the ImGui context (`io.UserData`) next to the
  ImGui style it belongs to, so there is no global variable. The light one also changes the graphs and their PNGs.
- **Help while typing:**
  - *Tab completes* names (`lang::Get_completions`): the user's variables and functions, `ans`, built-in functions,
    constants, and `/commands` at the start of a line. One match is put in at once (a function with its `(`), several
    first complete as far as they agree, then a list opens above the input line (Up, Down, Enter, Escape) with a few
    words for each (the value of a variable, the definition of a function, the description of a built-in).
  - *An operator first:* typing `*`, `+`, `^` or `%` into an empty line starts it with `ans ` (not `-`, which starts a
    negative number, and not `/`, which starts a command).
  - *A short welcome* (4 dimmed lines with examples and keys) in a console that has no lines yet.
- **Results:**
  - A double-click on a result puts it into the input line at the cursor, exactly (`1/3`, all digits of a rounded
    value), in brackets where it could join with the text around it (`lang::Text_for_insert`).
  - The right-click menu of a result has "Copy all digits" (the exact fraction, or all N digits), "Insert into the
    input line" and "Show all digits" / "Show fewer digits" (the line then shows up to max(D, N) digits).
  - *Digit groups* (a setting, off by default): long numbers in groups, `1 234 567` and `3.14159 26535 89793`, with a
    no-break space (`num::Group_digits`; the font has no thin space). Copying leaves the spaces out.
- **Precision presets** in the settings window: Fast (N = 16), Normal (100) and Precise (1000), for all tabs or one.
- **Variables panel** (F3, or "Variables" in the menu bar): ans, the variables and the functions of the focused
  console, docked at the right side when it opens. It follows every change (the rows are made again only when the
  variables of the console change, which always makes a new copy). A click on a row puts the name into the input
  line (a function with its `(`).
- **Not losing work:**
  - A tab has *unsaved changes* when its variables, functions, ans, graphs, own settings or name changed since the
    last `/save` or `/load` (`lang::Console::Has_unsaved_changes`, which compares the session file text without the
    lines). Lines alone (like the output of `/help`) are no work, and moving around in a graph is no change.
  - *Closing a tab* with unsaved changes asks: "Save" (into its file, or asks for a name first), "Don't save" or
    "Cancel".
  - *Open the last tabs at the start* (a setting, on by default): at the end every console that is not empty is
    written to `autosave/` next to the program (`lang::Save_open_tabs`: `tabs.json` with the order, the file of each
    tab, whether it had unsaved changes and the focused tab, plus one session file per tab), and the next start opens
    them again. With the setting off, closing the window asks about each tab with unsaved changes, one after the
    other.
  - `/undo` brings back what the last `/clear`, `/reset` or `/delete` took away (one step). For `/clear` the old
    lines come back in front of the new ones. For `/reset` and `/delete` it only works while nothing else changed
    since; otherwise it says so and changes nothing.
- **Recent sessions:** the File menu lists the last 8 files that were saved or loaded (`lang::Add_recent`, kept in
  `settings.json`), with their folder; a file that is gone is grayed out. A session file dropped onto the window is
  loaded (into the current tab if it is empty, otherwise into a new one), like "Load session".
- **Menu bar:** new tab, save and load, settings (N, G and output), help. "Save session" (Ctrl+S) saves into the
  file of the tab, or asks for a name first; "Save session as ..." always asks. "Load session ..." (Ctrl+O) lists the
  saved sessions and loads one into the current tab if it is empty, otherwise into a new tab. Both send `/save name`
  or `/load name` to the console, so it shows what happened. A tab that was saved or loaded shows the name of its
  file as its title.
- **Tab names:** a right-click on the tab of a console opens a small menu to give it a name ("Rename", "Remove the
  name"). The title is that name; without one, the name of the session file; otherwise "Console 1". The name is
  trimmed and at most 60 bytes (`lang::Console::Set_name`). It is saved in the session file (`"name"`), and
  `/load` sets it again (a file without a name takes the old one away). "Save session" suggests it as the file
  name when the tab has no file yet.
- **Help window** with two tabs, chosen in the Help menu or with F1 and F2 (pressed again, they close it):
  - *Basics*: what you can type, the commands and the keys, as tables (the same as `/syntax` and `/help`).
  - *Functions*: one part per category (powers and roots, rounding, whole numbers, counting, random numbers,
    conditions and loops), each can be opened and closed, "Open all" and "Close all", and a search field that
    opens every category with a match. All categories are closed each time the help window opens, and again when
    the search is cleared. A click on a function opens its details and parameters, the same text as
    `/func Name`. The search also looks in the details, and opens them when only they match. The categories come from the builtin table (`fn::Function_category`), so
    `/func` lists them the same way.
- **Settings** are saved in `settings.json` next to the executable: default N and G, output digits D, notation and
  its limits `a` and `b`, digit groups, complex results, font size, scale, theme, "open the last tabs at the start" and the recent
  sessions. `Ctrl` + mouse wheel changes the font size by one pixel per step
  (`lang::Font_size_after_wheel`: touchpad steps add up, turning the other way starts from 0), except over a graph,
  where it zooms only y. The size is used from the next frame on and saved like a change in the settings window. A session can set its own N, G and output settings, which
  override the defaults for that tab (section 6.1).


### 7.1 Textbook math in older lines

Older inputs and their results are drawn like in a textbook: fractions stacked, powers raised, roots with a root
sign, `Pi` as π, `Abs(x)` as |x|, `<=` as ≤, matrices as a grid in square brackets, and `1.2…e+30` as `1.2…·10³⁰`.
The input line stays text, because a formula that changes its shape while typing is hard to edit. A setting
("Textbook math in older lines", on by default) switches it off. Copying, double-click and the selection still use
the text.

- **Boxes** (`language/math_layout.*`, no ImGui): `lang::Math_of_input` builds a tree of boxes (text, row, fraction,
  power, root, brackets, matrix) from the syntax tree of the parser. Brackets are only drawn where they are needed:
  a fraction needs none, the base of a power does (`(1/2)²`, `(√2)²`). A number and a letter, π, a root or brackets
  need no `·` (`2π`, `3√2`, `2√2π²`, `2(a + b)`). `-1/2` has its minus before the bar. The highlights of the input
  line color numbers and built-in names, and decide whether `pi` is π (a user variable `pi` is not).
- **Results:** `lang::Math_of_result` keeps the digits as text and draws the exact value in brackets as a formula
  (`= 0.333… (⅓)`), each cell of a matrix the same way.
- **Only where it changes something:** `2 + 3` stays text. So do commands, inputs that end in an error (the `^`
  marks must stay under the text), lines longer than 1000 characters or deeper than 40 levels, and formulas wider
  than the window (they would need wrapping).
- **Layout:** `lang::Layout_math` places everything around the middle line of the text (fraction bars, the middle of
  `+`), with the width of a text as a function: the font of the window, or a fixed width in the tests. Exponents and
  the index of a root are 0.7 and 0.55 of the size. Brackets around something taller than a line are drawn as
  lines and grow with it. The result is a list of texts and lines; the console tab only draws them
  (`Draw_math`) and keeps the boxes and layouts by the text of the line, so a frame does not parse anything again.

### 7.2 Export as Markdown or LaTeX

`/export name.md` or `/export name.tex` (also File → "Export as Markdown or LaTeX ...") writes the lines of the tab
into the folder of the sessions (a full path works too, a missing ending is `.md`). `lang::Lines_to_markdown` and
`lang::Lines_to_latex` (`language/console_export.*`) group the lines by input:

- A calculation with a result: the input as code (so it can be typed in again), then one formula with the input
  and its result: `$$\sqrt{8} = 2.828427125\ldots \left(2\sqrt{2}\right)$$`. In LaTeX: `\texttt{> Sqrt(8)}` and
  `\[ ... \]`.
- Everything else (commands and their output, errors with their `^` marks, `Defined f(x)`): as on the screen, in a
  code block (` ```text `) or `verbatim`.
- The LaTeX file is a whole document (`article`, `amsmath`). For pdfLaTeX it declares the characters the console
  uses (≈, …, π, ...); XeLaTeX and LuaLaTeX know them anyway.

**Copy as LaTeX** (right-click on a line, `lang::Line_to_latex`): an exact result as its exact value
(`2\sqrt{2}`, `\frac{1}{3}`, a matrix as `bmatrix`), a rounded one as its shown digits (`0.6931471806\ldots`), an
input as a formula. `Math_to_latex` writes names of more than one letter upright (`\mathrm{Sin}`) and leaves out
spaces that LaTeX does not need.


## 8. Graphs

**Opening:** `/graph x^2; Sin(x); a*Cos(x)` opens a graph tab with these functions, split at `;` outside brackets.
Each text is parsed first: a parse error, or a definition like `f(x) := x`, gives an error line and no graph. The
console says "Opened a graph of x^2, Sin(x), a*Cos(x)". `/graph` (or `/graph3d`) alone opens an empty graph
("Opened an empty graph"), to write the functions in its sidebar.

**Belongs to its console:** a graph is part of the console it was opened from (`lang::Console::Get_graphs`), like
its variables. So it:

- uses the variables and user functions of that console, **live**: after `a = 3` in the console, the curve of
  `a*Cos(x)` is drawn again. Only a change of a value the functions use starts over (also a value inside a user
  function they call, and `ans`), so other lines in the console keep the points (`graph::Plotter::Set_input`).
- is saved with the session (section 9) and comes back with `/load`. `/load` replaces the graphs of the tab.
- closes when its console closes. Closing the graph tab deletes the graph.

**Ctrl+W** closes the focused tab, a console or a graph, like its x (a console with unsaved work asks first).

`x` is the variable of the graph. A user variable called `x` is hidden inside the graph.

**Curves with a parameter:** a function written like a point, `(Cos(t), Sin(t))`, is a curve (x(t), y(t))
(`lang::Split_curve`: outer brackets with exactly one `,` outside calls and lists). Below its row in the tab are
the fields "t from [0] to [2*Pi]"; they can use variables of the console, and their errors are shown like a parse
error ("t from: ..."). `t` is the variable of a curve, like `x` of a function (a user variable `t` is hidden there).
Points are calculated at t = from + (to − from) · i / 2^20: first 1025 of them (every 1024th i), then, for the view
of now, a point in the middle of two neighbors whose line on the screen is longer than 3 pixels and may be seen, or
where one of them has no value (to find the end). At most 100000 points. Moving and zooming keep the points; a new
t range or new values start over. Lines are broken where there is no value, and where two neighbors are far apart
on the screen although the points between them are calculated as finely as possible ((t, 1/t) at t = 0). Curves get
no markers and no trace.

**The tab** (`ui/graph_tab`): on the left the list of functions, each with its color (a click picks one of 8), a box
to show or hide it, the text field (changes draw at once) and a button to remove it. A parse error is shown in red
under its row. "+ Add function" adds an empty row with an unused color. Below: "Reset view" and "Export PNG ...".
On the right the graph: grid, axes with labels (`1, 2 or 5 × 10^n` steps, `graph::Nice_step`, labels like `0.5`,
`-3`, `1.5e6`), the curves, the mouse position in plane units, and "Calculating ... 45 %" while points are missing.
Drag to move, the mouse wheel zooms at the mouse (with Shift only x, with Ctrl only y). The title of the tab is the
visible functions and the console: "x^2, Sin(x) - Console 1".

**Legend** (a box in the panel, on by default, saved with the graph as `"legend"`): the visible functions with their
colors at the top right of the graph, also in the exported PNG.

**Trace:** with the mouse over the graph, a thin line at its x and a dot on every curve, and the box at the top left
shows the mouse position and the y of every curve there (`graph::Get_trace`: the calculated point nearest to x).

**Zeros and crossings** (`graph/markers`): small rings where a visible curve crosses y = 0 (in its color) and where two
visible curves cross (gray), found from the calculated points: a value of exactly 0, or a change of sign between two
points. A change of sign where the values get bigger toward it is a pole (`1/x`, `Tan`), not a zero. More than 100
marks are not shown. With the mouse on a ring, a tooltip shows the place more exactly
(`graph::Get_marker_value`): bisection with the number system of the console at the precision of the graph. It is
exact when the place is a calculated point (`x = 2`) or a simple fraction (denominator up to 1000, checked exactly:
`x = 1/3`), otherwise rounded to 12 digits (`x ≈ 1.41421356237`). It is calculated once, when the mouse first comes to
the ring.

**Minima and maxima** are marked with triangles in the color of the curve (pointing up for a maximum, down for a
minimum), from the calculated points: a point bigger (smaller) than both neighbors, or two equal ones. Toward a real
top the steps between the points get smaller; toward a pole like `1/x^2` they get bigger, so that is no maximum. The
triangle is drawn at the top of the parabola through the three points. The tooltip ("Minimum of x^2 - 4", `x = 0`,
`y = -4`) comes from bisection on the sign of the derivative (`Derivative(x=x, f)`, `Plotter::Evaluate_derivative_at`),
exact like zeros. Where there is no derivative (`Abs(x - 0.3)` at its kink) it is rounded to 6 digits, and a simple
fraction close to it is checked exactly (`x = 3/10`).

**Numbers:** the graph uses **the same number system** as the console, with 16 digits (`graph::Graph_precision`:
N = 16, G = 3). A double has about 16 digits, so more would not change the picture, only make it slower. There is
no separate `double` path, so a graph shows what the calculator calculates; only the finished y is turned into a
double for drawing.

**Points** (`graph/plotter`):

- Every function is parsed once; the tree is evaluated for every x in a background thread (one per graph tab, with
  Cancel). Points are handed over in groups, so the curve grows while it is calculated, from the middle of the
  screen outwards.
- The points are at `x = i · 2^level` for whole `i`, with the level that gives at least one point per pixel
  (`graph::Get_sample_range`). x is exact (a fraction with a power of 2 below). After moving, the same points are
  needed again, so they are kept: moving only calculates the new part. Zooming uses another level; the last 6 levels
  are kept, so zooming back is quick.
- No value (an error like `1/0` or `Sqrt(-1)`) leaves a gap. A list gives one curve per item: `[Sin(x), Cos(x)]`.
- `Random()` gives the same value at the same x (its seed comes from the point), so the curve does not jump on
  every redraw.

**Drawing** (`graph/curves`, `ui/graph_tab`): ImGui's draw lists, no own OpenGL code. A curve is broken where there is
no value, and where it jumps across the whole area against the way it went (a pole of `Tan` or `1/x`); a steep
line like `10^6 * x` is not broken. Values far outside the area are clamped, so they still draw a steep line.

**Export PNG:** asks for a name. A name goes into the folder `graphs` next to the program, `.png` is added; a full
path is used as it is. When all points are calculated, one frame is drawn without the mouse position, and the
pixels of the graph area are read from that frame (`engine::Window::Read_pixels`) and written with our own PNG
writer (`util::Write_png`: no extra library; a few filters and deflate with fixed Huffman codes). The panel says
where the picture was saved.

### 8.1 3D graphs (milestone 14)

```
/graph3d x^2 - y^2; Sin(x)*Cos(y); (Cos(t), Sin(t), t/5)
```

`/graph3d` (also `/graph3`) opens a 3D graph tab. It works like a 2D graph: it belongs to its console, uses its
variables live, has the same list of functions on the left (color, show, text, remove, "+ Add function"), a legend,
"Reset view" and "Export PNG ...", and is saved with the session. Three kinds of functions:

- **Surfaces** `z = f(x, y)`: written as the right side, `x^2 - y^2`. x and y are the variables of the graph (user
  variables `x` and `y` are hidden inside it). A list gives one surface per item, like the curves of 2D.
- **Space curves** `(x(t), y(t), z(t))`: a point with three parts, with the range of t below the row like a 2D curve.
  A point with two parts gives the error "A curve in 3D needs three parts: (x(t), y(t), z(t))". A curve that stays at
  one place, like `(1, 2, 3)`, is drawn as a dot (`Scene_kind::DOT`, twice the line width), in 2D too (`(1, 2)`: a
  line of one point), so a single point can be seen.
- **Parametric surfaces** `(x(u, v), y(u, v), z(u, v))`: a point with three parts that reads u or v but not t (not
  as the variable of a Sum or Integral, `Graph_trees::Is_parametric_surface`). A point that reads t is a curve, also
  with u or v in it: `(Cos(t), Sin(t), u*t)` is a helix whose u comes from the console, with a slider. So the kind
  depends only on the text, never on what the console defines. A note says what happens (`graph::Function_note`, grey
  below the function, more in a tooltip): "u is a parameter here, not the variable of the console" when a surface
  hides a u or v of the console, "A curve in t; u is the variable of the console" for such a curve. Without u in the
  console, that curve gets the error `"u" is not defined. A curve uses t; for a surface use u and v instead of t`.
  Like the ball
  `(Cos(u)*Sin(v), Sin(u)*Sin(v), Cos(v))`. Below the row: "u from 0 to 2*Pi" and "v from 0 to Pi" (saved as
  `u_from`, `u_to`, `v_from`, `v_to` instead of the ends of t). u and v of the console are hidden inside it, like x
  and y of a surface. It does not depend on the view: the plotter calculates `PARAM_CELLS` (64) steps of u and of v,
  65 × 65 points, coarse first like a surface. The tab draws two triangles per cell (with the step that is done), a
  grid line every 8th u and v, holes where a point has no value, and cuts them at the box. Its z values count for the
  automatic z range where x and y are inside the area. Height colors and contours work on it too.
- **A name that nothing defines** (`lang::Undefined_name_error`), in 2D and 3D: functions, curves, relations and
  surfaces mark the first such name as their error, `"w" is not defined`. Defined are the graph's own names (x; t of a
  curve; x and y of a 3D surface and of a 2D relation, also z in 3D; u and v of a parametric surface), the variables
  and functions of the console, ans, constants, built-in functions and names bound by Sum. A parametric surface adds
  the hint `. A parametric surface uses u and v, define other names in the console first`. Without it, such a function
  showed no point and no word why. The plotters check after the ends of t, u and v; the tabs check relations in
  `Relation_error`, so the mark is in the whole text and not in "(left) - (right)".

**The view** (`dGraph::View_3d`): the middle of the x-y area and its half widths (`range_x` and `range_y`, 5 at
first, so x and y go from −5 to 5; the fields "x from ... to ..." and "y from ... to ..." show them and can be written
in, with calculations like the z fields, `graph::With_x_range`), two angles (`yaw` around the z axis, `pitch` above the x-y plane, from −90° to 90°) and a `zoom` of
the picture. The z range follows the values (below), or the fields "z from ... to ..." under the functions (empty is
"auto"; they can use variables and are checked like the ends of t). The box is 2 wide in x and y and 1.6 high in z
after scaling, so a surface of any size fills it. Orthographic projection (no perspective): parallel lines stay
parallel, and the picture is the same at every zoom.

- Drag rotates (yaw and pitch), Shift + drag moves the x-y area, the mouse wheel shows more or less of the x-y area
  (new points), Ctrl + wheel makes the picture bigger or smaller (no new points). "Reset view" goes back to the start.
- **Automatic z range:** from all values of the visible surfaces and curves: from the 5 % to the 95 % quantile, widened
  by the distance between them on each side, but never beyond the smallest and biggest value. A smooth surface keeps
  all of it (`x^2 + y^2` shows its corners), a pole is cut off (`1/(x^2 + y^2)`). A flat surface `z = 3` gets 2 to 4.
- Surfaces and curves are **clipped** at the box: the triangles are cut at its six planes (`graph::Clip_to_box`,
  Sutherland-Hodgman; lines with `graph::Clip_line_to_box`), so a cut-off pole has a flat edge instead of lines that
  leave the box.

**Points** (`graph/plotter_3d`): like 2D, the same number system with 16 digits, in a background thread with Cancel,
and the evaluation helpers are shared with the 2D plotter (`graph/evaluation`).

- A surface is calculated on the lattice `x = i · 2^level.x`, `y = j · 2^level.y` (exact fractions, like 2D), with
  for each axis the level that gives 48 to 96 cells along it (`graph::Levels`), so x from 0 to 1000 and y from 0 to 1
  both get enough points. Moving keeps the points that are still needed. The thread calculates
  coarse first (every 16th point in both directions, then every 8th, 4th, 2nd, every one), so a rough surface appears
  at once and gets finer; the tab draws the finest step whose points are all done. At most 6 levels are kept.
- A space curve is calculated like a 2D curve along t (first 1025 points), then more in the middle of two neighbors
  that are more than 1 % of the box apart. At most 100000 points.
- An error (`1/0`, `Sqrt(-1)`) or a complex value leaves a hole: a cell with a missing corner is not drawn.

**Drawing** (`graph/scene_3d`, `graph/scene_mesh`, `engine/scene_canvas`, `ui/graph_3d_tab`): `graph::Build_scene`
makes every cell two triangles and every piece of a curve a line, clips them and projects them, with a depth at
every corner. `graph::Add_scene` turns them into triangles for the graphics card (lines are thin rectangles, dots
small circles), and `engine::Scene_canvas` draws them into its own texture with a depth buffer and 4 samples per
pixel: what is nearer covers what is behind pixel by pixel, so surfaces that cross each other meet in a clean line,
and a curve is hidden where it goes behind a surface. The surfaces are pushed back a little, so their grid lines win
at the same depth. The texture is shown as an image in the tab; the front edges, labels, legend and trace are drawn
over it by ImGui, and the PNG export reads the window as in 2D. Each triangle is filled
in the color of its function, lit by a light from the viewer and from above (shade 0.35 to 1, both sides lit the
same), and the surface gets thin darker grid lines on every 4th line of the lattice (on every line while the coarse
points are shown). The box (`graph::Get_box_picture`): its three back walls as a light grid, the numbers
(`Nice_step`, `Axis_label` of 2D) along the lowest x and y edges and the left z edge (none for an axis that points
almost at the viewer, like z seen from straight above: they would cover each other), the names x, y, z at their ends,
and its front edges drawn last and faint, so they do not cut through the surfaces. The scene is made again only when
the view, the box, the points or the size of the tab changed. While the view moves (drag, wheel), it is made in
every frame; a scene with more than 30000 triangles (`graph::MAX_MOVING_TRIANGLES`) then uses every 2nd or 4th line of
the lattice (`graph::Step_while_moving`), so six surfaces still turn smoothly, and every line again when the mouse
stops. Triangles inside the box are not cut, and the projection works out its sines and cosines once per scene.
The texture is drawn again only when the scene, the colors or the size changed.

**Color by height** and **Contours** (checkboxes under the legend, saved with the graph as `"height_colors"` and
`"contours"`): a surface gets at each corner the color of its height in the box, from blue (bottom) over cyan, green
and yellow to red (top) (`graph::Height_color`), still lit like the rest, so the shape stays visible. Contour lines
are dark lines where z is a multiple of a round step (`Nice_step` of the z range, about 10 lines): on each piece of a
surface, between the two places where its edges cross that z (`graph::Contour_levels`). Seen from straight above,
this is a map with colors and contour lines.

**Trace:** with the mouse over the graph, the front-most surface under it gets a dot, and the box at the top left
shows the function and `x`, `y` and `z` there (`graph::Find_hit`: the point inside the triangle, in plane units; the
projection is straight, so the weights of the corners on the screen are the weights in the plane). A curve counts
when it is within 6 pixels of the mouse.

**Files:** a 3D graph is saved like a 2D one with `"kind": "3d"`, its view as `"view": {"center_x", "center_y",
"range_x", "range_y", "yaw", "pitch", "zoom"}` (older files have one `"range"` for both) and `"z_from"`, `"z_to"`. A graph without `"kind"` is a 2D graph, so older files
load as before.

### 8.2 Keys on a graph

A graph tab that has the keyboard (it was clicked) also moves with keys. Holding a key moves the view at a steady
speed, the same at any number of frames per second (`graph::Apply_keys`, `graph::Apply_keys_3d`; a frame counts as at
most 0.1 s, so a frame after a long wait does not jump). While a key is held the tab counts as busy, so the frames keep
coming. Nothing happens while a text field is written in, or with Ctrl or Alt held (the shortcuts of the program).

| Keys | 2D | 3D |
|---|---|---|
| Left, Right | Move by half the visible area per second | Move along x by half the x range per second, however the graph is turned |
| Up, Down | The same, up and down | Move along y the same way |
| E, Q | Show half (E) or twice (Q) as much per second, around the middle | The same for x and y, like the wheel |
| W, S | – | Seen more from above (W) or from the side (S), at most straight above or below |
| A, D | – | Turn around the z axis; D like dragging to the right |
| Shift + E, Q | Like E, Q | A bigger or smaller picture, like Ctrl + wheel |
| Shift + Up, Down | Like Up, Down | Move along z: the z range by half its height per second |

Shift + Up and Down write the new z range into the fields "z from" and "to" (empty fields start from the range on the
screen), rounded to about 1/10000 of the height (`graph::Range_end_text`: `3.142`, `-1.235e8`), so it stays.
While the view moves, the 3D scene is made coarser like while dragging (section 8.1).

**Range fields:** both tabs show the visible area as "x from ... to ..." and "y from ... to ..." (`ui::Range_fields`).
A field that is written in keeps its text; when it is left after a change (Enter or a click elsewhere) its value
(a calculation like `2*Pi` works) sets that end, the other end stays (`graph::With_x_range`, 2D and 3D). A wrong value
shows a red line until the area changes. The 2D tab also has "Equal scale" (`graph::Equal_scale`: the bigger of the
two scales for both, so circles are round and nothing visible goes away).

### 8.3 Sliders

Every variable of the console that the functions of a graph use and that is one real number gets a slider in the
sidebar (`graph::Number_variables`: also inside user functions they call, but not their parameters, not names that Sum
binds, not the variables of the graph, not lists or complex numbers). The ends of t, of u and v and of an area count
too (`Area_integral::Get_slider_names`).

- Dragging sets the variable in the console, like typing `a = 2.37` (no line is written): other graphs and later
  calculations see it, and it is saved with the session. The value is rounded to about 1/10000 of the slider's range
  and stored exactly as that decimal. While a calculation runs in the console, the slider does nothing.
- The play button moves it from one end to the other in 4 seconds and back (`graph::Animate_slider`). A step is taken
  only when the graph shows the last value completely, so a slow graph plays slower but never shows half pictures.
- The range is -10 to 10 at first, or a power of 10 more for a bigger value (`graph::Default_slider_range`), and can
  be written in below the slider. The ranges are saved with the graph (`"sliders"`); changing one is no work, like
  the view. An error of a range field stays until the next try or until its slider is gone.
- While new points are calculated after a change, the plotters show the old points where the new ones are not there
  yet (and a whole old curve), so dragging does not flicker.

### 8.4 Areas and integrals

Every function of x in a 2D graph has the checkbox "Area" below it (not curves, not relations). On, it shows the
fields "from" and "to" (calculations with variables, like the ends of t; `"area": true, "area_from", "area_to"` in the
file, only when it is on):

- The area between the curve and the x axis from "from" to "to" is shaded in the color of the function, from the lines
  of the curve as they are drawn (`graph::Get_area_shape`: one piece per line segment, two triangles where it crosses
  the x axis; filled without anti-aliasing so the pieces join without seams).
- Its integral is calculated with the console's own `Integral(x=from, to, f)` in a background thread
  (`graph::Area_integral`, cancelled when the input changes), with the digits and the notation of the console: exact
  for a polynomial (`Integral = 4/3`), otherwise numerically (`Integral ≈ -6`). It is shown below the fields and in
  the graph, on the other side of the x axis than most of the area, and moved so two texts do not cover each other.
  An error (an end that is no number, an integral that fails) is shown below the fields. A change of a variable the
  function or the ends use calculates it again; other changes keep it. After such a change (a slider) the old integral
  is shown until the new one is there; new ends or a new function show no old value. `y = f(x)` has an area too.

### 8.5 Relations: implicit curves and regions

```
/graph x^2 + y^2 = 4; y < Sin(x)*2; x^2/9 + y^2/4 <= 1; x*y = 1
```

An entry of a 2D graph with exactly one `=`, `==`, `<`, `<=`, `>` or `>=` outside of all brackets
(`lang::Split_relation`, with the tokens, so `Sum(k=1, 3, k)` is no relation and `0 < x < 1` neither) is a relation:

- `y = f(x)` (left side only y, and no y on the right) is the function f(x) as usual, with its markers and area.
- With `=` (or `==`) the points where both sides are equal are drawn as a line: an implicit curve.
- With `<`, `<=`, `>` or `>=` the region where it holds is shaded in the color of the function, its border drawn as a
  line (thinner for `<` and `>`, where the border does not belong to it).
- Each side is parsed on its own; an error is marked in the whole text (`lang::Relation_error`), also by `/graph`.

How: x and y are both variables of the graph. The difference g = left − right is calculated like a surface of a 3D
graph by a `Plotter_3d` of the tab, on a lattice of the visible area whose cells are 6 to 12 pixels wide
(`graph::Get_relation_grid`; indices like the 3D lattice, so moving keeps the points, coarse points first). For each
cell (`graph::Get_relation_picture`): the curve by marching squares (the zero on an edge by linear interpolation; at a
saddle the middle of the cell decides), the region as the part of the cell where g < 0 (or > 0, ...), cut along the
same edges, which is always convex. A cell with a corner without a value is left out.

A pole of g where it changes its sign (`Tan(x) = y`, `1/(x - 0.1) = y`) is no part of the curve: on such an edge the
values jump the other way than on the edges just before and after it (1/x falls on both sides and jumps up), and
further than they change there; through a real zero they keep their direction. Such a crossing gives no line. The
shading of a region still ends there, because the relation really changes at the pole.


### 8.6 Points from lists

```
/graph [1, 2, 3], [2, 4, 5]; ([0, 1, 2], data); [t, 2*t], [0, t]
```

A point or curve may leave out its brackets: `lang::Split_point` takes the commas outside of all brackets when the
text is not one `( ... )` (`[1, 2], [3, 4]` is the point of two lists). Each part may be a list: the curve is then one
point (or curve) per item, `([1, 2, 3], [2, 4, 5])` the three points (1, 2), (2, 4) and (3, 5); a number goes with
every item, `([1, 2, 3], 0)`; lists of other lengths give no point. A curve sample (`graph::Curve_sample`) is
{x, y} (in 3D {x, y, z}) for each item one after the other; an item without a real value is NaN, so only that
point is missing.

A curve that does not read t, also not inside the user functions it calls (`graph::Reads_name`), is the same at every
t: it is calculated only at t index 0 (not 1025 times), drawn as dots, and gets no t range in the sidebar. In 2D,
`/graph x^2, x^3` (a point without brackets that reads x) is an error with the hint to use `;` for several functions;
with brackets, `(x^2, x^3)`, it is a curve as before.

### 8.7 Undo in a graph, closing and reopening tabs

- **Undo:** each graph tab keeps the history of its list of functions (`graph::Function_history`): texts, colors,
  visibility, ranges, the area checkbox. A change is one step when the field is left (typing "x^2" is one step, not
  three). "Undo" and "Redo" next to "+ Add function", and `Ctrl+Z`, `Ctrl+Y` (or `Ctrl+Shift+Z`) while the tab has
  the keyboard and no field is written in. At most 100 steps; a new change ends the redo steps.
- **Close tab** in the File menu (and `Ctrl+W`) closes the tab that has the keyboard, a console or a graph.
- **Reopen closed tab** in the File menu, `Ctrl+Shift+T` (like in browsers; `Ctrl+Shift+Tab` already switches tabs in
  ImGui): the last 20 closed tabs are kept. A console comes back with everything (`Console::Get_state`, its file and
  whether it had unsaved changes), and the graphs that were closed with it get its new number. A graph comes back
  with its view, sliders and functions into its console (`Console::Restore_graph`), if that console is still open.
  A console with nothing in it is not kept.

### 8.8 Right-click: tangents and exact places

A right-click on a 2D graph opens a menu (`ui::Graph_tab::Draw_menu`, the logic in `graph/tangents.hpp`):

- **On a mark** (zero, crossing, minimum, maximum): "Calculate exactly in the console" runs a line in the console of
  the graph, so the place gets all N digits and /why: `Solve(x=1.4140625, 1.421875, x^2 - 2)` between the two
  calculated points around the mark (`graph::Marker_command`), `(f) - (g)` for a crossing, `Derivative(x=x, f)` for a
  minimum or maximum, `(f)[1]` for an item of a list. The tooltip of a mark says so.
- **On a curve** (a function of x at most about a letter above or below the mouse, `graph::Nearest_curve`):
  "Tangent of f at x = 1.5". x is the mouse rounded to a short decimal finer than a pixel (`graph::Tangent_place`),
  exact. y and the slope come from f and `Derivative(x=x, f)` at x with the number system of the graph, so they are
  exact where the console would be. The tangent is drawn through the box, and a box at the bottom left shows
  `y = 3*x - 2.25`, the point and the slope (`≈` for rounded ones), with "Add as function", "Copy" and "Close". It is
  calculated again when the values change (a slider), and goes away when its function changes.

### 8.9 Implicit surfaces in 3D

```
/graph3d x^2 + y^2 + z^2 = 16; z = x*y/5; x^2 + y^2 - z^2 = 4
```

An entry of a 3D graph with one `=` outside of all brackets is an equation (`lang::Split_relation` as in 2D;
`<` and the others are an error in 3D). `z = f(x, y)` (left only z, no z on the right) is the usual surface f. Any
other equation is the implicit surface where g = left − right is 0.

`graph::Implicit_plotter` calculates g in a background thread on a lattice of the box (64 cells along each side, x,
y and z exact from the doubles of the lattice): first every 4th point (17^3), then every 2nd and every point, but
only in the cubes of the coarser lattice where g changes its sign or has no value at some corners, and in the cubes
next to them. So the time goes where the surface is, not into the empty space around it. After each lattice
the triangles are handed over: each cube is cut into 6 tetrahedra around its diagonal (next cubes cut their common
side the same way, so there are no holes), and in each tetrahedron the surface is 1 or 2 triangles between the zeros
on its edges (linear interpolation, `graph::March_tetrahedra`). Corners without a value leave their cube out.

The triangles go into the scene like the pieces of a surface (shade, depth, the mouse shows x, y and z). The box:
x and y from the view; z from the other functions or the fields, and with only equations like the x range, so that
`x^2 + y^2 + z^2 = 16` fits. A new box (zooming) starts over; the old triangles stay until the first new lattice is
done. Sliders work for the names the equations use.

## 9. Files

- **Sessions** are saved as JSON with `/save name` and loaded with `/load name` (`language/session_file.hpp`):
  - A name goes into the folder `sessions` next to the program, and `.json` is added: `/save my test` writes
    `sessions/my test.json`. A full path is used as it is.
  - Saved: the variables, the user functions (as their text, parsed and checked again when loaded), `ans`, what
    `/why` needs, the own settings of the tab (not the defaults, see 6.1), the console lines, the older inputs,
    the name of the tab, if it has one, and its graphs: `"graphs": [{"functions": [{"text": "x^2", "color": 0,
    "visible": true}], "view": {"center_x": 0, "center_y": 0, "scale_x": 0.025, "scale_y": 0.025}, "legend": true}]`.
    A curve also has `"t_from"` and `"t_to"` (texts like `"2*Pi"`), a parametric surface `"u_from"`, `"u_to"`,
    `"v_from"`, `"v_to"`, a function with its area shown `"area": true`, `"area_from"`, `"area_to"` (section 8.4). The
    ranges are also saved when they were changed and the text is (for now) something else, so typing never loses them.
    A 3D graph has `"kind": "3d"`, its own view and `"z_from"`, `"z_to"` (section 8.1). A graph that
    can not be read is left out with an error line; a broken view shows the usual area. A damaged file (any value
    replaced by one of the wrong type, any key left out) gives an error or loads, it never crashes; the tests try this
    for every value of a full session.
    Not saved: the state of the random generator.
  - Values keep every digit and their exact flag: `{"fraction": "1/3", "exact": true}`,
    `{"decimal": "14142135623730950488e-19", "exact": false}`, complex numbers as
    `{"complex": [{"fraction": "3", "exact": true}, {"fraction": "-4", "exact": true}]}` (real part, imaginary part)
    and lists as `{"list": [values]}`. Loading never rounds them, also when the computer has a smaller N. The own
    setting "Complex results" of a tab is saved as `"complex_results"`, like the other settings.
  - `/load` replaces everything of the tab. Then come the loaded lines, the `/load` line and "Loaded …: 2 variables,
    1 function". The tab remembers its file, so `/save` alone saves there again. Saving into a file that another tab
    or session wrote says "(the old file was replaced)".
  - A file that is not JSON, or not a session file (it has `"program": "ExactCalculator"` and `"kind": "session"`),
    gives an error and changes nothing. A broken part (one variable, one function, one setting) is left out with an
    error line, and the rest is loaded.
- **The last tabs** (section 7): `autosave/tabs.json` and `autosave/tab_1.json`, ... (session files) next to the
  program, written at the end and read at the next start.
- Files have a version number (now 1). A newer file is read as well as possible, with a note.
- Saving is safe: write a new file, then replace the old one.


## 10. Milestones

| # | Milestone | Result |
|---|---|---|
| 0 | Setup (done) | Makefile, test framework, empty benchmark, this plan, README |
| 1 | Number core (done) | First `BigInt` (the digit math), then the two systems on top of it: `Fraction` and `Decimal`, and the wrapper `Number` with exact flag and precision. Read and print, compare, `+ - * / %`, integer `^`, rounding. Tests and benchmark. |
| 2 | Language (done) | Tokenizer, parser, tree, evaluator, variables, `ans`, booleans, error messages with position, the places where exactness was lost (for `/why`). All tested without a window. |
| 3 | App shell (done) | Window, console tab, several tabs with their own sessions, worker thread with Cancel, settings for N, G and the output, `settings.json`, `/commands` (including `/why`) and menu |
| 4 | Simple functions (done) | `Abs`, `Round`, `Floor`, `Ceil`, `Min`, `Max`, `Gcd`, `Lcm`, `Fac`, `Choose`, `Perm`, `Nthprime`, `Random…`, `If`, `Sum`, `Prod` |
| 5 | Hard functions (done) | `Sqrt`, `Root`, `^` with every exponent, `Exp`, `Ln`, `Log`, the time behind a result, `Sin`, `Cos`, `Tan`, `Asin`, `Acos`, `Atan`, the constants `Pi`, `E`, `G`, `C`, `U` |
| 6 | User functions and saving (done) | `f(x, y) := ...` with recursion, `/save` and `/load` with the File menu |
| 6.5 | Fixes after using it (done) | Details and parameters for every function (`/func Name`, Help window), the arguments while typing a call, settings only in the settings window, selecting and copying older lines with `Ctrl+C`, naming a console with a right-click on its tab |
| 7 | Lists (done) | `[...]`, indexing, element-wise math, list functions (`Len`, `Avg`, `Median`, `Sort`, `Range`, `Sum(list)`, `Prod(list)`). The functions with any number of arguments (`Min`, `Max`, `Gcd`, `Lcm`) also take a single list: `Max([4, -1, 7])`. |
| 8 | Graphs (done) | `/graph f(x); g(x)`, graph tabs with a list of functions and colors, live from the variables of the console, background calculation, caching, zoom and move, saved with the session, export as PNG |
| 9 | Polish (done) | Syntax highlighting (section 7), build and test on Linux (Ubuntu 24.04, g++ 13: app, tests and benchmark without warnings), README, help window |
| 10 | Easier to use (done) | Section 7: Tab completion, ans for an operator, welcome, double-click and all digits of a result, digit groups, precision presets, unsaved changes, the last tabs at the start, recent sessions and dropped files, `/undo`, the variables panel, a light theme. Section 8: legend, trace, zeros and crossings. |
| 11 | More functions (done) | Section 5.7: `Cbrt`, `Hypot`, `Atan2`, `Deg`, `Rad`, the hyperbolic functions, `Sign`, `Trunc`, `Frac`, `Num`, `Den`, `Fraction`, `Isprime`, `Factor`, `Divisors`, `Phi`, `Fib`, statistics, more list functions, `Solve`, `Derivative`, `Integral`. `i` is kept for complex numbers. |
| 12 | Limits and curves (done) | Section 5.8: `Limit`, `Inf` as an end of `Integral`, `Sec`, `Csc`, `Cot`, powers with huge whole exponents. Section 8: curves (x(t), y(t)) with their t range, minima and maxima. |
| 13 | Matrices and complex numbers (done) | Section 5.9: `i`, `4i`, complex math and 27 functions with complex versions (with the new `Re`, `Im`, `Conj`, `Arg`), the setting "Complex results", complex values in session files. Section 5.10: `@`, `Det`, `Inv`, `Transpose`, `Trace`, `Rank`, `Rref`, `Linsolve`, `Identity`, `Mpow`, `Shape`, exact with fractions. |
| 14 | 3D graphs (done) | Section 8.1: `/graph3d` with surfaces z = f(x, y), space curves (x(t), y(t), z(t)) and parametric surfaces (x(u, v), y(u, v), z(u, v)), shaded with a grid, rotate and zoom, automatic or own z range, trace, legend, PNG export, saved with the session |
| 15 | Solving and graphs (done) | Section 5.7: `Roots`, `Solve` with equations, `Derivative` with a variable power. Section 8.6 to 8.9: points from lists, undo in graphs, closing and reopening tabs, tangents and exact places by right-click, implicit surfaces in 3D. |
| 16 | Exact roots, speed and textbook math (done) | Section 4.5: exact forms with roots and Pi (`Sqrt(8) = 2*Sqrt(2)`, `Sin(Pi/6) = 1/2`, `Sqrt(2)^2 = 2`). Section 4.3: Karatsuba and NTT multiplication, Newton division, binary splitting for Pi, E and logarithms. Section 7.1 and 7.2: older lines drawn like in a textbook, `/export` as Markdown or LaTeX, Copy as LaTeX. |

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
   gives the same numbers again. `tests/random_tests.cpp` also checks random exact calculations against a reference
   in the test itself, with a fixed seed: fractions with `+ - * / % ^` against `__int128` fractions (written with all
   and with the fewest brackets), functions against `std::` (within one step of the nearest `double`), `Floor`, `Round`,
   `Num`, ... and comparisons, typed decimals, `Det`/`Inv`/`Linsolve` of whole-number matrices (Bareiss), and the
   `Integral` and `Derivative` of random polynomials.
3. **Exact checks:** results that are known to every digit: `1/3*3 == 1`, `Fac(25)`, `2^200`, the first 1000 digits
   of Pi and E, `Sqrt(2)^2 = 2` exactly, `Sin(x)^2 + Cos(x)^2 = 1` to N digits, reading and printing a number gives
   the same text.

Rules:

- Bug fixes: first a test that fails because of the bug, then the fix.
- Never wait a fixed time for another thread; wait for a condition with a timeout.
- UI and OpenGL code are not tested automatically; say so when they changed.
- Before a milestone is done, the tests also run once with AddressSanitizer and UBSan on Linux:
  `make tests LINUX_CFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -std=c++23 -isystem include"`
  in a copy of the project (or after `make clean`), with `ulimit -s 65536`: the frames of a sanitized build are
  several times bigger, so the recursion tests would stop early in 8 MB. The recursion guard reads the stack with
  `__builtin_frame_address`, because AddressSanitizer moves local variables to a "fake stack" on the heap.
- `make benchmark` measures `*`, `/`, `Sqrt`, `Pi` and more with 100, 1000 and 10000 digits, and the methods for `*`
  and `/` alone up to 100000 digits (section 4.3).


## 12. Open questions

None right now. New questions go here as a table: question and proposal.
