# Changelog

## 1.0.3
- Fixed: at large stations such as Berlin Hauptbahnhof the list of lines and directions could stay empty, and the
  departures could fail, because Transitous' answer came close to or over the 64 KB the app takes. The plugin now asks
  for the next 16 departures and leaves out the service's disruption notices, which the tile does not show.
- Long destinations on narrow boards ("Sonnenallee/Baumschulenstr.") take a smaller font, and when that is not
  enough show their first words, instead of ending in dots.
- On a board, a delay that does not fit beside the line's badge goes behind the destination; and "Times may be old"
  shows under the departures whenever there is room, also on a board whose rows are not all filled.

## 1.0.2
- The second stop is always shown in the tile's settings, under the first stop's, no longer in a folded section.

## 1.0.1
- Fixed: the list of lines and directions stayed empty ("Nothing found"). It now lists the lines of the stop's next 20
  departures; open the list again later if a rare line is missing.

## 1.0.0
- First version: the next departures of one or two stops on one tile, live from Transitous, for Berlin (BVG, VBB) and
  every other region Transitous covers.
- Choose the lines and directions you take at each stop, and the walk to each stop.
- Started from ov_departures of Max Gramser's tessera-plugins.
