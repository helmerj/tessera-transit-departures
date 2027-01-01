#pragma once
// What the tile decides, apart from what it draws: which departures it shows, how late one runs, what it says when it
// has none, and when the plugin asks again for the second stop. Plain C++ without the screen, so
// tests/test_departures.cpp checks it on a PC.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstdlib>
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
  int8_t hue = -1;   // the screen's hue nearest the line's own colour (tessera::Hue as a number), -1: the line has none
};

// A colour of the timetable as Transitous gives it ("f0d722": the line's colour of GTFS, without "#").
struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
};

// Reads "f0d722" or "#f0d722"; false for anything else (an empty text: the line has no colour of its own).
inline bool read_rgb(const char *text, Rgb &out) {
  if (!text) return false;
  if (*text == '#') ++text;
  if (strlen(text) != 6) return false;
  unsigned v[3];
  for (int i = 0; i < 3; ++i) {
    char two[3] = {text[2 * i], text[2 * i + 1], 0};
    char *end = nullptr;
    v[i] = static_cast<unsigned>(strtoul(two, &end, 16));
    if (*end || !isxdigit(static_cast<unsigned char>(two[0])) || !isxdigit(static_cast<unsigned char>(two[1])))
      return false;
  }
  out = {static_cast<uint8_t>(v[0]), static_cast<uint8_t>(v[1]), static_cast<uint8_t>(v[2])};
  return true;
}

// A colour as the eye sees it (CIELAB): lightness, and the two axes of its tone, from green to red and blue to yellow.
struct Lab {
  float l = 0, a = 0, b = 0;
};
inline float linear(uint8_t c) {
  const float x = c / 255.0f;
  return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}
inline Lab lab_of(Rgb c) {
  const float r = linear(c.r), g = linear(c.g), b = linear(c.b);
  const float x = (0.4124f * r + 0.3576f * g + 0.1805f * b) / 0.95047f;
  const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
  const float z = (0.0193f * r + 0.1192f * g + 0.9505f * b) / 1.08883f;
  auto f = [](float t) { return t > 0.008856f ? std::cbrt(t) : 7.787f * t + 16.0f / 116.0f; };
  return {116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))};
}

// Which of the screen's hues comes nearest a line's colour: the one of the same tone (its angle around the grey axis),
// whatever its lightness, so a light blue tram stays blue and a deep purple train stays purple. -1 for a colour with
// hardly any tone (grey, black, a pale brown): the caller's grey. `hues` are the screen's coloured hues, `count` of them.
inline int nearest_hue(Rgb colour, const Rgb *hues, int count) {
  constexpr float GREY_BELOW = 20;   // chroma: tested on Berlin's lines (tests/test_departures.cpp)
  constexpr float HALF_TURN = 3.14159265f;
  const Lab c = lab_of(colour);
  if (std::hypot(c.a, c.b) < GREY_BELOW) return -1;
  const float angle = std::atan2(c.b, c.a);
  int best = -1;
  float nearest = 10;
  for (int i = 0; i < count; ++i) {
    const Lab h = lab_of(hues[i]);
    float apart = std::fabs(angle - std::atan2(h.b, h.a));
    if (apart > HALF_TURN) apart = 2 * HALF_TURN - apart;
    if (apart < nearest) nearest = apart, best = i;
  }
  return best;
}

// Whether black words read better on `ground` than white ones: the larger contrast of the two (WCAG's ratio).
inline bool dark_words(Rgb ground) {
  const float l = 0.2126f * linear(ground.r) + 0.7152f * linear(ground.g) + 0.0722f * linear(ground.b);
  return (l + 0.05f) / 0.05f >= 1.05f / (l + 0.05f);
}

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
