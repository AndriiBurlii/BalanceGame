#!/usr/bin/env python3
"""Correlate captured button edges, response transitions and UART exports."""
import argparse
import hashlib
import json
import math
from pathlib import Path
from analyze_vcd import read_vcd, uart

parser = argparse.ArgumentParser()
parser.add_argument('vcd', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
traces, end = read_vcd(args.vcd)
lines = uart(traces['UART_TX'])
exports = []
begin = None
for line in lines:
    if line['text'].startswith('export=begin'):
        begin = line['time_ns']
    elif line['text'].startswith('export=end') and begin is not None:
        exports.append((begin, line['time_ns']))
        begin = None
buttons = [traces['BUTTON'][0][i] for i in range(1, len(traces['BUTTON'][0]))
           if traces['BUTTON'][1][i-1] == 0 and traces['BUTTON'][1][i] == 1]
response = list(traces['RESPONSE'][0])[1:]
events = []
j = 0
for i, edge in enumerate(buttons):
    while j < len(response) and response[j] < edge:
        j += 1
    next_edge = buttons[i + 1] if i + 1 < len(buttons) else end
    if j < len(response) and response[j] < next_edge:
        reacted = response[j]
        events.append({'edge_ns': edge, 'response_ns': reacted,
                       'edge_to_response_us': (reacted-edge)/1000,
                       'during_export': any(a <= edge <= b for a, b in exports)})
        j += 1
latencies = sorted(x['edge_to_response_us'] for x in events)
result = {'vcd_sha256': hashlib.sha256(args.vcd.read_bytes()).hexdigest(),
          'duration_ns': end, 'button_rises': len(buttons), 'paired_responses': len(events),
          'unpaired_rises': len(buttons)-len(events), 'completed_exports': len(exports),
          'events_during_export': sum(x['during_export'] for x in events),
          'max_us': max(latencies) if latencies else None,
          'p99_us': latencies[math.ceil(.99*len(latencies))-1] if latencies else None,
          'definition': 'BUTTON rising edge to next RESPONSE transition; includes debounce. '
                        'Export interval is from start of decoded begin line to start of end line.',
          'events': events}
args.output.write_text(json.dumps(result, indent=2)+'\n')
print('button rises', len(buttons), 'paired', len(events),
      'during complete export', result['events_during_export'])
