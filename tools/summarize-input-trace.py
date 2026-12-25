#!/usr/bin/env python3
"""Report nearest-rank desktop spans in microseconds, one isolated run."""
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import sys

samples = defaultdict(list)
stalls = Counter()
counts = Counter()
starts = {}
scenario = 'startup'
feedback = {'keyboard': ('key', 'XMMS_Player'), 'playlist': ('key', 'XMMS_Playlist'),
            'menu': ('press', 'menu'), 'dock': ('press', 'icon'), 'dialog': ('key', 'settings')}
rows = sorted(map(json.loads, Path(sys.argv[1]).read_text().splitlines()), key=lambda e: e['ts'])
for row in rows:
    stage, detail, ts = row['stage'], row.get('detail', ''), row['ts']
    if stage == 'scenario':
        scenario = detail
        counts[scenario] += 1
        continue
    fields = dict(f.split('=', 1) for f in detail.replace(',', ' ').split() if '=' in f)
    if 'waited_us' in fields:
        name = stage.removesuffix('.end')
        if name in ('input.dispatch', 'cover.move'):
            name += '.' + scenario
        samples[name].append(int(fields['waited_us']))
    if 'stall' in fields:
        stalls[fields['stall']] += 1
    if stage == 'input.arrive':
        age = int(fields['age_us'])
        if age >= 0:
            samples['age.' + scenario].append(age)
        if scenario in feedback and fields['kind'] == feedback[scenario][0]:
            starts[scenario] = ts
    if stage in ('input.draw', 'input.paint', 'input.after-paint'):
        counts[stage + '.' + detail] += 1
        if scenario in starts and detail == feedback[scenario][1] and stage != 'input.draw':
            samples['next-frame.' + scenario].append(ts - starts.pop(scenario))

print('span n p50 p95 p99 max (us)')
for name, values in sorted(samples.items()):
    values.sort()
    print(name, len(values), *(values[math.ceil(p * len(values)) - 1] for p in (.5, .95, .99, 1)))
print('callbacks', dict(stalls))
print('counts', dict(counts))
missing = [name for name in feedback if not samples['next-frame.' + name]]
missing += [name for name in ('visible', 'partial', 'hidden') if not samples['cover.move.' + name]]
if missing or not counts['done']:
    sys.exit(f'Incomplete run: missing {missing}, done={counts["done"]}')
