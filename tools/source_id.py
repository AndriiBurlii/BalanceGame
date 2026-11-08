#!/usr/bin/env python3
"""Content identity of firmware inputs, independent of Git metadata and reports."""
from pathlib import Path
import hashlib

root = Path(__file__).resolve().parents[1]
def firmware_files():
    paths = [p for p in (root / 'firmware').rglob('*') if p.is_file()
             and not any(part == 'build' or part.startswith('build-')
                         for part in p.relative_to(root / 'firmware').parts)]
    simulation = [p for p in (root / 'sim').glob('*') if p.is_file()]
    return sorted(paths + simulation + [root / 'diagram.json', root / 'wokwi.toml', Path(__file__).resolve()])

def source_id():
    digest = hashlib.sha256()
    for path in firmware_files():
        digest.update(str(path.relative_to(root)).encode() + b'\0')
        digest.update(path.read_bytes())
    return digest.hexdigest()

if __name__ == '__main__':
    print(source_id()[:12])
