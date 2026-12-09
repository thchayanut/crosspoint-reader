#include "FlashcardView.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace flashcards {
namespace {

// Geometry from the approved mockup (tools/flashcard_mock_r6.py, 528 x 792).
constexpr int WORD_TOP = 40;
constexpr int RULE_Y = 300;
constexpr int ANSWER_Y = RULE_Y + 26;
constexpr int MARGIN = 40;
constexpr int ROW_H = 40;  // the theme's button-hint height

std::string upper(const std::string& s) {
  std::string out = s;
  for (auto& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return out;
}

void doubleRule(const GfxRenderer& r, const int x0, const int x1, const int y) {
  r.drawLine(x0, y, x1, y, true);
  r.drawLine(x0, y + 3, x1, y + 3, true);
}

// The word, centred in the band above the rule. Same place on both sides of the card.
void drawWord(const GfxRenderer& r, const CardFonts& f, const std::string& bo, const int w) {
  const int width = textWidth(r, f.big, bo.c_str());
  const int lineH = r.getLineHeight(f.big);
  const int y = WORD_TOP + (RULE_Y - WORD_TOP - lineH) / 2;
  r.drawText(f.big, (w - width) / 2, y, bo.c_str());
}

// Phonetic in capitals, then the meaning beside a thick bar. Returns the y below them. With show false
// nothing is drawn but the same y comes back, so whatever follows sits in the same place on both sides.
int drawAnswerHead(const GfxRenderer& r, const CardFonts& f, const std::string& ph, const std::string& en,
                   const int w, const bool show) {
  int y = ANSWER_Y;
  if (!ph.empty()) {
    if (show) r.drawText(f.small, MARGIN, y, upper(ph).c_str(), true, EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, 3);
    y += r.getLineHeight(f.small) + 4;
  }
  const int meanH = r.getLineHeight(f.meaning);
  const auto lines = r.wrappedText(f.meaning, en.c_str(), w - 2 * MARGIN - 20, 2);
  if (!lines.empty()) {
    if (show) r.fillRect(MARGIN, y + 6, 6, meanH * static_cast<int>(lines.size()) - 12, true);
    for (const auto& line : lines) {
      if (show) r.drawText(f.meaning, MARGIN + 20, y, line.c_str());
      y += meanH;
    }
  }
  return y;
}

// A small numbered circle, centred on cx, cy.
void numberBadge(const GfxRenderer& r, const CardFonts& f, const int n, const int cx, const int cy) {
  constexpr int D = 26;
  r.drawRoundedRect(cx - D / 2, cy - D / 2, D, D, 2, D / 2, true);
  char s[4];
  snprintf(s, sizeof(s), "%d", n);
  const int tw = textWidth(r, f.small, s);
  r.drawText(f.small, cx - tw / 2, cy - r.getLineHeight(f.small) / 2, s);
}

// Word card below the rule. The parts are on both sides; their glosses and the word's own phonetic and
// meaning only on the back.
void drawWordBody(const GfxRenderer& r, const CardFonts& f, const Card& c, const int w, const int bottom,
                  const bool back) {
  int y = drawAnswerHead(r, f, c.ph, c.en, w, back);
  if (c.entries.empty()) return;
  y += 22;
  r.drawText(f.small, MARGIN, y, "ส่วนประกอบ");
  y += r.getLineHeight(f.small) + 2;
  r.fillRect(MARGIN, y, w - 2 * MARGIN, 2, true);
  y += 10;
  const int midH = r.getLineHeight(f.mid);
  int boW = 0;
  for (const auto& e : c.entries) boW = std::max(boW, textWidth(r, f.mid, e.bo.c_str()));
  const int glossX = MARGIN + 42 + std::max(130, boW + 24);
  int n = 0;
  for (const auto& e : c.entries) {
    if (y + midH > bottom) break;
    numberBadge(r, f, ++n, MARGIN + 13, y + midH / 2);
    r.drawText(f.mid, MARGIN + 42, y, e.bo.c_str());
    if (!back) {
      y += midH + 4;
      continue;
    }
    const auto gloss = r.wrappedText(f.mid, e.en.c_str(), w - MARGIN - glossX, 1);
    if (!gloss.empty()) r.drawText(f.mid, glossX, y, gloss[0].c_str());
    y += midH + 4;
  }
}

// Root card below the rule: the root's gloss, then each word built on it: Tibetan on the left; phonetic
// and meaning stacked on the right. The front has the words only.
void drawRootBody(const GfxRenderer& r, const CardFonts& f, const Card& c, const int w, const int bottom,
                  const bool back) {
  int y = drawAnswerHead(r, f, "", c.en, w, back);
  y += 14;
  const int midH = r.getLineHeight(f.mid);
  const int smallH = r.getLineHeight(f.small);
  const int rowH = std::max(midH, 2 * smallH) + 8;
  int boW = 0;
  for (const auto& e : c.entries) boW = std::max(boW, textWidth(r, f.mid, e.bo.c_str()));
  const int rightX = MARGIN + std::min(200, boW + 24);
  const int rightW = w - MARGIN - rightX;
  size_t shown = 0;
  for (const auto& e : c.entries) {
    if (y + rowH > bottom) break;
    r.drawText(f.mid, MARGIN, y + (rowH - 8 - midH) / 2, e.bo.c_str());
    if (!back) {
      y += rowH;
      ++shown;
      continue;
    }
    r.drawText(f.small, rightX, y, upper(e.ph).c_str(), true, EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, 2);
    const auto meaning = r.wrappedText(f.small, e.en.c_str(), rightW, 1);
    if (!meaning.empty()) r.drawText(f.small, rightX, y + smallH, meaning[0].c_str());
    y += rowH;
    ++shown;
  }
  if (shown < c.entries.size()) {
    char more[24];
    snprintf(more, sizeof(more), "+%u", static_cast<unsigned>(c.entries.size() - shown));
    r.drawText(f.small, w - MARGIN - textWidth(r, f.small, more), bottom - smallH, more);
  }
}

// Symbols drawn with lines, so no font can be missing them. cx, cy = centre; about 22 px across.
void symbol(const GfxRenderer& r, const Slot s, const int cx, const int cy) {
  switch (s) {
    case Slot::None:
      return;
    case Slot::NotYet:  // ✕
      r.drawLine(cx - 9, cy - 9, cx + 9, cy + 9, 3, true);
      r.drawLine(cx - 9, cy + 9, cx + 9, cy - 9, 3, true);
      return;
    case Slot::Know:  // ✓
      r.drawLine(cx - 11, cy, cx - 3, cy + 9, 3, true);
      r.drawLine(cx - 3, cy + 9, cx + 12, cy - 10, 3, true);
      return;
    case Slot::Back:  // ↩: down from the right, then left, with the head on the left
      r.drawLine(cx + 10, cy - 9, cx + 10, cy + 4, 3, true);
      r.drawLine(cx + 10, cy + 4, cx - 10, cy + 4, 3, true);
      r.drawLine(cx - 10, cy + 4, cx - 4, cy - 2, 3, true);
      r.drawLine(cx - 10, cy + 4, cx - 4, cy + 10, 3, true);
      return;
    case Slot::Flip:  // ⇄: right on top, left below
      r.drawLine(cx - 12, cy - 5, cx + 12, cy - 5, 2, true);
      r.drawLine(cx + 12, cy - 5, cx + 7, cy - 10, 2, true);
      r.drawLine(cx + 12, cy + 5, cx - 12, cy + 5, 2, true);
      r.drawLine(cx - 12, cy + 5, cx - 7, cy + 10, 2, true);
      return;
  }
}

}  // namespace

int textWidth(const GfxRenderer& r, const int font, const char* text) {
  // Shaped width: getTextWidth adds up unshaped Tibetan codepoints and comes out about 1.8x too wide.
  return r.getTextAdvanceX(font, text, EpdFontFamily::REGULAR);
}

int estimateBigSize(const int widthAtSize, const int size) {
  for (int i = 0; i < BIG_SIZE_COUNT; ++i) {
    if (static_cast<long>(widthAtSize) * BIG_SIZES[i] <= static_cast<long>(WORD_MAX_W) * size) return i;
  }
  return BIG_SIZE_COUNT - 1;
}

void drawButtonRow(GfxRenderer& r, const Slot (&slots)[4], const int w, const int h) {
  // Centres of the theme's four hint boxes (BaseTheme::drawButtonHints), which sit over the buttons.
  static constexpr int WIDE[4] = {91, 207, 321, 437};
  static constexpr int NARROW[4] = {78, 183, 298, 403};
  const int* cx = w >= 528 ? WIDE : NARROW;
  for (int i = 0; i < 4; ++i) symbol(r, slots[i], cx[i], h - ROW_H / 2);
}

void drawCardScreen(GfxRenderer& r, const CardFonts& f, const Card& c, const bool back, const char* count,
                    const int w, const int h) {
  drawWord(r, f, c.bo, w);
  // A plain word card keeps the word-only front; a card with parts or words shows them on the front too.
  if (!back && c.entries.empty()) return;
  if (back && count && *count) r.drawText(f.small, w - 22 - textWidth(r, f.small, count), 12, count);
  doubleRule(r, 28, w - 29, RULE_Y);
  const int bottom = h - ROW_H - 6;
  if (c.type == CardType::Root) {
    drawRootBody(r, f, c, w, bottom, back);
  } else {
    drawWordBody(r, f, c, w, bottom, back);
  }
}

void drawSummary(GfxRenderer& r, const CardFonts& f, const char* title, const unsigned known, const unsigned notYet,
                 const int w, const int h) {
  const int midH = r.getLineHeight(f.mid);
  const int meanH = r.getLineHeight(f.meaning);
  int y = h / 2 - midH - meanH;
  if (title && *title) r.drawText(f.mid, (w - textWidth(r, f.mid, title)) / 2, y, title);
  y += midH + 24;
  char line[64];
  snprintf(line, sizeof(line), "จำได้ %u · ยังไม่ได้ %u", known, notYet);
  r.drawText(f.meaning, (w - textWidth(r, f.meaning, line)) / 2, y, line);
}

}  // namespace flashcards
