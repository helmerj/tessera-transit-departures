#pragma once
// What the tile decides, apart from what it draws: which departures it shows, how late one runs, what it says when it
// has none, and when the plugin asks again for the second stop. Plain C++ without the screen, so
// tests/test_departures.cpp checks it on a PC.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <vector>

namespace esphome::transit_departures {

// One departure as the app maps it (tessera-plugin.yaml, fetches "departures" and "departures_2"): the line, its
// direction (0 or 1, as the timetable numbers it), where it goes, when it leaves (expected and as planned, in seconds
// since 1970), whether it is cancelled, and which of the tile's two stops it leaves from.
struct Departure {
  char line[12] = "";
  char dir[4] = "";
  char to[49] = "";
  uint32_t at = 0, plan = 0;
  bool off = false;
  uint8_t stop = 0;
};

// A line and direction a person chose at one of the two stops, as the inspector's list keeps it ("U7 0").
struct Chosen {
  char key[24] = "";
  uint8_t stop = 0;
};

// A connection as the inspector's list keeps it: the line and its direction, joined by a space ("U7 0"), as the app
// joins the two paths of the `lines` fetch's value.
inline std::string key_of(const char *line, const char *dir) {
  std::string key = std::string(line) + " " + dir;
  const size_t first = key.find_first_not_of(' '), last = key.find_last_not_of(' ');
  return first == std::string::npos ? std::string() : key.substr(first, last - first + 1);
}

// The town a stop's name ends with, " (Berlin)", or "": a destination in the same town drops it.
inline std::string town_of(const std::string &name) {
  const size_t open = name.rfind(" (");
  if (open == std::string::npos || name.empty() || name.back() != ')') return {};
  return name.substr(open);
}

// Where it goes, without the town of its stop: "U Rudow (Berlin)" at a stop in Berlin is "U Rudow".
inline std::string without_town(const std::string &to, const std::string &town) {
  if (!town.empty() && to.size() > town.size() && to.compare(to.size() - town.size(), town.size(), town) == 0)
    return to.substr(0, to.size() - town.size());
  return to;
}

// A destination shortened until `fits` says it fits its row: whole words first ("A.d.Kosmonauten/Rhinstr->Umstieg" is
// "A.d.Kosmonauten/Rhinstr"), cut before a space, "/", "-", ",", "(" or ">", else at a letter, never within one. No
// dots: what stays is the start of the name, which says where it goes.
template <class Fits> std::string shortened(const std::string &to, Fits fits) {
  if (to.empty() || fits(to)) return to;
  for (size_t end = to.size(); end > 0; --end) {
    const char c = to[end - 1];
    if (!strchr(" /-,(>", c)) continue;
    std::string part = to.substr(0, end - 1);
    while (!part.empty() && strchr(" /-,(>", part.back())) part.pop_back();
    if (!part.empty() && fits(part)) return part;
  }
  std::string part = to;
  while (!part.empty() && !fits(part)) {   // one whole letter at a time: its continuation bytes, then its first
    while (!part.empty() && (static_cast<unsigned char>(part.back()) & 0xC0) == 0x80) part.pop_back();
    if (!part.empty()) part.pop_back();
  }
  return part;
}

// A cancelled flag as the app sends it: a JSON flag, or a text when the map kept the answer's word ("True", "true").
inline bool flag_text(const char *text) { return text && strcasecmp(text, "true") == 0; }

// Of a line and direction the person chose at its stop; every departure of a stop where they chose none.
template <class List> bool chosen(const List &picks, const Departure &d) {
  bool any = false;
  const std::string key = key_of(d.line, d.dir);
  for (const auto &k : picks) {
    if (k.stop != d.stop) continue;
    any = true;
    if (key == k.key) return true;
  }
  return !any;
}

// Whether someone who leaves now, `walk` minutes from the stop, still makes it (half a minute's grace).
inline bool reachable(const Departure &d, uint32_t now, int walk) {
  return d.at + 30 >= now + static_cast<uint32_t>(walk) * 60;
}

// The departures of both stops a person can still make, of the lines they chose, soonest first; of two at the same
// moment the first stop's first.
template <class List, class Picks>
std::vector<const Departure *> next_departures(const List *first, const List *second, const Picks &picks,
                                               const int walk[2], uint32_t now) {
  std::vector<const Departure *> next;
  if (!now) return next;
  for (const List *from : {first, second}) {
    if (!from) continue;
    for (const auto &d : *from)
      if (chosen(picks, d) && reachable(d, now, walk[d.stop])) next.push_back(&d);
  }
  std::stable_sort(next.begin(), next.end(), [](const Departure *a, const Departure *b) { return a->at < b->at; });
  return next;
}

// How many whole minutes late a departure runs, from one minute on; 0 when on time, early, cancelled or unknown.
inline long late_minutes(const Departure &d) {
  if (d.off || !d.plan || d.at < d.plan + 60) return 0;
  return static_cast<long>((d.at - d.plan) / 60);
}

// The countdown to the second: "4:07", "0:42", "61:00"... (the tile shows a time of day from an hour on).
inline std::string minutes_seconds(uint32_t left) {
  char text[16];
  snprintf(text, sizeof text, "%u:%02u", static_cast<unsigned>(left / 60), static_cast<unsigned>(left % 60));
  return text;
}

// What the tile knows of its two stops, and what it says instead of departures: the key of a text of the screen
// ("choose_stop", "waiting", "failed", "none") or nothing, and whether the times may be old.
struct Feeds {
  bool has[2] = {false, false};      // a stop is chosen
  bool clock = false;                // the screen knows the time
  const char *wait = "";             // the first stop's data: "" with departures, else why not ("failed", ...)
  bool stale = false;                // the first stop's departures are the last good ones, the service failed since
  bool second_asked = false;         // the plugin keeps a feed for the second stop
  bool second_answered = false;      // it got an answer at least once
  bool second_failed = false;        // its last question failed
};

struct Verdict {
  const char *why = nullptr;
  bool old = false;
};

inline Verdict verdict(const Feeds &f, bool none_left) {
  const bool first_answered = f.has[0] && !*f.wait;
  const bool second_answered = f.second_asked && f.second_answered;
  const bool first_failed = !f.has[0] || strcmp(f.wait, "failed") == 0;
  const bool second_failed = !f.has[1] || (f.second_asked && f.second_failed && !f.second_answered);
  Verdict v;
  if (!f.has[0] && !f.has[1]) v.why = "choose_stop";
  else if (!f.clock) v.why = "waiting";
  else if (!first_answered && !second_answered) v.why = first_failed && second_failed ? "failed" : "waiting";
  else if (none_left) v.why = "none";
  v.old = (first_answered && f.stale) || (second_answered && f.second_failed) ||
          (f.has[0] && f.has[1] && first_answered != second_answered && (first_failed || second_failed));
  return v;
}

// When the plugin asks the app again for the second stop's departures: once a minute; a question without an answer in
// half a minute is let go; when the app is not there, again in five seconds; asked too often, a minute and a half
// after the last.
struct Asking {
  uint32_t asked = 0;   // the number of the question on its way, 0 for none
  uint32_t sent = 0;    // when it was sent, on the screen's clock
  uint32_t next = 0;    // when to ask again

  bool due(uint32_t now) {
    if (asked && now >= sent + 30) asked = 0;
    return !asked && now >= next;
  }
  void send(uint32_t number, uint32_t now) {
    asked = number;
    sent = now;
    next = now + (number ? 60 : 5);
  }
  void heard(bool too_often) {
    asked = 0;
    if (too_often) next = sent + 90;
  }
};

}  // namespace esphome::transit_departures
