#include "Flashcards.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace flashcards {
namespace {

// Split on TAB. Returns the number of fields written to `out` (at most `max`), or max+1 if there are more.
size_t splitTabs(std::string_view line, std::string_view* out, const size_t max) {
  size_t n = 0;
  size_t start = 0;
  while (true) {
    const size_t tab = line.find('\t', start);
    const std::string_view field = line.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start);
    if (n == max) return max + 1;
    out[n++] = field;
    if (tab == std::string_view::npos) return n;
    start = tab + 1;
  }
}

std::string_view trimEol(std::string_view line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.remove_suffix(1);
  return line;
}

// Longest line: a root card with 8 words of 3 fields.
constexpr size_t MAX_FIELDS = 4 + 3 * 8;

}  // namespace

bool parseHeader(std::string_view line, std::string& title) {
  line = trimEol(line);
  if (line.size() >= 3 && static_cast<uint8_t>(line[0]) == 0xEF && static_cast<uint8_t>(line[1]) == 0xBB &&
      static_cast<uint8_t>(line[2]) == 0xBF) {
    line.remove_prefix(3);  // UTF-8 BOM
  }
  constexpr std::string_view MAGIC = "#flashcards 1";
  if (line.substr(0, MAGIC.size()) != MAGIC) return false;
  line.remove_prefix(MAGIC.size());
  if (!line.empty() && line[0] != '\t') return false;
  title = line.empty() ? std::string() : std::string(line.substr(1));
  return true;
}

bool peekCard(std::string_view line, CardType& type, uint32_t& hash) {
  line = trimEol(line);
  if (line.size() < 3 || line[1] != '\t' || (line[0] != 'W' && line[0] != 'R')) return false;
  type = line[0] == 'W' ? CardType::Word : CardType::Root;
  const size_t end = line.find('\t', 2);
  if (end == std::string_view::npos || end == 2) return false;
  hash = keyHash(line.substr(2, end - 2));
  return true;
}

bool parseCard(std::string_view line, Card& out) {
  line = trimEol(line);
  std::string_view f[MAX_FIELDS];
  const size_t n = splitTabs(line, f, MAX_FIELDS);
  if (n > MAX_FIELDS || n < 4 || f[0].size() != 1 || f[1].empty() || f[2].empty()) return false;
  out = Card{};
  out.key = std::string(f[1]);
  out.bo = std::string(f[2]);
  if (f[0] == "W") {
    if (n < 5 || (n - 5) % 2) return false;
    out.type = CardType::Word;
    out.ph = std::string(f[3]);
    out.en = std::string(f[4]);
    for (size_t i = 5; i < n; i += 2) out.entries.push_back({std::string(f[i]), "", std::string(f[i + 1])});
    return true;
  }
  if (f[0] == "R") {
    if ((n - 4) % 3) return false;
    out.type = CardType::Root;
    out.en = std::string(f[3]);
    for (size_t i = 4; i < n; i += 3) {
      out.entries.push_back({std::string(f[i]), std::string(f[i + 1]), std::string(f[i + 2])});
    }
    return true;
  }
  return false;
}

void Schedule::load(std::string_view text) {
  states.clear();
  size_t pos = 0;
  bool first = true;
  while (pos < text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string_view::npos) eol = text.size();
    const std::string_view line = trimEol(text.substr(pos, eol - pos));
    pos = eol + 1;
    if (first) {
      first = false;
      if (line != "#progress 1") return;  // unknown format: start fresh rather than misread it
      continue;
    }
    // hash box due intro
    char buf[48];
    if (line.empty() || line.size() >= sizeof(buf)) continue;
    std::copy(line.begin(), line.end(), buf);
    buf[line.size()] = '\0';
    char* p = buf;
    char* end = nullptr;
    const unsigned long hash = std::strtoul(p, &end, 16);
    if (end == p || *end != '\t') continue;
    p = end + 1;
    const unsigned long box = std::strtoul(p, &end, 10);
    if (end == p || *end != '\t' || box < 1 || box > MAX_BOX) continue;
    p = end + 1;
    const unsigned long due = std::strtoul(p, &end, 10);
    if (end == p || *end != '\t' || due > 0xFFFF) continue;
    p = end + 1;
    const unsigned long intro = std::strtoul(p, &end, 10);
    if (end == p || *end != '\0' || intro > 0xFFFF) continue;
    states.push_back({static_cast<uint32_t>(hash), static_cast<uint8_t>(box), static_cast<uint16_t>(due),
                      static_cast<uint16_t>(intro)});
  }
  std::sort(states.begin(), states.end(), [](const CardState& a, const CardState& b) { return a.hash < b.hash; });
  // A repeated hash keeps its last line.
  std::vector<CardState> unique;
  unique.reserve(states.size());
  for (const auto& s : states) {
    if (!unique.empty() && unique.back().hash == s.hash) {
      unique.back() = s;
    } else {
      unique.push_back(s);
    }
  }
  states.swap(unique);
}

std::string Schedule::save() const {
  std::string out = "#progress 1\n";
  out.reserve(out.size() + states.size() * 24);
  char line[48];
  for (const auto& s : states) {
    snprintf(line, sizeof(line), "%08lx\t%u\t%u\t%u\n", static_cast<unsigned long>(s.hash), s.box, s.due, s.intro);
    out += line;
  }
  return out;
}

const CardState* Schedule::find(const uint32_t hash) const {
  const auto it = std::lower_bound(states.begin(), states.end(), hash,
                                   [](const CardState& s, const uint32_t h) { return s.hash < h; });
  return it != states.end() && it->hash == hash ? &*it : nullptr;
}

CardState Schedule::grade(const uint32_t hash, const bool right, const uint16_t today) {
  auto it = std::lower_bound(states.begin(), states.end(), hash,
                             [](const CardState& s, const uint32_t h) { return s.hash < h; });
  if (it == states.end() || it->hash != hash) it = states.insert(it, CardState{hash, 0, 0, today});
  if (right) {
    it->box = static_cast<uint8_t>(std::min<int>(it->box + 1, MAX_BOX));
    if (it->box < 2) it->box = 2;  // a new card known at once skips box 1
  } else {
    it->box = 1;
  }
  it->due = static_cast<uint16_t>(today + INTERVAL_DAYS[it->box]);
  return *it;
}

uint16_t Schedule::introducedOn(const uint16_t today) const {
  return static_cast<uint16_t>(
      std::count_if(states.begin(), states.end(), [today](const CardState& s) { return s.intro == today; }));
}

uint16_t Schedule::lastDay() const {
  uint16_t day = 0;
  for (const auto& s : states) day = std::max(day, s.intro);
  return day;
}

std::vector<uint16_t> buildSession(const std::vector<uint32_t>& hashes, const std::vector<CardType>& types,
                                   const CardType type, const Schedule& schedule, const uint16_t today) {
  std::vector<uint16_t> due;
  std::vector<uint16_t> fresh;
  const size_t introduced = schedule.introducedOn(today);
  const size_t freshLimit = introduced >= NEW_PER_DAY ? 0 : NEW_PER_DAY - introduced;
  for (size_t i = 0; i < hashes.size() && i < types.size(); ++i) {
    if (types[i] != type) continue;
    const CardState* s = schedule.find(hashes[i]);
    if (!s) {
      if (fresh.size() < freshLimit) fresh.push_back(static_cast<uint16_t>(i));
    } else if (s->due <= today) {
      due.push_back(static_cast<uint16_t>(i));
    }
  }
  std::stable_sort(due.begin(), due.end(),
                   [&](const uint16_t a, const uint16_t b) {
                     return schedule.find(hashes[a])->box < schedule.find(hashes[b])->box;
                   });
  due.insert(due.end(), fresh.begin(), fresh.end());
  return due;
}

std::vector<uint16_t> buildExtraSession(const std::vector<uint32_t>& hashes, const std::vector<CardType>& types,
                                        const CardType type, const Schedule& schedule) {
  std::vector<uint16_t> fresh;
  std::vector<uint16_t> seen;
  for (size_t i = 0; i < hashes.size() && i < types.size(); ++i) {
    if (types[i] != type) continue;
    if (schedule.find(hashes[i])) {
      seen.push_back(static_cast<uint16_t>(i));
    } else if (fresh.size() < NEW_PER_DAY) {
      fresh.push_back(static_cast<uint16_t>(i));
    }
  }
  if (!fresh.empty()) return fresh;
  std::stable_sort(seen.begin(), seen.end(), [&](const uint16_t a, const uint16_t b) {
    const CardState* x = schedule.find(hashes[a]);
    const CardState* y = schedule.find(hashes[b]);
    return x->due != y->due ? x->due < y->due : x->box < y->box;
  });
  if (seen.size() > NEW_PER_DAY) seen.resize(NEW_PER_DAY);
  return seen;
}

uint16_t dayNumber(int year, const int month, const int day) {
  // Howard Hinnant's days_from_civil.
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(year - era * 400);
  const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<uint16_t>(era * 146097 + static_cast<int>(doe) - 719468);
}

std::vector<std::string> tibetanBreakPieces(const std::string_view text) {
  // U+0F0B tsheg = E0 BC 8B, U+0F0D shad = E0 BC 8D.
  std::vector<std::string> pieces;
  size_t start = 0;
  for (size_t i = 0; i + 2 < text.size(); ++i) {
    if (static_cast<uint8_t>(text[i]) == 0xE0 && static_cast<uint8_t>(text[i + 1]) == 0xBC &&
        (static_cast<uint8_t>(text[i + 2]) == 0x8B || static_cast<uint8_t>(text[i + 2]) == 0x8D)) {
      const size_t end = i + 3;
      if (end < text.size()) {
        pieces.emplace_back(text.substr(start, end - start));
        start = end;
      }
      i += 2;
    }
  }
  if (start < text.size()) pieces.emplace_back(text.substr(start));
  return pieces;
}

}  // namespace flashcards
