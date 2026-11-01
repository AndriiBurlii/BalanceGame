#!/usr/bin/env python3
"""Create UART schedules. Creating a schedule is not a simulation result."""
from pathlib import Path
import argparse
import json

parser = argparse.ArgumentParser()
parser.add_argument('scenario', choices=['S1', 'S2', 'S3', 'boundary', 'fault', 'power'])
parser.add_argument('output', type=Path)
args = parser.parse_args()
events = []
def send(at, text):
    events.append({'after_seconds': at, 'text': text})
send(0.5, 'rig off')
send(0.7, 'load 20')
send(0.9, 'quiet off')
if args.scenario == 'S1':
    send(1.5, 'stats reset')
    send(92, 'stats')
    send(96, 'status')
elif args.scenario == 'S2':
    send(1, 'calibrate')
    send(3, 'stats reset')
    for second in range(5, 3606, 30):
        send(second, 'start')
        send(second + 24, 'status')
        if second % 300 == 5:
            send(second + 25, 'export')
    send(3610, 'stats')
    send(3614, 'export')
elif args.scenario == 'S3':
    send(1, 'calibrate')
    send(3, 'rig on')
    send(20, 'rig off')
    send(20.5, 'abort')
    send(22, 'stats reset')
    send(22.5, 'rig on')
    for index in range(1200):
        second = 23 + index * .05
        send(second, 'status' if index % 4 else 'export')
    send(83.2, 'rig off')
    send(83.5, 'abort')
    send(86, 'stats')
    send(90, 'export')
elif args.scenario == 'boundary':
    send(1, 'calibrate')
    for index, period in enumerate([20, 10, 5, 2, 1]):
        start = 3 + index * 25
        send(start, f'load {period}')
        send(start + .5, 'stats reset')
        send(start + 21, 'stats')
    send(129, 'load 20')
elif args.scenario == 'fault':
    send(1, 'calibrate'); send(3, 'start'); send(6, 'imuaddr 0x69')
    send(9, 'stats'); send(12, 'imuaddr 0x68'); send(13, 'start')
    send(14, 'calibrate'); send(16, 'start'); send(18, 'abort')
    send(20, 'stats'); send(24, 'export')
else:
    send(1, 'calibrate'); send(3, 'start'); send(3.5, 'abort')
    for index, phase in enumerate(['body', 'commit']):
        start = 5 + index * 5
        send(start, f'cut {phase}'); send(start+.2, 'start'); send(start+.5, 'abort')
        send(start+1.5, 'stats'); send(start+2, 'recover'); send(start+3, 'export')
    send(16, 'reset'); send(19, 'status'); send(20, 'export')
events.sort(key=lambda e: e['after_seconds'])
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(events, indent=2)+'\n')
print(f'{args.scenario}: {len(events)} scheduled commands, last at {events[-1]["after_seconds"]} host seconds; not yet executed')
