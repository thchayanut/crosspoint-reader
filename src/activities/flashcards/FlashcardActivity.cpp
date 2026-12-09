#include "FlashcardActivity.h"

#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <SdCardFont.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {

constexpr const char* DIR = "/.flashcards";
constexpr const char* FONT_DIR = "/.flashcards/fonts";
constexpr const char* FONT_NAMES[3] = {"TissaMean_24", "TissaTB_14", "TissaTB_10"};
constexpr uint8_t FONT_SIZES[3] = {24, 14, 10};
constexpr int BIG_START = 2;  // 40 pt until the first card is measured
// Private ids, far from the generated hashes in fontIds.h and the SD font system's ids.
constexpr int FONT_ID_BASE = 0x0F1A5C00;
constexpr size_t MIN_FREE_BLOCK = 48 * 1024;  // same guard as SdCardFontSystem's size variants
constexpr size_t MAX_LINE = 1024;              // longest line of the 650-word deck: 289 bytes
constexpr size_t AGAIN_GAP = 5;                // a card answered wrong comes back 5 cards later, once

// Line-by-line reader over a HalFile with the byte offset of each line.
class LineReader {
 public:
  explicit LineReader(HalFile& f) : file(f) {}
  // False at end of file. An overlong line is returned truncated (and then fails to parse).
  bool next(std::string& line, uint32_t& offset) {
    line.clear();
    offset = pos;
    bool any = false;
    while (true) {
      if (head == tail) {
        const int n = file.read(buf, sizeof(buf));
        if (n <= 0) return any;
        head = 0;
        tail = static_cast<size_t>(n);
      }
      const char c = buf[head++];
      ++pos;
      any = true;
      if (c == '\n') return true;
      if (line.size() < MAX_LINE) line += c;
    }
  }

 private:
  HalFile& file;
  char buf[512];
  size_t head = 0;
  size_t tail = 0;
  uint32_t pos = 0;
};

uint16_t todayNumber() {
  struct tm local = {};
  if (!halClock.localTime(local) || local.tm_year < 120) return 0;
  return flashcards::dayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

// Without a clock (today 0) a deck keeps its last study day. Day 0 made every card known once due "tomorrow"
// forever and used up the daily new cards for good (Jo 2026-12-10: the word deck would not play again).
uint16_t studyDay(const uint16_t today, const flashcards::Schedule& s) { return today ? today : s.lastDay(); }

std::string deckPath(const std::string& file) { return std::string(DIR) + "/" + file + ".tsv"; }
std::string progressPath(const std::string& file) { return std::string(DIR) + "/" + file + ".progress"; }

}  // namespace

void FlashcardActivity::onEnter() {
  Activity::onEnter();
  today = todayNumber();
  bool fontsOk;
  {
    RenderLock lock;
    fontsOk = loadFonts();
  }
  if (!fontsOk) {
    screen = Screen::Message;
    message = "Flashcards: fonts missing in /.flashcards/fonts (TissaCard_56/48/40/34/28, TissaMean_24, TissaTB_14, "
              "TissaTB_10)";
  } else {
    scanDecks();
    if (decks.empty()) {
      screen = Screen::Message;
      message = "Flashcards: no deck in /.flashcards (*.tsv from tools/flashcard_deck.py)";
    } else {
      screen = Screen::List;
    }
  }
  requestUpdate();
}

void FlashcardActivity::onExit() {
  if (screen == Screen::Front || screen == Screen::Back) saveSchedule();
  // ActivityManager::exitActivity calls onExit with the render lock already held, and the lock is
  // not recursive: taking it again here hung the device for good (Jo 2026-12-06, Back from the list).
  unloadFonts();
  Activity::onExit();
}

bool FlashcardActivity::loadFonts() {
  for (int i = 0; i < 3; ++i) {
    const size_t largest = HalMemory::getInternalHeap().largestBlockBytes;
    if (largest < MIN_FREE_BLOCK) {
      LOG_ERR("FLASH", "Low heap before font %s: %u", FONT_NAMES[i], static_cast<unsigned>(largest));
      unloadFonts();
      return false;
    }
    char path[96];
    snprintf(path, sizeof(path), "%s/%s.cpfont", FONT_DIR, FONT_NAMES[i]);
    auto* font = new (std::nothrow) SdCardFont();
    if (!font || !font->load(path)) {
      LOG_ERR("FLASH", "Cannot load %s", path);
      delete font;
      unloadFonts();
      return false;
    }
    const int id = FONT_ID_BASE + 1 + i;
    renderer.registerSdCardFont(id, font);
    renderer.insertFont(id, EpdFontFamily(FONT_SIZES[i], font->getEpdFont(0), font->getEpdFont(1),
                                          font->getEpdFont(2), font->getEpdFont(3)));
    fonts[i] = font;
  }
  fontIds = flashcards::CardFonts{FONT_ID_BASE, FONT_ID_BASE + 1, FONT_ID_BASE + 2, FONT_ID_BASE + 3};
  if (!useBigSize(BIG_START)) {
    unloadFonts();
    return false;
  }
  return true;
}

// Swap the one big font to BIG_SIZES[index]. Only one big font is in memory at a time. On failure the
// previous size stays (or none, the first time).
bool FlashcardActivity::useBigSize(const int index) {
  if (index == bigIndex) return true;
  if (index < 0 || index >= flashcards::BIG_SIZE_COUNT) return false;
  const int previous = bigIndex;
  if (bigFont) {
    renderer.removeFont(FONT_ID_BASE);
    delete bigFont;
    bigFont = nullptr;
    bigIndex = -1;
  }
  const size_t largest = HalMemory::getInternalHeap().largestBlockBytes;
  char path[96];
  snprintf(path, sizeof(path), "%s/TissaCard_%d.cpfont", FONT_DIR, flashcards::BIG_SIZES[index]);
  auto* font = largest >= MIN_FREE_BLOCK ? new (std::nothrow) SdCardFont() : nullptr;
  if (!font || !font->load(path)) {
    LOG_ERR("FLASH", "Cannot load %s (largest block %u)", path, static_cast<unsigned>(largest));
    delete font;
    return previous >= 0 && previous != index && useBigSize(previous);
  }
  const auto size = static_cast<uint8_t>(flashcards::BIG_SIZES[index]);
  renderer.registerSdCardFont(FONT_ID_BASE, font);
  renderer.insertFont(FONT_ID_BASE, EpdFontFamily(size, font->getEpdFont(0), font->getEpdFont(1),
                                                  font->getEpdFont(2), font->getEpdFont(3)));
  bigFont = font;
  bigIndex = index;
  LOG_INF("FLASH", "Big font %u pt, largest block now %u", size,
          static_cast<unsigned>(HalMemory::getInternalHeap().largestBlockBytes));
  return true;
}

// The largest size whose shaped width fits WORD_MAX_W (R4-2, R8-1): estimate from the loaded size, then step
// down while it is still too wide. The smallest size is used even when it does not fit.
void FlashcardActivity::fitBigFont() {
  if (!cardLoaded || bigIndex < 0) return;
  const char* word = card.bo.c_str();
  auto width = [&]() {
    renderer.ensureSdCardFontReady(FONT_ID_BASE, word);
    return flashcards::textWidth(renderer, FONT_ID_BASE, word);
  };
  int index = flashcards::estimateBigSize(width(), flashcards::BIG_SIZES[bigIndex]);
  useBigSize(index);
  while (bigIndex < flashcards::BIG_SIZE_COUNT - 1 && width() > flashcards::WORD_MAX_W) {
    if (!useBigSize(bigIndex + 1)) break;
  }
}

void FlashcardActivity::unloadFonts() {
  for (int i = 0; i < 3; ++i) {
    if (!fonts[i]) continue;
    renderer.removeFont(FONT_ID_BASE + 1 + i);
    delete fonts[i];
    fonts[i] = nullptr;
  }
  if (bigFont) {
    renderer.removeFont(FONT_ID_BASE);
    delete bigFont;
    bigFont = nullptr;
  }
  bigIndex = -1;
}

bool FlashcardActivity::scanDeck(const std::string& file, std::string& title, std::vector<CardRef>& out) const {
  HalFile f;
  if (!Storage.openFileForRead("FLASH", deckPath(file), f)) return false;
  LineReader reader(f);
  std::string line;
  uint32_t offset = 0;
  if (!reader.next(line, offset) || !flashcards::parseHeader(line, title)) {
    LOG_ERR("FLASH", "Not a deck: %s", file.c_str());
    return false;
  }
  if (title.empty()) title = file;
  out.clear();
  while (reader.next(line, offset)) {
    flashcards::CardType type;
    uint32_t hash;
    if (!flashcards::peekCard(line, type, hash)) continue;  // comments, blank or broken lines
    if (out.size() >= 0xFFFF) break;
    out.push_back({offset, hash, type});
  }
  return true;
}

void FlashcardActivity::loadSchedule(const std::string& file, flashcards::Schedule& s) const {
  std::string text;
  if (Storage.readFileToString("FLASH", progressPath(file), 256 * 1024, text)) {
    s.load(text);
  } else {
    s.load("");
  }
}

bool FlashcardActivity::saveSchedule() {
  if (openRow >= decks.size()) return false;
  const std::string text = schedule.save();
  const bool ok = Storage.writeFile(progressPath(decks[openRow].file).c_str(), String(text.c_str()));
  if (!ok) LOG_ERR("FLASH", "Cannot save progress for %s", decks[openRow].file.c_str());
  return ok;
}

void FlashcardActivity::scanDecks() {
  decks.clear();
  Storage.ensureDirectoryExists(DIR);
  auto dir = Storage.open(DIR);
  if (!dir || !dir.isDirectory()) return;
  std::vector<std::string> files;
  dir.rewindDirectory();
  char name[128];
  for (auto e = dir.openNextFile(); e; e = dir.openNextFile()) {
    e.getName(name, sizeof(name));
    const size_t len = strlen(name);
    if (e.isDirectory() || !strncmp(name, "._", 2) || len < 5 || strcmp(name + len - 4, ".tsv") != 0) continue;
    files.emplace_back(name, len - 4);
  }
  std::sort(files.begin(), files.end());

  std::vector<CardRef> scan;
  for (const auto& file : files) {
    std::string title;
    if (!scanDeck(file, title, scan)) continue;
    flashcards::Schedule s;
    loadSchedule(file, s);
    std::vector<uint32_t> hashes;
    std::vector<flashcards::CardType> types;
    hashes.reserve(scan.size());
    types.reserve(scan.size());
    for (const auto& r : scan) {
      hashes.push_back(r.hash);
      types.push_back(r.type);
    }
    for (const auto type : {flashcards::CardType::Word, flashcards::CardType::Root}) {
      DeckEntry d{file, title, type};
      for (const auto t : types) d.total += t == type;
      if (d.total == 0) continue;
      for (const auto i : flashcards::buildSession(hashes, types, type, s, studyDay(today, s))) {
        if (s.find(hashes[i])) {
          ++d.due;
        } else {
          ++d.fresh;
        }
      }
      decks.push_back(std::move(d));
    }
  }
  if (selected >= decks.size()) selected = 0;
}

void FlashcardActivity::openDeck(const size_t row) {
  openRow = row;
  std::string title;
  if (!scanDeck(decks[row].file, title, refs)) {
    screen = Screen::Message;
    message = "Flashcards: cannot read " + decks[row].file;
    return;
  }
  loadSchedule(decks[row].file, schedule);
  std::vector<uint32_t> hashes;
  std::vector<flashcards::CardType> types;
  hashes.reserve(refs.size());
  types.reserve(refs.size());
  for (const auto& r : refs) {
    hashes.push_back(r.hash);
    types.push_back(r.type);
  }
  sessionDay = studyDay(today, schedule);
  queue = flashcards::buildSession(hashes, types, decks[row].type, schedule, sessionDay);
  if (queue.empty()) queue = flashcards::buildExtraSession(hashes, types, decks[row].type, schedule);
  position = 0;
  reviewed = 0;
  again = 0;
  repeated.clear();
  cleanNext = true;  // from the list: a full clean before the first card
  cardsSinceClean = 0;
  if (queue.empty()) {
    screen = Screen::Done;
    return;
  }
  screen = loadCurrentCard() ? Screen::Front : Screen::Message;
  fitBigFont();
}

bool FlashcardActivity::loadCurrentCard() {
  cardLoaded = false;
  if (position >= queue.size()) return false;
  HalFile f;
  if (!Storage.openFileForRead("FLASH", deckPath(decks[openRow].file), f) || !f.seek(refs[queue[position]].offset)) {
    message = "Flashcards: cannot read card";
    return false;
  }
  LineReader reader(f);
  std::string line;
  uint32_t offset;
  if (!reader.next(line, offset) || !flashcards::parseCard(line, card)) {
    message = "Flashcards: broken card line";
    return false;
  }
  cardLoaded = true;
  return true;
}

void FlashcardActivity::grade(const bool right) {
  const uint16_t index = queue[position];
  schedule.grade(refs[index].hash, right, sessionDay);
  ++reviewed;
  if (!right) ++again;
  // A wrong card comes back once in the round (Jo 2026-12-10: with ✕ on a few cards the round never ended);
  // wrong again, it waits for the next day like any box-1 card.
  if (!right && std::find(repeated.begin(), repeated.end(), index) == repeated.end()) {
    repeated.push_back(index);
    const size_t at = std::min(queue.size(), position + 1 + AGAIN_GAP);
    queue.insert(queue.begin() + static_cast<long>(at), index);
  }
  saveSchedule();  // every answer: the device may sleep at any time
  ++position;
  if (position >= queue.size()) {
    screen = Screen::Done;
    return;
  }
  if (++cardsSinceClean >= 10) {
    cardsSinceClean = 0;
    cleanNext = true;
  }
  screen = loadCurrentCard() ? Screen::Front : Screen::Message;
  fitBigFont();
}

void FlashcardActivity::loop() {
  using B = MappedInputManager::Button;
  // render() reads the state below on the render task: change it under the render lock.
  RenderLock lock(*this);
  // Side buttons (plan 002, Jo 2026-12-09): the same logical page buttons as the reader, so they follow the
  // side-button layout setting. Released, not pressed: one press must not flip the card and grade it too.
  const bool sideNext = mappedInput.wasReleased(B::PageForward);
  const bool sidePrev = mappedInput.wasReleased(B::PageBack);
  switch (screen) {
    case Screen::Message:
      if (mappedInput.wasReleased(B::Back) || mappedInput.wasReleased(B::Confirm)) finish();
      return;
    case Screen::List: {
      if (mappedInput.wasReleased(B::Back)) {
        finish();
        return;
      }
      const bool down = mappedInput.wasPressed(B::Down) || mappedInput.wasPressed(B::Right);
      const bool up = mappedInput.wasPressed(B::Up) || mappedInput.wasPressed(B::Left);
      if (down || up) {
        selected = (selected + (down ? 1 : decks.size() - 1)) % decks.size();
        requestUpdate();
      } else if (mappedInput.wasReleased(B::Confirm)) {
        openDeck(selected);
        requestUpdate();
      }
      return;
    }
    // Cards: front buttons by position (plan 003), not by the remap setting.
    case Screen::Front:
      if (mappedInput.wasFrontSlotReleased(1)) {
        scanDecks();
        screen = Screen::List;
        requestUpdate();
      } else if (mappedInput.wasFrontSlotReleased(2) || mappedInput.wasFrontSlotReleased(3) || sideNext || sidePrev) {
        screen = Screen::Back;
        requestUpdate();
      }
      return;
    case Screen::Back:
      if (mappedInput.wasFrontSlotReleased(1)) {
        scanDecks();
        screen = Screen::List;
        requestUpdate();
      } else if (mappedInput.wasFrontSlotReleased(0) || sidePrev) {
        grade(false);
        requestUpdate();
      } else if (mappedInput.wasFrontSlotReleased(2) || mappedInput.wasFrontSlotReleased(3) || sideNext) {
        grade(true);
        requestUpdate();
      }
      return;
    case Screen::Done:
      if (mappedInput.wasFrontSlotReleased(0) || mappedInput.wasFrontSlotReleased(1) ||
          mappedInput.wasFrontSlotReleased(2) || mappedInput.wasFrontSlotReleased(3) || sideNext || sidePrev) {
        scanDecks();
        screen = Screen::List;
        requestUpdate();
      }
      return;
  }
}

void FlashcardActivity::drawFooter(const char* back, const char* confirm, const char* left, const char* right) {
  const auto labels = mappedInput.mapLabels(back, confirm, left, right);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void FlashcardActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int bodyH = h - metrics.buttonHintsHeight;

  if (screen == Screen::Message) {
    UITheme::drawCenteredWrappedText(renderer, Rect{20, 0, w - 40, bodyH}, UI_10_FONT_ID, message.c_str(), 8);
    drawFooter(tr(STR_BACK), "", "", "");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }

  const int mid = fontIds.mid;
  const int small = fontIds.small;
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  for (int pass = 0; pass < 2; ++pass) {
    if (pass == 1) {
      scope.endScanAndPrewarm();
      renderer.clearScreen();
    }
    if (screen == Screen::List) {
      renderer.drawText(mid, 24, 24, "Flashcards");
      const int rowH = renderer.getLineHeight(mid) + renderer.getLineHeight(small) + 16;
      int y = 24 + renderer.getLineHeight(mid) + 20;
      for (size_t i = 0; i < decks.size() && y + rowH < bodyH; ++i) {
        const auto& d = decks[i];
        if (i == selected) renderer.fillRect(12, y - 6, w - 24, rowH - 4, true);
        const bool ink = i != selected;
        const std::string name = d.title + (d.type == flashcards::CardType::Root ? " · พยางค์" : " · คำ");
        renderer.drawText(mid, 24, y, name.c_str(), ink);
        char counts[80];
        snprintf(counts, sizeof(counts), "ถึงกำหนด %u · ใหม่ %u · ทั้งหมด %u", d.due, d.fresh, d.total);
        renderer.drawText(small, 24, y + renderer.getLineHeight(mid), counts, ink);
        y += rowH;
      }
      if (today == 0) renderer.drawText(small, 24, bodyH - renderer.getLineHeight(small) - 8, "! no clock: set time");
    } else if (screen == Screen::Done) {
      flashcards::drawSummary(renderer, fontIds, decks[openRow].title.c_str(), reviewed - again, again, w, h);
    } else if (cardLoaded) {
      char count[24];
      snprintf(count, sizeof(count), "%u / %u", static_cast<unsigned>(position + 1),
               static_cast<unsigned>(queue.size()));
      flashcards::drawCardScreen(renderer, fontIds, card, screen == Screen::Back, count, w, h);
    }
  }

  using flashcards::Slot;
  if (screen == Screen::List) {
    drawFooter(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  } else if (screen == Screen::Front) {
    const Slot row[4] = {Slot::None, Slot::Back, Slot::None, Slot::Flip};
    flashcards::drawButtonRow(renderer, row, w, h);
  } else if (screen == Screen::Back) {
    const Slot row[4] = {Slot::NotYet, Slot::Back, Slot::None, Slot::Know};
    flashcards::drawButtonRow(renderer, row, w, h);
  }
  // Cards: fast refresh (unchanged pixels stay put, so the word does not flash on a flip), with a full clean
  // before the first card and every 10 cards after it (R7-3).
  auto mode = HalDisplay::FAST_REFRESH;
  if (screen == Screen::List || screen == Screen::Done || cleanNext) mode = HalDisplay::HALF_REFRESH;
  if (screen == Screen::Front) cleanNext = false;
  renderer.displayBuffer(mode);
}
