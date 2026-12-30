# Feature: transit_departures, a Tessera tile for public transport departures (BVG first, worldwide via Transitous)

## Branching

- **Ticket:** VC-0 (no ticket; personal project)
- **Base:** `main` of a new repository (`helmerj/tessera-transit-departures`); it has no `dev` branch, and the plugin
  needs no unreleased Tessera firmware, so it targets Tessera `main` (plugin API 0.39).
- **Branch:** `feature/VC-0-transit-departures` off `main` (the first commit on `main` holds only this plan, the LICENSE
  and the README credits).

## Credits (kept in README.md, LICENSE and every release)

| Whose | What we use | Licence | How it is credited |
|---|---|---|---|
| Max Gramser, [tessera-plugins](https://github.com/MaxGramser/tessera-plugins) | Scaffold from `tools/new_plugin.py`, the `ov_departures` plugin as starting point, `design/` recipes (`pen.h`, `letters.h` if copied), docs and tools for check/bench/store image | MIT, (c) 2026 Max Gramser | README "Credits" section first; LICENSE keeps Max Gramser's copyright notice beside ours for the derived files; `CHANGELOG.md` 1.0.0 line names the origin |
| Alex Jung, [ha-departures](https://github.com/alex-jung/ha-departures) ("Public Transport Departures") and [ha-departures-card](https://github.com/alex-jung/ha-departures-card) | Idea, provider choice (Transitous), what a departure row shows (line, destination, minutes, delay, cancelled, platform) | MIT | README "Credits": inspiration and the same data source; no code copied |
| [Transitous](https://transitous.org) | Departure and stop-search API (`api.transitous.org`) | Service terms of Transitous; data per feed | README "Credits" and "Privacy" |
| VBB (Verkehrsverbund Berlin-Brandenburg) | GTFS + GTFS-RT feeds that Transitous serves for BVG | CC BY 4.0 | README "Credits": "Contains data of VBB, CC BY 4.0" (rule 7 of design/SKILL.md keeps the name off the tile) |

## Feature Description

A Tessera tile that shows when the next bus, tram, U-Bahn, S-Bahn or train leaves a chosen stop, live, with the walk to
the stop taken off. It reads the same source as the Home Assistant "Public Transport Departures" integration
(ha-departures v3+), Transitous, so it works for BVG/VBB and every other region Transitous covers (about 65 countries),
without an account or key. Success: the tile shows correct live departures for the user's BVG stops on the real screen
and passes `check.py`, `preview.py --strict` and `store_image.py`.

## User Story

As a Berlin parent with a Tessera screen at home
I want one tile that shows the next departures of the bus stop and the U-Bahn stop near my house, only for the lines
and directions my kids take to school
So that the kids see at a glance in the morning whether to leave now, as the HA departures card shows today

### What the HA card does today and the tile must match

- Two stops (a bus stop and a U-Bahn stop) on one board.
- Per stop, only chosen connections: a connection is a line in one direction (ha-departures keys a line by
  `route_id` + `direction_id`); one direction or both may be chosen.
- Departures of all chosen connections in one list, soonest first, with delay and cancellations.

## Problem Statement

The user's departures live in Home Assistant (ha-departures sensors and its Lovelace card). Tessera has a departures
plugin only for the Netherlands (`ov_departures`, OVapi). A Tessera tile of an entity cannot carry ha-departures'
`times` attribute (a list of objects; docs/MANIFEST.md, "Tiles", `attributes`: "texts and numbers, not objects"), so
reading the HA sensors would give only the next departure per line, not a departure board.

## Solution Statement

A plugin in a repository of its own, started from `ov_departures` and mapped to Transitous.

> **As built (Step 3 findings, 2026-12-30).** Tessera's validator (`plugin_manifest.py`, `_Fetch.each`) refuses `each`
> on a fetch that fills a list of choices ("a fetch that fills a list of choices asks once"), so a `stops` list cannot
> feed one `connections` list. The tile therefore has **two stop slots**: `stop` + `lines` + `walk`, and in the group
> "Second stop" `stop_2` + `lines_2` + `walk_2`. The first stop is the tile's `data` (`departures`, limit 16); the
> second is a fetch the screen asks for (`departures_2`, `asked: [stop]`, 0.27), asked once a minute by the plugin, which
> keeps the answer for every tile of that stop (`on_message` is the plugin's). A two-path `value` is joined with a space
> (`plugin_fetch.apply_choices`), so a connection is `"U7 0"`. `mode` is not mapped: the line badge already names the
> kind ("U7", "M41"), and an icon beside it would repeat it (design rule 7); the full page has no group heads. Transitous
> asks every client for a User-Agent with name, version and contact URL: every fetch sends one. 20 mapped items are
> 2.3 KB on the recorded answers. The bullets below are the first design, kept for the record.

- **Option `stops`**: a `choice` with `multiple: 4`, `search: true`, `options_from: stops` (0.12). Fetch `stops`:
  `https://api.transitous.org/api/v1/geocode?text={search}&type=STOP`, `items: "$[*]"`, `value: id`, `label: name`.
  The person types "Hermannplatz" and picks "U Hermannplatz (Berlin)" (`de-VBB_de:11000:900078101`), then a second
  stop; the parent id covers every platform of a stop, both directions (verified live 2026-12-30).
- **Fetch `departures`** (every 60 s, shared by all tiles and screens), `each: stops` (one ask per stop):
  `https://api.transitous.org/api/v5/stoptimes?stopId={stops}&n=20`, mapped:
  `items: "$.stopTimes[*]"`, fields `line: routeShortName`, `dir: directionId`, `to: headsign`,
  `at: { path: place.departure, as: epoch }`, `plan: { path: place.scheduledDeparture, as: epoch }`,
  `mode: mode`, `cancelled: cancelled`, `live: realTime`, `stop: { each: label }`; `sort: at`, `limit: 30`.
  The items of all stops are one list (docs/FETCH.md, "Once per value").
- **Option `connections`**: a `choice` with `multiple: 16`, `options_from: connections`, empty = every departure.
  Fetch `connections` (every 1 h, `each: stops`, same URL with `n=100`): `value: [routeShortName, directionId]`,
  `label: [routeShortName, headsign]`, so the inspector lists "U7 · U Rudow (Berlin)" and "U7 · S+U Rathaus Spandau
  (Berlin)" as two entries, one per direction; the person ticks one direction, both, or several lines. The value is
  line + direction id, not the headsign, because a short-turning U7 to "U Britz-Süd" is still the same direction.
- **Filtering on the screen:** `where` takes no list and Transitous has no line or direction parameter, so the screen
  keeps only items whose `line · dir` equals a chosen value. `n=20` per stop and `limit: 30` keep the message under its
  2.6 KB with fields this small; Step 3 measures it on a real answer of the user's busiest stop.
- **Walk time per stop**: `walk_1` .. `walk_4` (0-30 min, optional numbers in group "Walk to each stop"), matched to
  `stops` by order; a departure you cannot reach from its own stop is skipped. One number would make the bus stop
  in front of the door and the U-Bahn three minutes away wrong for one of them.
- **Options, in this order:** `stops`, `connections`, walk group, `late` (show delays, toggle).
- **Screen:** the ov_departures tile logic (countdown on the screen's clock, walk filter, stale/wait states), redesigned
  per design/SKILL.md: mode shown as an icon instead of a word (bus, tram, subway, train, ferry), cancelled trips shown as
  "cancelled" in muted ink instead of a time, delay "+2" only for real-time trips, the city suffix " (Berlin)" dropped
  from a destination when the stop has the same one, long destinations rolled with `ui::marquee` (0.30).
- **Permissions:** `network: [api.transitous.org]`, `attributes: [cloud]`, `privacy:` link to the README's Privacy.

### Design: the six sentences (design/SKILL.md)

0. **Who and what for:** hung by the door, to work out when to leave; serious to read, figures first (Apple-like).
1. **Question:** "When does my next U7 / M41 leave, and can I still make it?"
2. **Answer:** the minutes until the next departure you can make ("4 min"), largest on the tile.
3. **Drawing:** the line in its own badge-like word and the countdown; on 2+ columns a departure board, one row per
   departure, the soonest largest; the mode icon replaces the word "Bus", which also tells the bus stop from the
   U-Bahn stop without printing the stop's name on every row (the name only on the whole page, as a quiet group head).
4. **World:** a station's departure board (rows, right-aligned minutes) - not taken: a clock face with hands per line
   (unreadable at two metres), a timeline strip (needs width a 1x1 lacks).
5. **Left out:** platform (only on the whole page), agency, trip origin, accessibility, line colour as a number
   (forbidden; `routeColor` is not mapped), "Updated", the service name.

## Relevant Files

### Existing Files to Modify (in MaxGramser/tessera-plugins, only at the end, only after approval)

- `community/transit_departures.yaml` - listing entry (`repo`, `path: .`, `maintainer: helmerj`), via a pull request
  from the helmerj account. Optional, separate step.

### New Files to Create (repository `tessera-transit-departures`, plugin at its root, `path: .`)

- `tessera-plugin.yaml` - manifest: id `transit_departures`, `api: "0.30"` (raise if a newer part is used),
  `maintainer: helmerj`, `topics: [travel]`, `boards: any`, tile `next`, the three fetches, permissions, privacy.
- `plugin.yaml` - ESPHome package that loads the component (from the scaffold, unchanged in shape).
- `components/transit_departures/{__init__.py,transit_departures.h,transit_departures.cpp}` - the tile.
- `translations/en.json` (complete), `translations/de.json` (complete; Berlin user) - parts `app` and `screen`.
- `preview.yaml` - recorded real Transitous answers of the user's bus stop and U-Bahn stop with `{now+Nm}` times: both
  stops with chosen connections (first, for the store image), one stop with every departure, one direction only, the
  longest destination ("S+U Rathaus Spandau"), a cancelled trip, a delayed trip, an empty answer, and `sizes: [full]`.
- `README.md` - plain English, `## Set up` numbered steps, `## Privacy`, `## Credits`, `## How it works`.
- `CHANGELOG.md` - `## 1.0.0`.
- `LICENSE` - MIT, (c) 2026 Jurgen Helmers, plus Max Gramser's notice for the derived files.
- `AGENTS.md`, `CLAUDE.md` - written by `new_plugin.py` for a repository of its own (point to ../tessera-plugins).
- `store.png` - from `tools/store_image.py`.
- `.gitignore` - `.preview/`, `__pycache__/`.

## Implementation Plan

### Phase 1: Foundation (lane: scaffold)

Scaffold from `ov_departures` into a scratch folder (the tool refuses an existing target), move it into this repository,
set maintainer, licence, credits; create the GitHub repository under `helmerj`.

### Phase 2: Core Implementation (lane: plugin)

Manifest and fetches against recorded Transitous answers, then the C++ tile, then translations.

### Phase 3: Integration (lane: bench + publish)

Bench on every default screen with `--strict`, critique rounds, `--live` once, store image, push, real screen test by
the user; optional community listing PR.

Single lane, strictly sequential: every phase reads the previous one's output. No Execution Topology needed.

## Step by Step Tasks

IMPORTANT: Execute every step in order, top to bottom.

### Step 1: Scaffold the plugin from ov_departures

- `cd ../tessera-plugins && python3 tools/new_plugin.py transit_departures <scratchpad>/transit_departures --from ov_departures`
  (the repo-of-its-own form, so it writes AGENTS.md and CLAUDE.md), then copy its contents into this repository
  without touching `docs/`.
- **Done when:** `components/transit_departures/` exists, namespace `esphome::transit_departures`, manifest `id: transit_departures`.

### Step 2: Ownership, licence and credits

- `maintainer: helmerj`; LICENSE MIT "(c) 2026 Jurgen Helmers" plus "Portions (c) 2026 Max Gramser, from
  tessera-plugins (MIT)"; README `## Credits` with the table above; remove the README's "copy of" line.
- **Done when:** `check.py .` no longer reports placeholder maintainer, licence or README.

### Step 3: Record real Transitous answers

- Ask the user for their two stops (names suffice; the geocode finds the ids). Save their `v1/geocode` answers and
  one `v5/stoptimes?n=20` answer per stop at the morning school time; trim `tripFrom`/`tripTo` and unused keys;
  replace times with `{now+Nm}`; add the edge cases listed under `preview.yaml`. Read Transitous' usage terms and note
  any required User-Agent or rate limit.
- Measure the mapped message of both stops together (30 items, 9 fields) against the 2.6 KB limit; if it does not
  fit, drop `plan` and `live` first (delay then comes only from `at` vs nothing), then lower `limit`.
- Verify in Tessera's app source (`screen_manager/app`, fetch mapping) two things the docs leave open: how a `value`
  of two paths is joined (expected " · ", as `label`), and that an `options_from` fetch takes `each`. Fallback if not:
  `connections` per stop as separate options `lines_1`..`lines_4`, each with `options_from` on its own stop.
- **Done when:** `preview.yaml` holds those answers, none of them a recorded error; the size and both open points are
  written down with evidence.

### Step 4: Manifest and fetches

- Rewrite `tessera-plugin.yaml` per Solution Statement (fetches `departures`, `connections`, `stops`; options; permissions;
  `preview: { badge: "{line}", title: "{to}", countdown: at }`; `memory: 1200`; `sizes: { min: 1x1, max: 3x3, full: true }`).
- Add a `User-Agent` header naming the plugin and repository if Transitous asks for one (no personal data).
- **Done when:** `check.py .` prints `transit_departures: ok` apart from the C++ and store image.

### Step 5: The tile in C++

- Adapt `NextTile` from ov_departures: read the chosen `connections` and the walk per stop in `create()`; in
  `on_state` keep only items whose `line · dir` is chosen (all when none is); walk filter per item's `stop`;
  parse `mode`, `cancelled`, `live`; mode icon; cancelled rendering;
  delay only when `live`; strip the shared city suffix; `ui::marquee` on destinations; keep text as `tessera::Text`,
  lists as `tessera::List` (PSRAM); keep own coordinates; no timers.
- Iterate with `python3 ../tessera-plugins/tools/syntax.py .`.
- **Done when:** `syntax.py .` compiles cleanly.

### Step 6: Translations

- `en.json` and `de.json`, parts `app` (names, hints, summary of at most ~110 characters) and `screen` ("now", "min",
  "cancelled", "Choose a stop", "No departures", "may be old").
- **Done when:** `check.py .` reports no missing key in `en`.

### Step 7: Bench and critique, at least three rounds

- `python3 ../tessera-plugins/tools/preview.py . --strict` (timeout 20 min; `--board cyd` for quick rounds); open
  `.preview/overview.png`, the smallest and largest screen, light and dark, tile and full page; go through
  `design/critique.md`, write down three faults, fix the design, repeat.
- **Done when:** exit 0, no warning in `.preview/summary.json`, and a critique round finds nothing left.

### Step 8: Live check

- `preview.py . --live` once against Transitous for U Hermannplatz.
- **Done when:** the live pictures show real departures, not a wait state.

### Step 9: Store image, changelog, version

- `python3 ../tessera-plugins/tools/store_image.py . --from .preview`; look at it; `CHANGELOG.md` `## 1.0.0`.
- **Done when:** `store.png` exists, passes `check.py`, and shows departures on three screens.

### Step 10: Publish the repository

- Requires `gh` logged in as `helmerj` (now: `jhelmersaurivolt`): user runs `! gh auth login` (or `gh auth switch`).
- `gh repo create helmerj/tessera-transit-departures --public --source . --push`; tag `v1.0.0` and a GitHub release.
- **Done when:** the repository is on GitHub and the Tessera app can add it by link.

### Step 11: Real screen test (user)

- In the Tessera app, add the repository link, place **Next departure**, add both stops, tick the school connections, compare with the HA
  departures card for 10 minutes.
- **Done when:** both show the same departures within a minute; boards not tried are listed.

### Step 12 (optional, separate approval): Community listing

- Pull request to MaxGramser/tessera-plugins adding `community/transit_departures.yaml`, from `helmerj`.
- **Done when:** PR opened; its CI is green.

### Step 13: Run Validation Commands

- Execute every command in Validation Commands.
- **Done when:** all commands exit 0.

## Testing Strategy

### Unit Tests

The plugin system has no unit-test harness for a tile; behaviour is verified on the bench with fixtures in
`preview.yaml` (docs/TESTING.md, docs/PREVIEW.md). Each new behaviour gets a fixture that a deliberate break turns red
(global rule 7.2): remove the walk filter, the cancelled branch, the suffix strip, and see the picture or finding change.

### Integration Tests

- Happy path: `preview.py . --live` with a real Berlin stop.
- Failure path: a fixture with `wait: failed` and one with `stale: true`: the tile keeps the stop name and says why.

### Edge Cases

- No stop chosen -> "Choose a stop", no fetch (`wait: not_filled`).
- Two stops, one fails -> the other's departures with "may be old" (`stale: true`), never an empty board.
- Connections chosen but none departs in the 30 items -> "No departures soon", not "No departures".
- A connection chosen for a stop later removed -> ignored, no error.
- Same line at both stops (bus passes both) -> two rows, told apart by the stop's walk time and, on the full page, the
  group head.
- Stop with no departures (night) -> "No departures until ..." or "No departures".
- Cancelled trip -> muted "cancelled", never counted as the next one you can make.
- Delay without real-time data -> no "+N".
- Destination longer than the row -> marquee, never cut with dots.
- Departure an hour or more away -> time of day.
- Walk time larger than every departure -> next departures you can make, or "No departures".
- Another country's stop (e.g. Zurich, Amsterdam) -> same tile, no Berlin-specific text.

## Acceptance Criteria

- [ ] `check.py .` prints `transit_departures: ok`.
- [ ] `preview.py . --strict` exits 0 with no warning on all four default screens, light and dark, 1x1 to full page.
- [ ] `preview.py . --live` shows real departures for U Hermannplatz.
- [ ] One tile shows both of the user's stops, only the chosen line+direction connections, soonest first.
- [ ] The tile on the user's screen matches the HA departures card for the same stops and connections within 1 minute.
- [ ] README credits Max Gramser's tessera-plugins first, Alex Jung's integration and card, Transitous and VBB (CC BY 4.0).
- [ ] No API key, account or personal data in the manifest, fetch or repository.
- [ ] Zero regressions: nothing in MaxGramser/tessera-plugins changes except the optional community file.

## Validation Commands

- `python3 ../tessera-plugins/tools/check.py .`
- `python3 ../tessera-plugins/tools/syntax.py .`
- `python3 ../tessera-plugins/tools/preview.py . --strict`
- `python3 ../tessera-plugins/tools/preview.py . --live`
- `python3 ../tessera-plugins/tools/store_image.py . --from .preview`

## Notes

- **Why not the HA sensors:** a tile of an entity gets attribute lists only as texts or numbers, and `fields` has
  `numbers` but no list of texts or epochs; ha-departures' `times` is a list of objects. A second tile reading the
  sensors stays possible later if Tessera adds such a kind.
- **Filtering on the screen, not in the app:** `where` takes no list (docs/FETCH.md), so the app sends the soonest 30
  departures of all stops and the screen keeps the chosen connections. Risk: at a very busy stop the 30 soonest may
  hold few chosen ones; for two neighbourhood stops 20 departures each cover about 20-40 minutes, enough for "leave
  now". Measured in Step 3; if short, Transitous' `mode` parameter (e.g. only `BUS` at the bus stop) narrows the ask.
- **Same source as the integration:** ha-departures v3+ calls `api.transitous.org/api/v5/stoptimes` once a minute per
  stop; this plugin adds one more such call per distinct stop. Before v3 ha-departures used EFA and could not serve
  Berlin.
- **Line colours** (`routeColor`) are hex numbers; Tessera forbids colours as numbers, so lines are ink, not BVG yellow.
- **Not verifiable here:** audio/camera do not apply; every board is bench-able. A real screen test is the user's.

## Build log (2026-12-30)

- Steps 1-9 done. `check.py`: ok. `syntax.py`: ok. `preview.py --strict`: exit 0, 0 warnings on cyd, guition,
  waveshare43-portrait and jc8012p4a1. `preview.py --live` (guition): real departures, 0 warnings. `store.png` made.
- Critique rounds:
  1. Every row had the same size. Boards with room for 4+ rows now get a hero (line, destination, the countdown large).
  2. A 10-inch page had small words. Tiles 50 mm or taller use BODY_LARGE/HEADLINE; the single cell reaches the DIGITS
     faces; a 1x3 column is a board.
  3. Narrow boards cut destinations, and the waiting/failed states were a small line. Narrow rows now take two lines
     (line and time on top, destination whole below, delay beside the time). The states are one sentence in
     BODY_LARGE in the middle.
- Bug found on the bench: the app maps a JSON boolean as the text "True" (`short(str(value))`). Cancelled is read
  without case.
- Open items: Steps 10 (publish), 11 (real screen) and 12 (community listing) wait for the user.
