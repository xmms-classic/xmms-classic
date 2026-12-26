#!/usr/bin/env python3
"""Print nearest-rank visualization timings from one isolated batch."""
import json
import math
import re
import sys
from collections import defaultdict
from pathlib import Path


def report(mode, events):
    events = [e for e in events if e["stage"].startswith("vis.")]
    transitions = [e for e in events if e["stage"] == "vis.fullscreen"]
    times = defaultdict(list)
    spans = defaultdict(list)
    for event in sorted(events, key=lambda e: e['ts']):
        if event['corr'] != mode:
            raise ValueError('mixed runs')
        stage = event['stage'].removeprefix('vis.')
        times[stage].append(event['ts'])
        detail = event.get('detail', '')
        cost = re.search(r'waited_us=(\d+)', detail)
        if cost:
            cost = int(cost.group(1))
            if stage in ('egl.draw', 'egl.read', 'texture') and len(times[stage]) == 1:
                stage += '.first'
            spans[stage].append(cost)
    states = {e['detail'] for e in transitions}
    required = ['audio-arrival', 'capture', 'draw', 'pixels']
    if mode == 'classic':
        required.append('plugin-callback')
    else:
        required += ['socket-serve', 'client.socket-wait', 'client.dispatch',
                     'gl.shader', 'gl.ticker-upload', 'client.first-frame']
        required += ['gl.frame'] if mode == 'direct' else ['egl.read', 'texture']
        if not {'requested=on', 'requested=off', 'state=1', 'state=0'} <= states:
            raise ValueError('incomplete fullscreen transition')
        for key in ('title-changed', 'resize', 'fullscreen'):
            if len(times[key]) < 2:
                raise ValueError(f'{mode}: missing transition {key}')
    for key in required:
        if not times[key]:
            raise ValueError(f'{mode}: missing {key}')
    for key in ('audio-arrival', 'dispatch', 'draw', 'client.dispatch',
                'gl.frame', 'texture', 'pixels'):
        seq = times[key][1:] if key == 'texture' else times[key]
        if len(seq) > 1:
            spans[key + ' interval'] = [b - a for a, b in zip(seq, seq[1:])]
    print(f'\n### {mode}\n')
    print(f"Pending frames replaced: {len(times['replaced'])}. Failed polls: {len(times['poll-failed'])}.\n")
    print('| ms | n | p50 | p95 | p99 | max | >1 s |')
    print('|---|---:|---:|---:|---:|---:|---:|')
    for name, samples in sorted(spans.items()):
        samples.sort()
        n = len(samples)
        values = [samples[math.ceil(n * q / 100) - 1] for q in (50, 95, 99, 100)]
        row = ' | '.join(f'{v / 1000:.3f}' for v in values)
        print(f'| {name} | {n} | {row} | {sum(v > 1000000 for v in samples)} |')


if __name__ == '__main__':
    for mode in ('classic', 'direct', 'egl'):
        with (Path(sys.argv[1]) / (mode + '.jsonl')).open() as stream:
            report(mode, map(json.loads, stream))
