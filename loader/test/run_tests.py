#!/usr/bin/env python3
"""Run actual C/Lua host tests, never label them Android or Unity tests."""
import hashlib
import json
import os
import re
import subprocess
import tempfile
import warnings
import struct
import zlib
import zipfile
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime,timezone
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]


def sources_hashes():
    paths=[p for p in (ROOT/'loader').rglob('*')if p.is_file()]
    paths += [*(ROOT.parent.glob('*.inc')),*(ROOT.parent.glob('*.h')),ROOT.parent/'ukmap_core.c']
    return {os.path.relpath(p,ROOT):hashlib.sha256(p.read_bytes()).hexdigest()for p in sorted(set(paths))}


def png(width, height):
    def chunk(name, data):
        return struct.pack('!I', len(data)) + name + data + struct.pack('!I', zlib.crc32(name + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('!IIBBBBB', width, height, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\x00' + b'\xff\x80\x40\xff' * width) * height))
            + chunk(b'IEND', b''))


def manager_fixtures(folder):
    inbox=Path(folder)/'inbox';inbox.mkdir()
    fixtures={
        'Sample.zip':[('ModLoader/mods/sample/main.lua','_G.starts=(_G.starts or 0)+1\nfunction on_stop() _G.stops=(_G.stops or 0)+1 end'),
            ('ModLoader/mods/sample/sample.cfg','# unchanged\r\nname=alpha\r\n'),
            ('ModLoader/mods/sample/icon.png',png(32,16)),
            ('ModLoader/mods/sample/v5/asset.dat','nested asset'),('Source/sample/main.lua','error("wrong root")')],
        'Traversal.zip':[('demo/main.lua','return true'),('demo/../../outside','blocked')],
        'Broken.zip':[('broken/main.lua','local !')],
        'Duplicate.zip':[('demo/main.lua','return true'),('demo/data.dat','one'),('demo/data.dat','two')],
        'Example Mod.zip':[('main.lua','return true'),('icon.png',png(1025,1))],
        'Other.zip':[('other/main.lua','return true')],
    }
    for example in ('loader_info', 'session_timer'):
        main=ROOT.parent/'examples'/example/'main.lua'
        fixtures[example+'.zip']=[(example+'/main.lua',main.read_bytes())]
    with warnings.catch_warnings():
        warnings.filterwarnings('ignore',message='Duplicate name:')
        for name,entries in fixtures.items():
            with zipfile.ZipFile(inbox/name,'w',zipfile.ZIP_DEFLATED) as z:
                for path,data in entries:z.writestr(path,data)
    with zipfile.ZipFile(inbox/'Symlink.zip','w') as z:
        z.writestr('symlink/main.lua','return true')
        link=zipfile.ZipInfo('symlink/asset')
        link.create_system=3;link.external_attr=0o120777<<16
        z.writestr(link,'../outside')

def main():
    validation=ROOT/'validation';validation.mkdir(exist_ok=True)
    start=sources_hashes();lua=ROOT.parent/'third_party/lua-5.5.0/src';build=ROOT/'build/host';build.mkdir(parents=True,exist_ok=True)
    flags=['gcc','-std=gnu11','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',
           '-Wall','-Wno-unused-function','-Wno-unused-variable','-Wno-unused-parameter',
           '-I'+str(lua),'-I'+str(ROOT/'loader/src'),'-I'+str(ROOT.parent),'-I'+str(ROOT.parent/'third_party/miniz'),'-DMINIZ_NO_ZLIB_APIS','-DMINIZ_NO_DEFLATE_APIS']
    lua_sources=[p for p in sorted(lua.glob('*.c'))if p.name not in ('lua.c','luac.c','onelua.c','ltests.c')]
    def compile_lua(source):
        target=build/(source.stem+'.o')
        digest=hashlib.sha256(source.read_bytes()+json.dumps(flags).encode()).hexdigest()
        marker=target.with_suffix('.sha256')
        if not target.exists()or not marker.exists()or marker.read_text()!=digest:
            process=subprocess.run(flags+['-c',str(source),'-o',str(target)],cwd=ROOT,text=True,capture_output=True)
            if process.returncode:raise RuntimeError(process.stdout+process.stderr)
            marker.write_text(digest)
        return str(target)
    objects=list(ThreadPoolExecutor(max_workers=4).map(compile_lua,lua_sources))
    lua_binary=build/'lua_host'
    subprocess.run(flags+[str(lua/'lua.c')]+objects+['-lm','-ldl','-o',str(lua_binary)],cwd=ROOT,check=True)
    common=[ROOT.parent/'ukmap_core.c']+[ROOT.parent/'third_party/miniz'/name for name in ['miniz.c','miniz_zip.c','miniz_tinfl.c']]
    # Compile shared C dependencies once per suite, including header changes.
    for src in common:
        target=build/(src.stem+'.o')
        subprocess.run(flags+['-c',str(src),'-o',str(target)],cwd=ROOT,check=True)
        objects.append(str(target))
    compile_output=[]
    targets=[
        ('diagnostics_test',['loader/src/diagnostics.c','test/diagnostics_test.c'],['-lpthread']),
        ('player_clock_test',['test/player_clock_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('player_world_test',['test/player_world_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('bridge_compat_test',['test/bridge_compat_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('online_bridge_test',['test/online_bridge_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('render_bridge_test',['test/render_bridge_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('isolation_test',['test/isolation_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('log_session_test',['test/log_session_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('lookup_cache_test',['test/lookup_cache_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('log_batch_test',['test/log_batch_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('scene_bridge_test',['test/scene_bridge_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('legacy_render_test',['-DML_GAME_6B','test/render_bridge_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('stability_test',['test/stability_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('scene_profile_test',['test/scene_profile_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread']),
        ('mod_manager_test',['test/mod_manager_test.c','loader/src/diagnostics.c']+objects,['-lm','-ldl','-lpthread'])]
    def compile_target(target):
        name,inputs,libs=target
        process=subprocess.run(flags+inputs+['-o',str(validation/name)]+libs,cwd=ROOT,text=True,capture_output=True)
        if process.returncode:raise RuntimeError(process.stdout+process.stderr)
        return process.stdout+process.stderr
    with ThreadPoolExecutor(max_workers=2) as pool:
        compile_output.extend(pool.map(compile_target,targets))
    (validation/'host_compile_warnings.txt').write_text(''.join(compile_output))
    env=dict(os.environ);env['ASAN_OPTIONS']='detect_leaks=1'
    commands=[('legacy_render',['validation/legacy_render_test']),('stability',['validation/stability_test']),('player_clock',['validation/player_clock_test']),('player_world',['validation/player_world_test']),('session_log',['validation/log_session_test']),
              ('diagnostics',['validation/diagnostics_test']),
              ('bridge',['validation/bridge_compat_test']),
              ('online_bridge',['validation/online_bridge_test']),
              ('render_bridge',['validation/render_bridge_test']),
              ('render_hud',[str(lua_binary),'test/render_test.lua']),
              ('isolation_console_off',['validation/isolation_test','0']),
              ('isolation_console_on',['validation/isolation_test','1']),
              ('console_ui',[str(lua_binary),'test/console_test.lua']),('credit_ui',[str(lua_binary),'test/credit_test.lua']),
              ('lookup_cache',['validation/lookup_cache_test']),('log_batch',['validation/log_batch_test']),
              ('scene_bridge',['validation/scene_bridge_test']),('scene_profile',['validation/scene_profile_test']),
              ('mods_ui',[str(lua_binary),'test/mod_manager_ui_test.lua']),('mods_files',['validation/mod_manager_test'])]
    results=[]
    for name,command in commands:
        with tempfile.TemporaryDirectory(prefix='modloader-host-') as scratch:
            if name=='mods_files':
                manager_fixtures(scratch)
                command=[*command,scratch]
            process=subprocess.run(command,cwd=ROOT,env=env,text=True,capture_output=True,timeout=60)
        output=process.stdout+process.stderr;(validation/(name+'.log')).write_text(output)
        if process.returncode:
            print(output)
            raise SystemExit(process.returncode)
        if name=='bridge':assert 'HOOK-TEST: PASSED (errors=0)'in output and 'a_test: all checks PASSED'in output
        if name=='console_ui':assert re.search(r'TOTAL\s+1[0-9]\s+\d+',output)
        results.append({'name':name,'passed':True,'summary':[s for s in output.splitlines()if s.startswith(('PASS','TOTAL','HOOK-TEST','MOCK:'))]})
        print('PASS',name)
    end=sources_hashes();assert start==end,'Runtime source changed while tests ran'
    version=re.search(r'^#define ML_LOADER_VERSION "([^"]+)"',(ROOT/'loader/src/modloader.c').read_text(),re.M).group(1)
    report={'version':version,'utc':datetime.now(timezone.utc).isoformat(),'passed':True,
            'results':results,'source_sha256':end,'source_unchanged':True,'lua':'5.5.0',
            'address_sanitizer':True,'undefined_behavior_sanitizer':True,'leak_sanitizer':True,
            'android_tested':False,'unity_tested':False,
            'test_sha256':{str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest()
                           for p in sorted((ROOT/'test').rglob('*')) if p.is_file() and '__pycache__' not in p.parts},
            'limits':['Host mocks cover managed API contracts and register dispatch, not native ARM64 trampolines.',
                      'No Unity rendering, device touch routing or actual game scene lifecycle executed.',
                      'Host fixtures cannot verify Android graphics or frame rates.']}
    (validation/'results.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
    print('All host checks passed; Android/Unity verification remains pending.')


if __name__=='__main__':main()
