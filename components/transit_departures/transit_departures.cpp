// The tile started as ov_departures of MaxGramser/tessera-plugins (MIT, (c) 2026 Max Gramser): its countdown, its
// sizes and its states. What is new here: two stops in one list, the lines and directions a person chose, a walk per
// stop, cancelled trips, and the second stop asked by the screen.
#include "transit_departures.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <string>
#include <vector>

namespace esphome::transit_departures {

using tessera::Font;
namespace ui = tessera::ui;

namespace {

void copy(char *out, size_t size, const char *text) { snprintf(out, size, "%s", text ? text : ""); }

Rgb rgb_of(lv_color_t c) { return {c.red, c.green, c.blue}; }

// The screen's hue nearest a line's own colour (departures.h, nearest_hue), as a number of tessera::Hue; -1 for a line
// without a colour, which keeps the accent.
int8_t hue_of(const char *colour) {
  Rgb own;
  if (!read_rgb(colour, own)) return -1;
  constexpr tessera::Hue COLOURED[] = {tessera::Hue::RED,    tessera::Hue::ORANGE, tessera::Hue::YELLOW,
                                       tessera::Hue::GREEN,  tessera::Hue::TEAL,   tessera::Hue::BLUE,
                                       tessera::Hue::INDIGO, tessera::Hue::PURPLE, tessera::Hue::PINK};
  constexpr int COUNT = sizeof COLOURED / sizeof COLOURED[0];
  Rgb screen[COUNT];
  for (int i = 0; i < COUNT; ++i) screen[i] = rgb_of(ui::pigment(COLOURED[i]));
  const int i = nearest_hue(own, screen, COUNT);
  return static_cast<int8_t>(i < 0 ? tessera::Hue::GREY : COLOURED[i]);
}

}  // namespace

void read_departures(JsonArrayConst items, tessera::List<Departure> &out, uint8_t stop) {
  out.clear();
  for (JsonObjectConst item : items) {
    Departure d;
    d.at = item["at"] | 0u;
    if (!d.at) continue;
    d.plan = item["plan"] | 0u;
    copy(d.line, sizeof d.line, item["line"] | "");
    copy(d.dir, sizeof d.dir, item["dir"] | "");
    copy(d.to, sizeof d.to, item["to"] | "");
    d.hue = hue_of(item["color"] | "");
    // A flag the app maps as text ("true"), or as a flag where the map keeps one.
    JsonVariantConst off = item["cancelled"];
    d.off = off.is<bool>() ? off.as<bool>() : flag_text(off | "");
    d.stop = stop;
    out.push_back(d);
  }
}

// The tile. A single cell: the next departure you can make big, its line and destination above it, the two after it
// below. Two columns or more: a row per departure, as many as fit. The first stop's times come once a minute as the
// tile's data, the second stop's through the plugin; the countdown runs every second on the screen's own clock, and
// only a text that changes is set again.
class NextTile : public tessera::Tile {
 public:
  explicit NextTile(TransitDepartures *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    read_stop(c.options["stop"], c.options["lines"], 0);
    read_stop(c.options["stop_2"], c.options["lines_2"], 1);
    walk_[0] = c.options["walk"] | 0;
    walk_[1] = c.options["walk_2"] | 0;
    late_ = c.options["late"] | true;
    // Two columns, or one column three cells high: a board. A single cell, or one of two: the next departure large.
    list_ = c.columns >= 2 || c.rows >= 3;
    // A tall tile is read from across the room: its rows take the larger faces.
    if (height_ >= ui::mm(50)) to_font_ = Font::BODY_LARGE, when_font_ = Font::HEADLINE;
    list_face_ = to_font_;
    head_ = std::max(ui::line_height(when_font_), ui::line_height(to_font_)) + ui::px(4);
    gap_ = ui::px(ui::large() ? 8 : 5);
    if (list_) {
      const int row = head_ + gap_;
      // A board with room for four rows or more gives the next departure you can make the hero's place: its line and
      // destination, and under them its countdown, large. The rest is the list below it.
      hero_ = (height_ + gap_) / row >= 4;
      int top = 0;
      if (hero_) {
        hero_font_ = Font::TITLE;
        for (Font f : {Font::DIGITS_LARGE, Font::DIGITS, Font::VALUE, Font::HEADLINE})
          if (ui::line_height(f) <= (height_ - head_) / 3) {
            hero_font_ = f;
            break;
          }
        rows_.resize(1);
        make_row(rows_[0], c.parent, 0, true, false);
        big_ = ui::label(c.parent, hero_font_, theme::INK);
        lv_obj_set_size(big_, width_, ui::line_height(hero_font_));
        lv_obj_set_pos(big_, 0, head_);
        top = head_ + ui::line_height(hero_font_) + gap_;
      }
      // Where a long destination ("S+U Rathaus Spandau  +2") does not fit between the line and the time, each row takes
      // two lines: the line and the time, and the destination whole under them.
      const int pad = ui::px(ui::large() ? 8 : 5);
      two_lines_ = ui::text_width("M41", when_font_) + 2 * pad + ui::px(6) +
                       ui::text_width("S+U Rathaus Spandau  +12", to_font_) + ui::px(6) +
                       ui::text_width("88 min", when_font_) > width_;
      const int pitch = row + (two_lines_ ? ui::line_height(to_font_) : 0);
      const int count = std::max(1, std::min(MAX_ROWS, (height_ - top + gap_) / pitch));
      const size_t from = rows_.size();
      rows_.resize(from + count);
      for (int i = 0; i < count; ++i) make_row(rows_[from + i], c.parent, top + i * pitch, !hero_ && i == 0, true);
      if (!hero_) {
        // Waiting, empty or failed: one sentence in the middle of the board, as large as the single cell says it.
        why_ = ui::label(c.parent, Font::BODY_LARGE, theme::MUTED);
        lv_obj_set_width(why_, width_);
        lv_obj_set_pos(why_, 0, (height_ - ui::line_height(Font::BODY_LARGE)) / 2);
      }
      note_ = ui::label(c.parent, Font::BODY, theme::MUTED);
      lv_obj_set_size(note_, width_, ui::line_height(Font::BODY));
      lv_obj_set_pos(note_, 0, height_ - ui::line_height(Font::BODY));
    } else {
      rows_.resize(1);
      make_row(rows_[0], c.parent, 0, true, false);
      big_ = ui::label(c.parent, Font::VALUE, theme::INK);
      lv_obj_set_width(big_, width_);
      later_ = ui::label(c.parent, Font::BODY, theme::MUTED);
      lv_obj_set_size(later_, width_, ui::line_height(Font::BODY));
      lv_obj_set_pos(later_, 0, height_ - ui::line_height(Font::BODY));
    }
  }

  void on_state(JsonObjectConst data) override {
    read_departures(data["items"].as<JsonArrayConst>(), first_, 0);
    stale_ = data["stale"] | false;
    wait_ = roomy::text(std::string(data["wait"] | ""));
  }

  void on_tick(uint32_t now) override {
    const TransitDepartures::Feed *second = nullptr;
    if (has_stop_[1] && now) second = plugin_->second(stop_2_.c_str(), now);
    // The departures you can still make: of a chosen line and direction, not gone, and not leaving before you could
    // walk to their stop. The two stops in one list, soonest first.
    const bool first = has_stop_[0] && wait_.empty();
    const auto next = next_departures(first ? &first_ : nullptr, second ? &second->items : nullptr, chosen_, walk_, now);
    const std::string wait = roomy::plain(wait_);   // a copy, alive while feeds points into it
    Feeds feeds;
    feeds.has[0] = has_stop_[0], feeds.has[1] = has_stop_[1];
    feeds.clock = now != 0;
    feeds.wait = wait.c_str();
    feeds.stale = stale_;
    feeds.second_asked = second != nullptr;
    feeds.second_answered = second && second->answered;
    feeds.second_failed = second && second->failed;
    const Verdict v = verdict(feeds, next.empty());
    const char *why = v.why;
    old_ = v.old;
    if (list_) paint_list(next, why, now);
    else paint_single(next, why, now);
  }

  void on_theme() override {
    for (auto &r : rows_) {
      paint_badge(r, r.hue);
      ui::set_color(r.to, r.when && !r.off ? theme::INK : theme::MUTED);
      if (r.when) ui::set_color(r.when, r.off ? theme::MUTED : theme::INK);
    }
    if (big_) ui::set_color(big_, theme::INK);
    if (later_) ui::set_color(later_, theme::MUTED);
    if (note_) ui::set_color(note_, theme::MUTED);
    if (why_) ui::set_color(why_, theme::MUTED);
  }

 private:
  static constexpr int MAX_ROWS = 10;

  struct Row {
    lv_obj_t *badge{}, *number{}, *to{}, *when{};
    int y = 0;
    bool off = false, rolls = false;
    int8_t hue = -1;   // the badge's hue (tessera::Hue as a number), -1: the accent
  };

  // The badge in the line's hue, its number in black or white, whichever reads better on it; the accent for a line
  // without a colour of its own.
  void paint_badge(Row &r, int8_t hue) {
    r.hue = hue;
    if (hue < 0) {
      lv_obj_set_style_bg_color(r.badge, ui::color(theme::ACCENT), 0);
      ui::set_color(r.number, theme::ON_ACCENT);
      return;
    }
    const auto h = static_cast<tessera::Hue>(hue);
    ui::set_color(r.badge, h);
    lv_obj_set_style_text_color(r.number, dark_words(rgb_of(ui::hue(h))) ? lv_color_black() : lv_color_white(), 0);
  }

  void read_stop(JsonVariantConst pick, JsonVariantConst lines, int i) {
    const char *value = pick["value"] | "";
    has_stop_[i] = *value != '\0';
    if (i == 1) stop_2_ = roomy::text(std::string(value));
    town_[i] = roomy::text(town_of(pick["label"] | ""));
    for (JsonVariantConst line : lines.as<JsonArrayConst>()) {
      Chosen k;
      copy(k.key, sizeof k.key, line["value"] | "");
      k.stop = static_cast<uint8_t>(i);
      if (k.key[0]) chosen_.push_back(k);
    }
  }

  void make_row(Row &r, lv_obj_t *parent, int y, bool rolls, bool with_when) {
    r.y = y;
    r.rolls = rolls;
    r.badge = ui::block(parent, theme::ACCENT);
    r.number = ui::label(r.badge, when_font_, theme::ON_ACCENT);
    lv_label_set_long_mode(r.number, LV_LABEL_LONG_CLIP);
    lv_obj_center(r.number);
    r.to = ui::label(parent, to_font_, with_when ? theme::INK : theme::MUTED);
    lv_obj_set_width(r.to, width_);
    // The destination of the first row may be longer than its room ("S+U Rathaus Spandau"): it rolls by. The rows under
    // it keep their dots: a list of lines that all roll is restless.
    if (rolls) ui::marquee(r.to);
    if (with_when) {
      r.when = ui::label(parent, when_font_, theme::INK);
      lv_obj_set_style_text_align(r.when, LV_TEXT_ALIGN_RIGHT, 0);
    }
  }

  int badge_width(const std::string &line) const {
    const int pad = ui::px(ui::large() ? 8 : 5);
    return line.empty() ? 0 : std::min(width_ / 2, ui::text_width(line, when_font_) + 2 * pad);
  }
  int when_width(const std::string &when, bool off) const {
    return when.empty() ? 0 : ui::text_width(when, off ? to_font_ : when_font_) + ui::px(2);
  }
  // The room of a row's destination: beside the badge and the time, or the whole width under them.
  int to_room(const Row &r, const std::string &line, const std::string &when, bool off) const {
    const bool under = two_lines_ && r.when;
    const int x = !line.empty() && !under ? badge_width(line) + ui::px(6) : 0;
    const int w = r.when && !under ? when_width(when, off) : 0;
    return std::max(1, width_ - x - (w ? w + ui::px(6) : 0));
  }
  bool fits(const std::string &text, Font face, int room) const { return ui::text_width(text, face) + ui::px(2) <= room; }

  // The line's badge as wide as its number, and the rest of the row beside it. A row that rolls shows its destination
  // whole; the others take the list's face, and when that is still too long, the destination's first words
  // (departures.h, shortened).
  void place_row(Row &r, const std::string &line, const std::string &to, const std::string &when, bool off = false,
                 int8_t hue = -1) {
    const bool shown = !line.empty();
    r.off = off;
    if (hue != r.hue) paint_badge(r, hue);
    lv_obj_set_style_opa(r.badge, shown ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    ui::set_text(r.number, line);
    const int badge_w = badge_width(line);
    lv_obj_set_size(r.badge, std::max(1, badge_w), head_);
    lv_obj_set_pos(r.badge, 0, r.y);
    lv_obj_center(r.number);
    const bool under = two_lines_ && r.when;
    const int x = shown && !under ? badge_w + ui::px(6) : 0;
    if (r.when) {
      const Font f = off ? to_font_ : when_font_;
      ui::set_text(r.when, when);
      ui::set_font(r.when, f);
      ui::set_color(r.when, off ? theme::MUTED : theme::INK);
      const int w = when_width(when, off);
      lv_obj_set_size(r.when, std::max(1, w), ui::line_height(f));
      lv_obj_set_pos(r.when, width_ - w, r.y + (head_ - ui::line_height(f)) / 2);
    }
    ui::set_color(r.to, r.when && !off ? theme::INK : theme::MUTED);
    const int room = to_room(r, line, when, off);
    const Font face = r.rolls ? to_font_ : list_face_;
    const std::string fitted =
        r.rolls ? to : shortened(to, [&](const std::string &text) { return fits(text, face, room); });
    ui::set_font(r.to, face);
    ui::set_text(r.to, fitted);
    lv_obj_set_size(r.to, room, ui::line_height(face));
    lv_obj_set_pos(r.to, x, under ? r.y + head_ : r.y + (head_ - ui::line_height(face)) / 2);
  }

  // Where it goes, without the town both stops are in, and how late it runs when that is a minute or more.
  std::string where_to(const Departure &d, bool with_delay = true) const {
    const std::string to = without_town(d.to, roomy::plain(town_[d.stop]));
    const std::string late = late_text(d);
    return with_delay && !late.empty() ? to + "  " + late : to;
  }

  // "+2" for a departure a minute or more late, else nothing.
  std::string late_text(const Departure &d) const {
    const long minutes = late_ ? late_minutes(d) : 0;
    if (!minutes) return {};
    return tessera::format(plugin_->text("late"), minutes);
  }

  // How long until a departure leaves. The next one you can make counts down to the second (12:05, 0:42), so you know
  // exactly when to go; the ones after it in whole minutes. An hour or more away is a time of day.
  std::string when_text(uint32_t at, uint32_t now, bool exact = false) const {
    if (exact) {
      if (at <= now) return plugin_->text("now");
      const uint32_t left = at - now;
      if (left >= 3600) return tessera::clock_text(at);
      return minutes_seconds(left);
    }
    if (at <= now + 59) return plugin_->text("now");
    const uint32_t minutes = (at - now) / 60;
    if (minutes >= 60) return tessera::clock_text(at);
    return tessera::format(plugin_->text("minutes"), static_cast<long>(minutes));
  }

  void paint_single(const std::vector<const Departure *> &all, const char *why, uint32_t now) {
    // A cancelled trip is no departure you can make: the single cell shows only the ones that run.
    std::vector<const Departure *> next;
    for (const Departure *d : all)
      if (!d->off) next.push_back(d);
    if (!why && next.empty()) why = "none";
    Row &r = rows_[0];
    if (why) {
      place_row(r, "", "", "");
      big_text(plugin_->text(why), Font::BODY_LARGE, theme::MUTED);
      ui::set_text(later_, "");
      return;
    }
    const Departure &d = *next[0];
    place_row(r, d.line, where_to(d), "", false, d.hue);
    // The time takes the largest face that fits the card; the line with the next times stays only where it costs the
    // time nothing. The face is chosen for the shape of the time, not its digits, so it never jumps as a second goes.
    const std::string when = when_text(d.at, now, true);
    const std::string shape = digits_as_zero(when);
    const Font alone = fitting(shape, height_ - head_);
    const bool with_later = fitting(shape, height_ - head_ - ui::line_height(Font::BODY)) == alone;
    big_text(when, alone, theme::INK, with_later);
    std::string list;
    for (size_t i = 1; i < next.size() && i < 3; ++i) {
      if (!list.empty()) list += " \u00B7 ";
      list += when_text(next[i]->at, now);
    }
    if (!with_later) ui::set_text(later_, "");
    else if (old_) ui::set_text(later_, plugin_->text("old"));
    else ui::set_text(later_, list.empty() ? std::string() : tessera::fill(plugin_->text("then"), "list", list));
  }

  static std::string digits_as_zero(std::string text) {
    for (char &c : text)
      if (c >= '1' && c <= '9') c = '0';
    return text;
  }

  // The largest of the big faces `text` fits in, `room` high and the card wide; BODY_LARGE when none does.
  Font fitting(const std::string &text, int room) const {
    for (Font f : {Font::DIGITS_LARGE, Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE})
      if (ui::covers(text, f) && ui::text_width(text, f) <= width_ && ui::line_height(f) <= room) return f;
    return Font::BODY_LARGE;
  }

  void big_text(const std::string &text, Font face, theme::Role role, bool with_later = true) {
    ui::set_font(big_, face);
    ui::set_color(big_, role);
    ui::set_text(big_, text);
    const int h = ui::line_height(face);
    lv_obj_set_height(big_, h);
    const int top = head_, bottom = height_ - (with_later ? ui::line_height(Font::BODY) : 0);
    lv_obj_set_pos(big_, 0, top + std::max(0, (bottom - top - h) / 2));
  }

  void paint_list(const std::vector<const Departure *> &next, const char *why, uint32_t now) {
    size_t row = 0;
    const Departure *hero = nullptr;
    if (hero_) {
      // The hero is the first departure that runs; a cancelled one before it stays in the list, saying so.
      for (const Departure *d : next)
        if (!d->off) {
          hero = d;
          break;
        }
      if (!why && !hero) why = "none";
      if (why) {
        place_row(rows_[0], "", "", "");
        ui::set_font(big_, Font::BODY_LARGE);
        ui::set_color(big_, theme::MUTED);
        ui::set_text(big_, plugin_->text(why));
      } else {
        place_row(rows_[0], hero->line, where_to(*hero), "", false, hero->hue);
        const std::string when = when_text(hero->at, now, true);
        ui::set_font(big_, ui::covers(when, hero_font_) ? hero_font_ : Font::VALUE);
        ui::set_color(big_, theme::INK);
        ui::set_text(big_, when);
      }
      row = 1;
    }
    if (why_) ui::set_text(why_, why ? plugin_->text(why) : "");
    // Without a hero, the first departure that runs counts down to the second in its row.
    const Departure *exact = hero;
    if (!hero_)
      for (const Departure *d : next)
        if (!d->off) {
          exact = d;
          break;
        }
    // First what each row says, then one face for the destinations of the rows that do not roll: the screen's own when
    // every one fits, the small one for all of them when one does not, so the rows of a list stand alike.
    struct Says {
      std::string line, to, when;
      bool off = false;
      int8_t hue = -1;
    };
    std::vector<Says> says(rows_.size());
    size_t k = 0;
    for (size_t i = row; i < rows_.size(); ++i) {
      if (why) continue;
      while (k < next.size() && next[k] == hero) ++k;
      if (k >= next.size()) continue;
      const Departure &d = *next[k++];
      Says &s = says[i];
      s.line = d.line, s.off = d.off, s.hue = d.hue;
      s.when = d.off ? plugin_->text("cancelled") : when_text(d.at, now, &d == exact);
      s.to = where_to(d, !two_lines_);
      // In a row of two lines the delay stands before the time where the line has room beside the badge, else behind
      // the destination.
      const std::string late = two_lines_ ? late_text(d) : std::string();
      if (!late.empty()) {
        const std::string both = late + "  " + s.when;
        if (badge_width(s.line) + ui::px(6) + when_width(both, s.off) <= width_) s.when = both;
        else s.to += "  " + late;
      }
    }
    list_face_ = to_font_;
    for (size_t i = row; i < rows_.size(); ++i)
      if (!rows_[i].rolls && !fits(says[i].to, to_font_, to_room(rows_[i], says[i].line, says[i].when, says[i].off)))
        list_face_ = Font::BODY;
    const Row *last = hero_ ? &rows_[0] : nullptr;   // the lowest row that says something
    for (; row < rows_.size(); ++row) {
      place_row(rows_[row], says[row].line, says[row].to, says[row].when, says[row].off, says[row].hue);
      if (!says[row].line.empty()) last = &rows_[row];
    }
    // The bottom line says when the times are old, if there is room below the rows that show departures.
    const int bottom = !last ? 0 : last == &rows_[0] && hero_ ? head_ + ui::line_height(hero_font_)
                                                              : last->y + head_ + (two_lines_ ? ui::line_height(to_font_) : 0);
    const int used = bottom + gap_;
    ui::set_text(note_, old_ && used + ui::line_height(Font::BODY) <= height_ ? plugin_->text("old") : "");
  }

  TransitDepartures *plugin_;
  int width_ = 0, height_ = 0, head_ = 0, gap_ = 0;
  int walk_[2] = {0, 0};
  bool has_stop_[2] = {false, false};
  bool list_ = false, hero_ = false, two_lines_ = false, stale_ = false, late_ = true, old_ = false;
  Font hero_font_ = Font::VALUE, to_font_ = Font::BODY, when_font_ = Font::TITLE, list_face_ = Font::BODY;
  tessera::Text wait_, stop_2_;
  tessera::Text town_[2];
  tessera::List<Chosen> chosen_;
  tessera::List<Departure> first_;
  tessera::List<Row> rows_;
  lv_obj_t *big_{}, *later_{}, *note_{}, *why_{};
};

void TransitDepartures::setup() {
  add_tile("next", [this]() { return new NextTile(this); });
}

const TransitDepartures::Feed *TransitDepartures::second(const char *stop, uint32_t now) {
  Feed *f = nullptr;
  for (auto &o : feeds_)
    if (strcmp(o.stop, stop) == 0) f = &o;
  if (!f) {   // in the place of the one read longest ago
    f = &feeds_[0];
    for (auto &o : feeds_)
      if (o.used < f->used) f = &o;
    f->items.clear();
    *f = Feed();
    copy(f->stop, sizeof f->stop, stop);
  }
  f->used = now;
  // A question that got no answer in half a minute is let go, so a lost one never stops the asking.
  if (f->asking.due(now)) {
    JsonDocument request;
    request["ask"] = "fetch:departures_2";
    request["data"]["stop"] = f->stop;
    f->asking.send(tessera::send(this, request.as<JsonObjectConst>()), now);   // 0: the app is not there
  }
  return f;
}

void TransitDepartures::on_message(JsonObjectConst message) {
  const uint32_t re = message["re"] | 0u;
  if (!re) return;
  for (auto &f : feeds_) {
    if (f.asking.asked != re) continue;
    const bool ok = message["ok"] | false;
    JsonObjectConst result = message["result"];
    if (ok) {
      read_departures(result["items"].as<JsonArrayConst>(), f.items, 1);
      f.answered = true;
      f.failed = result["stale"] | false;
    } else {
      // The app keeps the last answer when the service fails; a question asked too often waits a little longer.
      f.failed = true;
    }
    f.asking.heard(!ok && strcmp(message["error"] | "", "too_often") == 0);
    tessera::refresh();
    return;
  }
}

}  // namespace esphome::transit_departures
