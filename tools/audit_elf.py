#!/usr/bin/env python3
"""Verify the actual output ELF and record facts tied to its SHA256."""
import hashlib,json,struct,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def verify_elf():
    p=ROOT/'out/libmodloader.so';data=p.read_bytes()
    assert data[:6]==b'\x7fELF\x02\x01'and struct.unpack_from('<HH',data,16)==(3,183)
    offset=struct.unpack_from('<Q',data,32)[0];size,count=struct.unpack_from('<HH',data,54)
    headers=[struct.unpack_from('<IIQQQQQQ',data,offset+i*size)for i in range(count)]
    loads=[h for h in headers if h[0]==1];stack=[h for h in headers if h[0]==0x6474e551]
    assert loads and all(h[7]==16384 and h[2]%h[7]==h[3]%h[7]for h in loads)
    assert len(stack)==1 and not stack[0][1]&1
    assert any(h[0]==0x6474e552 for h in headers)
    dynamic=subprocess.check_output(['readelf','-dW',str(p)],text=True)
    assert 'BIND_NOW'in dynamic and '(INIT_ARRAY)'in dynamic and '(INIT_ARRAYSZ)'in dynamic
    assert '(SONAME)'in dynamic and '[libmodloader.so]'in dynamic
    needed=[line.split('[')[1].split(']')[0]for line in dynamic.splitlines()if '(NEEDED)'in line]
    assert set(needed)=={'libc.so','libm.so','libdl.so','liblog.so'}
    report={'passed':True,'machine':'AArch64','type':'DYN','load_alignment':16384,'load_segments':len(loads),
        'stack_executable':False,'relro':True,'bind_now':True,'constructor_init_array':True,
        'needed':needed,'device_execution':False,'sha256':hashlib.sha256(data).hexdigest()}
    (ROOT/'validation').mkdir(exist_ok=True)
    (ROOT/'validation/elf_audit.json').write_text(json.dumps(report,indent=2)+'\n')
    return report
if __name__=='__main__':
    print(json.dumps(verify_elf(),indent=2))
