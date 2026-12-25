#include "function_help.hpp"

#include <algorithm>

// "Library-private" functions
namespace {
    using fn::Function_help;

    const std::vector<Function_help> FUNCTION_HELP = {
        // ---- Powers, roots and logarithms ----
        {"Sqrt", {{{"x", "a number >= 0"}}},
         "The square root of x: the number that gives x when multiplied by itself.\n"
         "Exact when x is the square of a fraction: Sqrt(9/4) = 3/2, Sqrt(2^200) = 2^100. Other roots stay exact as "
         "roots: Sqrt(8) = 2*Sqrt(2), Sqrt(2)^2 = 2, Sqrt(Pi^2) = Pi. Only a root of a rounded number, or of a number "
         "above 9.2 * 10^18 that can not be split into primes, is rounded to N + G digits.\n"
         "Sqrt(-4) is an error: a negative number has no real square root. With complex results on (settings) it is "
         "2i. A complex x gives the root with a real part >= 0: Sqrt(3 + 4i) = 2 + i. Sqrt(x) is the same as x^(1/2)."},
        {"Cbrt", {{{"x", "any number"}}},
         "The cube root of x: the number that gives x when taken three times. Cbrt(27/8) = 3/2, and a negative x has "
         "a negative cube root: Cbrt(-8) = -2.\n"
         "Exact, also when the root is no fraction: Cbrt(16) = 2*Cbrt(2). The same as Root(3, x)."},
        {"Root", {{{"n", "which root: 3 for the cube root"}, {"x", "the number"}}},
         "The n-th root of x, the same as x^(1/n): Root(3, 8) = 2, Root(4, 81/16) = 3/2.\n"
         "A negative x needs an odd n: Root(3, -27) = -3, but Root(2, -4) is an error. n can be any number except 0, "
         "also a fraction: Root(1/2, 3) = 3^2 = 9.\n"
         "Exact, also when the root is no fraction (for n up to 1000): Root(4, 4/9) = Sqrt(6)/3, Root(6, 8) = "
         "Sqrt(2)."},
        {"Exp", {{{"x", "the power of e"}}},
         "e to the power of x, where e = 2.718281828... is Euler's number: Exp(1) = E, Exp(Ln(5)) = 5.\n"
         "Only Exp(0) = 1 is exact, every other result is rounded. Results up to about 10^(10^18) work: Exp(1000000) "
         "has 434295 digits before the point."},
        {"Ln", {{{"x", "a number > 0"}}},
         "The natural logarithm of x (to the base e): the power of e that gives x. Ln(E) = 1, Ln(Exp(2)) = 2.\n"
         "Only Ln(1) = 0 is exact. Close to 1 all digits stay right: Ln(1 + 10^-50) = 9.99...e-51.\n"
         "Ln(0) and Ln of a negative number are errors. With complex results on (settings), Ln(-1) = Pi i. For a "
         "complex z, Ln(z) = Ln(Abs(z)) + Arg(z) i."},
        {"Log", {{{"b", "the base, > 0 and not 1"}, {"x", "a number > 0"}}},
         "The logarithm of x to the base b: the power of b that gives x. Log(2, 8) = 3, Log(10, 0.001) = -3.\n"
         "Exact when the result is a fraction: Log(4, 8) = 3/2, Log(9, 1/27) = -3/2. Otherwise rounded: Log(10, 2) = "
         "0.30102999...\n"
         "The base comes first, like in Root(n, x). Log(10, x) is the common logarithm, Log(2, x) the binary one."},

        {"Hypot", {{{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "Sqrt(a^2 + b^2): the long side of a right triangle with the short sides a and b. Hypot(3, 4) = 5.\n"
         "With more numbers it is the length of a vector in more dimensions: Hypot(1, 2, 2) = 3. Exact when the result "
         "is a fraction."},

        // ---- Trigonometry ----
        {"Sin", {{{"x", "an angle in radians"}}},
         "The sine of the angle x, in radians (a full circle is 2*Pi): Sin(Pi/2) = 1, Sin(Pi/6) = 1/2.\n"
         "Exact for 0 and for multiples of Pi/12 and Pi/10 that need no root inside a root: Sin(Pi/4) = Sqrt(2)/2, "
         "Sin(Pi/12) = (Sqrt(6) - Sqrt(2))/4, Sin(Pi) = 0. Sin(Pi/5) and Sin(1) are rounded. For degrees, use "
         "Rad: Sin(Rad(30)) = 1/2.\n"
         "With a rounded x, a result that is only the rounding error of x becomes 0. x may have up to 100000 digits "
         "before the point."},
        {"Cos", {{{"x", "an angle in radians"}}},
         "The cosine of the angle x, in radians: Cos(0) = 1, Cos(Pi) = -1, Cos(Pi/3) = 1/2.\n"
         "Exact at the same angles as Sin: Cos(Pi/6) = Sqrt(3)/2, Cos(Pi/5) = (1 + Sqrt(5))/4, Cos(Pi/2) = 0. For "
         "degrees, use Rad."},
        {"Tan", {{{"x", "an angle in radians"}}},
         "The tangent of the angle x, Sin(x) / Cos(x): Tan(Pi/4) = 1.\n"
         "Exact at the same angles as Sin: Tan(Pi/3) = Sqrt(3), Tan(Pi/12) = 2 - Sqrt(3). Where Cos(x) is 0, like at "
         "Pi/2, Tan has no value and gives an error."},
        {"Sec", {{{"x", "an angle in radians"}}},
         "The secant of the angle x, 1 / Cos(x): Sec(0) = 1, Sec(Pi/3) = 2.\n"
         "Exact at the same angles as Sin: Sec(Pi/4) = Sqrt(2). Where Cos(x) is 0, like at Pi/2, Sec has no value and "
         "gives an error."},
        {"Csc", {{{"x", "an angle in radians"}}},
         "The cosecant of the angle x, 1 / Sin(x): Csc(Pi/2) = 1, Csc(Pi/6) = 2.\n"
         "Exact at the same angles as Sin: Csc(Pi/3) = 2*Sqrt(3)/3. Where Sin(x) is 0, like at 0 and Pi, Csc has no "
         "value and gives an error."},
        {"Cot", {{{"x", "an angle in radians"}}},
         "The cotangent of the angle x, Cos(x) / Sin(x) = 1 / Tan(x): Cot(Pi/4) = 1, Cot(Pi/2) = 0.\n"
         "Exact at the same angles as Sin: Cot(Pi/6) = Sqrt(3). Where Sin(x) is 0, like at 0 and Pi, Cot has no value "
         "and gives an error."},
        {"Asin", {{{"x", "a number from -1 to 1"}}},
         "The angle from -Pi/2 to Pi/2 (in radians) whose sine is x: Asin(1) = Pi/2, Asin(1/2) = Pi/6.\n"
         "Exact for the values of Sin at its exact angles: Asin(Sqrt(2)/2) = Pi/4. Numbers outside -1 to 1 give an "
         "error."},
        {"Acos", {{{"x", "a number from -1 to 1"}}},
         "The angle from 0 to Pi (in radians) whose cosine is x: Acos(-1) = Pi, Acos(1/2) = Pi/3.\n"
         "Exact for the values of Cos at its exact angles: Acos(-Sqrt(3)/2) = 5*Pi/6. Numbers outside -1 to 1 give "
         "an error. Close to 1 all digits stay right."},
        {"Atan", {{{"x", "any number"}}},
         "The angle from -Pi/2 to Pi/2 (in radians) whose tangent is x: Atan(1) = Pi/4. Works for every x; a big x "
         "gives almost Pi/2.\n"
         "Exact for the values of Tan at its exact angles: Atan(Sqrt(3)) = Pi/3, Atan(2 - Sqrt(3)) = Pi/12."},

        {"Atan2", {{{"y", "the height of the point"}, {"x", "the width of the point"}}},
         "The angle of the point (x, y) from the positive x axis, from -Pi to Pi (in radians). Unlike Atan(y/x) it "
         "knows the quarter: Atan2(1, 1) = Pi/4, Atan2(1, -1) = 3/4 Pi, Atan2(-1, -1) = -3/4 Pi.\n"
         "y comes first, like in most languages. Atan2(0, 0) = 0. Exact at the exact angles of Atan."},
        {"Deg", {{{"x", "an angle in radians"}}},
         "Converts radians to degrees, x * 180 / Pi: Deg(Pi) = 180, Deg(Pi/6) = 30.\n"
         "Exact for a fraction times Pi (Deg(Pi/12) = 15) and for a fraction (Deg(1) = 180/Pi)."},
        {"Rad", {{{"x", "an angle in degrees"}}},
         "Converts degrees to radians, x * Pi / 180: Rad(180) = Pi. So Sin(Rad(30)) = 1/2 works with degrees.\n"
         "Exact for a fraction (Rad(45) = Pi/4) and for a fraction times Pi."},
        {"Sinh", {{{"x", "any number"}}},
         "The hyperbolic sine (e^x - e^-x) / 2. Sinh(0) = 0 is exact, all other results are rounded.\n"
         "Close to 0 all digits stay right: Sinh(10^-30) = 1.000...e-30."},
        {"Cosh", {{{"x", "any number"}}},
         "The hyperbolic cosine (e^x + e^-x) / 2, always >= 1. A hanging chain has this shape. Cosh(0) = 1 is exact, "
         "all other results are rounded. Cosh(x)^2 - Sinh(x)^2 = 1."},
        {"Tanh", {{{"x", "any number"}}},
         "The hyperbolic tangent Sinh(x) / Cosh(x), always between -1 and 1. Tanh(0) = 0 is exact, all other results "
         "are rounded. For a big x it is so close to 1 that it shows as \u2248 1."},
        {"Asinh", {{{"x", "any number"}}},
         "The inverse of Sinh: the number whose Sinh is x. Asinh(x) = Ln(x + Sqrt(x^2 + 1)), and Asinh(Sinh(2)) = 2.\n"
         "Asinh(0) = 0 is exact, all other results are rounded."},
        {"Acosh", {{{"x", "a number >= 1"}}},
         "The inverse of Cosh: the number >= 0 whose Cosh is x. Acosh(x) = Ln(x + Sqrt(x^2 - 1)).\n"
         "Acosh(1) = 0 is exact, all other results are rounded. Numbers below 1 give an error."},
        {"Atanh", {{{"x", "a number between -1 and 1"}}},
         "The inverse of Tanh: the number whose Tanh is x. Atanh(x) = Ln((1 + x) / (1 - x)) / 2.\n"
         "Atanh(0) = 0 is exact, all other results are rounded. -1, 1 and numbers outside give an error."},

        // ---- Complex numbers ----
        {"Re", {{{"z", "a complex number"}}},
         "The real part of z: Re(3 + 4i) = 3. For a real number x it is x.\n"
         "Complex numbers are written with i: 3 + 4i, or 3 + 4*i. i^2 = -1."},
        {"Im", {{{"z", "a complex number"}}},
         "The imaginary part of z, a real number: Im(3 + 4i) = 4. For a real number it is 0."},
        {"Conj", {{{"z", "a complex number"}}},
         "The complex conjugate: the sign of the imaginary part changes. Conj(3 + 4i) = 3 - 4i.\n"
         "z * Conj(z) = Abs(z)^2 is real."},
        {"Arg", {{{"z", "a complex number"}}},
         "The angle of z on the complex plane, from -Pi to Pi (Pi itself for the negative numbers): Arg(i) = Pi/2, "
         "Arg(-1) = Pi. Abs(z) is its size, so z = Abs(z) * Exp(Arg(z) i)."},

        // ---- Rounding, parts and size ----
        {"Abs", {{{"x", "any number"}}},
         "The distance of x from 0, so the number without its sign: Abs(-3) = 3, Abs(5/2) = 5/2.\n"
         "Always exact when x is. For a complex number its size: Abs(3 + 4i) = 5."},
        {"Sign", {{{"x", "any number"}}},
         "The sign of x: -1 for a negative number, 0 for 0, 1 for a positive number. Sign(-2.5) = -1.\n"
         "Exact when x is. With a rounded x close to 0 the result is marked as rounded, because x could have the other "
         "sign. For a complex z it is z / Abs(z): Sign(3 + 4i) = 3/5 + 4i/5."},
        {"Round", {{{"x", "the number"}}, {{"x", "the number"}, {"d", "digits after the point; negative: before"}}},
         "Rounds x to the nearest whole number. A number exactly in the middle goes away from 0: Round(2.5) = 3, "
         "Round(-2.5) = -3.\n"
         "With d, it keeps d digits after the point: Round(3.14159, 2) = 3.14. A negative d rounds before the point: "
         "Round(1234, -2) = 1200.\n"
         "Exact when x is. With a rounded x the result is marked as rounded too, because x could have been just on the "
         "other side."},
        {"Floor", {{{"x", "the number"}}},
         "Rounds down to the next whole number: Floor(2.7) = 2, Floor(-2.5) = -3, Floor(4) = 4.\n"
         "Exact when x is."},
        {"Ceil", {{{"x", "the number"}}},
         "Rounds up to the next whole number: Ceil(2.1) = 3, Ceil(-2.5) = -2, Ceil(4) = 4.\n"
         "Exact when x is."},
        {"Trunc", {{{"x", "the number"}}},
         "Cuts off the digits after the point, so it rounds toward 0: Trunc(2.7) = 2, Trunc(-2.7) = -2.\n"
         "For a positive x it is Floor(x), for a negative x Ceil(x). Exact when x is."},
        {"Frac", {{{"x", "the number"}}},
         "The part after the point: x - Trunc(x). Frac(7/4) = 3/4, Frac(2.25) = 0.25, Frac(-2.25) = -0.25 (it keeps "
         "the sign of x).\n"
         "Exact when x is."},
        {"Num", {{{"x", "a fraction"}}},
         "The numerator of x as a reduced fraction: Num(6/4) = 3, Num(0.75) = 3, Num(5) = 5.\n"
         "A number like Sqrt(2) or a rounded decimal has no exact fraction, so that is an error; Fraction(x) finds a "
         "fraction close to it."},
        {"Den", {{{"x", "a fraction"}}},
         "The denominator of x as a reduced fraction: Den(6/4) = 2, Den(0.75) = 4, Den(5) = 1.\n"
         "A number like Sqrt(2) or a rounded decimal has no exact fraction, so that is an error; Fraction(x) finds a "
         "fraction close to it."},
        {"Fraction", {{{"x", "the number"}}, {{"x", "the number"}, {"m", "the biggest allowed denominator"}}},
         "The fraction closest to x whose denominator is at most m (1000000 if m is left out). Fraction(Pi, 1000) = "
         "355/113, Fraction(0.3333333333) = 1/3, Fraction(Sqrt(2), 100) = 140/99.\n"
         "It uses the continued fraction of x, so no fraction with a smaller denominator is closer.\n"
         "The result is exact when x is exact, and also for a rounded x when every value within its N digits has the "
         "same answer. So Fraction(Ln(8)/Ln(2)) = 3 is exact."},
        {"Min", {{{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}, {{"list", "a list of numbers"}}},
         "The smallest of the numbers: Min(4, -1, 7) = -1. Needs at least 2 numbers, or one list: Min([4, -1, 7]) = -1.\n"
         "The comparison is exact, also between a fraction and a rounded number."},
        {"Max", {{{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}, {{"list", "a list of numbers"}}},
         "The biggest of the numbers: Max(4, -1, 7) = 7. Needs at least 2 numbers, or one list: Max([4, -1, 7]) = 7.\n"
         "The comparison is exact, also between a fraction and a rounded number."},

        // ---- Whole numbers ----
        {"Gcd", {{{"a", "a whole number"}, {"b", "a whole number"}, {"...", "more whole numbers"}},
                 {{"list", "a list of whole numbers"}}},
         "The greatest common divisor: the biggest whole number that divides all of them. Gcd(48, 18) = 6, "
         "Gcd(12, 18, 27) = Gcd([12, 18, 27]) = 3.\n"
         "Signs do not matter, and Gcd(a, 0) = Abs(a). The numbers must be whole."},
        {"Lcm", {{{"a", "a whole number"}, {"b", "a whole number"}, {"...", "more whole numbers"}},
                 {{"list", "a list of whole numbers"}}},
         "The least common multiple: the smallest whole number > 0 that all of them divide. Lcm(4, 6) = 12, "
         "Lcm(2, 3, 4) = Lcm([2, 3, 4]) = 12.\n"
         "Signs do not matter. If one of them is 0, the result is 0. The numbers must be whole."},
        {"Isprime", {{{"n", "a whole number"}}},
         "1 if n is a prime number, otherwise 0: Isprime(97) = 1, Isprime(91) = 0 (91 = 7 * 13). Numbers below 2 are "
         "no primes.\n"
         "Fast also for numbers with hundreds of digits (Miller-Rabin test). Up to 3.3 * 10^24 the answer is proven. "
         "Above it, a 0 is still proven, but a 1 is only almost sure (wrong with a chance below 10^-24), so it is "
         "marked as not exact."},
        {"Nthprime", {{{"n", "which prime: 1 for the first"}}},
         "The n-th prime number: Nthprime(1) = 2, Nthprime(3) = 5, Nthprime(1000) = 7919.\n"
         "n must be a whole number from 1 to 10000000."},

        {"Factor", {{{"n", "a whole number, not 0"}}},
         "The prime factors of n from small to big, each as often as it divides: Factor(360) = [2, 2, 2, 3, 3, 5], "
         "Factor(97) = [97]. A negative n gets the factor -1 first, and Factor(1) = [].\n"
         "Small factors come fast. A number that is the product of two primes with more than about 25 digits each can "
         "take very long; Esc cancels it."},
        {"Divisors", {{{"n", "a whole number, not 0"}}},
         "All divisors of n from small to big: Divisors(12) = [1, 2, 3, 4, 6, 12], Divisors(7) = [1, 7].\n"
         "For a negative n the divisors of -n. Len(Divisors(n)) counts them, Sum(Divisors(n)) adds them."},
        {"Phi", {{{"n", "a whole number >= 1"}}},
         "Euler's totient: how many of the numbers 1 to n have no common divisor with n (other than 1). Phi(12) = 4 "
         "(1, 5, 7, 11), and Phi(p) = p - 1 for a prime p.\n"
         "Calculated from the prime factors of n."},
        {"Fib", {{{"n", "a whole number"}}},
         "The n-th Fibonacci number: 0, 1, 1, 2, 3, 5, 8, ... Fib(0) = 0, Fib(1) = 1, Fib(10) = 55, and each is the "
         "sum of the two before.\n"
         "Negative n work too: Fib(-n) = (-1)^(n+1) Fib(n). Exact up to n = 100000; above that (up to 10^15) it is "
         "calculated from Phi^n / Sqrt(5) and rounded, because it has more than N + G digits anyway."},

        // ---- Counting ----
        {"Fac", {{{"n", "a whole number >= 0"}}},
         "The factorial n! = 1 * 2 * 3 * ... * n: Fac(5) = 120, Fac(0) = 1. The number of ways to put n things in an "
         "order.\n"
         "Always exact; a result with more than N + G digits is rounded like every long result. n can be up to "
         "10000000. Write Fac(n), because ! means \"not\"."},
        {"Choose", {{{"n", "how many there are"}, {"k", "how many are picked"}}},
         "The number of ways to pick k of n things, when the order does not matter (nCr, the binomial coefficient): "
         "Choose(5, 2) = 10. It is n! / (k! * (n-k)!).\n"
         "n and k are whole numbers >= 0. If k > n, the result is 0. Choose(49, 6) = 13983816 ways for a lottery."},
        {"Perm", {{{"n", "how many there are"}, {"k", "how many are picked"}}},
         "The number of ways to pick k of n things in an order (nPr): Perm(5, 2) = 20. It is n! / (n-k)!.\n"
         "n and k are whole numbers >= 0. If k > n, the result is 0."},

        // ---- Random numbers ----
        {"RandomInt", {{{"n", "the biggest possible number"}}, {{"a", "the smallest possible number"}, {"b", "the biggest possible number"}}},
         "A random whole number. RandomInt(n) is from 0 to n, RandomInt(a, b) from a to b; both ends are possible. "
         "RandomInt(1, 6) is a die.\n"
         "Every number in the range is equally likely, also for huge ranges. Each tab has its own random generator."},
        {"Random", {{}},
         "A random number from 0 to 1 (1 itself is never reached), with N random digits after the point. Every digit "
         "is random, and the value is exact: it is a fraction like 52394.../10^N.\n"
         "Random() needs the empty brackets, because it is a function."},

        // ---- Conditions and loops ----
        {"If", {{{"c", "the condition"}, {"a", "the result when c is true (not 0)"}, {"b", "the result when c is 0"}}},
         "a when the condition c is true (not 0), otherwise b: If(x > 0, x, -x) is Abs(x).\n"
         "Only the needed one of a and b is calculated, so If(x == 0, 0, 1/x) works for x = 0. This also makes "
         "functions that call themselves possible: fac(n) := If(n < 2, 1, n * fac(n - 1)).\n"
         "With a rounded condition the result is marked as rounded, because the choice could be wrong.\n"
         "A list as condition chooses item by item: If([1, 0, 1], 5, 7) = [5, 7, 5], and If(x > 0, x, 0) keeps the "
         "positive items of a list x. Then a and b are both calculated."},
        {"Sum", {{{"list", "a list of numbers"}},
                 {{"k=a", "the counting variable and its first value"}, {"b", "its last value"}, {"f", "what is added, for every k"}}},
         "Sum([1, 2, 3]) = 6 adds the numbers of a list; an empty list gives 0.\n"
         "Sum(k=a, b, f) adds f for every whole number k from a to b: Sum(k=1, 5, k^2) = 1 + 4 + 9 + 16 + 25 = 55. "
         "If f is a list, the result is a list: Sum(k=1, 3, [k, k^2]) = [6, 14].\n"
         "Any name works for k (except i, the imaginary unit), and k only exists inside the Sum. a and b "
         "are whole numbers; if b < a, the result is 0. At most 10^9 steps.\n"
         "The steps are calculated with more guard digits, so the rounding of many steps does not reach the N digits."},
        {"Prod", {{{"list", "a list of numbers"}},
                  {{"k=a", "the counting variable and its first value"}, {"b", "its last value"}, {"f", "what is multiplied, for every k"}}},
         "Prod([2, 3, 4]) = 24 multiplies the numbers of a list; an empty list gives 1.\n"
         "Prod(k=a, b, f) multiplies f for every whole number k from a to b: Prod(k=1, 5, k) = 120, "
         "Prod(k=1, 10, 1 + 1/k) = 11.\n"
         "Any name works for k (except i), and k only exists inside the Prod. If b < a, the result is 1. At most 10^9 steps."},

        // ---- Lists ----
        {"Len", {{{"list", "a list"}}},
         "The number of items of a list: Len([5, 1, 2]) = 3, Len([]) = 0.\n"
         "A list in the list is one item: Len([[1, 2], 3]) = 2. The last item is x[Len(x) - 1], or shorter x[-1]."},
        {"Sort", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The numbers from small to big: Sort([3, 1, 2]) = [1, 2, 3]. Big to small: -Sort(-x).\n"
         "The comparison is exact, also between a fraction and a rounded number."},
        {"Reverse", {{{"list", "a list"}}},
         "The items in the opposite order: Reverse([1, 2, 3]) = [3, 2, 1]. Big to small: Reverse(Sort(x))."},
        {"Unique", {{{"list", "a list"}}},
         "The list without repeated items: only the first of equal items stays, and the order is kept. "
         "Unique([3, 1, 3, 2, 1]) = [3, 1, 2].\n"
         "Items that are lists count as equal when all their items are equal."},
        {"Count", {{{"list", "a list"}, {"v", "the item to count"}}},
         "How often v is in the list: Count([1, 2, 1, 1], 1) = 3. How many items are bigger than 5: "
         "Sum(x > 5).\n"
         "The comparison is exact; with rounded numbers the result is marked as rounded."},
        {"Find", {{{"list", "a list"}, {"v", "the item to look for"}}},
         "The index of the first item equal to v, or -1 if there is none: Find([5, 7, 5], 5) = 0, "
         "Find([5, 7], 9) = -1. Indices start at 0, like in x[0]."},
        {"Slice", {{{"list", "a list"}, {"a", "the first index"}}, {{"list", "a list"}, {"a", "the first index"}, {"b", "the end index (not included)"}}},
         "The items from index a up to before index b: Slice([5, 6, 7, 8], 1, 3) = [6, 7]. Without b it goes to the "
         "end: Slice(x, 1) is x without its first item.\n"
         "Negative indices count from the end: Slice(x, -2) are the last two items. Indices outside the list stop at "
         "its end, like in Python."},
        {"Concat", {{{"a", "a list or a number"}, {"b", "a list or a number"}, {"...", "more"}}},
         "Joins lists into one: Concat([1, 2], [3], [4, 5]) = [1, 2, 3, 4, 5]. A number becomes one item: "
         "Concat(0, [1, 2]) = [0, 1, 2]."},
        {"Cumsum", {{{"list", "a list of numbers"}}},
         "The running sums: each item is the sum of the items up to it. Cumsum([1, 2, 3, 4]) = [1, 3, 6, 10].\n"
         "The last item is Sum(list)."},
        {"Range", {{{"a", "the first number"}, {"b", "the end: the last number, if it is reached"}},
                   {{"a", "the first number"}, {"b", "the end: the last number, if it is reached"}, {"step", "the distance, not 0"}}},
         "The list a, a + step, a + 2*step, ... as long as it does not go past b. The step is 1 if it is left out: "
         "Range(1, 4) = [1, 2, 3, 4], Range(0, 1, 1/4) = [0, 1/4, 1/2, 3/4, 1], Range(5, 1, -2) = [5, 3, 1].\n"
         "With math on the list it makes tables: Range(1, 5)^2 = [1, 4, 9, 16, 25]. At most 1000000 items."},
        {"Dot", {{{"a", "a list of numbers"}, {"b", "a list of numbers, as long as a"}}},
         "The dot product of two vectors: a[0] b[0] + a[1] b[1] + ... Dot([1, 2, 3], [4, 5, 6]) = 32.\n"
         "0 when the vectors are at a right angle. The same as Sum(a * b)."},
        {"Norm", {{{"v", "a list of numbers (a vector)"}}},
         "The length of a vector, Sqrt(Dot(v, v)): Norm([3, 4]) = 5, Norm([1, 2, 2]) = 3. For a number it is Abs.\n"
         "Exact when the result is a fraction."},
        {"Cross", {{{"a", "a list of 3 numbers"}, {"b", "a list of 3 numbers"}}},
         "The cross product of two vectors in space: a vector at a right angle to both, as long as the area of the "
         "parallelogram they span. Cross([1, 0, 0], [0, 1, 0]) = [0, 0, 1]."},

        {"Det", {{{"A", "a square matrix, like [[1, 2], [3, 4]]"}}},
         "The determinant: Det([[1, 2], [3, 4]]) = 1 * 4 - 2 * 3 = -2. 0 when the rows depend on each other.\n"
         "Gaussian elimination, exact with exact numbers (fractions). The numbers can be complex."},
        {"Inv", {{{"A", "a square matrix"}}},
         "The inverse matrix: Inv(A) @ A = Identity(n). Inv([[2, 0], [0, 4]]) = [[1/2, 0], [0, 1/4]].\n"
         "A matrix with the determinant 0 has none: that is an error. Exact with exact numbers."},
        {"Transpose", {{{"A", "a matrix, or a vector"}}},
         "The rows become the columns: Transpose([[1, 2], [3, 4]]) = [[1, 3], [2, 4]]. A vector [1, 2] becomes the "
         "column [[1], [2]]."},
        {"Trace", {{{"A", "a square matrix"}}},
         "The sum of the numbers on the diagonal: Trace([[1, 2], [3, 4]]) = 5."},
        {"Rank", {{{"A", "a matrix"}}},
         "The number of rows that do not depend on the others: Rank([[1, 2], [2, 4]]) = 1, because the second row is "
         "twice the first. The number of non-zero rows of Rref(A)."},
        {"Rref", {{{"A", "a matrix"}}},
         "The reduced row echelon form (Gauss-Jordan elimination): each row starts with a 1 that is the only number "
         "in its column. Rref([[1, 2, 3], [2, 4, 7]]) = [[1, 2, 0], [0, 0, 1]].\n"
         "With rounded numbers, numbers that are tiny against the others (below 10^-N of the biggest) count as 0."},
        {"Linsolve", {{{"A", "a square matrix"}, {"b", "a vector with a number per row of A, or a matrix"}}},
         "Solves the linear system A @ x = b: Linsolve([[1, 1], [1, -1]], [3, 1]) = [2, 1] (x + y = 3, x - y = 1).\n"
         "Exact with exact numbers. A b with several columns solves for each column. When the determinant of A is 0 "
         "there is no single solution: that is an error."},
        {"Identity", {{{"n", "the size, from 1 to 1000"}}},
         "The n x n identity matrix: 1 on the diagonal, 0 elsewhere. Identity(2) = [[1, 0], [0, 1]]. A @ Identity(n) = A."},
        {"Mpow", {{{"A", "a square matrix"}, {"n", "a whole number"}}},
         "A @ A @ ... @ A, n times: Mpow([[1, 1], [1, 0]], 10) = [[89, 55], [55, 34]] (Fibonacci numbers). "
         "Mpow(A, 0) = Identity(n), and a negative n uses Inv(A).\n"
         "A^n is something else: it takes the power of every number."},
        {"Shape", {{{"A", "a matrix or a vector"}}},
         "The number of rows and columns: Shape([[1, 2, 3], [4, 5, 6]]) = [2, 3]. A vector gives its length: "
         "Shape([1, 2, 3]) = [3]."},

        // ---- Statistics ----
        {"Avg", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The mean: the sum divided by the count. Avg([1, 2, 6]) = 3, Avg(1, 2) = 3/2.\n"
         "Exact for exact numbers. Needs at least one number."},
        {"Median", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The number in the middle after sorting: Median([5, 1, 3]) = 3. With an even count it is the mean of the "
         "two in the middle: Median([1, 2, 3, 10]) = 5/2.\n"
         "Unlike Avg, one very big number does not move it much. Needs at least one number."},
        {"Mode", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The number that is in the list most often: Mode([1, 3, 3, 2]) = 3. If several numbers are there equally "
         "often, the smallest of them: Mode([2, 1]) = 1."},
        {"Var", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The variance of a sample: the sum of the squared distances from the mean, divided by n - 1. "
         "Var([1, 2, 3, 4]) = 5/3.\n"
         "Use it when the numbers are a sample of something bigger; for a whole population use Varp. Needs at least two "
         "numbers. Exact for exact numbers."},
        {"Stdev", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The standard deviation of a sample, Sqrt(Var): how far the numbers are from their mean, typically. "
         "Stdev([2, 4, 4, 4, 5, 5, 7, 9]) = 2.138...\n"
         "For a whole population use Stdevp. Needs at least two numbers."},
        {"Varp", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The variance of a whole population: the mean of the squared distances from the mean (divided by n). "
         "Varp([1, 2, 3, 4]) = 5/4."},
        {"Stdevp", {{{"list", "a list of numbers"}}, {{"a", "a number"}, {"b", "a number"}, {"...", "more numbers"}}},
         "The standard deviation of a whole population, Sqrt(Varp): Stdevp([2, 4, 4, 4, 5, 5, 7, 9]) = 2."},
        {"Quantile", {{{"list", "a list of numbers"}, {"p", "the part, from 0 to 1"}}},
         "The value below which the part p of the sorted numbers lies: Quantile(x, 0.5) is the median, "
         "Quantile(x, 0.25) the lower quartile, Quantile(x, 0.9) the 90th percentile.\n"
         "Between two numbers it goes in a straight line (like Excel's PERCENTILE.INC): Quantile([1, 2, 3, 4], 0.5) "
         "= 2.5."},

        // ---- Solving, derivatives and integrals ----
        {"Solve", {{{"x=a", "the variable and one end of the search"}, {"b", "the other end"}, {"f", "the formula that should be 0"}},
                   {{"equations", "one or more equations like x + y = 3, separated by commas"}}},
         "An x from a to b where f is 0: Solve(x=1, 2, x^2 - 2) = Sqrt(2) = 1.414213562... To solve an equation "
         "g = h, solve g - h: Solve(x=0, 1, Cos(x) - x) = 0.739085133...\n"
         "f must have different signs at a and b; then there is a zero between them (if f has no jump). With "
         "several zeros it finds one of them, so make the range small.\n"
         "All N digits are right. The result is exact when the zero is a fraction that makes f exactly 0: "
         "Solve(x=0, 1, 3*x - 1) = 1/3. Any name works for x (except i).\n"
         "With equations it finds the names without a value: Solve(x + y = 3, x - y = 1) = [2, 1] (the order of the "
         "alphabet: x, then y). One unknown gives a number: Solve(3*x = 2) = 2/3. Linear equations are solved "
         "exactly, and Solve says when they have no solution or many. Other equations are solved with Newton's "
         "method from a few start values; that finds one solution: Solve(x^2 + y^2 = 4, y = x) = [1.414..., 1.414...]."},
        {"Roots", {{{"f", "a polynomial, or an equation like x^3 = 8"}}, {{"x", "the variable"}, {"f", "a polynomial in x"}}},
         "Every x where the polynomial f is 0, also the complex ones: Roots(x^2 - 1) = [-1, 1], "
         "Roots(x^2 + 4) = [-2i, 2i], Roots(x^3 = 8) = [2, -1 - 1.732...i, -1 + 1.732...i].\n"
         "A root that counts twice is there twice: Roots(x^3 - x^2) = [0, 0, 1]. The real roots come first, from "
         "small to big. Roots that are fractions are exact, the others are rounded to N digits.\n"
         "f can have other names with values: Roots(x^2 - a). When f has more than one name without a value, write "
         "the variable first: Roots(t, t^2 - 2*t)."},
        {"Derivative", {{{"x=a", "the variable and the point"}, {"f", "the formula"}}},
         "The derivative of f at x = a, the slope of its graph there: Derivative(x=3, x^2) = 6, "
         "Derivative(x=0, Sin(x)) = 1.\n"
         "It works with the formula, not with small steps, so it is as exact as any calculation: exact results stay "
         "exact. It also works through your own functions: Derivative(x=2, f(x)). The second derivative: "
         "Derivative(x=a, Derivative(y=x, f(y))).\n"
         "Functions that only jump (Round, Floor, Sign) have the derivative 0. Functions of whole numbers (Fac, Gcd) "
         "have none. To draw f', write it as a function: g(x) := Derivative(t=x, f(t))."},
        {"Integral", {{{"x=a", "the variable and where it starts (a number, Inf or -Inf)"}, {"b", "where it ends (a number, Inf or -Inf)"},
                      {"f", "the formula"}}},
         "The integral of f from a to b, the area under its graph (below the axis it counts negative): "
         "Integral(x=0, 1, x^2) = 1/3, Integral(x=0, Pi, Sin(x)) = 2.\n"
         "A polynomial with exact numbers gives an exact result. Everything else is calculated numerically (with the "
         "tanh-sinh method) to all N digits, and is rounded: Integral(x=0, 1, 4/(1 + x^2)) = Pi.\n"
         "f may be infinite at an end, like Integral(x=0, 1, 1/Sqrt(x)) = 2. A jump or a kink in the middle slows it "
         "down: then split the integral at that point.\n"
         "An end may be Inf or -Inf: Integral(x=0, Inf, Exp(-x)) = 1, Integral(x=-Inf, Inf, Exp(-x^2)) = Sqrt(Pi). "
         "f must get small fast enough far out (1/x^2 does, 1/x does not). A function that keeps swinging, like "
         "Sin(x)/x, does not work there, and a narrow peak far from 0 can be missed."},
        {"Limit", {{{"x=a", "the variable and the point it gets close to (a number, Inf or -Inf)"}, {"f", "the formula"}},
                   {{"x=a", "the variable and the point it gets close to (a number, Inf or -Inf)"}, {"f", "the formula"},
                    {"s", "1: only from above (x > a), -1: only from below (x < a)"}}},
         "The value that f gets close to when x gets close to a: Limit(x=0, Sin(x)/x) = 1, "
         "Limit(x=Inf, (1 + 1/x)^x) = E.\n"
         "Where f has a value at a and does not jump, it is that value. For 0/0, like Sin(x)/x, it uses L'Hopital's "
         "rule on the formula: then the result is exact when the values are, Limit(x=0, (1 - Cos(x))/x^2) = 1/2. "
         "Otherwise it calculates f closer and closer to a, with more and more digits, until the values agree to all "
         "N digits; such a result is rounded.\n"
         "With s = 1 only x > a counts, with s = -1 only x < a: Limit(x=0, Floor(x), 1) = 0, but Limit(x=0, Floor(x)) "
         "gives an error, because the two sides are different. An infinite limit (Limit(x=0, 1/x^2)) is an error, "
         "and so is a function that keeps swinging (Sin(1/x))."},
    };

    bool Equal_ignoring_case(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            return lower(x) == lower(y);
        });
    }
}

namespace fn {

    const Function_help* Find_function_help(std::string_view name) {
        const auto found = std::ranges::find_if(FUNCTION_HELP, [&](const Function_help& help) {
            return Equal_ignoring_case(help.name, name);
        });
        return found == FUNCTION_HELP.end() ? nullptr : &*found;
    }

    const std::vector<Function_help>& Get_function_help() {
        return FUNCTION_HELP;
    }

    std::string Form_to_text(std::string_view name, const Function_form& form) {
        std::string text = std::string(name) + "(";
        for (std::size_t i = 0; i < form.size(); i++) {
            text += (i == 0 ? "" : ", ") + std::string(form[i].name);
        }
        return text + ")";
    }

    std::vector<Parameter_help> Get_all_parameters(const Function_help& help) {
        std::vector<Parameter_help> parameters;
        for (const Function_form& form : help.forms) {
            for (const Parameter_help& parameter : form) {
                if (std::ranges::none_of(parameters, [&](const Parameter_help& listed) { return listed.name == parameter.name; })) {
                    parameters.push_back(parameter);
                }
            }
        }
        return parameters;
    }
}
