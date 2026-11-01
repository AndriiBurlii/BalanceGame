#!/usr/bin/env python3
"""Extract actual MCU aggregates; never infer success from scheduled actions."""
import argparse
import hashlib
import json
from pathlib import Path
import re
parser = argparse.ArgumentParser()
parser.add_argument('log', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
text = args.log.read_bytes().decode('ascii', 'replace')
def fields(line):
    result = {}
    for key, value in re.findall(r'(\w+)=([^\s]+)', line):
        result[key] = int(value) if re.fullmatch(r'-?\d+', value) else value
    return result
result = {'input': str(args.log), 'sha256': hashlib.sha256(args.log.read_bytes()).hexdigest(),
          'scope': 'MCU-sourced UART fields; host receipt timestamps are not execution timings',
          'builds': [], 'snapshots': [], 'button_events': [], 'outcomes': {}}
snapshot = None
for line in text.splitlines():
    if line.startswith('BalanceGame build='): result['builds'].append(fields(line))
    if line.startswith('MEASURE '):
        snapshot = {'measure':fields(line),'tasks':[]}; result['snapshots'].append(snapshot)
    elif snapshot is not None and line.startswith('STAT '): snapshot['tasks'].append(fields(line))
    elif snapshot is not None and line.startswith('EVENT '): snapshot['events'] = fields(line)
    elif snapshot is not None and line.startswith('STORE '): snapshot['store'] = fields(line)
    elif line.startswith('EVT button_edge_us='): result['button_events'].append(fields(line))
    if line.startswith('result '):
        outcome = fields(line).get('outcome','unknown')
        result['outcomes'][outcome] = result['outcomes'].get(outcome,0)+1
result['complete_snapshot_count'] = sum(len(s['tasks']) == 10 for s in result['snapshots'])
result['unproven'] = ['physical timing/power', 'UART wire response deadline without VCD correlation',
                     'S2 >=3600 MCU seconds unless window_us proves it']
args.output.write_text(json.dumps(result, indent=2)+'\n')
print(json.dumps({k:result[k] for k in ['complete_snapshot_count','outcomes']}, indent=2))
