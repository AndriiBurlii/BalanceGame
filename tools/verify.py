#!/usr/bin/env python3
"""Run two clean firmware builds and record actual provenance. Requires Docker."""
from pathlib import Path
import argparse
import datetime
import hashlib
import json
import shutil
import subprocess
from source_id import source_id, firmware_files, root

destination = root / 'docs/validation'
parser = argparse.ArgumentParser()
parser.add_argument('--raw-logs', type=Path, help='Optional private directory for unredacted original logs')
options = parser.parse_args()
if options.raw_logs:
    options.raw_logs.mkdir(parents=True, exist_ok=True)
destination.mkdir(exist_ok=True)
started = datetime.datetime.now().astimezone().isoformat()
result = {'started_at': started, 'source_id': source_id(),
          'source_commit': subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip(),
          'physical_hardware_tested': False,
          'wokwi': {'state': 'not_run', 'reason': 'This runner checks builds and host logic; launch Wokwi independently'},
          'pulseview': {'state': 'not_run', 'reason': 'This runner does not acquire or inspect digital signals'},
          'persistent_storage': 'Deferred to Lab 3; RAM clears on reset', 'steps': []}
manifest = {str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in firmware_files()}
(destination/'sources.json').write_text(json.dumps(manifest,indent=2)+'\n')
host_paths = sorted((root/'tests').glob('*.c')) + sorted((root/'tests/fixtures').glob('*.h')) + [root/'tests/Makefile',
    root/'tools/check_project.py', root/'tools/coverage.py', Path(__file__).resolve()]
(destination/'host-inputs.json').write_text(json.dumps(
    {str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in host_paths},
    indent=2)+'\n')

def run(name, command):
    with (destination/(name+'.log')).open('w') as log:
        log.write('started_at='+datetime.datetime.now().astimezone().isoformat()+'\n')
        log.write('command='+json.dumps(command)+'\n');log.flush()
        process = subprocess.run(command,cwd=root,stdout=log,stderr=subprocess.STDOUT)
    path = destination/(name+'.log')
    raw = path.read_bytes()
    if options.raw_logs:
        (options.raw_logs/path.name).write_bytes(raw)
    path.write_text(raw.decode().replace(str(root), '<project>'))
    result['steps'].append({'name':name,'command':command,'exit_code':process.returncode,
                            'raw_sha256':hashlib.sha256(raw).hexdigest(),
                            'published_log_sha256':hashlib.sha256(path.read_bytes()).hexdigest()})
    (destination/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    if process.returncode: raise SystemExit(name+' failed')

hashes = []
for number in (1,2):
    run('clean-'+str(number),['make','--no-print-directory','clean'])
    run('build-'+str(number),['make','--no-print-directory','build'])
    values = {extension:hashlib.sha256((root/'firmware/build'/('firmware.'+extension)).read_bytes()).hexdigest()
              for extension in ('elf','hex','bin')}
    hashes.append(values)
    (destination/('build-'+str(number)+'.sha256')).write_text(
        ''.join(value+'  firmware/build/firmware.'+key+'\n' for key,value in values.items()))
result['reproducible'] = hashes[0] == hashes[1]
assert result['reproducible'], 'Firmware builds differ'
run('host-tests',['make','--no-print-directory','test','sanitize'])
run('linux-tests',['make','--no-print-directory','test-linux'])
run('coverage',['make','--no-print-directory','coverage'])
coverage = next((root/'tests/build').glob('coverage-Linux-*/coverage.json'))
shutil.copy2(coverage,destination/'coverage.json')
environment = []
for command in (['uname','-sm'],['docker','version'],['docker','image','inspect','balancegame-build:local','--format','{{.Id}}'],
                ['docker','run','--rm','balancegame-build:local','arm-none-eabi-gcc','--version']):
    environment.append('$ '+' '.join(command)+'\n'+subprocess.check_output(command,cwd=root,text=True))
(destination/'environment.txt').write_text('\n'.join(environment))
result['finished_at'] = datetime.datetime.now().astimezone().isoformat()
result['firmware_sha256'] = hashes[1]
result['status'] = 'Build and host checks passed; simulation and signal verification incomplete'
(destination/'result.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result,indent=2))
