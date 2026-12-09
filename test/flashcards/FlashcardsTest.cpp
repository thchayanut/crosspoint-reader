#include <Flashcards.h>
#include <gtest/gtest.h>

using namespace flashcards;

// Lines as tools/flashcard_deck.py writes them (real rows of the 650-word CSV).
constexpr const char* kWord = "W\tདཀར་ཆག\tདཀར་ཆག\tkarchak\tTable of contents\tདཀར་\twhite\tཆག་པ\tbroken";
constexpr const char* kPlain = "W\tཀ་བ།\tཀ་བ།\tka wa\tPillar";
constexpr const char* kRoot = "R\tR:དཀར་\tདཀར\twhite\tདཀར་ཟས།\t\tVegetarian food\tདཀར་ཆག\tkarchak\tTable of contents";

TEST(FlashcardsDeck, Header) {
  std::string title;
  EXPECT_TRUE(parseHeader("#flashcards 1\t650 คำ\n", title));
  EXPECT_EQ(title, "650 คำ");
  EXPECT_TRUE(parseHeader("\xEF\xBB\xBF#flashcards 1\tBOM\r\n", title));
  EXPECT_EQ(title, "BOM");
  EXPECT_FALSE(parseHeader("#flashcards 2\tx", title));
  EXPECT_FALSE(parseHeader("id,page,letter", title));
}

TEST(FlashcardsDeck, WordCard) {
  Card c;
  ASSERT_TRUE(parseCard(kWord, c));
  EXPECT_EQ(c.type, CardType::Word);
  EXPECT_EQ(c.key, "དཀར་ཆག");
  EXPECT_EQ(c.ph, "karchak");
  EXPECT_EQ(c.en, "Table of contents");
  ASSERT_EQ(c.entries.size(), 2u);
  EXPECT_EQ(c.entries[1].bo, "ཆག་པ");
  EXPECT_EQ(c.entries[1].en, "broken");
  ASSERT_TRUE(parseCard(kPlain, c));
  EXPECT_TRUE(c.entries.empty());
}

TEST(FlashcardsDeck, RootCardKeepsAnEmptyPhonetic) {
  Card c;
  ASSERT_TRUE(parseCard(std::string(kRoot) + "\r\n", c));
  EXPECT_EQ(c.type, CardType::Root);
  EXPECT_EQ(c.bo, "དཀར");
  EXPECT_EQ(c.en, "white");
  ASSERT_EQ(c.entries.size(), 2u);
  EXPECT_EQ(c.entries[0].ph, "");
  EXPECT_EQ(c.entries[0].en, "Vegetarian food");
  EXPECT_EQ(c.entries[1].ph, "karchak");
}

TEST(FlashcardsDeck, MalformedLinesAreRefused) {
  Card c;
  EXPECT_FALSE(parseCard("W\tkey\tbo\tph", c));                   // no meaning
  EXPECT_FALSE(parseCard("W\tkey\tbo\tph\ten\tpart", c));         // part without gloss
  EXPECT_FALSE(parseCard("R\tR:x\tx\tgloss\tbo\tph", c));         // word without meaning
  EXPECT_FALSE(parseCard("X\tkey\tbo\tph\ten", c));               // unknown type
  EXPECT_FALSE(parseCard("W\t\tbo\tph\ten", c));                  // empty key
  CardType t;
  uint32_t h;
  EXPECT_TRUE(peekCard(kRoot, t, h));
  EXPECT_EQ(t, CardType::Root);
  EXPECT_EQ(h, keyHash("R:དཀར་"));
  EXPECT_FALSE(peekCard("#comment", t, h));
}

TEST(FlashcardsSchedule, LeitnerSteps) {
  Schedule s;
  const uint32_t h = keyHash("ཀ་བ།");
  const uint16_t day = 20427;
  auto st = s.grade(h, true, day);  // new and known at once: box 2, tomorrow
  EXPECT_EQ(st.box, 2);
  EXPECT_EQ(st.due, day + 1);
  st = s.grade(h, true, day + 1);
  EXPECT_EQ(st.box, 3);
  EXPECT_EQ(st.due, day + 1 + 3);
  st = s.grade(h, false, day + 4);  // wrong: back to box 1, due the same day
  EXPECT_EQ(st.box, 1);
  EXPECT_EQ(st.due, day + 4);
  for (int i = 0; i < 10; ++i) st = s.grade(h, true, day + 10);
  EXPECT_EQ(st.box, MAX_BOX);
  EXPECT_EQ(st.due, day + 10 + 14);
  EXPECT_EQ(st.intro, day);  // the first grade stays the introduction day
}

TEST(FlashcardsSchedule, SaveLoadRoundTripAndDamagedLines) {
  Schedule s;
  s.grade(keyHash("a"), true, 100);
  s.grade(keyHash("b"), false, 101);
  const std::string text = s.save();
  Schedule t;
  t.load(text + "garbage\nffffffff\t9\t1\t1\n0000000a\t2\t5\n");  // bad box, missing field
  ASSERT_EQ(t.size(), 2u);
  EXPECT_EQ(t.save(), text);
  EXPECT_EQ(t.find(keyHash("b"))->box, 1);
  Schedule u;
  u.load("#progress 9\n" + text.substr(text.find('\n') + 1));  // unknown version: start fresh
  EXPECT_EQ(u.size(), 0u);
}

TEST(FlashcardsSession, DueFirstByBoxThenNewUpToTheDailyLimit) {
  std::vector<uint32_t> hashes;
  std::vector<CardType> types;
  for (int i = 0; i < 30; ++i) {
    hashes.push_back(keyHash("w" + std::to_string(i)));
    types.push_back(CardType::Word);
  }
  hashes.push_back(keyHash("R:root"));
  types.push_back(CardType::Root);
  Schedule s;
  const uint16_t day = 500;
  s.grade(hashes[3], true, day - 3);   // box 2, due day-2: due
  s.grade(hashes[3], true, day - 2);   // box 3, due day+1: not due
  s.grade(hashes[5], true, day - 1);   // box 2, due day: due
  s.grade(hashes[7], false, day - 1);  // box 1, due day-1: due, comes first
  const auto session = buildSession(hashes, types, CardType::Word, s, day);
  ASSERT_GE(session.size(), 2u);
  EXPECT_EQ(session[0], 7);
  EXPECT_EQ(session[1], 5);
  // 2 due + 20 new (none introduced today); card 3 is not due.
  EXPECT_EQ(session.size(), 22u);
  EXPECT_EQ(std::count(session.begin(), session.end(), 3), 0);
  EXPECT_EQ(std::count(session.begin(), session.end(), 30), 0);  // root card is another session
  // 15 cards introduced today leave room for 5 new ones.
  for (int i = 10; i < 25; ++i) s.grade(hashes[i], true, day);
  const auto later = buildSession(hashes, types, CardType::Word, s, day);
  EXPECT_EQ(later.size(), 2u + 5u);
  const auto roots = buildSession(hashes, types, CardType::Root, s, day);
  EXPECT_EQ(roots, std::vector<uint16_t>{30});
}

TEST(FlashcardsSession, ExtraRoundAfterTheDailyLimitThenSoonestDue) {
  const uint16_t day = 20000;
  std::vector<uint32_t> hashes;
  std::vector<CardType> types;
  for (uint32_t i = 0; i < 30; ++i) {
    hashes.push_back(1000 + i);
    types.push_back(CardType::Word);
  }
  hashes.push_back(5000);
  types.push_back(CardType::Root);
  Schedule s;
  auto first = buildSession(hashes, types, CardType::Word, s, day);
  ASSERT_EQ(first.size(), NEW_PER_DAY);
  for (const auto i : first) s.grade(hashes[i], true, day);
  EXPECT_TRUE(buildSession(hashes, types, CardType::Word, s, day).empty());
  // Past the daily limit: the 10 cards not seen yet.
  const auto extra = buildExtraSession(hashes, types, CardType::Word, s);
  ASSERT_EQ(extra.size(), 10u);
  EXPECT_EQ(extra.front(), 20);
  for (const auto i : extra) s.grade(hashes[i], true, day);
  // All seen: soonest due first. Card 3 is in box 4 (due later); card 7 wrong today (due today).
  s.grade(hashes[3], true, day);
  s.grade(hashes[3], true, day);
  s.grade(hashes[7], false, day);
  const auto ahead = buildExtraSession(hashes, types, CardType::Word, s);
  ASSERT_EQ(ahead.size(), NEW_PER_DAY);
  EXPECT_EQ(ahead.front(), 7);
  EXPECT_EQ(std::count(ahead.begin(), ahead.end(), 3), 0);
  EXPECT_EQ(std::count(ahead.begin(), ahead.end(), 30), 0);  // never the other type
}

TEST(FlashcardsSchedule, LastDayIsTheLatestIntro) {
  Schedule s;
  EXPECT_EQ(s.lastDay(), 0);
  s.grade(1, true, 0);
  s.grade(2, true, 20793);
  s.grade(3, false, 20500);
  EXPECT_EQ(s.lastDay(), 20793);
}

TEST(FlashcardsDates, DayNumber) {
  EXPECT_EQ(dayNumber(1970, 1, 1), 0);
  EXPECT_EQ(dayNumber(2026, 12, 5), 20792);
  EXPECT_EQ(dayNumber(2024, 3, 1) - dayNumber(2024, 2, 28), 2);  // leap year
}

TEST(FlashcardsText, TibetanBreaksAfterTshegAndShad) {
  const auto p = tibetanBreakPieces("འཁྱགས་པའི་དུས་རབས།");
  ASSERT_EQ(p.size(), 4u);
  EXPECT_EQ(p[0], "འཁྱགས་");
  EXPECT_EQ(p[3], "རབས།");
  EXPECT_EQ(tibetanBreakPieces("ཀ").size(), 1u);
  EXPECT_EQ(tibetanBreakPieces("Table of contents").size(), 1u);
}
