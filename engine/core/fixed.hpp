#pragma once
#include <compare>
#include <cstdint>
#include <limits>

namespace firstframe {

// Authoritative signed Q16.16. Intermediate arithmetic uses int64_t.
// Multiplication truncates toward zero and all results saturate.
class Fixed {
public:
    static constexpr std::int64_t scale = 65536;

    static constexpr Fixed raw(std::int32_t value) { return Fixed(value); }
    static constexpr Fixed pixels(std::int32_t value) { return bounded(value * scale); }
    constexpr std::int32_t bits() const { return value_; }

    constexpr Fixed operator+(Fixed other) const { return bounded(std::int64_t(value_) + other.value_); }
    constexpr Fixed operator-(Fixed other) const { return bounded(std::int64_t(value_) - other.value_); }
    constexpr Fixed operator*(Fixed other) const { return bounded(std::int64_t(value_) * other.value_ / scale); }
    constexpr auto operator<=>(const Fixed&) const = default;
    constexpr Fixed() = default;

private:
    explicit constexpr Fixed(std::int32_t value) : value_(value) {}
    static constexpr Fixed bounded(std::int64_t value) {
        constexpr auto min = std::numeric_limits<std::int32_t>::min();
        constexpr auto max = std::numeric_limits<std::int32_t>::max();
        if (value < min) {
            return raw(min);
        }
        if (value > max) {
            return raw(max);
        }
        return raw(static_cast<std::int32_t>(value));
    }
    std::int32_t value_ = 0;
};
}
