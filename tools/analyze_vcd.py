#!/usr/bin/env python3
"""Inspect BalanceGame captures using PyVCD; retain timing and source identity.

PyVCD 0.4.1 (MIT), https://github.com/westerndigitalcorporation/pyvcd.
UART/I2C interpretation and the measurement summaries are local to this tool.
"""
import argparse
from array import array
from bisect import bisect_right
from collections import deque
import gzip
import hashlib
import heapq
import json
from pathlib import Path
import statistics
from vcd import VCDWriter
from vcd.reader import TokenKind, tokenize


def read_vcd(path):
    """Read one-bit channels in a 1 ns VCD, rejecting unknown logic values."""
    traces, names, now, scale_ok = {}, {}, 0, False
    opener = gzip.open if Path(path).suffix == '.gz' else open
    with opener(path, 'rb') as source:
        for token in tokenize(source):
            if token.kind is TokenKind.TIMESCALE:
                scale_ok = token.timescale.magnitude.value == 1 and token.timescale.unit.value == 'ns'
            elif token.kind is TokenKind.VAR and token.var.size == 1:
                names[token.var.id_code] = token.var.reference
                traces[token.var.reference] = (array('Q'), array('B'))
            elif token.kind is TokenKind.CHANGE_TIME:
                now = token.time_change
            elif token.kind is TokenKind.CHANGE_SCALAR and token.scalar_change.id_code in names:
                change = token.scalar_change
                if change.value not in ('0', '1'):
                    raise ValueError(f'Unknown signal value {change.value} at {now} ns')
                times, values = traces[names[change.id_code]]
                value = int(change.value)
                if times and times[-1] == now:
                    values[-1] = value
                elif not values or values[-1] != value:
                    times.append(now); values.append(value)
    if not scale_ok: raise ValueError('Only 1 ns VCD captures are supported')
    return traces, now


def at(trace, time):
    index = bisect_right(trace[0], time) - 1
    if index < 0: raise ValueError('No signal value at requested time')
    return trace[1][index]


def uart(trace, baud=115200):
    """Decode 8N1 at bit centres. Timestamps mark starts of complete lines."""
    times, values = trace
    bit_ns = 1e9 / baud
    ready_at = 0
    line, line_start, result = bytearray(), None, []
    for index in range(1, len(times)):
        start = times[index]
        if values[index-1] != 1 or values[index] != 0 or start < ready_at:
            continue
        if start + 10 * bit_ns > times[-1]: break
        if at(trace, start + bit_ns * 0.5) or not at(trace, start + bit_ns * 9.5):
            continue
        byte = 0
        for bit in range(8): byte |= at(trace, start + bit_ns * (bit + 1.5)) << bit
        ready_at = start + bit_ns * 9.75
        if line_start is None: line_start = start
        if byte == 10:
            result.append({'time_ns': line_start, 'text': line.decode('ascii', 'replace').rstrip('\r')})
            line.clear(); line_start = None
        else: line.append(byte)
    return result


def i2c(scl, sda):
    """Report addressed frames and ACK bits from observed edges, not intentions."""
    events = heapq.merge(((t, 0, v) for t, v in zip(*scl)),
                         ((t, 1, v) for t, v in zip(*sda)))
    clock = data = 1
    bits, current, result = deque(), None, []
    for time, signal, level in events:
        if signal == 1:
            if clock and level != data:
                if level == 0:
                    if current is not None:
                        current.update(end_ns=time, end='RESTART'); result.append(current)
                    current = {'start_ns': time, 'bytes': [], 'acks': [], 'byte_end_ns': []}
                    bits.clear()
                elif current is not None:
                    current.update(end_ns=time, end='STOP'); result.append(current); current = None
            data = level
        else:
            if current is not None and not clock and level:
                bits.append(data)
                if len(bits) == 9:
                    octet = 0
                    for _ in range(8): octet = (octet << 1) | bits.popleft()
                    current['bytes'].append(octet); current['acks'].append(bits.popleft() == 0)
                    current['byte_end_ns'].append(time)
            clock = level
    return result


def pulses(trace):
    started, result = None, []
    for time, value in zip(*trace):
        if value: started = time
        elif started is not None:
            result.append({'start_ns': started, 'width_ns': time-started}); started = None
    return result


def clip(traces, source, output, start, end):
    if not 0 <= start < end: raise ValueError('Invalid interval')
    output.parent.mkdir(parents=True, exist_ok=True)
    def channel_events(name, trace):
        return ((t-start, name, value) for t, value in zip(*trace) if start < t <= end)
    events = heapq.merge(*(channel_events(name, trace) for name, trace in traces.items()))
    with output.open('w') as target:
        with VCDWriter(target, timescale='1 ns', comment='Observed capture window') as writer:
            channels = {name: writer.register_var('logic', name, 'wire', size=1, init=at(trace, start))
                        for name, trace in traces.items()}
            for time, name, value in events: writer.change(channels[name], time, value)
    output.with_suffix('.origin.json').write_text(json.dumps({
        'source': source.name, 'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
        'start_ns': start, 'end_ns': end,
        'output_sha256': hashlib.sha256(output.read_bytes()).hexdigest()}, indent=2)+'\n')


def analyze(source, output, windows):
    traces, end = read_vcd(source)
    data = {'source': source.name, 'sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
            'end_ns': end, 'transitions': {name: len(trace[0]) for name, trace in traces.items()}}
    if 'SCL' in traces and 'SDA' in traces: data['transactions'] = i2c(traces['SCL'], traces['SDA'])
    for name in ('UART_TX', 'UART_RX'):
        if name in traces: data[name] = uart(traces[name])
    for name in ('BUTTON', 'ADC_MARK', 'HOLD_LED', 'IMU_MARK'):
        if name in traces: data[name+'_pulses'] = pulses(traces[name])
    if 'SCL' in traces:
        rising = [t for t, v in zip(*traces['SCL']) if v]
        periods = [b-a for a, b in zip(rising, rising[1:]) if 1000 < b-a < 20000]
        if periods: data['scl_period_median_ns'] = statistics.median(periods)
    if data.get('ADC_MARK_pulses'):
        rows = data['ADC_MARK_pulses']
        if len(rows)>1: data['adc_period_median_ns'] = statistics.median(b['start_ns']-a['start_ns'] for a,b in zip(rows,rows[1:]))
        data['adc_marker_width_median_ns'] = statistics.median(row['width_ns'] for row in rows)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.with_suffix('.json').write_text(json.dumps(data, indent=2)+'\n')
    output.with_suffix('.uart.txt').write_text('\n'.join(f"{item['time_ns']/1e6:.6f} ms {item['text']}" for item in data.get('UART_TX', []))+'\n')
    for specification in windows:
        label, separator, interval = specification.partition(':')
        if not separator or not label or not label.replace('_', '').replace('-', '').isalnum():
            raise ValueError('Window name must contain only letters, digits, _ or -')
        first, last = interval.split(':')
        start_ns, end_ns = (round(float(value) * 1e6) for value in (first, last))
        if end_ns > end:
            raise ValueError('Window extends beyond the capture')
        destination = output.parent / f'{label}.vcd'
        clip(traces, source, destination, start_ns, end_ns)
    print(f'Analyzed {source.name}: {len(traces)} channels, {end} ns')


def main():
    command = argparse.ArgumentParser(description=__doc__)
    command.add_argument('source', type=Path)
    command.add_argument('--output', type=Path, required=True)
    command.add_argument('--window', action='append', default=[], metavar='NAME:START_MS:END_MS')
    options = command.parse_args()
    analyze(options.source, options.output, options.window)


if __name__ == '__main__':
    main()
