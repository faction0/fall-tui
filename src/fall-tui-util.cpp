#include "fall-tui-context.hpp"
#include <limits>
#include <string>
#include <utf8proc.h>

uint32_t MulDivRound(uint32_t a, uint32_t b, uint32_t divisor) {
  if (divisor == 0)
    return std::numeric_limits<uint32_t>::max();

  uint32_t       quotient   = 0;
  uint32_t       remainder  = 0;
  const uint32_t bQuo  = b / divisor;
  const uint32_t bRemainder = b % divisor;

  // Process one multiplier bit at a time so the product never needs a 64-bit intermediate.
  for (uint8_t bit = 32; bit > 0; bit--) {
    if (quotient > std::numeric_limits<uint32_t>::max() / 2)
      return std::numeric_limits<uint32_t>::max();
    quotient *= 2;

    if (remainder >= divisor - remainder) {
      remainder -= divisor - remainder;
      if (quotient == std::numeric_limits<uint32_t>::max())
        return quotient;
      quotient++;
    } else {
      remainder += remainder;
    }

    if ((a >> (bit - 1)) & 1) {
      if (bQuo > std::numeric_limits<uint32_t>::max() - quotient)
        return std::numeric_limits<uint32_t>::max();
      quotient += bQuo;

      if (remainder >= divisor - bRemainder) {
        remainder -= divisor - bRemainder;
        if (quotient == std::numeric_limits<uint32_t>::max())
          return quotient;
        quotient++;
      } else {
        remainder += bRemainder;
      }
    }
  }

  if (remainder >= divisor - remainder && quotient < std::numeric_limits<uint32_t>::max())
    quotient++;

  return quotient;
}

uint32_t SaturatingAdd32(uint32_t a, uint32_t b) {
  const uint32_t max = std::numeric_limits<uint32_t>::max();
  return b > max - a ? max : a + b;
}

int32_t ClampToInt32(uint32_t value) {
  const uint32_t max = static_cast<uint32_t>(std::numeric_limits<int32_t>::max());
  return value > max ? std::numeric_limits<int32_t>::max() : static_cast<int32_t>(value);
}

int32_t SignedDifference32(uint32_t a, uint32_t b) {
  if (a >= b)
    return ClampToInt32(a - b);

  const uint32_t negative = b - a;
  const uint32_t minMag   = static_cast<uint32_t>(std::numeric_limits<int32_t>::max()) + 1;
  if (negative >= minMag)
    return std::numeric_limits<int32_t>::min();

  return -static_cast<int32_t>(negative);
}

int32_t SaturatingAddInt32(int32_t a, int32_t b) {
  const int32_t max = std::numeric_limits<int32_t>::max();
  const int32_t min = std::numeric_limits<int32_t>::min();
  if (b > 0 && a > max - b)
    return max;
  if (b < 0 && a < min - b)
    return min;
  return a + b;
}

int32_t SaturatingSubtractInt32(int32_t a, int32_t b) {
  const int32_t max = std::numeric_limits<int32_t>::max();
  const int32_t min = std::numeric_limits<int32_t>::min();
  if (b > 0 && a < min + b)
    return min;
  if (b < 0 && a > max + b)
    return max;
  return a - b;
}

// planned use to use strings as ids this way.
inline constexpr uint32_t
  hash_32_fnv1a_const(const char* const str, const uint32_t value = 0x811c9dc5) noexcept {
  return (str[0] == '\0') ? value
                          : hash_32_fnv1a_const(&str[1], (value ^ uint32_t((uint8_t)str[0])) * 0x1000193);
}

int32_t CHRONOELAPSEDMS(std::chrono::steady_clock::time_point TP) {
  return static_cast<int32_t>(
    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - TP).count());
}

int32_t CHRONOELAPSEDMICRO(std::chrono::steady_clock::time_point TP) {
  return static_cast<int32_t>(
    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - TP).count());
}

std::string VT_CUR_COL(uint32_t x) {
  return std::string("\033[") + std::to_string(x) + "G";
}

std::string VT_CUR_ROW(uint32_t y) {
  return std::string("\033[") + std::to_string(y) + "d";
}

std::string VT_CUR_POS(uint32_t x, uint32_t y) {
  return std::string("\033[") + std::to_string(y) + ";" + std::to_string(x) + "H";
}

std::string VT_ERASE_RIGHT(uint32_t n) {
  return std::string("\033[") + std::to_string(n) + "X";
}

std::string VT_CUR_MOVE_RIGHT(uint32_t n) {
  return std::string("\033[") + std::to_string(n) + "C";
}

std::string VT_SCROLL_WIN_DOWN(uint32_t n) {
  return std::string("\033[") + std::to_string(n) + "D";
}

namespace {
  constexpr utf8proc_int32_t VS16CODEPOINT    = 0xfe0f;
  constexpr utf8proc_int32_t REGIONALSEGSTART = 0x1f1e6;
  constexpr utf8proc_int32_t REGIONALSEGEND   = 0x1f1ff;

  bool IsRegionalIndicator(utf8proc_int32_t cp) {
    return cp >= REGIONALSEGSTART && cp <= REGIONALSEGEND;
  }

  size_t CodepointWidth(utf8proc_int32_t cp) {
    const int8_t W = static_cast<int8_t>(utf8proc_charwidth(cp));
    return (W > 0) ? static_cast<size_t>(W) : 0;
  }
}  // namespace

std::array<size_t, 2>
  StringSizes(const std::string_view &sv, const uint32_t maxChars, const uint32_t maxBytes) {
  size_t bytes = 0;
  size_t cells = 0;

  size_t           pos                  = 0;
  size_t           clusterEnd           = 0;
  size_t           clusterWidth         = 0;
  bool             hasCluster           = false;
  bool             hasRegionalIndicator = false;
  utf8proc_int32_t prevCp               = 0;
  utf8proc_int32_t state                = 0;

  auto commitCluster = [&]() -> bool {
    if (!hasCluster)
      return true;
    if (maxBytes != 0 && clusterEnd > maxBytes)
      return false;
    if (maxChars != 0 && cells + clusterWidth > maxChars)
      return false;
    bytes = clusterEnd;
    cells += clusterWidth;
    return true;
  };

  while (pos < sv.size()) {
    utf8proc_int32_t       cp = 0;
    const utf8proc_ssize_t cpLen =
      utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(sv.data() + pos),
                       static_cast<utf8proc_ssize_t>(sv.size() - pos),
                       &cp);

    if (cpLen <= 0)
      break;

    if (!hasCluster) {
      hasCluster           = true;
      clusterWidth         = CodepointWidth(cp);
      hasRegionalIndicator = IsRegionalIndicator(cp);
      clusterEnd           = pos + static_cast<size_t>(cpLen);
      prevCp               = cp;
      pos                  = clusterEnd;
      continue;
    }

    if (utf8proc_grapheme_break_stateful(prevCp, cp, &state)) {
      if (!commitCluster()) {
        hasCluster = false;
        break;
      }
      clusterWidth         = CodepointWidth(cp);
      hasRegionalIndicator = IsRegionalIndicator(cp);
    } else {
      if (cp == VS16CODEPOINT && clusterWidth < 2)
        clusterWidth = 2;
      else if (IsRegionalIndicator(cp) && hasRegionalIndicator && clusterWidth < 2)
        clusterWidth = 2;
      if (IsRegionalIndicator(cp))
        hasRegionalIndicator = true;
    }

    clusterEnd = pos + static_cast<size_t>(cpLen);
    prevCp     = cp;
    pos        = clusterEnd;
  }

  commitCluster();
  return {bytes, cells};
}

std::array<size_t, 2> NextGrapheme(const std::string_view &sv) {
  if (sv.empty())
    return {0, 0};

  size_t           pos                  = 0;
  size_t           clusterWidth         = 0;
  bool             hasCluster           = false;
  bool             hasRegionalIndicator = false;
  utf8proc_int32_t prevCp               = 0;
  utf8proc_int32_t state                = 0;

  while (pos < sv.size()) {
    utf8proc_int32_t       cp = 0;
    const utf8proc_ssize_t cpLen =
      utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(sv.data() + pos),
                       static_cast<utf8proc_ssize_t>(sv.size() - pos),
                       &cp);

    if (cpLen <= 0) {
      return hasCluster ? std::array<size_t, 2> {pos, clusterWidth} : std::array<size_t, 2> {1, 1};
    }

    if (!hasCluster) {
      hasCluster           = true;
      clusterWidth         = CodepointWidth(cp);
      hasRegionalIndicator = IsRegionalIndicator(cp);
      pos += static_cast<size_t>(cpLen);
      prevCp = cp;
      continue;
    }

    if (utf8proc_grapheme_break_stateful(prevCp, cp, &state))
      break;

    if (cp == VS16CODEPOINT && clusterWidth < 2)
      clusterWidth = 2;
    else if (IsRegionalIndicator(cp) && hasRegionalIndicator && clusterWidth < 2)
      clusterWidth = 2;
    if (IsRegionalIndicator(cp))
      hasRegionalIndicator = true;

    pos += static_cast<size_t>(cpLen);
    prevCp = cp;
  }

  return {pos, clusterWidth};
}
