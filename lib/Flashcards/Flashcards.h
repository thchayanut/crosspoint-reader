#pragma once

// B3 flashcards: the deck file format and the Leitner review schedule. Pure logic, no SD or
// display access, so the host tests cover it (test/flashcards).
//
// Deck file (/.flashcards/<name>.tsv, made on the Mac by tools/flashcard_deck.py), UTF-8, TAB-separated:
//   #flashcards 1<TAB><title>
//   W<TAB>key<TAB>tibetan<TAB>phonetic<TAB>meaning[<TAB>part<TAB>gloss]...      word card (layout A)
//   R<TAB>key<TAB>root<TAB>gloss[<TAB>tibetan<TAB>phonetic<TAB>meaning]...       root syllable card (layout C)
// `key` names the card in the progress file and stays the same when the deck is rebuilt.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace flashcards {

enum class CardType : uint8_t { Word, Root };

struct Entry {  // Word card: (tibetan, gloss) parts. Root card: words built on the root.
  std::string bo, ph, en;
};

struct Card {
  CardType type = CardType::Word;
  std::string key, bo, ph, en;  // Root card: bo = root, en = its gloss, ph unused.
  std::vector<Entry> entries;   // Word: bo + en (gloss) per part. Root: bo + ph + en per word.
};

// FNV-1a of the key: the progress file stores this instead of the key itself.
constexpr uint32_t keyHash(const std::string_view key) {
  uint32_t h = 2166136261u;
  for (const char c : key) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
  return h;
}

// "#flashcards 1<TAB>title" -> title. False for any other first line.
bool parseHeader(std::string_view line, std::string& title);
// One card line. False for a malformed line (unknown type, missing fields, odd field count).
bool parseCard(std::string_view line, Card& out);
// Type and key of a card line without building the card (deck index scan).
bool peekCard(std::string_view line, CardType& type, uint32_t& hash);

// Leitner boxes 1..5. A card that is right moves up a box and comes back after INTERVAL_DAYS[box];
// a card that is wrong goes back to box 1 and comes again once in this session.
constexpr uint8_t MAX_BOX = 5;
// A wrong card (box 1) waits until the next day (Jo 2026-12-10): due the same day, it came back every time
// the deck was opened.
constexpr uint16_t INTERVAL_DAYS[MAX_BOX + 1] = {0, 1, 1, 3, 7, 14};
constexpr uint16_t NEW_PER_DAY = 20;

struct CardState {
  uint32_t hash = 0;
  uint8_t box = 0;     // 0 = never seen
  uint16_t due = 0;    // day number (days since 1970-01-01, local time)
  uint16_t intro = 0;  // day the card was first graded (counts new cards per day)
};

class Schedule {
 public:
  // Progress file text: "#progress 1" then "hash(hex)<TAB>box<TAB>due<TAB>intro" per line. Unknown or
  // broken lines are skipped, so a damaged file loses only those cards.
  void load(std::string_view text);
  std::string save() const;

  const CardState* find(uint32_t hash) const;
  // Right or wrong on `today`. Returns the new state.
  CardState grade(uint32_t hash, bool right, uint16_t today);
  // New cards first graded on `today`.
  uint16_t introducedOn(uint16_t today) const;
  // The latest day a card was first graded (0 for an empty schedule): the study day to use when the device
  // has no clock, so the schedule does not fall back to day 0.
  uint16_t lastDay() const;
  size_t size() const { return states.size(); }

 private:
  std::vector<CardState> states;  // sorted by hash
};

// The cards of one type to review on `today`, as indexes into `hashes`/`types`: due cards (lowest box
// first, then deck order), then new cards in deck order up to NEW_PER_DAY minus those already
// introduced today.
std::vector<uint16_t> buildSession(const std::vector<uint32_t>& hashes, const std::vector<CardType>& types,
                                   CardType type, const Schedule& schedule, uint16_t today);

// One more round when buildSession is empty (nothing due, today's new cards used up; Jo 2026-12-10: "played
// it through, then it would not play again"): the next NEW_PER_DAY new cards in deck order, past the daily
// limit; when every card has been seen, the NEW_PER_DAY cards due soonest (lowest box first on a tie).
std::vector<uint16_t> buildExtraSession(const std::vector<uint32_t>& hashes, const std::vector<CardType>& types,
                                        CardType type, const Schedule& schedule);

// Days since 1970-01-01 for a civil date (proleptic Gregorian).
uint16_t dayNumber(int year, int month, int day);

// Split Tibetan text after each tsheg (U+0F0B) or shad (U+0F0D): the places a Tibetan line may break.
std::vector<std::string> tibetanBreakPieces(std::string_view text);

}  // namespace flashcards
