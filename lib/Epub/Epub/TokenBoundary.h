#pragma once

#include <cstdint>

#include "hyphenation/HyphenationCommon.h"

// ParsedText stores each boundary in two bit-packed vectors. Together the bits distinguish
// ordinary word gaps, CJK-style stretchable zero-width gaps, unbreakable attachment, and
// breakable attachment after visible hyphens/dashes.
namespace TokenBoundary {

// A continuation normally forbids a line break. noSpaceBefore marks the fourth state where the
// text stays attached when unbroken but the line breaker may still stop at the boundary.
constexpr bool allowsBreak(const bool continues, const bool noSpaceBefore) { return !continues || noSpaceBefore; }

// Ordinary word gaps and CJK zero-width gaps participate in justification. Attached text does
// not, except for a literal space token with a continuation, including one after a hyphen or ellipsis.
constexpr bool isJustifiableGap(const bool continues, const bool isStretchableSpace) {
  return !continues || isStretchableSpace;
}

// Soft hyphens become visible only when their conditional break is taken. U+2011 exists to forbid
// a break. Every other character classified by isExplicitHyphen is a visible break opportunity.
// Tibetan writes no spaces between words: a line may end after the tsheg (U+0F0B) that closes each
// syllable, or after a shad (U+0F0D, U+0F0E). Like a visible dash, the mark stays on the line it ends
// and no hyphen is added. U+0F0C (non-breaking tsheg) exists to forbid that break.
constexpr bool isTibetanBreakAfter(const uint32_t cp) { return cp == 0x0F0B || cp == 0x0F0D || cp == 0x0F0E; }

inline bool allowsBreakAfterExplicitHyphen(const uint32_t cp) {
  constexpr uint32_t NON_BREAKING_HYPHEN_CP = 0x2011;
  if (isTibetanBreakAfter(cp)) return true;
  return isExplicitHyphen(cp) && !isSoftHyphen(cp) && cp != NON_BREAKING_HYPHEN_CP;
}

// B2: U+200B ZERO WIDTH SPACE marks where a line may break in text written without spaces
// (Thai). ParsedText::addWord splits a word there and drops the ZWSP. When ZWSP_STRETCHES, the
// boundary is a zero-width gap that justification may widen like a CJK gap; otherwise it is a
// breakable attachment. B2 keeps it attached: on device, widening only the word boundaries left
// visible holes inside Thai text (Jo, 2026-12-05), so a justified Thai line spreads its space
// between all Thai clusters instead (ParsedText::extractLine, indic::thaiClusterBoundary).
inline constexpr char ZWSP_UTF8[] = "\xE2\x80\x8B";
inline constexpr bool ZWSP_STRETCHES = false;

}  // namespace TokenBoundary
