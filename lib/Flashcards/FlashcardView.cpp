#include "FlashcardView.h"

#include <GfxRenderer.h>

#include <string>
#include <vector>

namespace flashcards {
namespace {

// Greedy Tibetan wrap: a line may break only after a tsheg or shad (tibetanBreakPieces). A piece wider
// than the line stays whole on its own line.
std::vector<std::string> wrapTibetan(const GfxRenderer& r, const int font, const std::string& text, const int width) {
  std::vector<std::string> lines;
  std::string line;
  for (const auto& piece : tibetanBreakPieces(text)) {
    const std::string candidate = line + piece;
    if (!line.empty() && r.getTextWidth(font, candidate.c_str()) > width) {
      lines.push_back(line);
      line = piece;
    } else {
      line = candidate;
    }
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

// Text drawn only on the back still takes its space on the front.
void textIf(const GfxRenderer& r, const bool show, const int font, const int x, const int y, const std::string& s) {
  if (show && !s.empty()) r.drawText(font, x, y, s.c_str());
}

constexpr int BULLET_GAP = 10;
constexpr int GLOSS_GAP = 18;  // a measured " " can be 0 px wide in these fonts

// Layout A: phonetic above the word (like furigana), meaning below, then the parts with their glosses.
void drawWord(GfxRenderer& r, const CardFonts& f, const Card& c, const bool back, const int x0, const int y0,
              const int w, const int h) {
  const int margin = 40;
  const int x = x0 + margin;
  const int width = w - 2 * margin;
  const int bottom = y0 + h;
  int y = y0 + 90;

  textIf(r, back, f.mid, x, y, c.ph);
  y += r.getLineHeight(f.mid);

  const int bigH = r.getLineHeight(f.big);
  for (const auto& line : wrapTibetan(r, f.big, c.bo, width)) {
    r.drawText(f.big, x, y, line.c_str());
    y += bigH;
  }

  const int midH = r.getLineHeight(f.mid);
  for (const auto& line : r.wrappedText(f.mid, c.en.c_str(), width, 3)) {
    textIf(r, back, f.mid, x, y, line);
    y += midH;
  }

  y += midH;
  const int bullet = r.getTextWidth(f.mid, "·") + BULLET_GAP;
  for (const auto& part : c.entries) {
    if (y + midH > bottom) break;
    r.drawText(f.mid, x, y, "·");
    r.drawText(f.mid, x + bullet, y, part.bo.c_str());
    const int gx = x + bullet + r.getTextWidth(f.mid, part.bo.c_str()) + GLOSS_GAP;
    textIf(r, back, f.mid, gx, y, part.en);
    y += midH;
  }
}

// Layout C: the root large on the left with its gloss below; the words built on it on the right,
// each with its phonetic above and its meaning below.
void drawRoot(GfxRenderer& r, const CardFonts& f, const Card& c, const bool back, const int x0, const int y0,
              const int w, const int h) {
  const int left = x0 + 34;
  const int leftW = 170;
  const int right = left + leftW + 30;
  const int rightW = x0 + w - 24 - right;
  const int bottom = y0 + h;
  const int top = y0 + 60;

  int y = top;
  const int bigH = r.getLineHeight(f.big);
  for (const auto& line : wrapTibetan(r, f.big, c.bo, leftW)) {
    r.drawText(f.big, left, y, line.c_str());
    y += bigH;
  }
  if (back && !c.en.empty()) {
    y += 12;
    for (const auto& line : r.wrappedText(f.mid, c.en.c_str(), leftW, 2)) {
      r.drawText(f.mid, left, y, line.c_str());
      y += r.getLineHeight(f.mid);
    }
  }

  const int smallH = r.getLineHeight(f.small);
  const int midH = r.getLineHeight(f.mid);
  const int entryH = smallH + midH + smallH + 14;
  y = top;
  for (const auto& e : c.entries) {
    if (y + entryH > bottom) break;
    textIf(r, back, f.small, right, y, e.ph);
    r.drawText(f.mid, right, y + smallH, e.bo.c_str());
    const auto meaning = r.wrappedText(f.small, e.en.c_str(), rightW, 1);
    if (!meaning.empty()) textIf(r, back, f.small, right, y + smallH + midH, meaning[0]);
    y += entryH;
  }
}

}  // namespace

void drawCard(GfxRenderer& renderer, const CardFonts& fonts, const Card& card, const bool back, const int x,
              const int y, const int w, const int h) {
  if (card.type == CardType::Root) {
    drawRoot(renderer, fonts, card, back, x, y, w, h);
  } else {
    drawWord(renderer, fonts, card, back, x, y, w, h);
  }
}

}  // namespace flashcards
