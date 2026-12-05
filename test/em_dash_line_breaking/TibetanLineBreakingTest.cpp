#include <Epub/ParsedText.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace {

// Stub renderer: every code point is 8 px wide, a space 4 px.
std::vector<std::vector<std::string>> layout(const std::vector<const char*>& words, const bool hyphenation,
                                             const uint16_t width, std::vector<std::vector<int16_t>>* xpos = nullptr) {
  GfxRenderer renderer;
  BlockStyle style;
  style.alignment = CssTextAlign::Left;
  ParsedText text(hyphenation, false, style, 0);
  for (const char* word : words) text.addWord(word, EpdFontFamily::REGULAR);
  std::vector<std::vector<std::string>> lines;
  text.layoutAndExtractLines(renderer, 0, width, [&](std::unique_ptr<TextBlock> block, auto) {
    auto& line = lines.emplace_back();
    if (xpos) xpos->emplace_back();
    for (uint16_t i = 0; i < block->wordCount(); ++i) {
      line.emplace_back(block->wordText(i));
      if (xpos) xpos->back().push_back(block->wordXpos(i));
    }
  });
  return lines;
}

// བཀའ་ (4 cp, 32 px) · ཆོས་ (4 cp, 32 px) · ཀྱི་ (4 cp, 32 px) · གསུང་། (6 cp, 48 px): one "word", no spaces.
const char* kPhrase = "བཀའ་ཆོས་ཀྱི་གསུང་།";

}  // namespace

TEST(TibetanLineBreaking, BreaksAfterTshegWithoutHyphen) {
  const auto lines = layout({kPhrase}, /*hyphenation=*/false, 70);
  const std::vector<std::vector<std::string>> expected{{"བཀའ་", "ཆོས་"}, {"ཀྱི་"}, {"གསུང་།"}};
  EXPECT_EQ(lines, expected);
}

TEST(TibetanLineBreaking, WideLineKeepsSyllablesAttached) {
  std::vector<std::vector<int16_t>> xpos;
  const auto lines = layout({kPhrase}, /*hyphenation=*/false, 400, &xpos);
  const std::vector<std::vector<std::string>> expected{{"བཀའ་", "ཆོས་", "ཀྱི་", "གསུང་།"}};
  ASSERT_EQ(lines, expected);
  // Attached pieces sit edge to edge: no space is inserted between syllables.
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 32, 64, 96}));
}

TEST(TibetanLineBreaking, HyphenationOnDoesNotSplitInsideASyllable) {
  // A line narrower than one syllable: the fallback may not cut a stack or add a hyphen.
  Hyphenator::setPreferredLanguage("bo");
  // 28 px: no syllable (32 px) fits, but a two-code-point prefix plus a hyphen (24 px) would, so the
  // fallback is really consulted (at 20 px no prefix fits and the test proves nothing).
  const auto lines = layout({kPhrase}, /*hyphenation=*/true, 28);
  for (const auto& line : lines) {
    for (const auto& word : line) {
      EXPECT_EQ(word.find('-'), std::string::npos) << word;
      // No piece may start with a subjoined letter or vowel sign (U+0F71..U+0FBC: UTF-8 E0 BD B1.. / E0 BE ..).
      ASSERT_GE(word.size(), 3u);
      const auto b1 = static_cast<unsigned char>(word[1]);
      const auto b2 = static_cast<unsigned char>(word[2]);
      EXPECT_FALSE((b1 == 0xBD && b2 >= 0xB1) || b1 == 0xBE) << word;
    }
  }
}

TEST(TibetanLineBreaking, NonBreakingTshegHoldsTogether) {
  // U+0F0C forbids the break: the 7 code points stay one piece even on a line too narrow for them.
  const auto lines = layout({"བཀའ༌ཆོས"}, /*hyphenation=*/false, 40);
  const std::vector<std::vector<std::string>> expected{{"བཀའ༌ཆོས"}};
  EXPECT_EQ(lines, expected);
}
