#!/usr/bin/env python3
"""Prepare pinned local build inputs without installing system packages."""
import ctypes.util
import hashlib
import json
import os
import shutil
import subprocess
import tarfile
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
INPUTS=[
 ('https://www.lua.org/ftp/lua-5.5.0.tar.gz','lua-5.5.0.tar.gz','57ccc32bbbd005cab75bcc52444052535af691789dba2b9016d5c50640d68b3d'),
 ('https://deb.debian.org/debian/pool/main/l/llvm-toolchain-19/clang-19_19.1.7-3+b1_amd64.deb','clang-19_19.1.7-3+b1_amd64.deb','bbb74458d782b7792b61b0eed92746df5e6d033778c045cf8c2b3835b7c4efc4'),
 ('https://deb.debian.org/debian/pool/main/l/llvm-toolchain-19/libclang-cpp19_19.1.7-3+b1_amd64.deb','libclang-cpp19_19.1.7-3+b1_amd64.deb','a7d2b6df51050834f6ea5c0d5e34869c2298b0bcdaa91eff17ba3db2cd545c47'),
 ('https://deb.debian.org/debian/pool/main/l/llvm-toolchain-19/libclang-common-19-dev_19.1.7-3+b1_amd64.deb','libclang-common-19-dev_19.1.7-3+b1_amd64.deb','4018e40e2d4144fe38c45822e68cca63c1bf6c7872c3073ebb262ad4b2f9b8bc'),
 ('https://deb.debian.org/debian/pool/main/l/llvm-toolchain-19/lld-19_19.1.7-3+b1_amd64.deb','lld-19_19.1.7-3+b1_amd64.deb','756a805e8811d527dd2b5417f016c9342b8631fa9c1ddcd56265c13ae33bf3a4'),
 ('https://codeload.github.com/aosp-mirror/platform_bionic/tar.gz/refs/tags/android-7.0.0_r1','bionic-android-7.0.0_r1.tar.gz','60c75732796cffeff2006f63d556abb7af462939cdc710ff79edf56d26535d74'),
 ('https://raw.githubusercontent.com/openjdk/jdk21u/200266b74850139c33bfb09ce5f14e48693f20b6/src/java.base/share/native/include/jni.h','jni.h','99e64ebbe749e6df284f852f11b3c73f6ea97baf15120428f40f887fe0616e61'),
 ('https://raw.githubusercontent.com/openjdk/jdk21u/200266b74850139c33bfb09ce5f14e48693f20b6/src/java.base/unix/native/include/jni_md.h','jni_md.h','88cb5c33e306900dd35a78d5a439087123b8e91b0986bb5acb42cc9bd2fcc42e'),
]


def main():
    tool=ROOT/'toolchain';downloads=tool/'downloads';downloads.mkdir(parents=True,exist_ok=True)
    def fetch(spec):
        url,name,expected=spec;path=downloads/name
        if not path.exists():
            temporary=path.with_suffix(path.suffix+'.part')
            with urllib.request.urlopen(url,timeout=60)as response,temporary.open('wb')as output:
                while True:
                    chunk=response.read(1024*1024)
                    if not chunk:break
                    output.write(chunk)
            os.replace(temporary,path)
        actual=hashlib.sha256(path.read_bytes()).hexdigest()
        if actual!=expected:raise RuntimeError('SHA256 mismatch: '+name)
        return {'url':url,'file':name,'sha256':actual,'bytes':path.stat().st_size}
    records=list(ThreadPoolExecutor(max_workers=4).map(fetch,INPUTS))
    prefix=tool/'debian';prefix.mkdir(exist_ok=True)
    for item in records:
        path=downloads/item['file']
        if path.suffix=='.deb':subprocess.run(['dpkg-deb','-x',str(path),str(prefix)],check=True)
        elif path.suffix=='.h':
            jni=tool/'jni';jni.mkdir(exist_ok=True);shutil.copyfile(path,jni/path.name)
        else:
            with tarfile.open(path)as archive:archive.extractall(tool,filter='data')
    (downloads/'pinned_inputs.json').write_text(json.dumps(records,indent=2)+'\n')
    # Native compilation needs the host's libLLVM19 and its regular runtime
    # dependencies; this helper never changes global package configuration.
    env=dict(os.environ);env['LD_LIBRARY_PATH']=str(prefix/'usr/lib/llvm-19/lib')+(':'+env['LD_LIBRARY_PATH']if env.get('LD_LIBRARY_PATH')else'')
    subprocess.run([str(prefix/'usr/bin/clang-19'),'--version'],env=env,check=True)
    lua=tool/'lua-5.5.0/src';host=tool/'host_lua/lua';host.parent.mkdir(exist_ok=True)
    sources=[str(p)for p in sorted(lua.glob('*.c'))if p.name not in ('lua.c','luac.c','onelua.c','ltests.c')]
    subprocess.run(['gcc','-std=gnu11','-O2','-DLUA_USE_LINUX','-I'+str(lua)]+sources+[str(lua/'lua.c'),'-o',str(host),'-lm','-ldl'],check=True)
    subprocess.run([str(host),'-v'],check=True)
    print('Pinned toolchain prepared locally. System libLLVM19 is required; no system package was installed.')


if __name__=='__main__':main()
