#pragma once

// B3 flashcards (D-008), redesigned by plan 003 (Jo via ask-desk flashcard-r2-001…006, 2026-12-09).
// Decks are /.flashcards/*.tsv (tools/flashcard_deck.py); progress is /.flashcards/<deck>.progress.
// Fonts come from /.flashcards/fonts/ and are loaded only while this screen is open: TissaMean_24,
// TissaTB_14, TissaTB_10, and ONE of TissaCard_{56,48,40,34,28}: the largest that fits the card's word.
//
// Screens: deck list -> card front -> card back -> next card ... -> summary.
// List: Up/Down (or Left/Right) + Confirm, Back = home (the device's own button roles).
// Cards use the front buttons by position, whatever the remap setting: 1 = not yet (back), 2 = deck list,
// 3 and 4 = flip (front) / know (back). Side buttons: next = flip / know, previous = flip / not yet.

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
  uint16_t today = 0;       // 0 = no trusted clock
  uint16_t sessionDay = 0;  // day of the open deck: today, or the deck's last study day without a clock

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
  std::vector<uint16_t> repeated;  // cards already put back once in this round
  flashcards::Card card;
  bool cardLoaded = false;

  bool useBigSize(int index);
  void fitBigFont();

  SdCardFont* fonts[3] = {nullptr, nullptr, nullptr};  // meaning, mid, small
  SdCardFont* bigFont = nullptr;
  int bigIndex = -1;                                    // into flashcards::BIG_SIZES
  uint8_t cardsSinceClean = 0;                          // full clean every 10 cards (R7-3)
  bool cleanNext = false;
  flashcards::CardFonts fontIds;
};
