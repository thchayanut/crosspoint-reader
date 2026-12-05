#include <Epub/ParsedText.h>
#include <Epub/TokenBoundary.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace {

// Stub renderer: every code point is 8 px wide, a space 4 px.
// `forms`: the renderer gives complex-script words a display form, as a font that shapes does.
// `rightEdges` gets each word's x plus the width of what the page draws for it.
std::vector<std::vector<std::string>> layout(const std::vector<const char*>& words, const bool hyphenation,
                                             const uint16_t width, std::vector<std::vector<int16_t>>* xpos = nullptr,
                                             const CssTextAlign align = CssTextAlign::Left, const bool forms = false,
                                             std::vector<std::vector<int>>* rightEdges = nullptr) {
  GfxRenderer renderer;
  renderer.displayForms = forms;
  BlockStyle style;
  style.alignment = align;
  ParsedText text(hyphenation, false, style, 0);
  for (const char* word : words) text.addWord(word, EpdFontFamily::REGULAR);
  std::vector<std::vector<std::string>> lines;
  text.layoutAndExtractLines(renderer, 0, width, [&](std::unique_ptr<TextBlock> block, auto) {
    auto& line = lines.emplace_back();
    if (xpos) xpos->emplace_back();
    if (rightEdges) rightEdges->emplace_back();
    for (uint16_t i = 0; i < block->wordCount(); ++i) {
      line.emplace_back(block->wordText(i));
      if (xpos) xpos->back().push_back(block->wordXpos(i));
      if (rightEdges) {
        rightEdges->back().push_back(block->wordXpos(i) +
                                     renderer.getTextAdvanceX(0, block->laidOutWord(i), EpdFontFamily::REGULAR));
      }
    }
  });
  return lines;
}

// ภาษา (4 cp, 32 px) · ไทย (3 cp, 24 px) · ง่าย (4 cp, 32 px), joined by ZWSP: one "word", no spaces.
const char* kPhrase = "ภาษา​ไทย​ง่าย";

}  // namespace

TEST(ThaiLineBreaking, BreaksAtZwspAndDropsIt) {
  const auto lines = layout({kPhrase}, /*hyphenation=*/false, 60);
  const std::vector<std::vector<std::string>> expected{{"ภาษา", "ไทย"}, {"ง่าย"}};
  EXPECT_EQ(lines, expected);
}

TEST(ThaiLineBreaking, WideLineSetsWordsEdgeToEdge) {
  std::vector<std::vector<int16_t>> xpos;
  const auto lines = layout({kPhrase}, /*hyphenation=*/false, 400, &xpos);
  const std::vector<std::vector<std::string>> expected{{"ภาษา", "ไทย", "ง่าย"}};
  ASSERT_EQ(lines, expected);
  // A ZWSP is zero width: no space appears between the words when the line is not justified.
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 32, 56}));
}

TEST(ThaiLineBreaking, RealSpaceStaysASpace) {
  std::vector<std::vector<int16_t>> xpos;
  const auto lines = layout({"ภาษา​ไทย", "ง่าย"}, /*hyphenation=*/false, 400, &xpos);
  const std::vector<std::vector<std::string>> expected{{"ภาษา", "ไทย", "ง่าย"}};
  ASSERT_EQ(lines, expected);
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 32, 60}));  // 4 px space before ง่าย only
}

TEST(ThaiLineBreaking, JustifiedLineWithoutDisplayFormsKeepsZwspAttached) {
  // กกกก ขขขข คคคค (32 px each), width 80: the first line holds two words and is justified. A font
  // that cannot shape gives no display forms, so nothing spreads; the ZWSP gap does not stretch.
  std::vector<std::vector<int16_t>> xpos;
  const auto lines =
      layout({"กกกก​ขขขข​คคคค"}, /*hyphenation=*/false, 80, &xpos, CssTextAlign::Justify);
  ASSERT_EQ(lines.size(), 2u);
  ASSERT_EQ(lines[0].size(), 2u);
  if (TokenBoundary::ZWSP_STRETCHES) {
    EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 48}));  // the 16 px left over goes into the ZWSP gap
  } else {
    EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 32}));
  }
}

TEST(ThaiLineBreaking, JustifiedThaiSpreadsBetweenClusters) {
  // Line 1 = กกกก ขขขข (64 px) on 80 px: 16 px over 7 slots (3 inside each word, 1 at the ZWSP),
  // shared 2 2 2 | 3 | 2 2 3. The last line is not justified.
  std::vector<std::vector<int16_t>> xpos;
  std::vector<std::vector<int>> right;
  const auto lines = layout({"กกกก​ขขขข​คคคค"}, /*hyphenation=*/false, 80, &xpos,
                            CssTextAlign::Justify, /*forms=*/true, &right);
  const std::vector<std::vector<std::string>> expected{{"กกกก", "ขขขข"}, {"คคคค"}};
  ASSERT_EQ(lines, expected);
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 41}));
  EXPECT_EQ(right[0], (std::vector<int>{38, 80}));  // what the page draws ends at the margin
  EXPECT_EQ(xpos[1], (std::vector<int16_t>{0}));
  EXPECT_EQ(right[1], (std::vector<int>{32}));
}

TEST(ThaiLineBreaking, SpreadGivesARealSpaceTheSameShare) {
  // กกกก ขขขข with a real space (4 px) on 80 px: 12 px over 3 + 1 + 3 slots = 1 2 2 | 1 | 2 2 2.
  std::vector<std::vector<int16_t>> xpos;
  std::vector<std::vector<int>> right;
  const auto lines = layout({"กกกก", "ขขขข", "คคคคคคคคคคคค"}, /*hyphenation=*/false, 80, &xpos,
                            CssTextAlign::Justify, /*forms=*/true, &right);
  ASSERT_GE(lines.size(), 2u);
  ASSERT_EQ(lines[0], (std::vector<std::string>{"กกกก", "ขขขข"}));
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 42}));
  EXPECT_EQ(right[0], (std::vector<int>{37, 80}));
}

TEST(ThaiLineBreaking, SpreadKeepsMarksAndFollowingVowelsWithTheirCluster) {
  // น้ำใจ ดี: clusters น้ำ | ใจ and ดี — no space before ้ ำ or ี, and none between ใ and จ.
  std::vector<std::vector<int16_t>> xpos;
  std::vector<std::vector<int>> right;
  const auto lines = layout({"น้ำใจ", "ดี", "คคคคคคคคคคคค"}, /*hyphenation=*/false, 80, &xpos,
                            CssTextAlign::Justify, /*forms=*/true, &right);
  ASSERT_GE(lines.size(), 2u);
  ASSERT_EQ(lines[0], (std::vector<std::string>{"น้ำใจ", "ดี"}));
  // น้ำใจ 40 px + 4 px space + ดี 16 px = 60 px: 20 px over 2 slots (น้ำ|ใจ and the space).
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 64}));
  EXPECT_EQ(right[0], (std::vector<int>{50, 80}));
}

TEST(ThaiLineBreaking, SpreadLeavesLatinJustificationAlone) {
  std::vector<std::vector<int16_t>> xpos;
  const auto lines = layout({"aaaa", "bbbb", "cccccccccccc"}, /*hyphenation=*/false, 80, &xpos,
                            CssTextAlign::Justify, /*forms=*/true);
  ASSERT_GE(lines.size(), 2u);
  EXPECT_EQ(xpos[0], (std::vector<int16_t>{0, 48}));  // 12 px over the one space
}

TEST(ThaiLineBreaking, LeadingZwspAfterSpaceAddsNothing) {
  const auto lines = layout({"ภาษา", "​ไทย​"}, /*hyphenation=*/false, 400);
  const std::vector<std::vector<std::string>> expected{{"ภาษา", "ไทย"}};
  EXPECT_EQ(lines, expected);
}

TEST(ThaiLineBreaking, FallbackWithoutZwspKeepsGraphemesWhole) {
  // No ZWSP and a word wider than the line: the fallback break may not strand a mark, a following
  // vowel (ะ า ำ) or a leading vowel (เ แ โ ใ ไ) on the wrong side, and adds no hyphen.
  Hyphenator::setPreferredLanguage("th");
  const auto lines = layout({"เกี่ยวข้องกำลังใจ"}, /*hyphenation=*/true, 60);
  ASSERT_GT(lines.size(), 1u);  // 17 code points (136 px) cannot stay on one 60 px line
  const auto first = [](const std::string& s) {
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    return static_cast<uint32_t>(((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F));
  };
  const auto last = [&](const std::string& s) { return first(s.substr(s.size() - 3)); };
  for (const auto& line : lines) {
    for (std::string word : line) {
      EXPECT_NE(word.back(), '-') << word;  // Thai takes no hyphen at a break
      ASSERT_GE(word.size(), 3u) << word;
      const uint32_t f = first(word);
      const uint32_t l = last(word);
      EXPECT_FALSE(f == 0x0E31 || (f >= 0x0E34 && f <= 0x0E3A) || (f >= 0x0E47 && f <= 0x0E4E)) << word;
      EXPECT_FALSE(f == 0x0E30 || f == 0x0E32 || f == 0x0E33 || f == 0x0E45) << word;
      EXPECT_FALSE(l >= 0x0E40 && l <= 0x0E44) << word;
    }
  }
}

