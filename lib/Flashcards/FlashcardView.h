#pragma once

// Draws the flashcard screens (plan 003, design approved by Jo through ask-desk flashcard-r2-001…006,
// picture asks/img/r6-final.png in crosspoint-font-dev). Used by FlashcardActivity and by the Mac harness
// (cprender --card), so the harness pictures are the device's own drawing.
//
//   front: the word (or root syllable) alone, centred, as large as fits on one line.
//   back:  "12 / 659" top right · the word at the same place · double rule · phonetic · meaning · parts
//          (word card) or the words built on the root (root card).
//   row:   four symbols under the four front buttons, each action shown once, no boxes.

#include "Flashcards.h"

class GfxRenderer;

namespace flashcards {

struct CardFonts {
  int big = 0;      // the word or root: Tibetan only, one of BIG_SIZES (TissaCard_<pt>)
  int meaning = 0;  // the meaning (TissaMean_24: Tissa TH regular, Latin + Thai + Tibetan)
  int mid = 0;      // parts, root words (TissaTB_14)
  int small = 0;    // count, phonetic, labels (TissaTB_10)
};

// Main-word sizes, largest first (Jo R8-1: 64 pt cannot be built). One font file each on the card.
constexpr int BIG_SIZES[] = {56, 48, 40, 34, 28};
constexpr int BIG_SIZE_COUNT = 5;
constexpr int WORD_MAX_W = 448;  // 528 px screen minus 40 px margins

// Width of `text` as it is drawn (shaped). Use this, not getTextWidth, for Tibetan.
int textWidth(const GfxRenderer& renderer, int font, const char* text);

// Index into BIG_SIZES of the largest size expected to fit WORD_MAX_W, from the word's width at `size` pt.
// Widths scale about linearly with size; the caller checks the real width and steps down if needed.
int estimateBigSize(int widthAtSize, int size);

enum class Slot : uint8_t { None, NotYet, Back, Know, Flip };

// The whole card screen (w x h, the full panel). `count` is drawn top right on the back ("12 / 659").
void drawCardScreen(GfxRenderer& renderer, const CardFonts& fonts, const Card& card, bool back, const char* count,
                    int w, int h);

// End of a round: the deck title, then how many were right and how many still need work.
void drawSummary(GfxRenderer& renderer, const CardFonts& fonts, const char* title, unsigned known, unsigned notYet,
                 int w, int h);

// Four symbols at the four front-button positions, left to right as the buttons sit on the device.
void drawButtonRow(GfxRenderer& renderer, const Slot (&slots)[4], int w, int h);

}  // namespace flashcards
