#include "exact_form.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "series.hpp"

// "Library-private" functions
namespace {
    using num::BigInt;
    using num::Decimal;
    using num::Exact_form;
    using num::Exact_term;
    using num::Fraction;
    using num::Prime_power;
    using num::Radical;

    // ---- Splitting whole numbers into primes ----

    std::uint64_t Multiply_mod(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) {
        return static_cast<std::uint64_t>(static_cast<unsigned __int128>(a) * b % modulus);
    }

    std::uint64_t Power_mod(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus) {
        std::uint64_t result = 1;
        base %= modulus;
        for (; exponent != 0; exponent /= 2) {
            if (exponent % 2 == 1) {
                result = Multiply_mod(result, base, modulus);
            }
            base = Multiply_mod(base, base, modulus);
        }
        return result;
    }

    // Miller-Rabin with the first 12 primes as bases: right for every 64-bit number
    bool Is_prime(std::uint64_t n) {
        constexpr std::uint64_t BASES[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
        if (n < 2) {
            return false;
        }
        for (const std::uint64_t p : BASES) {
            if (n % p == 0) {
                return n == p;
            }
        }
        std::uint64_t odd = n - 1;
        int twos = 0;
        while (odd % 2 == 0) {
            odd /= 2;
            twos++;
        }
        for (const std::uint64_t base : BASES) {
            std::uint64_t x = Power_mod(base, odd, n);
            if (x == 1 || x == n - 1) {
                continue;
            }
            bool composite = true;
            for (int i = 1; i < twos && composite; i++) {
                x = Multiply_mod(x, x, n);
                composite = x != n - 1;
            }
            if (composite) {
                return false;
            }
        }
        return true;
    }

    // A factor of n, which is not a prime and has no factor below 1000 (Pollard's rho)
    std::uint64_t Find_factor(std::uint64_t n) {
        for (std::uint64_t c = 1;; c++) {
            const auto step = [n, c](std::uint64_t v) { return (Multiply_mod(v, v, n) + c) % n; };
            std::uint64_t slow = 2;
            std::uint64_t fast = 2;
            std::uint64_t factor = 1;
            while (factor == 1) {
                slow = step(slow);
                fast = step(step(fast));
                factor = std::gcd(slow > fast ? slow - fast : fast - slow, n);
            }
            if (factor != n) {
                return factor;
            }
        }
    }

    void Add_prime_factors(std::uint64_t n, std::map<std::uint64_t, std::int64_t>& factors) {
        if (n == 1) {
            return;
        }
        if (Is_prime(n)) {
            factors[n]++;
            return;
        }
        const std::uint64_t factor = Find_factor(n);
        Add_prime_factors(factor, factors);
        Add_prime_factors(n / factor, factors);
    }

    // The primes of n > 0 and how often each divides n. Nothing when n is 2^63 or more.
    std::optional<std::map<std::uint64_t, std::int64_t>> Prime_factors(const BigInt& n) {
        if (n.Sign() <= 0 || !n.Fits_int64()) {
            return std::nullopt;
        }
        auto rest = static_cast<std::uint64_t>(n.To_int64());
        std::map<std::uint64_t, std::int64_t> factors;
        for (std::uint64_t p = 2; p < 1000 && p * p <= rest; p++) {
            while (rest % p == 0) {
                factors[p]++;
                rest /= p;
            }
        }
        Add_prime_factors(rest, factors);
        return factors;
    }

    // ---- Radicals ----

    BigInt Big(std::uint64_t value) {
        return BigInt(static_cast<std::int64_t>(value)); // Primes here are below 2^63
    }

    std::uint64_t Root_index(const Radical& radical) {
        std::uint64_t index = 1;
        for (const Prime_power& power : radical) {
            index = std::lcm(index, static_cast<std::uint64_t>(power.denominator));
        }
        return index;
    }

    // factor / divisor * radical
    struct Radical_value {
        BigInt factor = BigInt(1);
        BigInt divisor = BigInt(1);
        Radical radical;
    };

    // Multiplies "value" by prime^(numerator/denominator), for any whole numerator: the whole part goes into factor or
    // divisor, the rest (between 0 and 1) into the radical. The primes must come in increasing order. False when the
    // root would be above MAX_ROOT_INDEX.
    bool Put_power(Radical_value& value, std::uint64_t prime, std::int64_t numerator, std::int64_t denominator) {
        const std::int64_t common = std::gcd(numerator, denominator);
        numerator /= common;
        denominator /= common;
        const std::int64_t whole = numerator >= 0 ? numerator / denominator : -((-numerator + denominator - 1) / denominator);
        const std::int64_t rest = numerator - whole * denominator; // 0 <= rest < denominator
        if (whole > 0) {
            value.factor *= num::Power(Big(prime), static_cast<std::uint64_t>(whole));
        } else if (whole < 0) {
            value.divisor *= num::Power(Big(prime), static_cast<std::uint64_t>(-whole));
        }
        if (rest != 0) {
            if (denominator > static_cast<std::int64_t>(num::MAX_ROOT_INDEX)) {
                return false;
            }
            value.radical.push_back({prime, static_cast<std::uint32_t>(rest), static_cast<std::uint32_t>(denominator)});
        }
        return true;
    }

    // Exponents of primes, as fractions numerator / denominator, added up
    using Exponents = std::map<std::uint64_t, std::pair<std::int64_t, std::int64_t>>;

    void Add_exponent(Exponents& exponents, std::uint64_t prime, std::int64_t numerator, std::int64_t denominator) {
        auto [place, added] = exponents.try_emplace(prime, numerator, denominator);
        if (!added) {
            auto& [n, d] = place->second;
            n = n * denominator + numerator * d;
            d *= denominator;
            const std::int64_t common = std::gcd(n, d);
            n /= common;
            d /= common;
        }
    }

    std::optional<Radical_value> From_exponents(const Exponents& exponents) {
        Radical_value value;
        for (const auto& [prime, exponent] : exponents) {
            if (exponent.first != 0 && !Put_power(value, prime, exponent.first, exponent.second)) {
                return std::nullopt;
            }
        }
        if (Root_index(value.radical) > num::MAX_ROOT_INDEX) {
            return std::nullopt;
        }
        return value;
    }

    void Add_radical(Exponents& exponents, const Radical& radical, std::int64_t sign, std::int64_t root) {
        for (const Prime_power& power : radical) {
            Add_exponent(exponents, power.prime, sign * power.numerator, static_cast<std::int64_t>(power.denominator) * root);
        }
    }

    // ---- Terms ----

    bool Same_kind(const Exact_term& a, const Exact_term& b) {
        return a.pi_power == b.pi_power && a.radical == b.radical;
    }

    std::optional<Exact_term> Multiply_terms(const Exact_term& a, const Exact_term& b) {
        const std::int64_t pi_power = static_cast<std::int64_t>(a.pi_power) + b.pi_power;
        if (std::abs(pi_power) > num::MAX_PI_POWER) {
            return std::nullopt;
        }
        Exponents exponents;
        Add_radical(exponents, a.radical, 1, 1);
        Add_radical(exponents, b.radical, 1, 1);
        const std::optional<Radical_value> product = From_exponents(exponents);
        if (!product) {
            return std::nullopt;
        }
        const Fraction coefficient = num::Multiply(num::Multiply(a.coefficient, b.coefficient),
                                                   num::Make_fraction(product->factor, product->divisor));
        return Exact_term{coefficient, static_cast<std::int32_t>(pi_power), product->radical};
    }

    std::optional<Exact_term> Invert_term(const Exact_term& term) {
        Exponents exponents;
        Add_radical(exponents, term.radical, -1, 1);
        const std::optional<Radical_value> inverse = From_exponents(exponents);
        if (!inverse) {
            return std::nullopt;
        }
        const Fraction coefficient = num::Multiply(num::Divide(num::Make_fraction(BigInt(1)), term.coefficient),
                                                   num::Make_fraction(inverse->factor, inverse->divisor));
        return Exact_term{coefficient, -term.pi_power, inverse->radical};
    }

    std::optional<Exact_form> Multiply_by_term(const Exact_form& value, const Exact_term& factor) {
        std::vector<Exact_term> terms;
        for (const Exact_term& term : value.Get_terms()) {
            std::optional<Exact_term> product = Multiply_terms(term, factor);
            if (!product) {
                return std::nullopt;
            }
            terms.push_back(std::move(*product));
        }
        return Exact_form::From_terms(std::move(terms));
    }

    Exact_form One() {
        return Exact_form::From_fraction(num::Make_fraction(BigInt(1)));
    }

    // ---- Digits ----

    Decimal Whole(std::int64_t value) {
        return Decimal{BigInt(value), 0};
    }

    Decimal Power_of_decimal(Decimal base, std::uint64_t exponent, std::int64_t digits) {
        Decimal result = Whole(1);
        for (; exponent != 0; exponent /= 2) {
            if (exponent % 2 == 1) {
                result = num::Multiply(result, base, digits).value;
            }
            if (exponent > 1) {
                base = num::Multiply(base, base, digits).value;
            }
        }
        return result;
    }

    // m^(1/n) for a whole m >= 1 with "digits" digits: Newton's method from about 14 digits of a double, the digits
    // doubling in every step, the last step done twice at full length
    Decimal Root_of_whole(const BigInt& m, std::uint32_t n, std::int64_t digits) {
        const std::int64_t working = digits + 5;
        const Decimal value = num::Make_decimal(m, 0, static_cast<std::int64_t>(m.Digit_count())).value;
        if (n == 1) {
            return num::Make_decimal(m, 0, digits).value;
        }
        const double log10_root = m.Log10_abs() / static_cast<double>(n);
        const double whole = std::floor(log10_root);
        Decimal x{BigInt(std::llround(std::pow(10.0, log10_root - whole) * 1e14)), static_cast<std::int64_t>(whole) - 14};
        std::vector<std::int64_t> steps{working, working};
        for (std::int64_t step = working / 2 + 2; step > 14; step = step / 2 + 2) {
            steps.push_back(step);
        }
        std::ranges::reverse(steps);
        const Decimal n_decimal = Whole(n);
        const Decimal n_minus_one = Whole(static_cast<std::int64_t>(n) - 1);
        for (const std::int64_t step : steps) {
            const Decimal quotient = num::Divide(value, Power_of_decimal(x, n - 1, step + 3), step + 3).value;
            const Decimal sum = num::Add(num::Multiply(x, n_minus_one, step + 3).value, quotient, step + 3).value;
            x = num::Divide(sum, n_decimal, step + 3).value;
        }
        return num::Make_decimal(x.mantissa, x.exponent, digits).value;
    }

    Decimal Radical_digits(const Radical& radical, std::int64_t digits) {
        const std::uint64_t index = Root_index(radical);
        BigInt m(1);
        for (const Prime_power& power : radical) {
            m *= num::Power(Big(power.prime), power.numerator * (index / power.denominator));
        }
        return Root_of_whole(m, static_cast<std::uint32_t>(index), digits);
    }

    std::int64_t Digit_count(std::int64_t value) {
        std::int64_t digits = 1;
        for (value = std::abs(value); value >= 10; value /= 10) {
            digits++;
        }
        return digits;
    }

    Decimal Term_digits(const Exact_term& term, std::int64_t digits, std::optional<Decimal>& pi) {
        Decimal value = num::Fraction_to_decimal(term.coefficient, digits).value;
        if (term.pi_power != 0) {
            const std::int64_t power_digits = digits + Digit_count(term.pi_power) + 3;
            if (!pi) {
                pi = num::Pi_decimal(power_digits, nullptr);
            }
            const Decimal power = Power_of_decimal(*pi, static_cast<std::uint64_t>(std::abs(term.pi_power)), power_digits);
            value = term.pi_power > 0 ? num::Multiply(value, power, digits).value : num::Divide(value, power, digits).value;
        }
        if (!term.radical.empty()) {
            value = num::Multiply(value, Radical_digits(term.radical, digits + 2), digits).value;
        }
        return value;
    }

    // ---- Text ----

    std::string Radical_text(const Radical& radical) {
        const std::uint64_t index = Root_index(radical);
        BigInt m(1);
        for (const Prime_power& power : radical) {
            m *= num::Power(Big(power.prime), power.numerator * (index / power.denominator));
        }
        if (index == 2) {
            return "Sqrt(" + m.To_text() + ")";
        }
        if (index == 3) {
            return "Cbrt(" + m.To_text() + ")";
        }
        return "Root(" + std::to_string(index) + ", " + m.To_text() + ")";
    }

    std::string Pi_text(std::int32_t power) {
        return power == 1 ? "Pi" : "Pi^" + std::to_string(power);
    }

    // numerator / denominator (both positive) times the Pi and the root of the term
    std::string Term_text(const Exact_term& term, const BigInt& numerator, const BigInt& denominator) {
        std::vector<std::string> top;
        if (!term.radical.empty()) {
            top.push_back(Radical_text(term.radical));
        }
        if (term.pi_power > 0) {
            top.push_back(Pi_text(term.pi_power));
        }
        std::string text = top.empty() || numerator != BigInt(1) ? numerator.To_text() : "";
        for (const std::string& part : top) {
            text += (text.empty() ? "" : "*") + part;
        }
        std::vector<std::string> bottom;
        if (denominator != BigInt(1)) {
            bottom.push_back(denominator.To_text());
        }
        if (term.pi_power < 0) {
            bottom.push_back(Pi_text(-term.pi_power));
        }
        if (bottom.size() == 1) {
            text += "/" + bottom[0];
        } else if (bottom.size() == 2) {
            text += "/(" + bottom[0] + "*" + bottom[1] + ")";
        }
        return text;
    }
}


namespace num {

    Exact_form Exact_form::From_fraction(const Fraction& value) {
        Exact_form form;
        if (!value.numerator.Is_zero()) {
            form.terms.push_back(Exact_term{value, 0, {}});
        }
        return form;
    }

    Exact_form Exact_form::Pi() {
        Exact_form form;
        form.terms.push_back(Exact_term{Make_fraction(BigInt(1)), 1, {}});
        return form;
    }

    std::optional<Exact_form> Exact_form::From_terms(std::vector<Exact_term> terms) {
        std::ranges::sort(terms, [](const Exact_term& a, const Exact_term& b) {
            if (a.pi_power != b.pi_power) {
                return a.pi_power < b.pi_power;
            }
            return a.radical < b.radical;
        });
        Exact_form form;
        for (Exact_term& term : terms) {
            if (term.coefficient.numerator.Is_zero()) {
                continue;
            }
            if (!form.terms.empty() && Same_kind(form.terms.back(), term)) {
                form.terms.back().coefficient = num::Add(form.terms.back().coefficient, term.coefficient);
                if (form.terms.back().coefficient.numerator.Is_zero()) {
                    form.terms.pop_back();
                }
            } else {
                form.terms.push_back(std::move(term));
            }
        }
        if (form.terms.size() > MAX_EXACT_TERMS) {
            return std::nullopt;
        }
        return form;
    }

    std::optional<Fraction> Exact_form::To_fraction() const {
        if (this->terms.empty()) {
            return Fraction{};
        }
        if (this->terms.size() == 1 && this->terms[0].pi_power == 0 && this->terms[0].radical.empty()) {
            return this->terms[0].coefficient;
        }
        return std::nullopt;
    }

    std::int64_t Exact_form::Longest_coefficient() const {
        std::uint64_t longest = 0;
        for (const Exact_term& term : this->terms) {
            longest = std::max({longest, term.coefficient.numerator.Digit_count(), term.coefficient.denominator.Digit_count()});
        }
        return static_cast<std::int64_t>(longest);
    }

    Exact_form Negate(const Exact_form& value) {
        std::vector<Exact_term> terms = value.Get_terms();
        for (Exact_term& term : terms) {
            term.coefficient = Negate(term.coefficient);
        }
        return *Exact_form::From_terms(std::move(terms)); // As many terms as before
    }

    std::optional<Exact_form> Add(const Exact_form& a, const Exact_form& b) {
        std::vector<Exact_term> terms = a.Get_terms();
        terms.insert(terms.end(), b.Get_terms().begin(), b.Get_terms().end());
        return Exact_form::From_terms(std::move(terms));
    }

    std::optional<Exact_form> Subtract(const Exact_form& a, const Exact_form& b) {
        return Add(a, Negate(b));
    }

    std::optional<Exact_form> Multiply(const Exact_form& a, const Exact_form& b) {
        std::vector<Exact_term> terms;
        for (const Exact_term& x : a.Get_terms()) {
            for (const Exact_term& y : b.Get_terms()) {
                std::optional<Exact_term> product = Multiply_terms(x, y);
                if (!product) {
                    return std::nullopt;
                }
                terms.push_back(std::move(*product));
            }
        }
        return Exact_form::From_terms(std::move(terms));
    }

    std::optional<Exact_form> Divide(const Exact_form& a, const Exact_form& b) {
        if (b.Is_zero()) {
            throw std::runtime_error("Division by zero");
        }
        // A sum is turned into a single term first: b = A + B*Sqrt(p) times A - B*Sqrt(p) is A^2 - B^2*p, without
        // Sqrt(p). That works when every term has the same power of Pi and only square roots.
        Exact_form top = a;
        Exact_form bottom = b;
        const std::int32_t pi_power = b.Get_terms()[0].pi_power;
        for (const Exact_term& term : b.Get_terms()) {
            const bool square_roots = std::ranges::all_of(term.radical, [](const Prime_power& power) { return power.denominator == 2; });
            if (term.pi_power != pi_power || !square_roots) {
                return std::nullopt;
            }
        }
        while (bottom.Get_terms().size() > 1) {
            std::optional<std::uint64_t> prime;
            for (const Exact_term& term : bottom.Get_terms()) {
                if (!term.radical.empty()) {
                    prime = term.radical[0].prime;
                    break;
                }
            }
            if (!prime) {
                return std::nullopt; // Never: terms without a root would have been put together
            }
            std::vector<Exact_term> conjugate_terms = bottom.Get_terms();
            for (Exact_term& term : conjugate_terms) {
                if (std::ranges::any_of(term.radical, [&](const Prime_power& power) { return power.prime == *prime; })) {
                    term.coefficient = Negate(term.coefficient);
                }
            }
            const std::optional<Exact_form> conjugate = Exact_form::From_terms(std::move(conjugate_terms));
            const std::optional<Exact_form> new_top = conjugate ? Multiply(top, *conjugate) : std::nullopt;
            const std::optional<Exact_form> new_bottom = conjugate ? Multiply(bottom, *conjugate) : std::nullopt;
            if (!new_top || !new_bottom) {
                return std::nullopt;
            }
            top = *new_top;
            bottom = *new_bottom;
        }
        const std::optional<Exact_term> inverse = Invert_term(bottom.Get_terms()[0]);
        if (!inverse) {
            return std::nullopt;
        }
        return Multiply_by_term(top, *inverse);
    }

    std::optional<Exact_form> Power(const Exact_form& value, std::int64_t exponent, std::int64_t max_digits) {
        if (exponent == 0) {
            return One();
        }
        std::optional<Exact_form> square = exponent > 0 ? value : Divide(One(), value);
        std::optional<Exact_form> result = One();
        for (std::uint64_t rest = exponent > 0 ? static_cast<std::uint64_t>(exponent) : 0 - static_cast<std::uint64_t>(exponent);
             rest != 0; rest /= 2) {
            if (!square || square->Longest_coefficient() > max_digits) {
                return std::nullopt;
            }
            if (rest % 2 == 1) {
                result = Multiply(*result, *square);
                if (!result || result->Longest_coefficient() > max_digits) {
                    return std::nullopt;
                }
            }
            if (rest > 1) {
                square = Multiply(*square, *square);
            }
        }
        return result;
    }

    std::optional<Exact_form> Root(const Exact_form& value, std::uint32_t n) {
        if (n == 1 || value.Is_zero()) {
            return value;
        }
        if (value.Get_terms().size() != 1 || n > MAX_ROOT_INDEX) {
            return std::nullopt;
        }
        const Exact_term& term = value.Get_terms()[0];
        const bool negative = term.coefficient.numerator.Is_negative();
        if (term.pi_power % static_cast<std::int64_t>(n) != 0 || (negative && n % 2 == 0)) {
            return std::nullopt;
        }
        const auto top = Prime_factors(term.coefficient.numerator.Abs());
        const auto bottom = Prime_factors(term.coefficient.denominator);
        if (!top || !bottom) {
            return std::nullopt;
        }
        Exponents exponents;
        for (const auto& [prime, count] : *top) {
            Add_exponent(exponents, prime, count, n);
        }
        for (const auto& [prime, count] : *bottom) {
            Add_exponent(exponents, prime, -count, n);
        }
        Add_radical(exponents, term.radical, 1, n);
        const std::optional<Radical_value> root = From_exponents(exponents);
        if (!root) {
            return std::nullopt;
        }
        const BigInt sign(negative ? -1 : 1);
        const Exact_term result{Make_fraction(sign * root->factor, root->divisor), term.pi_power / static_cast<std::int32_t>(n), root->radical};
        return Exact_form::From_terms({result});
    }

    Decimal Evaluate(const Exact_form& value, std::int64_t digits) {
        if (value.Is_zero()) {
            return Decimal{};
        }
        // A sum whose terms cancel loses digits at the front, so it is calculated again with that many more
        std::int64_t working = digits + 10;
        for (int round = 0; round < 10; round++) {
            std::optional<Decimal> pi;
            Decimal sum;
            std::int64_t top = std::numeric_limits<std::int64_t>::min();
            for (const Exact_term& term : value.Get_terms()) {
                const Decimal part = Term_digits(term, working, pi);
                top = std::max(top, Top_digit_position(part));
                sum = num::Add(sum, part, working).value;
            }
            if (sum.mantissa.Is_zero()) {
                working *= 2;
                continue;
            }
            const std::int64_t lost = top - Top_digit_position(sum);
            if (lost <= working - digits - 6) {
                return Make_decimal(sum.mantissa, sum.exponent, digits).value;
            }
            working = digits + lost + 16;
        }
        throw std::runtime_error("An exact value could not be calculated (a bug)");
    }

    std::string To_input_text(const Exact_form& value) {
        if (value.Is_zero()) {
            return "0";
        }
        // In reading order: by the power of Pi, then smaller roots first ("Sqrt(2) + Sqrt(3) + Sqrt(30)")
        std::vector<Exact_term> terms = value.Get_terms();
        const auto key = [](const Exact_term& term) {
            const std::uint64_t index = Root_index(term.radical);
            BigInt m(1);
            for (const Prime_power& power : term.radical) {
                m *= num::Power(Big(power.prime), power.numerator * (index / power.denominator));
            }
            return std::make_tuple(term.pi_power, index, m);
        };
        std::ranges::stable_sort(terms, [&](const Exact_term& a, const Exact_term& b) { return key(a) < key(b); });
        // A positive term first: "Sqrt(5) - 1", not "-1 + Sqrt(5)"
        const auto positive = std::ranges::find_if(terms, [](const Exact_term& term) { return !term.coefficient.numerator.Is_negative(); });
        if (positive != terms.end()) {
            std::rotate(terms.begin(), positive, positive + 1);
        }
        const bool all_negative = positive == terms.end();
        const bool any_pi_below = std::ranges::any_of(terms, [](const Exact_term& term) { return term.pi_power < 0; });

        // A sum of terms with denominators: one denominator for all, "(Sqrt(6) - Sqrt(2))/4"
        BigInt common(1);
        for (const Exact_term& term : terms) {
            common = Divide(common, Gcd(common, term.coefficient.denominator)).quotient * term.coefficient.denominator;
        }
        const bool grouped = terms.size() > 1 && !any_pi_below && common != BigInt(1);

        std::string text;
        for (std::size_t i = 0; i < terms.size(); i++) {
            const Fraction& coefficient = terms[i].coefficient;
            const bool negative = coefficient.numerator.Is_negative() != (grouped && all_negative);
            if (i == 0) {
                text += negative ? "-" : "";
            } else {
                text += negative ? " - " : " + ";
            }
            if (grouped) {
                const BigInt whole = (coefficient.numerator * Divide(common, coefficient.denominator).quotient).Abs();
                text += Term_text(terms[i], whole, BigInt(1));
            } else {
                text += Term_text(terms[i], coefficient.numerator.Abs(), coefficient.denominator);
            }
        }
        if (grouped) {
            return (all_negative ? "-(" : "(") + text + ")/" + common.To_text();
        }
        return text;
    }
}
