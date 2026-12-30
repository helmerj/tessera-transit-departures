"""Live answers of Transitous, put through the Tessera app's own code: every fetch of tessera-plugin.yaml as the app
carries it out, for a few large Berlin stations and a bus stop.

    tools/.cache/preview-venv/bin/python tests/test_fetches.py          (tests/run.sh runs it)

What it guards, each a way the plugin failed or could fail without a word on the screen:
- an answer over the app's 64 KB (plugin_fetch.MAX_BYTES) is dropped: in 1.0.0 the inspector's list of lines asked
  for 100 departures (221 KB) and stayed empty ("Nothing found");
- the list of lines is not empty, and each value is a line and a direction ("U7 0"), as the tile matches it;
- a stop's id is a value the app takes when the screen asks for the second stop (answers.py, ASKED_VALUE): any other
  is refused, and the second stop shows nothing;
- the first stop's departures, cut to a tile's message (plugins/sizes.py, fitted_data), and the second stop's,
  bounded as an answer to the screen, keep enough departures to fill the largest tile.

It needs the Tessera app's code: the bench's copy (tools/.cache/tessera-main of tessera-plugins, beside this
repository), or TESSERA_APP=<homeassistant_espscreen>/screen_manager/app. And the network: it asks Transitous about
30 questions, a second apart.
"""
import json
import os
import re
import sys
import time
import urllib.request
from pathlib import Path
from zoneinfo import ZoneInfo

import yaml

ROOT = Path(__file__).resolve().parent.parent
APP = Path(os.environ.get('TESSERA_APP') or
           ROOT.parent / 'tessera-plugins' / 'tools' / '.cache' / 'tessera-main' / 'screen_manager' / 'app')
sys.path.insert(0, str(APP))
try:
    import plugin_fetch
    import plugin_manifest as pm
    from plugins import sizes
except ImportError as error:
    sys.exit(f'The Tessera app\'s code is not at {APP} ({error}): run the bench of tessera-plugins once, or set TESSERA_APP.')

ZONE = ZoneInfo('Europe/Berlin')
# Large stations, where an answer is longest, and a bus stop. Searched by name, as a person does in the inspector.
STATIONS = ['S+U Alexanderplatz', 'S+U Berlin Hauptbahnhof', 'S+U Zoologischer Garten', 'U Hermannplatz',
            'Sonnenallee/Pannierstr.']
# A tile shows at most 10 rows (transit_departures.cpp, MAX_ROWS); the first stop's data must keep at least that many
# of its departures, the second stop's answer as many, before the tile keeps only the lines a person chose.
ROWS = 10
# The options of a tile of two stops, as its message carries them beside the data (the labels the app keeps).
OPTIONS = {
    'stop': {'value': 'de-VBB_de:11000:900100003', 'label': 'S+U Alexanderplatz Bhf (Berlin)'},
    'lines': [{'value': 'U2 0', 'label': 'U2 · S+U Pankow (Berlin)'}, {'value': 'U8 1', 'label': 'U8 · S+U Wittenau (Berlin)'}],
    'walk': 5,
    'stop_2': {'value': 'de-VBB_de:11000:900075103::1', 'label': 'Sonnenallee/Pannierstr. (Berlin)'},
    'lines_2': [{'value': 'M41 0', 'label': 'M41 · S+U Hauptbahnhof'}],
    'walk_2': 1,
    'late': True,
}
LINE_VALUE = re.compile(r'^\S+ [01]$')

failures = []


def expect(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failures.append(what)


def kb(size):
    return 'over 64 KB' if size > plugin_fetch.MAX_BYTES else f'{size / 1024:.1f} KB'


def fetch(manifest, fetch_id, values):
    """The answer of one fetch as the app asks it: the URL and headers filled in by the app's own code, the bytes it
    would take (at most MAX_BYTES, one more to see a longer one), and the answer as JSON (None when longer)."""
    spec = next(f for f in manifest['fetch'] if f['id'] == fetch_id)
    url, headers = plugin_fetch.fill(spec, values, {})
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(request, timeout=10) as answer:
        body = answer.read(plugin_fetch.MAX_BYTES + 1)
    time.sleep(1)   # Transitous is a community service: one question a second
    return spec, len(body), (json.loads(body) if len(body) <= plugin_fetch.MAX_BYTES else None)


def main():
    raw = yaml.safe_load((ROOT / 'tessera-plugin.yaml').read_text())
    english = json.loads((ROOT / 'translations' / 'en.json').read_text())
    manifest = pm.check(raw, english)
    budget = sizes.X_BUDGET - sizes.json_size(OPTIONS)
    print(f'The Tessera app\'s code from {APP}; a tile\'s data has {budget} bytes beside its options.')
    for name in STATIONS:
        print(f'\n{name}')
        spec, size, data = fetch(manifest, 'stops', {'search': name})
        choices = plugin_fetch.apply_choices(spec['map'], data) if data is not None else []
        expect(bool(choices), f'the search finds it ({len(choices)} stops)')
        if not choices:
            continue
        stop = next((c for c in choices if c['label'].startswith(name)), choices[0])
        expect(bool(pm.ASKED_VALUE.match(stop['value'])),
               f'its id {stop["value"]!r} is a value the app takes for the second stop')

        spec, size, data = fetch(manifest, 'lines', {'stop': stop['value']})
        expect(size <= plugin_fetch.MAX_BYTES, f'the list of lines: {kb(size)} of at most 64')
        lines = plugin_fetch.apply_choices(spec['map'], data) if data is not None else []
        expect(bool(lines), f'the list of lines has {len(lines)} lines and directions')
        bad = [c['value'] for c in lines if not LINE_VALUE.match(c['value'])]
        expect(not bad, f'each is a line and a direction ("U7 0"){": not " + ", ".join(bad[:3]) if bad else ""}')

        spec, size, data = fetch(manifest, 'departures', {'stop': stop['value']})
        expect(size <= plugin_fetch.MAX_BYTES, f'its departures: {kb(size)} of at most 64')
        mapped = plugin_fetch.apply_map(spec['map'], data, zone=ZONE) if data is not None else {'items': []}
        sent = sizes.fitted_data(mapped, budget)
        kept = len(sent.get('items') or [])
        expect(kept >= min(ROWS, len(mapped['items'])) and kept > 0,
               f'as the first stop: {kept} of {len(mapped["items"])} departures fit the tile\'s message')

        spec = next(f for f in manifest['fetch'] if f['id'] == 'departures_2')
        answer = sizes.bounded(plugin_fetch.apply_map(spec['map'], data, {'stop': stop['value']}, zone=ZONE), mapped=True) \
            if data is not None else None
        kept = len((answer or {}).get('items') or [])
        expect(kept >= min(ROWS, len(mapped['items'])) and kept > 0,
               f'as the second stop: {kept} departures fit the answer to the screen')
        items = (answer or {}).get('items') or []
        expect(all(isinstance(i.get('at'), int) and i.get('line') for i in items), 'each has a line and a time')

    print()
    if failures:
        print(f'{len(failures)} failed')
        return 1
    print('test_fetches: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
