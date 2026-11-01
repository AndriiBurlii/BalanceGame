#!/usr/bin/env python3
"""Read post-LTO DWARF call-frame information. This is not a runtime watermark."""
import argparse
import hashlib
import json
from pathlib import Path
from elftools.elf.elffile import ELFFile
from elftools.dwarf.callframe import FDE
parser = argparse.ArgumentParser()
parser.add_argument('elf', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
with args.elf.open('rb') as source:
    elf = ELFFile(source)
    symbols = elf.get_section_by_name('.symtab')
    names = {s['st_value'] & ~1:s.name for s in symbols.iter_symbols() if s['st_info']['type']=='STT_FUNC'}
    frames = []
    for entry in elf.get_dwarf_info().CFI_entries():
        if not isinstance(entry,FDE): continue
        address = entry['initial_location']
        offsets = [row['cfa'].offset for row in entry.get_decoded().table if row.get('cfa') and row['cfa'].offset is not None]
        frames.append({'address':hex(address),'name':names.get(address,'unresolved'),'max_cfa_offset':max(offsets,default=0)})
    functions = [s.name for s in symbols.iter_symbols() if s['st_info']['type']=='STT_FUNC' and s['st_size']]
    covered = {f['name'] for f in frames}
    sections = {s.name:s['sh_size'] for s in elf.iter_sections() if s['sh_flags'] & 2}
result={'elf_sha256':hashlib.sha256(args.elf.read_bytes()).hexdigest(),
        'method':'Post-LTO DWARF CFI max CFA offset per function, not a call-chain total',
        'sections':sections,'frames':sorted(frames,key=lambda f:f['max_cfa_offset'],reverse=True),
        'functions_without_cfi':sorted(set(functions)-covered),
        'limitations':['No whole-program bound without indirect-call/library/IRQ call chains',
                       'Cortex-M exception entry stacks 32 bytes plus possible 4-byte alignment per nested entry',
                       'Runtime watermark must still be measured on the actual MCU/Wokwi path']}
args.output.write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({'largest_frames':result['frames'][:8],'missing_cfi':len(result['functions_without_cfi'])},indent=2))
