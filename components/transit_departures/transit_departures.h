#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "departures.h"

namespace esphome::transit_departures {

// Reads the app's items into `out`: the departures with a time, in the order they came.
void read_departures(JsonArrayConst items, tessera::List<Departure> &out, uint8_t stop);

// The plugin: one tile type, "next" (plugin:transit_departures.next in a layout). A tile has one data, the first stop's
// departures; the second stop's the plugin asks the app for (fetch "departures_2") once a minute, for every tile that
// shows that stop, and keeps the answer here, where on_message hears it.
class TransitDepartures : public Component, public tessera::Plugin {
 public:
  struct Feed {
    char stop[65] = "";
    tessera::List<Departure> items;
    Asking asking;           // when to ask again (departures.h)
    uint32_t used = 0;       // when a tile last read it
    bool answered = false;   // an answer came, at least once
    bool failed = false;     // the last question failed: the items are older
  };

  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  // The second stop's departures for a tile, asked again when they are a minute old. `now` is the screen's clock.
  const Feed *second(const char *stop, uint32_t now);

 protected:
  static constexpr int FEEDS = 4;
  Feed feeds_[FEEDS];
};

}  // namespace esphome::transit_departures
