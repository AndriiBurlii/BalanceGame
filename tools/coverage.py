#!/usr/bin/env python3
"""Run portable suites with GCC coverage and report via gcovr 7.2 (BSD-3-Clause)."""
from pathlib import Path
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
folder = root / 'tests' / 'build' / 'gcovr'
if folder.exists(): shutil.rmtree(folder)  # only this generated report directory
folder.mkdir(parents=True)
flags = '-std=c11 -O0 -g -Wall -Wextra -Werror --coverage -fprofile-abs-path'
subprocess.run(['make', '-C', str(root/'tests'), 'test', 'BUILD=build/gcovr', f'CFLAGS={flags}'], check=True)
command = [sys.executable, '-m', 'gcovr', '--root', str(root), '--object-directory', str(folder),
           '--filter', str(root) + r'/firmware/(App|Devices)/.*\.c$',
           '--filter', str(root) + r'/firmware/Platform/tx_stream\.c$',
           '--json-summary-pretty', '--json-summary', str(folder/'coverage.json'),
           '--fail-under-line', '85', '--fail-under-branch', '70', '--print-summary', str(folder)]
subprocess.run(command, cwd=root/'tests', check=True)
