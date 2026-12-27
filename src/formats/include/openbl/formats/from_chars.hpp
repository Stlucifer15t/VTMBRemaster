#pragma once

// Reading a number out of text, the way std::from_chars does, for the types this
// project's text formats actually hold.
//
// Why this exists: libc++ — the C++ library the Android NDK ships, so the one an
// arm64 build gets — declares the floating-point overloads of std::from_chars and
// *deletes* them. Its `include/charconv` pulls in `__charconv/from_chars_integral.h`
// and no floating counterpart, and the NDK r27 compiler put it plainly on the first
// machine to compile this library for aarch64:
//
//     src/formats/ain.cpp:111:28: error: call to deleted function 'from_chars'
//
// (the Actions run 52069670200 of 2026-12-27; the same header was checked against
// the sources of llvmorg-18.1.8 and llvmorg-19.1.0 — neither has one). libstdc++ and
// MSVC's STL implement them, so on the desktop this name is std::from_chars and
// nothing about a desktop build changes.
//
// The floating-point case is spelled by a name of ours rather than by adding an
// overload to namespace std, which the standard does not permit.

#include <charconv>

namespace openbl::formats {

// Integers, and anything else the standard covers, go straight through — including
// the base, which only integers take.
template <class T>
std::from_chars_result from_chars(const char* first, const char* last, T& value, int base = 10) {
    return std::from_chars(first, last, value, base);
}

// A decimal number in the shape C++'s `from_chars` accepts and `scanf` does not: no
// leading whitespace, no leading '+' (the standard rejects one, for integers and for
// floats alike — see the note at the top of src/formats/particle.cpp), no hexadecimal
// float, no locale's decimal point. A bare ".5" is fine, and — because the standard's
// floating-point form is the one `strtod` reads — so are "inf" and "nan".
// It stops at the first character that is not part of the number, sets `value` only
// when it read one, and reports `result_out_of_range` when the number is too large or
// too small to be the type — the same contract, so the callers that turned a map's
// text into positions keep agreeing with the original game down to the last bit.
std::from_chars_result from_chars(const char* first, const char* last, float& value);
std::from_chars_result from_chars(const char* first, const char* last, double& value);

// The portable implementation of the two above, callable on every platform. The unit
// test compares it against std::from_chars where the standard one exists, which is how
// the code that runs only on Android is checked on a Linux box.
std::from_chars_result from_chars_strtod(const char* first, const char* last, float& value);
std::from_chars_result from_chars_strtod(const char* first, const char* last, double& value);

} // namespace openbl::formats
