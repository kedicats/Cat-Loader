#!/usr/bin/env python3
"""Build Android API24 AArch64 using local clang, Bionic headers and link stubs.

This follows the archived project's NDK-free build strategy. Stub shared objects
are link-time descriptions only; they are never packaged or installed. Android
resolves the resulting imports against its real libc/libm/libdl/liblog.
"""
import argparse
import hashlib
import shutil
import json
import os
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]


def symbols(path):
    text=subprocess.check_output(['readelf','-Ws',str(path)],text=True)
    undefined,defined=set(),set()
    for line in text.splitlines():
        parts=line.split()
        if len(parts)>=8 and parts[0].endswith(':'):
            name=parts[7]
            if re.fullmatch(r'[A-Za-z_]\w*',name):
                (undefined if parts[6]=='UND' else defined).add(name)
    return undefined,defined


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jobs',type=int,default=4)
    parser.add_argument("--game",choices=("6B","8c2","8D"),default="8D")
    args=parser.parse_args()
    tool=ROOT/'toolchain';prefix=tool/'debian/usr/lib/llvm-19'
    clang=prefix/'bin/clang';linker=prefix/'bin/ld.lld'
    if not clang.exists():clang=tool/'debian/usr/bin/clang-19'
    if not linker.exists():linker=tool/'debian/usr/bin/ld.lld-19'
    headers=prefix/'lib/clang/19/include'
    bionic=tool/'platform_bionic-android-7.0.0_r1/libc'
    lua=tool/'lua-5.5.0/src'
    build=ROOT/'build/arm64';out=ROOT/'out';stubs=build/'stubs'
    for path in (build,out,stubs):path.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ);env['LD_LIBRARY_PATH']=str(prefix/'lib')+(':'+env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH')else'')
    flags=['--target=aarch64-linux-android24','-nostdinc','-isystem',str(headers)]
    for path in (bionic/'arch-arm64/include',bionic/'include',bionic.parent/'libm/include',bionic/'kernel/uapi',bionic/'kernel/uapi/asm-arm64',bionic/'kernel/android/uapi'):
        flags+=['-isystem',str(path)]
    flags+=['-ffile-prefix-map='+str(ROOT)+'=.','-fPIC','-O2','-fvisibility=hidden','-mno-outline-atomics','-fno-stack-protector',
            '-fno-builtin-sprintf','-fno-builtin-vsprintf',
            '-DLUA_USE_LINUX','-I'+str(tool/'jni'),'-I'+str(lua),'-I'+str(ROOT/'loader/src'),'-I'+str(ROOT),'-I'+str(ROOT/'third_party/miniz'),'-DMINIZ_NO_ZLIB_APIS','-DMINIZ_NO_DEFLATE_APIS']
    if args.game=="6B":flags.append("-DML_GAME_6B")
    if args.game=="8c2":flags.append("-DML_GAME_8C2")
    sources=[ROOT/'loader/src/modloader.c',ROOT/'loader/src/diagnostics.c',ROOT/'loader/src/ukmap_core.c']
    sources += [ROOT/'third_party/miniz'/name for name in ['miniz.c','miniz_zip.c','miniz_tinfl.c']]
    sources += [p for p in sorted(lua.glob('*.c')) if p.name not in ('lua.c','luac.c','onelua.c','ltests.c')]
    objects=[]
    def compile_one(source):
        target=build/(source.stem+'.o')
        result=subprocess.run([str(clang)]+flags+['-Wall','-c',str(source),'-o',str(target)],
                              env=env,text=True,capture_output=True)
        if result.returncode:raise RuntimeError(str(source)+'\n'+result.stdout+result.stderr)
        return target,result.stderr
    warnings=[]
    for obj,warning in ThreadPoolExecutor(max_workers=max(1,args.jobs)).map(compile_one,sources):
        objects.append(obj)
        if warning:warnings.append(warning)
    undefined,defined=set(),set()
    for obj in objects:
        a,b=symbols(obj);undefined.update(a);defined.update(b)
    external=undefined-defined
    libraries={'libc':set(),'libm':set(),'libdl':set(),'liblog':set()}
    math=set('acos asin atan atan2 ceil cos cosh exp floor fmod frexp ldexp log log10 modf pow sin sinh sqrt tan tanh exp2 log2 trunc round lround llround fabs fabsf fmin fmax'.split())
    for name in external:
        category='liblog' if name=='__android_log_print' else 'libdl' if name in ('dlopen','dlsym','dlclose','dlerror') else 'libm' if name in math else 'libc'
        libraries[category].add(name)
    # A stub must not accidentally stand in for a missed internal Lua symbol.
    assert not any(s.startswith(('lua_','luaL_','luaopen_','hk_','ml_')) for s in external),external
    for library,names in libraries.items():
        cfile=stubs/(library+'.c');obj=stubs/(library+'.o')
        declarations=[]
        for name in sorted(names):
            if name in ('stdin','stdout','stderr','environ'):declarations.append('void *'+name+';')
            elif name=='__sF':declarations.append('char __sF[4096];')
            else:declarations.append('void '+name+'(void){}')
        cfile.write_text('\n'.join(declarations)+'\n')
        subprocess.run([str(clang),'--target=aarch64-linux-android24','-fPIC','-ffreestanding','-fno-builtin','-c',str(cfile),'-o',str(obj)],env=env,check=True)
        subprocess.run([str(linker),'-shared','-soname',library+'.so','-o',str(stubs/(library+'.so')),str(obj)],env=env,check=True)
    target=out/'libmodloader.so'
    subprocess.run([str(linker),'-shared','-s','-z','noexecstack','-z','relro','-z','now',
                    '-z','max-page-size=16384','--eh-frame-hdr','--build-id=sha1','--gc-sections',
                    '-soname','libmodloader.so','-o',str(target)]+list(map(str,objects))+[
                    '-L'+str(stubs),'-lc','-lm','-ldl','-llog'],env=env,check=True)
    needed=subprocess.check_output(['readelf','-d',str(target)],text=True)
    assert all('['+lib+'.so]' in needed for lib in libraries)
    final_undefined,_=symbols(target)
    assert final_undefined==external,(final_undefined,external)
    data=target.read_bytes()
    for source in ('credit.lua','netlib.lua','error_console.lua','mod_manager.lua'):
        assert (ROOT/'loader/builtin'/source).read_bytes()+b'\0' in data,source
    version=re.search(r'^#define ML_LOADER_VERSION "([^"]+)"',(ROOT/'loader/src/modloader.c').read_text(),re.M).group(1)
    assert b'modloadersettgins.txt' in data and version.encode()+b'\0' in data
    assert b'g_stage' not in data and b'stage 0: baska' not in data
    notices = out / "licenses"
    notices.mkdir(exist_ok=True)
    (notices / "CatLoader.txt").write_text(
        "Cat Loader — Copyright © 2026 Mister Cat\nGPL-3.0-only\n\n"
        + (ROOT / "LICENSE").read_text(encoding="utf-8"), encoding="utf-8")
    for dependency, filename in (("lua-5.5.0", "Lua.txt"), ("miniz", "miniz.txt")):
        shutil.copyfile(ROOT / "third_party" / dependency / "LICENSE", notices / filename)
    report={'target':'aarch64-linux-android24','compiler':subprocess.check_output([str(clang),'--version'],env=env,text=True).splitlines()[0],
            'binary_bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),'page_alignment':16384,
            'link_strategy':'Bionic API24 headers, link-only stubs; real Android system libraries at runtime',
            'needed':sorted(lib+'.so' for lib in libraries),'undefined_system_symbols':sorted(external),
            'compiled_sources':len(sources),'warnings':warnings,'android_tested':False,
            'game':args.game,
            'source_sha256':{os.path.relpath(p,ROOT):hashlib.sha256(p.read_bytes()).hexdigest()
                             for p in sorted((ROOT/'loader').rglob('*'))if p.is_file()}}
    (ROOT/'validation').mkdir(exist_ok=True)
    (ROOT/'validation/arm64_build.json').write_text(json.dumps(report,indent=2)+'\n')
    (ROOT/'validation/arm64_build_warnings.txt').write_text(''.join(warnings))
    print(json.dumps({k:report[k]for k in ('target','binary_bytes','sha256','compiled_sources','android_tested','game')},indent=2))


if __name__=='__main__':main()
