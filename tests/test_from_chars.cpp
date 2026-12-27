#include "openbl/formats/from_chars.hpp"

#include <doctest/doctest.h>

#include <cerrno>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>

using namespace openbl::formats;

namespace {

struct Parsed {
    std::ptrdiff_t offset = -1; // how far into the text the number reached
    std::string ec;             // "ok", "invalid", "range"
    bool finite = false;
    float f = 0.0f;
    double d = 0.0;
};

const char* name_of(std::errc ec) {
    if (ec == std::errc()) {
        return "ok";
    }
    if (ec == std::errc::invalid_argument) {
        return "invalid";
    }
    return "range";
}

template <class F, class Parse>
Parsed run(std::string_view s, Parse parse) {
    std::string text(s); // so that a NUL follows, which is not what from_chars sees
    F value = F{};
    const auto result = parse(text.data(), text.data() + text.size(), value);
    Parsed out;
    out.offset = result.ptr - text.data();
    out.ec = name_of(result.ec);
    if (out.ec == "ok") {
        out.finite = std::isfinite(value);
        out.f = static_cast<float>(value);
        out.d = static_cast<double>(value);
    }
    return out;
}

// The whole point of the file: the numbers a map's text holds must come out the same
// wherever they are read, so the portable path is held against the standard one on the
// machine that has both. This is what checks the code that only runs on Android — where
// libc++ deleted std::from_chars for floats, which is why the portable path exists.
template <class F>
void agree(std::string_view s) {
    const Parsed standard = run<F>(s, [](const char* a, const char* b, F& v) { return std::from_chars(a, b, v); });
    const Parsed portable = run<F>(s, [](const char* a, const char* b, F& v) { return from_chars_strtod(a, b, v); });
    INFO("input \"" << s << "\"");
    REQUIRE(standard.ec == portable.ec);
    REQUIRE(standard.offset == portable.offset);
    if (standard.ec == "ok") {
        // Bits, not `==`: "-0" and "0" parse to values that compare equal and are not
        // the same number, and the game's text has both.
        if constexpr (std::is_same_v<F, float>) {
            CHECK(std::memcmp(&standard.f, &portable.f, sizeof(float)) == 0);
        } else {
            CHECK(std::memcmp(&standard.d, &portable.d, sizeof(double)) == 0);
        }
    }
}

constexpr const char* kTexts[] = {
    "0",
    "-0",
    "1",
    "-1",
    "12",
    "3.25",
    "-3.25",
    ".5",
    "-.5",
    "1.",
    "-1.",
    "0.0000001",
    "1e3",
    "1E3",
    "1e+3",
    "1e-3",
    "-2.5e-17",
    "6.02e23",
    "1e",       // the exponent is not part of the number: it stops after the 1
    "1e+",      // likewise
    "1.5x",     // stops at the junk, as strtod and the standard both do
    "0x1p3",    // no hexadecimal float: reads the 0 and stops
    " 1",       // no leading whitespace
    "\t1",
    "+1",       // the standard rejects a leading plus
    "inf",      // the standard's float form is strtod's, so these two names are numbers
    "-inf",
    "INFINITY",
    "nan",
    "NaN",
    "",
    "-",
    ".",
    "-.",
    "1,2,3",
    "169.0",            // a lightmap scale, as the maps write it
    "-0.0001",          // subnormal: both report the range, which is what matters
    "1e40",             // does not fit a float
    "1e-45",
    "340282356779733660000000000000000000000",
    "0.1",
    "0.3",
    "1.0000000000000002",
};

} // namespace

TEST_CASE("from_chars: the portable float path agrees with the standard one") {
    for (const std::string_view s : kTexts) {
        agree<float>(s);
    }
}

TEST_CASE("from_chars: the portable double path agrees with the standard one") {
    for (const std::string_view s : kTexts) {
        agree<double>(s);
    }
}

TEST_CASE("from_chars: integers keep going through std::from_chars, base included") {
    const std::string text = "255x";
    int value = 0;
    auto r = from_chars(text.data(), text.data() + text.size(), value);
    CHECK(r.ec == std::errc());
    CHECK(value == 255);
    CHECK(r.ptr == text.data() + 3);

    const std::string hex = "ff";
    value = 0;
    r = from_chars(hex.data(), hex.data() + hex.size(), value, 16);
    CHECK(r.ec == std::errc());
    CHECK(value == 255);

    // The shape a caller in src/formats/pickle.cpp depends on: exactly two digits.
    const std::string pair = "7g";
    value = 0;
    r = from_chars(pair.data(), pair.data() + 2, value, 16);
    CHECK(r.ec == std::errc());
    CHECK(value == 7);
    CHECK(r.ptr == pair.data() + 1);
}

TEST_CASE("from_chars: a number the type cannot hold is refused, not clamped") {
    const std::string text = "1e40";
    float value = 1234.0f;
    const auto r = from_chars_strtod(text.data(), text.data() + text.size(), value);
    CHECK(r.ec == std::errc::result_out_of_range);
    CHECK(r.ptr == text.data() + text.size());
    CHECK(value == 1234.0f); // the callers all test `ec`, so what it left is unused
}
