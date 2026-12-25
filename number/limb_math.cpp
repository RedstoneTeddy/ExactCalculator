#include "limb_math.hpp"

#include <algorithm>
#include <utility>

// "Library-private" functions
namespace {
    using num::Limbs;
    constexpr std::uint64_t BASE = 1'000'000'000;
    constexpr std::size_t NEWTON_BASE_LIMBS = 16; // A reciprocal this short comes from long division
    constexpr int MAX_CORRECTIONS = 8;             // Newton's quotient is off by a few at most; more: long division

    void Trim(Limbs& limbs) {
        while (!limbs.empty() && limbs.back() == 0) {
            limbs.pop_back();
        }
    }

    int Compare(const Limbs& a, const Limbs& b) {
        if (a.size() != b.size()) {
            return a.size() < b.size() ? -1 : 1;
        }
        for (std::size_t i = a.size(); i-- > 0;) {
            if (a[i] != b[i]) {
                return a[i] < b[i] ? -1 : 1;
            }
        }
        return 0;
    }

    Limbs Add(const Limbs& a, const Limbs& b) {
        const Limbs& longer = a.size() >= b.size() ? a : b;
        const Limbs& shorter = a.size() >= b.size() ? b : a;
        Limbs result;
        result.reserve(longer.size() + 1);
        std::uint64_t carry = 0;
        for (std::size_t i = 0; i < longer.size(); i++) {
            std::uint64_t sum = longer[i] + carry + (i < shorter.size() ? shorter[i] : 0);
            carry = sum >= BASE ? 1 : 0;
            result.push_back(static_cast<std::uint32_t>(sum - carry * BASE));
        }
        if (carry != 0) {
            result.push_back(1);
        }
        return result;
    }

    // a - b in place, needs a >= b
    void Subtract_from(Limbs& a, const Limbs& b) {
        std::int64_t borrow = 0;
        for (std::size_t i = 0; i < a.size() && (i < b.size() || borrow != 0); i++) {
            std::int64_t difference = static_cast<std::int64_t>(a[i]) - borrow - (i < b.size() ? static_cast<std::int64_t>(b[i]) : 0);
            borrow = difference < 0 ? 1 : 0;
            a[i] = static_cast<std::uint32_t>(difference + borrow * static_cast<std::int64_t>(BASE));
        }
        Trim(a);
    }

    // result += part * BASE^offset, in place
    void Add_at(Limbs& result, const Limbs& part, std::size_t offset) {
        if (result.size() < offset + part.size() + 1) {
            result.resize(offset + part.size() + 1, 0);
        }
        std::uint64_t carry = 0;
        std::size_t i = 0;
        for (; i < part.size() || carry != 0; i++) {
            if (offset + i >= result.size()) {
                result.push_back(0);
            }
            std::uint64_t sum = result[offset + i] + carry + (i < part.size() ? part[i] : 0);
            carry = sum >= BASE ? 1 : 0;
            result[offset + i] = static_cast<std::uint32_t>(sum - carry * BASE);
        }
    }

    // The limbs from "from" to "to" (not included), as a number of its own
    Limbs Slice(const Limbs& limbs, std::size_t from, std::size_t to) {
        to = std::min(to, limbs.size());
        Limbs part(limbs.begin() + static_cast<std::ptrdiff_t>(std::min(from, to)), limbs.begin() + static_cast<std::ptrdiff_t>(to));
        Trim(part);
        return part;
    }

    // number / BASE^count, rounded down
    Limbs Drop_low(const Limbs& limbs, std::size_t count) {
        return Slice(limbs, count, limbs.size());
    }

    // number * BASE^count
    Limbs Shift_up(const Limbs& limbs, std::size_t count) {
        if (limbs.empty()) {
            return {};
        }
        Limbs result(count, 0);
        result.insert(result.end(), limbs.begin(), limbs.end());
        return result;
    }

    std::uint32_t Divide_small(Limbs& a, std::uint32_t divisor) {
        std::uint64_t remainder = 0;
        for (std::size_t i = a.size(); i-- > 0;) {
            const std::uint64_t current = remainder * BASE + a[i];
            a[i] = static_cast<std::uint32_t>(current / divisor);
            remainder = current % divisor;
        }
        Trim(a);
        return static_cast<std::uint32_t>(remainder);
    }

    Limbs Multiply_small(const Limbs& a, std::uint32_t factor) {
        Limbs result;
        result.reserve(a.size() + 1);
        std::uint64_t carry = 0;
        for (const std::uint32_t limb : a) {
            const std::uint64_t current = static_cast<std::uint64_t>(limb) * factor + carry;
            result.push_back(static_cast<std::uint32_t>(current % BASE));
            carry = current / BASE;
        }
        if (carry != 0) {
            result.push_back(static_cast<std::uint32_t>(carry));
        }
        Trim(result);
        return result;
    }

    // ---- The number-theoretic transform modulo three primes P = c * 2^k + 1 ----

    template <std::uint32_t P>
    std::uint32_t Power_mod(std::uint64_t base, std::uint64_t exponent) {
        std::uint64_t result = 1;
        base %= P;
        while (exponent != 0) {
            if (exponent & 1) {
                result = result * base % P;
            }
            base = base * base % P;
            exponent >>= 1;
        }
        return static_cast<std::uint32_t>(result);
    }

    // In place; "inverse" also divides by the size. The size is a power of 2.
    template <std::uint32_t P, std::uint32_t ROOT>
    void Transform(std::vector<std::uint32_t>& values, bool inverse) {
        const std::size_t n = values.size();
        for (std::size_t i = 1, j = 0; i < n; i++) {
            std::size_t bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1) {
                j ^= bit;
            }
            j ^= bit;
            if (i < j) {
                std::swap(values[i], values[j]);
            }
        }
        std::vector<std::uint32_t> roots;
        for (std::size_t length = 2; length <= n; length <<= 1) {
            std::uint32_t step = Power_mod<P>(ROOT, (P - 1) / length);
            if (inverse) {
                step = Power_mod<P>(step, P - 2);
            }
            const std::size_t half = length / 2;
            roots.resize(half);
            roots[0] = 1;
            for (std::size_t k = 1; k < half; k++) {
                roots[k] = static_cast<std::uint32_t>(static_cast<std::uint64_t>(roots[k - 1]) * step % P);
            }
            for (std::size_t start = 0; start < n; start += length) {
                for (std::size_t k = 0; k < half; k++) {
                    const std::uint32_t even = values[start + k];
                    const auto odd = static_cast<std::uint32_t>(static_cast<std::uint64_t>(values[start + k + half]) * roots[k] % P);
                    values[start + k] = even + odd >= P ? even + odd - P : even + odd;
                    values[start + k + half] = even >= odd ? even - odd : even + P - odd;
                }
            }
        }
        if (inverse) {
            const std::uint64_t scale = Power_mod<P>(n, P - 2);
            for (std::uint32_t& value : values) {
                value = static_cast<std::uint32_t>(value * scale % P);
            }
        }
    }

    // The convolution of a and b modulo P (each sum of products of limbs, without carries)
    template <std::uint32_t P, std::uint32_t ROOT>
    std::vector<std::uint32_t> Convolve(const Limbs& a, const Limbs& b, std::size_t size) {
        std::vector<std::uint32_t> fa(size, 0);
        std::vector<std::uint32_t> fb(size, 0);
        for (std::size_t i = 0; i < a.size(); i++) {
            fa[i] = a[i] % P;
        }
        for (std::size_t i = 0; i < b.size(); i++) {
            fb[i] = b[i] % P;
        }
        Transform<P, ROOT>(fa, false);
        Transform<P, ROOT>(fb, false);
        for (std::size_t i = 0; i < size; i++) {
            fa[i] = static_cast<std::uint32_t>(static_cast<std::uint64_t>(fa[i]) * fb[i] % P);
        }
        Transform<P, ROOT>(fa, true);
        return fa;
    }

    constexpr std::uint32_t P1 = 998'244'353; // 119 * 2^23 + 1
    constexpr std::uint32_t P2 = 167'772'161; // 5 * 2^25 + 1
    constexpr std::uint32_t P3 = 469'762'049; // 7 * 2^26 + 1

    // ---- Newton's method for 1 / v ----

    // About BASE^(m + precision) / v (m = v.size()), with an error of a few units: the precision limbs of 1/v after
    // the first one
    Limbs Reciprocal(const Limbs& v, std::size_t precision) {
        const std::size_t m = v.size();
        if (precision <= NEWTON_BASE_LIMBS) {
            // BASE^(precision + t) / (the top t limbs of v)
            const std::size_t t = std::min(m, precision + 2);
            const Limbs top = Slice(v, m - t, m);
            Limbs power(precision + t, 0);
            power.push_back(1);
            Limbs quotient;
            Limbs remainder;
            num::Divide_limbs(power, top, quotient, remainder);
            return quotient;
        }
        // y at about half the precision, then one step: Y = y B^(J - j) + y R / B^(L + 2j - J) with the residual
        // R = B^(L + j) - T y, where the top L limbs T of v stand for v / B^(m - L). This is the same as
        // 2 y B^(J - j) - T y^2 / B^(L + 2j - J), but R is small, so y R is a much shorter product than T y^2.
        const std::size_t j = precision / 2 + 1;
        const Limbs y = Reciprocal(v, j);
        const std::size_t length = std::min(m, precision + 2);
        const Limbs top = Slice(v, m - length, m);
        const Limbs product = num::Multiply_limbs(top, y);
        Limbs target(length + j, 0);
        target.push_back(1);
        const bool y_too_small = Compare(product, target) <= 0;
        Limbs residual = y_too_small ? target : product;
        Subtract_from(residual, y_too_small ? product : target);
        // The low limbs of R change the result by less than 1 together
        const std::size_t shift = length + 2 * j - precision;
        const std::size_t dropped = length + j > precision + 1 ? std::min(length + j - precision - 1, shift) : 0;
        const Limbs change = Drop_low(num::Multiply_limbs(y, Drop_low(residual, dropped)), shift - dropped);
        Limbs result = Shift_up(y, precision - j);
        if (y_too_small) {
            return Add(result, change);
        }
        if (Compare(result, change) < 0) {
            return Reciprocal(v, NEWTON_BASE_LIMBS); // Never seen; the corrections of the quotient fix a rough start
        }
        Subtract_from(result, change);
        return result;
    }
}

namespace num {

    Limbs Multiply_school(const Limbs& a, const Limbs& b) {
        if (a.empty() || b.empty()) {
            return {};
        }
        // Column by column: a product of two limbs is below 10^18, so 18 of them still fit into 64 bits. Each group
        // of 18 is split into the part above BASE (high) and below (low) only once, not after every product.
        constexpr std::size_t GROUP = 18;
        Limbs result(a.size() + b.size(), 0);
        std::uint64_t carry = 0;
        for (std::size_t k = 0; k + 1 < result.size(); k++) {
            const std::size_t first = k >= b.size() ? k - b.size() + 1 : 0;
            const std::size_t last = std::min(k, a.size() - 1);
            std::uint64_t high = 0;
            std::uint64_t low = carry;
            for (std::size_t i = first; i <= last; i += GROUP) {
                const std::size_t end = std::min(last + 1, i + GROUP);
                std::uint64_t sum = 0;
                for (std::size_t x = i; x < end; x++) {
                    sum += static_cast<std::uint64_t>(a[x]) * b[k - x];
                }
                high += sum / BASE;
                low += sum % BASE;
            }
            result[k] = static_cast<std::uint32_t>(low % BASE);
            carry = high + low / BASE;
        }
        result.back() = static_cast<std::uint32_t>(carry); // The product has at most a.size() + b.size() limbs
        Trim(result);
        return result;
    }

    Limbs Multiply_karatsuba(const Limbs& a_in, const Limbs& b_in) {
        const Limbs& a = a_in.size() >= b_in.size() ? a_in : b_in; // The longer one
        const Limbs& b = a_in.size() >= b_in.size() ? b_in : a_in;
        if (b.size() < KARATSUBA_LIMBS) {
            return Multiply_school(a, b);
        }
        Limbs result;
        if (a.size() >= 2 * b.size()) {
            // Very different lengths: pieces of a as long as b
            for (std::size_t offset = 0; offset < a.size(); offset += b.size()) {
                Add_at(result, Multiply_limbs(Slice(a, offset, offset + b.size()), b), offset);
            }
            Trim(result);
            return result;
        }
        // (a1 B^h + a0)(b1 B^h + b0) = a1 b1 B^2h + ((a0 + a1)(b0 + b1) - a0 b0 - a1 b1) B^h + a0 b0
        const std::size_t h = a.size() / 2;
        const Limbs a0 = Slice(a, 0, h);
        const Limbs a1 = Slice(a, h, a.size());
        const Limbs b0 = Slice(b, 0, h);
        const Limbs b1 = Slice(b, h, b.size());
        const Limbs low = Multiply_limbs(a0, b0);
        const Limbs high = Multiply_limbs(a1, b1);
        Limbs middle = Multiply_limbs(Add(a0, a1), Add(b0, b1));
        Subtract_from(middle, low);
        Subtract_from(middle, high);
        result = low;
        Add_at(result, middle, h);
        Add_at(result, high, 2 * h);
        Trim(result);
        return result;
    }

    Limbs Multiply_ntt(const Limbs& a, const Limbs& b) {
        if (a.empty() || b.empty()) {
            return {};
        }
        std::size_t size = 1;
        while (size < a.size() + b.size()) {
            size <<= 1;
        }
        const std::vector<std::uint32_t> r1 = Convolve<P1, 3>(a, b, size);
        const std::vector<std::uint32_t> r2 = Convolve<P2, 3>(a, b, size);
        const std::vector<std::uint32_t> r3 = Convolve<P3, 3>(a, b, size);
        // Each sum is below (a.size()) * 10^18 < P1 P2 P3: the Chinese remainder theorem (Garner) gives it exactly
        const std::uint64_t p1_inverse_mod_p2 = Power_mod<P2>(P1, P2 - 2);
        const std::uint64_t p1p2_mod_p3 = static_cast<std::uint64_t>(P1) % P3 * P2 % P3;
        const std::uint64_t p1p2_inverse_mod_p3 = Power_mod<P3>(p1p2_mod_p3, P3 - 2);
        Limbs result;
        result.reserve(a.size() + b.size() + 1);
        unsigned __int128 carry = 0;
        for (std::size_t i = 0; i < a.size() + b.size(); i++) {
            const std::uint64_t x1 = r1[i];
            const std::uint64_t t1 = (r2[i] + P2 - x1 % P2) % P2 * p1_inverse_mod_p2 % P2;
            const std::uint64_t x12_mod_p3 = (x1 + static_cast<std::uint64_t>(P1) % P3 * t1) % P3;
            const std::uint64_t t2 = (r3[i] + P3 - x12_mod_p3) % P3 * p1p2_inverse_mod_p3 % P3;
            const unsigned __int128 value = x1 + static_cast<unsigned __int128>(P1) * t1
                                          + static_cast<unsigned __int128>(P1) * P2 * t2;
            carry += value;
            result.push_back(static_cast<std::uint32_t>(carry % BASE));
            carry /= BASE;
        }
        while (carry != 0) {
            result.push_back(static_cast<std::uint32_t>(carry % BASE));
            carry /= BASE;
        }
        Trim(result);
        return result;
    }

    Limbs Multiply_limbs(const Limbs& a, const Limbs& b) {
        const std::size_t shorter = std::min(a.size(), b.size());
        if (shorter < KARATSUBA_LIMBS) {
            return Multiply_school(a, b);
        }
        if (shorter >= NTT_LIMBS && a.size() + b.size() <= MAX_NTT_LIMBS) {
            return Multiply_ntt(a, b);
        }
        return Multiply_karatsuba(a, b);
    }

    void Divide_long(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder) {
        // Knuth's algorithm D (The Art of Computer Programming, 4.3.1)
        const std::size_t n = v.size();
        const std::size_t m = u.size() - n;

        // Scale both, so the highest limb of the divisor is at least BASE / 2. Then the guess of every quotient
        // limb is at most 2 too big.
        const auto scale = static_cast<std::uint32_t>(BASE / (static_cast<std::uint64_t>(v.back()) + 1));
        Limbs un = Multiply_small(u, scale);
        un.resize(u.size() + 1, 0);
        const Limbs vn = Multiply_small(v, scale);

        quotient.assign(m + 1, 0);
        for (std::size_t j = m + 1; j-- > 0;) {
            // Guess the quotient limb from the two highest limbs, then correct it with the third
            const std::uint64_t top = static_cast<std::uint64_t>(un[j + n]) * BASE + un[j + n - 1];
            std::uint64_t guess = top / vn[n - 1];
            std::uint64_t rest = top % vn[n - 1];
            while (guess >= BASE || guess * vn[n - 2] > rest * BASE + un[j + n - 2]) {
                guess--;
                rest += vn[n - 1];
                if (rest >= BASE) {
                    break;
                }
            }

            // un -= guess * vn, shifted by j limbs
            std::int64_t borrow = 0;
            std::uint64_t carry = 0;
            for (std::size_t i = 0; i < n; i++) {
                const std::uint64_t product = guess * vn[i] + carry;
                carry = product / BASE;
                std::int64_t difference = static_cast<std::int64_t>(un[i + j]) - static_cast<std::int64_t>(product % BASE) - borrow;
                borrow = difference < 0 ? 1 : 0;
                difference += borrow * static_cast<std::int64_t>(BASE);
                un[i + j] = static_cast<std::uint32_t>(difference);
            }
            std::int64_t highest = static_cast<std::int64_t>(un[j + n]) - static_cast<std::int64_t>(carry) - borrow;

            if (highest < 0) { // Rare: the guess was still 1 too big, so add the divisor back once
                guess--;
                std::uint64_t add_carry = 0;
                for (std::size_t i = 0; i < n; i++) {
                    std::uint64_t sum = static_cast<std::uint64_t>(un[i + j]) + vn[i] + add_carry;
                    add_carry = sum >= BASE ? 1 : 0;
                    sum -= add_carry * BASE;
                    un[i + j] = static_cast<std::uint32_t>(sum);
                }
                highest += static_cast<std::int64_t>(add_carry);
            }
            un[j + n] = static_cast<std::uint32_t>(highest);
            quotient[j] = static_cast<std::uint32_t>(guess);
        }
        Trim(quotient);

        un.resize(n);
        Trim(un);
        Divide_small(un, scale); // Undo the scaling; it divides without a remainder
        remainder = std::move(un);
    }

    void Divide_newton(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder) {
        if (Compare(u, v) < 0) {
            quotient.clear();
            remainder = u;
            return;
        }
        const std::size_t m = v.size();
        const std::size_t precision = u.size() - m + 3; // The quotient has at most u.size() - m + 1 limbs
        const Limbs inverse = Reciprocal(v, precision);
        // The low m - 1 limbs of u change u * inverse / BASE^(m + precision) by less than 1, so they are left out
        const std::size_t dropped = m - 1;
        quotient = Drop_low(Multiply_limbs(Drop_low(u, dropped), inverse), m + precision - dropped);
        // The quotient is off by a few at most: the remainder shows which way
        Limbs product = Multiply_limbs(quotient, v);
        int corrections = 0;
        while (Compare(product, u) > 0 && corrections < MAX_CORRECTIONS) {
            Subtract_from(quotient, Limbs{1});
            Subtract_from(product, v);
            corrections++;
        }
        if (Compare(product, u) <= 0) {
            remainder = u;
            Subtract_from(remainder, product);
            while (Compare(remainder, v) >= 0 && corrections < MAX_CORRECTIONS) {
                quotient = Add(quotient, Limbs{1});
                Subtract_from(remainder, v);
                corrections++;
            }
            if (Compare(remainder, v) < 0) {
                return;
            }
        }
        Divide_long(u, v, quotient, remainder); // Never seen: the reciprocal was too rough
    }

    void Divide_limbs(const Limbs& u, const Limbs& v, Limbs& quotient, Limbs& remainder) {
        if (Compare(u, v) < 0) {
            quotient.clear();
            remainder = u;
            return;
        }
        if (v.size() == 1) {
            quotient = u;
            const std::uint32_t rest = Divide_small(quotient, v[0]);
            remainder = rest == 0 ? Limbs{} : Limbs{rest};
            return;
        }
        if (std::min(v.size(), u.size() - v.size() + 1) >= NEWTON_DIVISION_LIMBS) {
            Divide_newton(u, v, quotient, remainder);
            return;
        }
        Divide_long(u, v, quotient, remainder);
    }
}
