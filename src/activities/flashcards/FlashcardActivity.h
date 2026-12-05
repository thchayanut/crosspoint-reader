#pragma once

// B3 flashcards (D-008). Decks are /.flashcards/*.tsv (tools/flashcard_deck.py); progress is
// /.flashcards/<deck>.progress (flashcards::Schedule). Fonts come from /.flashcards/fonts/ and are loaded only
// while this screen is open: TissaCard_40 (the big word) and TissaTB_14 / TissaTB_10.
//
// Screens: deck list -> card front -> card back -> next card ... -> done.
// Buttons: list Up/Down (or Left/Right) + Confirm, Back = home. Front: Confirm turns the card.
// Back: Left = again (box 1, comes back in this session), Right or Confirm = known. Back = deck list.

#include <Flashcards.h>
#include <FlashcardView.h>

#include <string>
#include <vector>

#include "activities/Activity.h"

class SdCardFont;

class FlashcardActivity final : public Activity {
 public:
  explicit FlashcardActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Flashcards", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Screen : uint8_t { Message, List, Front, Back, Done };

  struct DeckEntry {  // one row of the list: the word cards or the root cards of one deck file
    std::string file;  // name without ".tsv"
    std::string title;
    flashcards::CardType type;
    uint16_t due = 0;
    uint16_t fresh = 0;
    uint16_t total = 0;
  };

  struct CardRef {
    uint32_t offset;
    uint32_t hash;
    flashcards::CardType type;
  };

  bool loadFonts();
  void unloadFonts();
  void scanDecks();
  bool scanDeck(const std::string& file, std::string& title, std::vector<CardRef>& refs) const;
  void loadSchedule(const std::string& file, flashcards::Schedule& schedule) const;
  bool saveSchedule();
  void openDeck(size_t row);
  bool loadCurrentCard();
  void grade(bool right);
  void drawFooter(const char* back, const char* confirm, const char* left, const char* right);

  Screen screen = Screen::Message;
  std::string message;
  uint16_t today = 0;  // 0 = no trusted clock: every graded card counts as due again

  std::vector<DeckEntry> decks;
  size_t selected = 0;

  // The open deck.
  size_t openRow = 0;
  std::vector<CardRef> refs;
  flashcards::Schedule schedule;
  std::vector<uint16_t> queue;  // indexes into refs
  size_t position = 0;
  uint16_t reviewed = 0;
  uint16_t again = 0;
  flashcards::Card card;
  bool cardLoaded = false;

  SdCardFont* fonts[3] = {nullptr, nullptr, nullptr};
  flashcards::CardFonts fontIds;
};
