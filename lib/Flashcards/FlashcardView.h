#pragma once

// Draws one flashcard (B3, D-008): layout A for a word card, layout C for a root syllable card.
// The back is the front with the answers filled into space the front leaves empty: nothing that is on
// the front moves when the card turns. Used by FlashcardActivity and by the Mac harness (cprender --card).

#include "Flashcards.h"

class GfxRenderer;

namespace flashcards {

struct CardFonts {
  int big = 0;    // the word or root: large, Tibetan only (TissaCard_40)
  int mid = 0;    // Tibetan + Latin + Thai at reading size (TissaTB_14)
  int small = 0;  // phonetic, glosses (TissaTB_10)
};

// Draw `card` into the box x, y, w, h. Draw twice inside a font prewarm scope, as the reader does.
void drawCard(GfxRenderer& renderer, const CardFonts& fonts, const Card& card, bool back, int x, int y, int w, int h);

}  // namespace flashcards
