# Departures

A tile that shows the next departures from the stops near your home: bus, tram, U-Bahn, S-Bahn or train, updated live. It hides departures you can no longer catch, based on how many minutes you need to walk to the respective stop. One tile holds up to two stops, for example the U-Bahn station and the bus stop in front of your house, and shows only the lines and directions you choose.

The departure times are fetched from [Transitous](https://transitous.org), the free, community-run timetable service that the Home Assistant integration [Public Transport Departures](https://github.com/alex-jung/ha-departures) also reads. It covers Berlin (BVG and the rest of VBB) and many other regions of the world, and needs no account and no key.

On a single cell the tile shows the next departure you can make, as big as the cell allows, with its line and destination above it and the two after it below. On a tile of two columns or more it is a departure board: one row per departure of both stops together, soonest first, as many as fit.

## Set up

1. Add the plugin to a screen in Tessera (Plugins, or the Plugins tab of the screen). The screen builds once.
2. In Layout, place the **Next departure** tile from the library's Plugins group. Two columns wide gives a departure board; one cell shows the next departure large.
3. In the inspector, under **Stop**, type the name of your stop (such as *Hermannplatz*) and pick it from the list. Search with the town when the name is common (*Hauptstraße Berlin*).
4. Under **Lines and directions**, pick the ones you take. Each line is listed once per direction, with where it goes: *U7 · U Rudow (Berlin)* and *U7 · S+U Rathaus Spandau (Berlin)*. For both directions of a line, pick both of its entries; for three lines both ways, pick six (up to 12 per stop). Leave it empty to see every departure of the stop.
5. Set **Walk to the stop** to how many minutes it takes you to walk there. A departure that leaves before you could get there is not shown. Example: with 4 minutes, a bus that leaves in 3 minutes is hidden, one that leaves in 6 minutes is shown.
6. For a second stop, fill in **Second stop** below the first stop's settings in the same way: its stop, its lines and directions, its walk.

## Good to know

- Tessera asks Transitous once a minute per stop, for every screen and tile together. The screen counts down on its own clock in between: the next departure you can make to the second (1:00), the ones after it in minutes (2 min and 5 min).
- A direction is the line's own, not its last stop: a U7 to Rudow that ends early at Britz-Süd still shows when you chose *U7 · U Rudow*.
- A time an hour or more away is shown as a time of day; a departure that is due says "now".
- A departure that runs a minute or more late gets "+1" behind where it goes. Turn **Show delays** off to leave that out. A cancelled trip says so in place of its time and is never counted as your next departure.
- When Transitous does not answer, the tile keeps the last times it had and says they may be old.
- The list of lines and directions shows the lines of the stop's next 16 departures. A line that runs rarely may be missing from it for a while: open the list again later.
- The tile looks at the next 16 departures of each stop. At a large station where your line leaves rarely, it may show fewer of yours than fit.
- Each line's badge has the line's colour from the timetable, as near as the screen's own colours come (a U4 yellow, a U7 blue), with its number in black or white, whichever reads better. A line without a colour keeps the accent.
- Works on every board, the CYD included. Tried on a real screen: the Guition ESP32-S3-4848S040 (4 inches, 480 by 480, firmware 0.88.0). The other boards were tried on the bench only.

## Privacy

Tessera (the app in Home Assistant, not the screen) asks `api.transitous.org` for the stops you search for and the departures of the stops you chose. Transitous sees the address of your Home Assistant, those stop names and stop codes, and a note that the request comes from this plugin (its name, version and this page, as Transitous asks of every client). No key, account or personal data is sent. Transitous' own privacy statement: [transitous.org/privacy](https://transitous.org/privacy/).

## Credits

- **Max Gramser**, [tessera-plugins](https://github.com/MaxGramser/tessera-plugins) (MIT): this plugin started as his `ov_departures` example, and its tools, docs and design rules made it. Parts of the tile are his, under his copyright notice in LICENSE.
- **Alex Jung**, [ha-departures](https://github.com/alex-jung/ha-departures) and [ha-departures-card](https://github.com/alex-jung/ha-departures-card) (MIT): the idea, the choice of Transitous, and what a departure row shows. No code was copied.
- **Transitous** ([transitous.org](https://transitous.org)): the departures and the stop search. The data comes from [its sources](https://transitous.org/sources/); for Berlin that is VBB Verkehrsverbund Berlin-Brandenburg (CC BY 4.0), and the stop search uses OpenStreetMap (© OpenStreetMap contributors, ODbL).
- **Claude Code** ([claude.com/claude-code](https://claude.com/claude-code)), Anthropic's AI coding assistant: the plugin's code, tests and this README were written with it. The author chose what it does, reviewed it and tried and tested and uses the plugin on a real screen in his kitchen.

## How it works

- `tessera-plugin.yaml`: the tile, its options, and the fetches the app carries out: the departures of each stop (Transitous' `stoptimes`), the stop search (`geocode`), and a stop's lines and directions for the inspector's list.
- `components/transit_departures/`: the ESPHome component that draws the tile, keeps the chosen lines and directions, asks for the second stop's departures, and counts down. What it decides apart from what it draws (which departures, how late, what it says instead, when it asks again) is `departures.h`, plain C++.
- `translations/`: the words on the screen (`screen`) and in the app (`app`), in English and German.

## Tests

`tests/run.sh` runs both, with the bench of [tessera-plugins](https://github.com/MaxGramser/tessera-plugins) checked out beside this repository:

- `tests/test_departures.cpp`: the tile's logic on a PC (the lines chosen per stop, the walk, delays, cancelled trips, two stops in one list, what it says when it has nothing, when it asks again for the second stop).
- `tests/test_fetches.py`: every fetch against Transitous' live answers for large Berlin stations, through the Tessera app's own code: each answer under the app's 64 KB, a list of lines that is not empty, stop ids the app takes for the second stop, and enough departures left after the app cuts them to a screen's message.

`preview.yaml` holds the bench's examples: two stops, one stop, a bus stop, the full list of Berlin Hauptbahnhof, the second stop alone, the second stop failing, no departures and no answer (`python3 tools/preview.py <this folder> --strict` in tessera-plugins).
