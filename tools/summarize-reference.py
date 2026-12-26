#!/usr/bin/env python3
"""Report each reference run independently. Times are milliseconds."""

import json
import math
import re
import sys
from collections import defaultdict
from pathlib import Path
from statistics import pvariance


def summarize(directory):
    rows = sorted(
        map(json.loads, (directory / 'input.jsonl').read_text().splitlines()),
        key=lambda event: event['ts'],
    )
    samples = defaultdict(list)
    previous = {}
    arrivals = {}
    marks = {}
    phase = ''
    opening = ''
    for row in rows:
        ts, stage = row['ts'], row['stage']
        detail = row.get('detail', '')
        if stage == 'scenario':
            phase = detail
            marks[phase] = ts
            if phase.startswith('idle-'):
                print(directory.name, phase)
            if phase in ('cold', 'warm'):
                opening = phase
            start = {
                'mapped': 'start',
                'search': 'jump',
                'searched': 'search',
                'prefs-map': opening,
                'closed': 'ok',
                'reply': 'peer',
            }.get(phase)
            if start:
                samples[start + '-to-' + phase].append(ts - marks[start])
        if stage in ('prefs.first-frame', 'prefs.first-usable'):
            samples[opening + '-frame'].append(ts - marks[opening])
        if stage == 'input.draw' and (phase, detail) in (
            ('resize', 'cover'),
            ('scroll', 'XMMS_Playlist'),
        ):
            stage = phase + '.draw'
        if stage == 'ipc.request.done' and detail.startswith('cmd=62 '):
            stage = 'plugin.set-enabled'
        if stage in (
            'resize.draw',
            'scroll.draw',
            'cover.move',
            'vis.audio-arrival',
            'vis.gl.frame',
            'vis.pixels',
            'player.tick.begin',
            'cover.tick.begin',
            'vis.client.dispatch',
        ):
            if stage in previous:
                samples[stage + '.interval'].append(ts - previous[stage])
            previous[stage] = ts
        if stage == 'input.arrive':
            arrivals[re.search(r'id=(\d+)', detail)[1]] = phase
        match = re.search(r'waited_us=(\d+)', detail)
        if match:
            if stage == 'input.dispatch':
                stage += '.' + re.search(r'kind=(\w+)', detail)[1]
                origin = arrivals[re.search(r'id=(\d+)', detail)[1]]
                if origin in ('drag', 'resize'):
                    stage += '.' + origin
            if stage == 'prefs.apply.end':
                stage += '.' + phase
            samples[stage].append(int(match[1]))
        if stage in ('vis.poll-failed', 'vis.client.exit'):
            print(directory.name, (stage + ' ' + detail).rstrip())
    if 'done' not in marks:
        raise ValueError(f'{directory}: incomplete after {phase}')
    if directory.name.endswith('-off') and any(row['stage'] != 'scenario' for row in rows):
        raise ValueError(f'{directory}: trace events in control')
    if 'cold-frame' in samples and len(samples.get('plugin.set-enabled', [])) != 2:
        raise ValueError(f'{directory}: missing plugin edit')
    for name, data in sorted(samples.items()):
        data.sort()
        if data[-1] > 1000000:
            print(directory.name, name, 'outliers-ms', *(x / 1000 for x in data if x > 1000000))
        ranks = [data[math.ceil(len(data) * p) - 1] / 1000 for p in (0.5, 0.95, 0.99, 1)]
        print(
            directory.name,
            name,
            len(data),
            *ranks,
            round(pvariance(data) / 1e6, 4),
            *(
                sum(x > cutoff for x in data)
                for cutoff in (8000, 16000, 16667, 50000, 100000, 1000000)
            ),
        )
    for line in (directory / 'run.log').read_text().splitlines():
        if line.startswith('sink '):
            print(directory.name, line)


print('run span n p50 p95 p99 max variance >8 >16 >16.667 >50 >100 >1000')
for path in sys.argv[1:]:
    summarize(Path(path))
