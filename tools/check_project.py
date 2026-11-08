#!/usr/bin/env python3
"""Check BalanceGame's portable module boundaries and vendored ADC manifest.

The ADC vendor hashes are the local baseline declared in docs/adc-vendor-manifest.json;
they check for drift, not independent proof of origin. Functional rules are tested in C.
"""
from pathlib import Path
import hashlib
import json
import re

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = ROOT / 'firmware'
STANDARD = {'stdbool.h', 'stdint.h', 'stddef.h', 'string.h', 'math.h',
            'stdio.h', 'limits.h', 'stdlib.h'}
# Allowed product dependencies, not a global allowlist: game cannot import history,
# and persistence cannot acquire sensors or hardware by including another module.
MODULES = {
    'game': {'game.h'},
    'pose': {'pose.h'},
    'difficulty': {'difficulty.h', 'pose.h'},
    'button': {'button.h'},
    'history': {'history.h', 'game.h'},
    'score_store': {'score_store.h', 'history.h'},
    'mpu6050': {'mpu6050.h'},
}

def fail(message):
    raise SystemExit(f'BalanceGame project check: {message}')

def check_boundaries():
    seen = set()
    for directory in (FIRMWARE / 'App', FIRMWARE / 'Devices'):
        for path in sorted(directory.glob('*.[ch]')):
            module = path.stem
            if module not in MODULES:
                fail(f'unclassified portable module {path.relative_to(ROOT)}')
            seen.add(module)
            source = path.read_text()
            includes = set(re.findall(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', source, re.M))
            unexpected = includes - STANDARD - MODULES[module]
            if unexpected:
                fail(f'{path.relative_to(ROOT)}: disallowed includes {sorted(unexpected)}')
            if re.search(r'\bHAL_|\bGPIO[A-F]\b|stm32c0xx', source):
                fail(f'{path.relative_to(ROOT)} depends on hardware HAL')
    if seen != MODULES.keys():
        fail(f'missing modules {sorted(MODULES.keys() - seen)}')

def check_product_wiring():
    runtime = (FIRMWARE / 'Platform/runtime.c').read_text()
    requirements = {
        'difficulty snapshot for start': r'difficulty_for_start\s*\(',
        'game owner': r'game_start\s*\(',
        'history update': r'history_append\s*\(',
        'journal submission': r'score_store_submit\s*\(',
        'journal progression': r'score_store_step\s*\(',
        'IMU sampling': r'board_imu_poll\s*\(',
    }
    for description, pattern in requirements.items():
        if not re.search(pattern, runtime):
            fail(f'runtime missing {description}')
    main = (FIRMWARE / 'Core/Src/main.c').read_text()
    if not re.search(r'while\s*\(\s*1\s*\)[\s\S]*?runtime_poll\s*\(', main):
        fail('main must call runtime_poll in the super-loop')
    if 'HAL_Delay(1000)' in main:
        fail('blocking template delay present in main')
    make = (ROOT / 'tests/Makefile').read_text()
    for name in ('test_game', 'test_pose', 'test_difficulty', 'test_driver', 'test_runtime', 'test_store'):
        if not (ROOT / 'tests' / f'{name}.c').is_file() or name not in make:
            fail(f'missing registered suite {name}')

def check_vendor():
    vendor = FIRMWARE / 'Drivers/STM32C0xx_HAL_Driver'
    if not (vendor / 'Inc/stm32c0xx_hal_adc.h').is_file():
        fail('ADC vendor header missing')
    manifest = json.loads((ROOT / 'docs/adc-vendor-manifest.json').read_text())
    for relative, expected in manifest['files'].items():
        path = vendor / relative
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            fail(f'ADC vendor baseline differs: {relative}')

if __name__ == '__main__':
    check_boundaries()
    check_product_wiring()
    check_vendor()
    print('BalanceGame module boundaries, super-loop wiring, suites and ADC vendor hashes: PASS')
