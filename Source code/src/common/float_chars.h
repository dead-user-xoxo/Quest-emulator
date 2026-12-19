#pragma once
// std::from_chars for floating point needs macOS 26 (it is missing from older libc++ runtimes), so
// this app reads decimals through strtod instead, which every macOS has. It follows from_chars:
// no leading space or '+', "0x" is not read in the general format, and an out-of-range number
// returns result_out_of_range and leaves `out` alone. The process keeps the "C" number locale.
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string>
#include <system_error>
#include <type_traits>

namespace questemulator::chars {

struct Result {
  const char* ptr;
  std::errc ec;
};

template <class T>
Result from_chars(const char* first, const char* last, T& out, std::chars_format fmt = std::chars_format::general) {
  static_assert(std::is_floating_point_v<T>);
  if (first == last) return {first, std::errc::invalid_argument};
  const char lead = *first;
  if (lead == ' ' || lead == '\t' || lead == '\n' || lead == '\r' || lead == '\f' || lead == '\v' || lead == '+')
    return {first, std::errc::invalid_argument};
  const bool hex = fmt == std::chars_format::hex;
  const bool negative = lead == '-';
  const char* digits = first + (negative ? 1 : 0);
  // General format never reads a "0x" prefix: the zero is the whole number.
  if (!hex && last - digits >= 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
    out = negative ? T(-0.0) : T(0);
    return {digits + 1, std::errc{}};
  }
  std::string text;
  if (negative) text += '-';
  const std::size_t prefix = hex ? 2 : 0;
  if (hex) text += "0x";
  text.append(digits, last);
  const std::size_t sign = negative ? 1 : 0;
  char* end = nullptr;
  errno = 0;
  T value;
  if constexpr (std::is_same_v<T, float>) value = std::strtof(text.c_str(), &end);
  else if constexpr (std::is_same_v<T, double>) value = std::strtod(text.c_str(), &end);
  else value = std::strtold(text.c_str(), &end);
  const std::size_t used = std::size_t(end - text.c_str());
  if (used <= sign + prefix) return {first, std::errc::invalid_argument};
  const char* stop = digits + (used - sign - prefix);
  if (errno == ERANGE && (std::isinf(value) || value == 0)) return {stop, std::errc::result_out_of_range};
  out = value;
  return {stop, std::errc{}};
}

}  // namespace questemulator::chars
