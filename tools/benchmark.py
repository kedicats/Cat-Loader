#!/usr/bin/env python3
"""Compare identical callback/bridge workloads with lookup cache enabled/disabled."""
import argparse,json,os,subprocess,time,statistics,hashlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
source_hashes={str(s.relative_to(ROOT)):hashlib.sha256(s.read_bytes()).hexdigest()
               for s in sorted((ROOT/'loader').rglob('*'))if s.is_file()}
p=argparse.ArgumentParser();p.add_argument('--quick',action='store_true');a=p.parse_args()
build=ROOT/'build/bench';build.mkdir(parents=True,exist_ok=True)
lua=ROOT/'third_party/lua-5.5.0/src'
flags=['gcc','-std=gnu11','-O2','-DNDEBUG','-I'+str(lua),'-I'+str(ROOT/'loader/src'),'-I'+str(ROOT),'-I'+str(ROOT/'third_party/miniz'),'-DMINIZ_NO_ZLIB_APIS','-DMINIZ_NO_DEFLATE_APIS']
# Keep assertions active: callback work and verification must never compile away.
flags.remove('-DNDEBUG')
sources=[s for s in sorted(lua.glob('*.c'))if s.name not in('lua.c','luac.c','onelua.c','ltests.c')]
def compile_one(src):
 obj=build/(src.stem+'.o');subprocess.run(flags+['-c',str(src),'-o',str(obj)],check=True,capture_output=True);return str(obj)
objects=list(ThreadPoolExecutor(max_workers=3).map(compile_one,sources))
extra=[str(ROOT/'loader/src/diagnostics.c'),str(ROOT/'loader/src/ukmap_core.c')]+[str(ROOT/'third_party/miniz'/s)for s in('miniz.c','miniz_zip.c','miniz_tinfl.c')]
bins={}
for label,defines in [('uncached',['-DML_LOOKUP_CACHE_DISABLED=1','-DML_LOG_BATCH_DISABLED=1']),('cached',[])]:
 binary=build/label
 command=flags+defines+[str(ROOT/'test/lookup_benchmark.c')]+objects+extra+['-lm','-ldl','-lpthread','-o',str(binary)]
 result=subprocess.run(command,capture_output=True,text=True)
 if result.returncode:raise RuntimeError(result.stderr[-5000:])
 bins[label]=binary
# Keep measurements off concurrent build workloads, and use the same CPU for
# both variants. Repetitions alternate variants to reduce scheduling bias.
cpu=min(os.sched_getaffinity(0));os.sched_setaffinity(0,{cpu})
results=[]
for workload,width in [('noop',64),('bridge',8),('bridge',64),('bridge',256),('alloc',64),('logging',64),('errors',64),('churn',64)]:
 for mods in ([1,8,32]if a.quick else[1,4,8,16,32]):
  row={'workload':workload,'mods':mods,'metadata_width':width}
  runs={label:[]for label in bins}
  for repeat in range(1 if a.quick else 3):
   for label,binary in bins.items():
    run=subprocess.run([str(binary),str(mods),str(width),'180'if a.quick else'400',workload],check=True,capture_output=True,text=True)
    runs[label].append(json.loads(run.stdout.strip().splitlines()[-1]))
  for label,repeats in runs.items():
   row[label]=dict(repeats[0])
   for key in ('p50_us','p95_us','p99_us','cold_frame_us'):row[label][key]=statistics.median(r[key]for r in repeats)
   row[label]['runs']=len(repeats)
  row['p50_speedup']=round(row['uncached']['p50_us']/max(.001,row['cached']['p50_us']),3);results.append(row)
  print(json.dumps(row),flush=True)
assert source_hashes=={str(s.relative_to(ROOT)):hashlib.sha256(s.read_bytes()).hexdigest()
                      for s in sorted((ROOT/'loader').rglob('*'))if s.is_file()},'Runtime source changed during measurement'
report={'scope':'Host native/Lua bridge; not Android FPS. Same callbacks and work, no frame dropping. Median of repeated process runs, microseconds for all mods in one frame.','results':results,'android_tested':False,'pinned_cpu':cpu,'source_sha256':source_hashes}
(ROOT/'validation').mkdir(exist_ok=True)
(ROOT/'validation/benchmark.json').write_text(json.dumps(report,indent=2)+'\n')
