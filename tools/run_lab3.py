#!/usr/bin/env python3
"""Run a prepared schedule against the actual MCU UART, paced by MCU t_ms.

The serial server must already belong to this task. Never starts a GUI session.
"""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import re
import time
import serial
parser = argparse.ArgumentParser()
parser.add_argument('--port', type=int, default=4504)
parser.add_argument('--schedule', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--wall-limit', type=float, default=14400)
args = parser.parse_args()
schedule = json.loads(args.schedule.read_text())
if schedule != sorted(schedule, key=lambda e:e['after_seconds']): raise ValueError('schedule must be sorted')
args.output.parent.mkdir(parents=True, exist_ok=True)
if args.output.exists(): raise FileExistsError(args.output)
base = current = None
first = None
elapsed_before_reset = 0
reset_pending = False
resets = 0
events = []
started = datetime.datetime.now().astimezone().isoformat()
wall = time.monotonic()
pending = bytearray()
last_command = 0
end_reason = 'wall_limit'
last_due = schedule[-1]['after_seconds']
try:
    with serial.serial_for_url(f'rfc2217://localhost:{args.port}',baudrate=115200,timeout=.1) as port, args.output.open('xb') as log:
        port.write(b'status\n')
        while time.monotonic()-wall < args.wall_limit:
            raw = port.read(port.in_waiting or 1)
            if raw:
                log.write(raw); log.flush(); pending.extend(raw)
                while b'\n' in pending:
                    raw_line, _, pending = pending.partition(b'\n'); pending = bytearray(pending)
                    line = raw_line.decode('ascii','replace')
                    m = re.search(r'(?:^|\s)t_ms=(\d+)',line)
                    if m:
                        observed = int(m[1])
                        if reset_pending and line.lstrip('\x00').startswith('BalanceGame build='):
                            elapsed_before_reset += (current-base)&0xffffffff
                            base = observed
                            resets += 1
                            reset_pending = False
                        current = observed
                        if base is None: base = first = current
            if current is None: continue
            elapsed = (elapsed_before_reset + ((current-base)&0xffffffff))/1000
            # Pace each complete command. A real backpressure delay is retained in provenance.
            if schedule and elapsed >= schedule[0]['after_seconds'] and time.monotonic()-last_command > .005:
                item = schedule.pop(0); port.write((item['text']+'\n').encode('ascii'))
                if item['text'] == 'reset': reset_pending = True
                events.append({'mcu_observed_ms':current,'relative_mcu_seconds':elapsed,
                               'wall_seconds':time.monotonic()-wall,'text':item['text']})
                last_command = time.monotonic()
            if not schedule and elapsed >= last_due+4:
                end_reason='schedule_complete'; break
except Exception as error:
    end_reason=f'{type(error).__name__}: {error}'
finally:
    manifest={'started_at':started,'ended_at':datetime.datetime.now().astimezone().isoformat(),
        'port':args.port,'wall_seconds':time.monotonic()-wall,'mcu_start_ms':first,'mcu_end_ms':current,
        'reset_count':resets,'reset_pending':reset_pending,
        'end_reason':end_reason,'sent':events,'remaining':schedule,
        'schedule_sha256':hashlib.sha256(args.schedule.read_bytes()).hexdigest(),
        'log_sha256':hashlib.sha256(args.output.read_bytes()).hexdigest() if args.output.exists() else None,
        'timing_scope':'Schedule clock is observed MCU t_ms; host time only records test transport duration'}
    args.output.with_suffix('.session.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(end_reason, 'MCU',base,current,flush=True)
if end_reason!='schedule_complete' or reset_pending: raise SystemExit(1)
