#!/usr/bin/env python3
"""Decode captured mode-0 SPI edges. No expected transactions are inserted."""
import argparse
import hashlib
import json
from pathlib import Path
from analyze_vcd import at, read_vcd


def decode(traces):
    cs, clock = traces['SPI_CS'], traces['SPI_SCK']
    frames = []
    active = None
    previous_cs = 1
    intervals = []
    for time, value in zip(*cs):
        if previous_cs and not value:
            active = time
        elif not previous_cs and value and active is not None:
            intervals.append((active, time))
            active = None
        previous_cs = value
    edge = 0
    for begin, end in intervals:
        output, received = [], []
        mosi = miso = bits = 0
        while edge < len(clock[0]) and clock[0][edge] < begin:
            edge += 1
        while edge < len(clock[0]) and clock[0][edge] < end:
            time, value = clock[0][edge], clock[1][edge]
            if value:
                mosi = (mosi << 1) | at(traces['SPI_MOSI'], time)
                miso = (miso << 1) | at(traces['SPI_MISO'], time)
                bits += 1
                if bits == 8:
                    output.append(mosi)
                    received.append(miso)
                    mosi = miso = bits = 0
            edge += 1
        frames.append({'start_ns': begin, 'end_ns': end, 'mosi': bytes(output).hex(),
                       'miso': bytes(received).hex(), 'incomplete_bits': bits})
    return frames


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('vcd', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    traces, end = read_vcd(args.vcd)
    result = {'source_sha256': hashlib.sha256(args.vcd.read_bytes()).hexdigest(),
              'duration_ns': end, 'mode': 0, 'frames': decode(traces)}
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(len(result['frames']), 'captured SPI frames')
