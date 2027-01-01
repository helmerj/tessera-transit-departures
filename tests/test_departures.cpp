// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_departures.cpp -o /tmp/test_departures && /tmp/test_departures
// (from the repository's root; tests/run.sh runs it). What the tile decides (components/transit_departures/departures.h):
// which departures it shows, how late one runs, what it says instead, and when it asks again for the second stop.
#include <cstdio>
#include <string>
#include <vector>

#include "transit_departures/departures.h"

using namespace esphome::transit_departures;

static int failures = 0;
template <class T> static void expect(const T &got, const T &want, const char *what) {
  if (!(got == want)) {
    printf("FAIL %s\n", what);
    ++failures;
  }
}
static void expect_text(const std::string &got, const std::string &want, const char *what) {
  if (got != want) {
    printf("FAIL %s: \"%s\", not \"%s\"\n", what, got.c_str(), want.c_str());
    ++failures;
  }
}

static Departure dep(const char *line, const char *dir, uint32_t at, uint8_t stop = 0, uint32_t plan = 0, bool off = false) {
  Departure d;
  snprintf(d.line, sizeof d.line, "%s", line);
  snprintf(d.dir, sizeof d.dir, "%s", dir);
  snprintf(d.to, sizeof d.to, "%s", "U Rudow (Berlin)");
  d.at = at, d.plan = plan ? plan : at, d.off = off, d.stop = stop;
  return d;
}
static Chosen pick(const char *key, uint8_t stop) {
  Chosen c;
  snprintf(c.key, sizeof c.key, "%s", key);
  c.stop = stop;
  return c;
}

int main() {
  const uint32_t now = 1798617600;   // 30 December 2026, 08:00 in Berlin

  // The key the inspector's list keeps: the app joins line and direction with a space, and trims it.
  expect_text(key_of("U7", "0"), "U7 0", "key of a line and direction");
  expect_text(key_of("M41", ""), "M41", "key of a line without direction");
  expect_text(key_of("", ""), "", "key of nothing");

  // The town of a stop, dropped from destinations in the same town.
  expect_text(town_of("U Hermannplatz (Berlin)"), " (Berlin)", "town of a stop");
  expect_text(town_of("Sonnenallee/Pannierstr."), "", "a stop without its town");
  expect_text(town_of(""), "", "no stop");
  expect_text(without_town("U Rudow (Berlin)", " (Berlin)"), "U Rudow", "destination in the same town");
  expect_text(without_town("S Potsdam Hbf (Potsdam)", " (Berlin)"), "S Potsdam Hbf (Potsdam)", "another town stays");
  expect_text(without_town(" (Berlin)", " (Berlin)"), " (Berlin)", "a destination that is only the town stays");

  // A destination too long for its row: whole words first, else whole letters; never a broken letter, never dots.
  {
    auto within = [](size_t most) { return [most](const std::string &t) { return t.size() <= most; }; };
    expect_text(shortened("S+U Hauptbahnhof", within(30)), "S+U Hauptbahnhof", "a name that fits stays whole");
    expect_text(shortened("A.d.Kosmonauten/Rhinstr->Umstieg", within(26)), "A.d.Kosmonauten/Rhinstr",
                "cut before \"->\", the arrow's dash dropped too");
    expect_text(shortened("Sonnenallee/Baumschulenstr.", within(20)), "Sonnenallee", "cut at the slash");
    expect_text(shortened("Hohenschönhausen, Zingster Str.", within(20)), "Hohenschönhausen", "cut at the comma");
    expect_text(shortened("Lutherstadt Wittenberg Hbf", within(24)), "Lutherstadt Wittenberg", "cut at a space");
    expect_text(shortened("Kaulsdorf-Nord", within(12)), "Kaulsdorf", "cut at a hyphen");
    expect_text(shortened("Schönefeld", within(4)), "Sch", "no word fits: whole letters");
    expect_text(shortened("Schöneweide", within(4)), "Sch", "never half of \"ö\" (two bytes)");
    expect_text(shortened("", within(4)), "", "nothing stays nothing");
  }

  // Cancelled: the app sends Transitous' flag as a text of Python's ("True"), or as a flag.
  expect(flag_text("True"), true, "\"True\" is cancelled");
  expect(flag_text("true"), true, "\"true\" is cancelled");
  expect(flag_text("False"), false, "\"False\" runs");
  expect(flag_text(""), false, "no flag runs");
  expect(flag_text(nullptr), false, "a missing flag runs");

  // The lines chosen per stop: U7 to Rudow at the first stop, M41 to the Hauptbahnhof at the second.
  const std::vector<Chosen> picks = {pick("U7 0", 0), pick("M41 0", 1)};
  expect(chosen(picks, dep("U7", "0", now)), true, "the chosen direction");
  expect(chosen(picks, dep("U7", "1", now)), false, "the other direction of a chosen line");
  expect(chosen(picks, dep("U8", "0", now)), false, "a line not chosen");
  expect(chosen(picks, dep("M41", "0", now, 0)), false, "a line chosen at the other stop");
  expect(chosen(picks, dep("M41", "0", now, 1)), true, "the line chosen at the second stop");
  const std::vector<Chosen> only_first = {pick("U7 0", 0)};
  expect(chosen(only_first, dep("M29", "1", now, 1)), true, "a stop with nothing chosen shows every departure");
  expect(chosen(std::vector<Chosen>{}, dep("U8", "1", now)), true, "nothing chosen shows every departure");

  // The walk: a departure is shown while it is still reachable, with half a minute's grace.
  expect(reachable(dep("U7", "0", now + 300), now, 5), true, "leaving just as you arrive");
  expect(reachable(dep("U7", "0", now + 270), now, 5), true, "half a minute too late is still shown");
  expect(reachable(dep("U7", "0", now + 269), now, 5), false, "more than half a minute too late");
  expect(reachable(dep("U7", "0", now - 30), now, 0), true, "leaving now, no walk");
  expect(reachable(dep("U7", "0", now - 31), now, 0), false, "gone");

  // Two stops in one list: soonest first, filtered by line and walk per stop; equal times keep the first stop first.
  {
    const std::vector<Departure> first = {dep("U7", "0", now + 120), dep("U7", "0", now + 600), dep("U8", "0", now + 200),
                                          dep("U7", "0", now + 900)};
    const std::vector<Departure> second = {dep("M41", "0", now + 30, 1), dep("M41", "0", now + 600, 1),
                                           dep("M41", "1", now + 400, 1)};
    const int walk[2] = {5, 0};
    const auto next = next_departures(&first, &second, picks, walk, now);
    expect(next.size(), size_t{4}, "four departures you can make");
    if (next.size() == 4) {
      expect(next[0]->at, now + 30, "the bus first");
      expect(next[1]->at, now + 600, "then the U7, at the same time as a bus");
      expect(next[1]->stop, uint8_t{0}, "the first stop's first of two at once");
      expect(next[2]->stop, uint8_t{1}, "and the bus after it");
      expect(next[3]->at, now + 900, "the last U7");
    }
    expect(next_departures(&first, &second, picks, walk, 0).empty(), true, "no clock, no departures");
    expect(next_departures<std::vector<Departure>>(nullptr, &second, picks, walk, now).size(), size_t{2},
           "the second stop alone");
  }

  // Late: from one minute on, in whole minutes; never for a cancelled trip.
  expect(late_minutes(dep("U7", "0", now + 120, 0, now)), 2L, "two minutes late");
  expect(late_minutes(dep("U7", "0", now + 59, 0, now)), 0L, "59 seconds is on time");
  expect(late_minutes(dep("U7", "0", now + 60, 0, now)), 1L, "a minute late");
  expect(late_minutes(dep("U7", "0", now, 0, now + 120)), 0L, "early is on time");
  expect(late_minutes(dep("U7", "0", now + 300, 0, now, true)), 0L, "a cancelled trip is not late");
  {
    Departure d = dep("U7", "0", now + 300);
    d.plan = 0;
    expect(late_minutes(d), 0L, "no plan, no delay");
  }

  // The countdown to the second.
  expect_text(minutes_seconds(247), "4:07", "four minutes and seven seconds");
  expect_text(minutes_seconds(42), "0:42", "under a minute");
  expect_text(minutes_seconds(0), "0:00", "nothing left");

  // What the tile says instead of departures, and when it says the times may be old.
  {
    Feeds f;
    expect(std::string(verdict(f, true).why ? verdict(f, true).why : ""), std::string("choose_stop"), "no stop");
    f.has[0] = true;
    f.wait = "waiting";
    expect(std::string(verdict(f, true).why), std::string("waiting"), "no clock yet");
    f.clock = true;
    expect(std::string(verdict(f, true).why), std::string("waiting"), "the first answer is on its way");
    f.wait = "failed";
    expect(std::string(verdict(f, true).why), std::string("failed"), "the only stop failed");
    f.wait = "";
    expect(verdict(f, false).why == nullptr, true, "departures to show");
    expect(std::string(verdict(f, true).why), std::string("none"), "an answer without departures you can make");
    expect(verdict(f, false).old, false, "fresh times");
    f.stale = true;
    expect(verdict(f, false).old, true, "the first stop's last good times");

    // Both stops: the first answers, the second fails before any answer.
    Feeds g;
    g.has[0] = g.has[1] = true, g.clock = true;
    g.second_asked = true, g.second_failed = true;
    expect(verdict(g, false).why == nullptr, true, "the first stop's departures still show");
    expect(verdict(g, false).old, true, "and say the times may be old");
    g.second_answered = true;   // the second answered once, its last question failed
    expect(verdict(g, false).old, true, "the second stop's last good times");
    g.second_failed = false;
    expect(verdict(g, false).old, false, "both fresh");
    // The second stop alone answers: the first is still on its way.
    Feeds h;
    h.has[0] = h.has[1] = true, h.clock = true, h.wait = "waiting";
    h.second_asked = true, h.second_answered = true;
    expect(verdict(h, false).why == nullptr, true, "the second stop's departures show while the first waits");
    expect(verdict(h, false).old, false, "and are not old");
    h.wait = "failed";
    expect(verdict(h, false).old, true, "the first stop failed: say so");
    h.second_answered = false, h.second_failed = true;
    expect(std::string(verdict(h, true).why), std::string("failed"), "both stops failed");
    // Only the second stop is chosen.
    Feeds k;
    k.has[1] = true, k.clock = true, k.wait = "not_filled", k.second_asked = true;
    expect(std::string(verdict(k, true).why), std::string("waiting"), "the second stop alone, before its answer");
    k.second_answered = true;
    expect(verdict(k, false).why == nullptr, true, "the second stop alone, answered");
    expect(verdict(k, false).old, false, "an empty first stop makes nothing old");
  }

  // Asking for the second stop: once a minute; a lost question let go after half a minute; the app away, again in 5 s;
  // asked too often, 90 s after the last.
  {
    Asking a;
    expect(a.due(now), true, "the first question at once");
    a.send(7, now);
    expect(a.due(now + 10), false, "not while one is on its way");
    a.heard(false);
    expect(a.due(now + 59), false, "the answer came: not before a minute");
    expect(a.due(now + 60), true, "a minute on");
    a.send(8, now + 60);
    expect(a.due(now + 89), false, "no answer yet");
    expect(a.due(now + 90), false, "let go after half a minute, asked again a minute after it was sent");
    expect(a.asked, uint32_t{0}, "the lost question is let go");
    expect(a.due(now + 120), true, "asked again a minute after the lost one");
    a.send(0, now + 120);
    expect(a.due(now + 124), false, "the app was not there: not at once");
    expect(a.due(now + 125), true, "again five seconds later");
    a.send(9, now + 125);
    a.heard(true);
    expect(a.due(now + 214), false, "too often: wait");
    expect(a.due(now + 215), true, "ninety seconds after the last question");
  }

  // A line's colour: read from the timetable's text, matched to the nearest of the screen's coloured hues (their
  // colours of the light look, theme.h HUES, in the order of tessera::Hue from RED), words black or white on it.
  {
    Rgb c;
    expect(read_rgb("f0d722", c) && c.r == 240 && c.g == 215 && c.b == 34, true, "a colour read");
    expect(read_rgb("#F0D722", c) && c.r == 240, true, "a colour read with # and capitals");
    expect(read_rgb("", c), false, "no colour");
    expect(read_rgb("f0d72", c), false, "a colour too short");
    expect(read_rgb("f0d7zz", c), false, "a colour that is none");
    const char *screen[] = {"E5404A", "F57C1F", "F2B01E", "2FA84F", "0FA3A3", "1E88E5", "5B5FD9", "9A4FD6", "E0427F"};
    const char *names[] = {"RED", "ORANGE", "YELLOW", "GREEN", "TEAL", "BLUE", "INDIGO", "PURPLE", "PINK"};
    Rgb hues[9];
    for (int i = 0; i < 9; ++i) read_rgb(screen[i], hues[i]);
    // Berlin's lines as Transitous gave them (VBB), and the hue each should get; "GREY" for -1.
    const struct { const char *line, *colour, *hue; } berlin[] = {
        {"U1", "7dad4c", "GREEN"},  {"U2", "da421e", "RED"},     {"U3", "16683d", "GREEN"},  {"U4", "f0d722", "YELLOW"},
        {"U5", "7e5330", "ORANGE"}, {"U7", "009bd5", "BLUE"},    {"U8", "224f86", "BLUE"},   {"U9", "f3791d", "ORANGE"},
        {"S1", "da6ba2", "PINK"},   {"S3", "0066ad", "BLUE"},    {"S5", "eb7405", "ORANGE"}, {"S7", "816da6", "INDIGO"},
        {"S9", "992746", "PINK"},   {"RE1", "e2001a", "RED"},    {"RE2", "ffd502", "YELLOW"}, {"M1", "63b9e9", "BLUE"},
        {"M4", "ca1214", "RED"},    {"M13", "00a092", "TEAL"},   {"M19", "e3007c", "PINK"},  {"M45", "d40550", "RED"},
        {"M46", "00943e", "GREEN"}, {"M49", "604d42", "GREY"},   {"109", "836caa", "PURPLE"}, {"186", "a28779", "GREY"},
        {"N7", "1a1a17", "GREY"},   {"X34", "c79c66", "YELLOW"},
    };
    for (const auto &l : berlin) {
      Rgb line;
      read_rgb(l.colour, line);
      const int i = nearest_hue(line, hues, 9);
      expect_text(i < 0 ? "GREY" : names[i], l.hue, l.line);
    }
    // The words on a badge: black on yellow, white on a deep blue, and whichever reads better in between.
    Rgb ground;
    read_rgb("F2B01E", ground);
    expect(dark_words(ground), true, "black words on yellow");
    read_rgb("224f86", ground);
    expect(dark_words(ground), false, "white words on deep blue");
    read_rgb("1a1a17", ground);
    expect(dark_words(ground), false, "white words on black");
    read_rgb("ffffff", ground);
    expect(dark_words(ground), true, "black words on white");
  }

  if (failures) {
    printf("%d failed\n", failures);
    return 1;
  }
  printf("test_departures: ok\n");
  return 0;
}
