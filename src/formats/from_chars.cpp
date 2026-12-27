#include "openbl/formats/from_chars.hpp"

#include <cerrno>
#include <cmath>
#include <cstring>
#include <string>
#include <type_traits>

namespace openbl::formats {
namespace {

// The `strtof` of a chosen locale: `newlocale`/`strtof_l` are what glibc, bionic (the
// Android C library) and Apple's libSystem offer. MSVC's STL has the standard
// `from_chars` for floats, so the fallback below is never the one an MSVC build parses
// with; it is there so this file compiles anywhere the tests are built.
#if defined(__GLIBC__) || defined(__BIONIC__) || defined(__APPLE__)
#define OPENBL_STRTOF_LOCALE 1
#else
#define OPENBL_STRTOF_LOCALE 0
#endif

#if OPENBL_STRTOF_LOCALE
#include <locale.h>

locale_t c_numeric() {
    // One C locale for the process, made once. Without it the decimal point is
    // whatever the program's locale says, and a game that embeds a Python interpreter
    // — which is what src/script does — is a program whose locale is not its own
    // business to trust.
    static const locale_t value = newlocale(LC_ALL_MASK, "C", static_cast<locale_t>(nullptr));
    return value;
}
#endif

float to_float(const char* text, char** tail) {
#if OPENBL_STRTOF_LOCALE
    return strtof_l(text, tail, c_numeric());
#else
    return std::strtof(text, tail);
#endif
}

double to_double(const char* text, char** tail) {
#if OPENBL_STRTOF_LOCALE
    return strtod_l(text, tail, c_numeric());
#else
    return std::strtod(text, tail);
#endif
}

enum class Kind { none, decimal, infinity, not_a_number };

struct Token {
    Kind kind = Kind::none;
    const char* end = nullptr; // one past the last character of the number
};

// A case-insensitive prefix, which is how the standard spells the two names a float
// text format is allowed to have: [charconv.from.chars] makes the floating-point
// form's subject sequence the one of `strtod`, and `strtod` reads "inf", "INFINITY"
// and "nan". (The integer form has no such names, so a file's "nan" is a number
// nowhere in this project, and the desktop build's std::from_chars reads it as it
// does here rather than refusing it — checked by tests/test_from_chars.cpp.)
bool starts(const char* first, const char* last, const char* word) {
    for (const char* w = word; *w; ++w, ++first) {
        if (first == last) {
            return false;
        }
        const char c = *first;
        const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (lower != *w) {
            return false;
        }
    }
    return true;
}

// The shape C++'s from_chars accepts for a float: an optional '-', then either one of
// those two names or digits with at most one '.' and an exponent whose own sign may be
// '+' or '-'. A leading '+' is not part of it, nor is whitespace; ".5" is, and "0x1p3"
// is not (the standard's form has no hexadecimal float, so the 0 is the number).
Token scan(const char* first, const char* last) {
    const char* p = first;
    if (p != last && *p == '-') {
        ++p;
    }
    bool longer = false;
    if (starts(p, last, "inf")) {
        longer = starts(p + 3, last, "inity");
        return {Kind::infinity, longer ? p + 8 : p + 3};
    }
    if (starts(p, last, "nan")) {
        return {Kind::not_a_number, p + 3};
    }
    const char* mantissa = p;
    bool dot = false;
    for (; p != last; ++p) {
        const char c = *p;
        if (c >= '0' && c <= '9') {
            continue;
        }
        if (c == '.' && !dot) {
            dot = true;
            continue;
        }
        break;
    }
    if (p == mantissa) {
        return {Kind::none, first}; // no digit on either side of the point
    }
    const char* number_end = p;
    if (p != last && (*p == 'e' || *p == 'E')) {
        const char* q = p + 1;
        if (q != last && (*q == '+' || *q == '-')) {
            ++q;
        }
        const char* exponent_digits = q;
        while (q != last && *q >= '0' && *q <= '9') {
            ++q;
        }
        // "1e" and "1e+" are a number followed by something else, so the exponent
        // stays out of the number rather than making it invalid.
        if (q != exponent_digits) {
            number_end = q;
        }
    }
    return {Kind::decimal, number_end};
}

template <class T>
std::from_chars_result parse(const char* first, const char* last, T& value) {
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, double>);
    const Token token = scan(first, last);
    if (token.kind == Kind::none) {
        return {first, std::errc::invalid_argument};
    }
    // The C library's parser wants a terminated string, and the text is a view into a
    // buffer that belongs to somebody else, so the number is copied out. Sixty-four
    // characters is more digits than a float can use and longer than any number these
    // files hold; a longer token is rare enough to be worth a string for.
    const std::size_t length = static_cast<std::size_t>(token.end - first);
    char small[64];
    std::string large;
    const char* text = small;
    if (length + 1 <= sizeof small) {
        std::memcpy(small, first, length);
        small[length] = '\0';
    } else {
        large.assign(first, token.end);
        large.push_back('\0');
        text = large.c_str();
    }

    errno = 0;
    char* tail = nullptr;
    T number = T{};
    if constexpr (std::is_same_v<T, float>) {
        number = to_float(text, &tail);
    } else {
        number = to_double(text, &tail);
    }
    if (tail == text) {
        return {first, std::errc::invalid_argument};
    }
    // `tail` indexes the copy, whose first character is `first`'s (the '-' is copied
    // too), so the offset carries back to the caller's buffer.
    std::from_chars_result result{first + (tail - text), std::errc()};
    // `strtod`'s own report of a magnitude that does not fit. The two names above are
    // not a magnitude, so an infinity that came from the letters "inf" is what was
    // asked for and not an overflow.
    const bool letters = token.kind != Kind::decimal;
    // The C library reports ERANGE for a *subnormal* result as well, which is not what
    // the standard means: 1e-45 as a float is small but exact enough to be a number,
    // and libstdc++ says so. So a range error counts only when the magnitude left the
    // type altogether — past its largest, or rounded away to nothing.
    const bool out_of_range =
        !std::isfinite(number) ? !letters : (errno == ERANGE && number == T{});
    if (out_of_range) {
        // The standard leaves the value unspecified here; leaving it untouched is the
        // reading every caller in this project already assumes, since each one tests
        // `ec` before using it.
        result.ec = std::errc::result_out_of_range;
    } else {
        value = number;
    }
    return result;
}

} // namespace

std::from_chars_result from_chars_strtod(const char* first, const char* last, float& value) {
    return parse(first, last, value);
}

std::from_chars_result from_chars_strtod(const char* first, const char* last, double& value) {
    return parse(first, last, value);
}

std::from_chars_result from_chars(const char* first, const char* last, float& value) {
#if defined(_LIBCPP_VERSION)
    return from_chars_strtod(first, last, value);
#else
    // libstdc++ and MSVC's STL: the standard function, exactly as before this file
    // existed, so a desktop build's numbers cannot have moved.
    return std::from_chars(first, last, value);
#endif
}

std::from_chars_result from_chars(const char* first, const char* last, double& value) {
#if defined(_LIBCPP_VERSION)
    return from_chars_strtod(first, last, value);
#else
    return std::from_chars(first, last, value);
#endif
}

} // namespace openbl::formats
