"""Build the Android 8D, 8c2 or 6B ARMv7 loader and its pinned ARM/Thumb backend."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
from urllib.request import urlretrieve

ROOT = Path(__file__).resolve().parents[1]
SHADOWHOOK_SHA256 = "80794c3df5aa9992b240cc3d378c41bb22130c9af5aa8fc259e381f9f3bfd3a8"
SHADOWHOOK_URL = "https://codeload.github.com/bytedance/android-inline-hook/tar.gz/refs/tags/v2.0.0"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ndk", required=True, type=Path)
    parser.add_argument("--shadowhook-archive", type=Path)
    parser.add_argument("--jobs", default=4, type=int)
    parser.add_argument("--game",choices=("6B","8c2","8D"),default="8D")
    args = parser.parse_args()
    toolchain = args.ndk.resolve() / "toolchains/llvm/prebuilt/linux-x86_64/bin"
    clang = toolchain / "armv7a-linux-androideabi24-clang"
    build = ROOT / "build/armv7"
    out = ROOT / "out/armeabi-v7a"
    build.mkdir(parents=True, exist_ok=True)
    out.mkdir(parents=True, exist_ok=True)

    def run(*command):
        subprocess.run([str(x) for x in command], check=True)

    archive = args.shadowhook_archive or build / "shadowhook-2.0.0.tar.gz"
    if not archive.exists() and not args.shadowhook_archive:
        urlretrieve(SHADOWHOOK_URL, archive)
    if sha256(archive.read_bytes()).hexdigest() != SHADOWHOOK_SHA256:
        raise ValueError("ShadowHook archive did not match the pinned SHA-256")
    with tarfile.open(archive, "r:gz") as package:
        package.extractall(build, filter="data")
    project = build / "android-inline-hook-2.0.0"
    shadow = project / "shadowhook/src/main/cpp"
    includes = [shadow, shadow / "include", shadow / "arch/arm", shadow / "common"]
    includes.extend(shadow / "third_party" / name for name in ("xdl", "bsd", "lss"))
    # Keep ShadowHook's single-instruction branch patch and its slot manager.
    # Supply an allocator that can find a free page in the full branch range.
    trampo = shadow / "common/sh_trampo.c"
    original = trampo.read_text()
    old_mmap = """  void *hint = between ? (void *)(sh_util_page_end(range_low)) : NULL;
  new_ptr = (uintptr_t)(mmap(hint, trampo_page_size, PROT_READ | PROT_WRITE | PROT_EXEC,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));"""
    if original.count(old_mmap) != 1:
        raise ValueError("ShadowHook trampoline allocator no longer matches the pinned source")
    trampoline_source = build / trampo.name
    trampoline_source.write_text(original.replace(old_mmap, """  extern void *ml_arm_map_trampoline(size_t, uintptr_t, uintptr_t);
  new_ptr = (uintptr_t)ml_arm_map_trampoline(trampo_page_size, range_low, range_high);"""))
    shadow_sources = [
        *(path for path in shadow.glob("*.c") if path.name != "sh_jni.c"),
        *(shadow / "arch/arm").glob("*.c"),
        *(shadow / "arch/arm").glob("*.S"),
        *(path for path in (shadow / "common").glob("*.c") if path != trampo), trampoline_source,
        *(shadow / "third_party").glob("*/*.c"),
    ]
    lua = ROOT / "third_party/lua-5.5.0/src"
    miniz = ROOT / "third_party/miniz"
    src = ROOT / "loader/src"
    loader_sources = [
        src / "modloader.c", src / "diagnostics.c", src / "hook_armv7.S", src / "shadowhook_direct.c",
        src / "ukmap_core.c",
        *(miniz / name for name in ("miniz.c", "miniz_zip.c", "miniz_tinfl.c")),
        *(path for path in lua.glob("*.c") if path.stem not in ("lua", "luac", "onelua", "ltests")),
    ]
    shared = ["-shared", "-Wl,--no-undefined,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384",
              "-Wl,--gc-sections", "-Wl,--strip-all"]

    def compile_group(group, sources, flags):
        directory = build / group
        directory.mkdir(exist_ok=True)

        def compile_one(source):
            name = sha256(str(source).encode()).hexdigest()[:10] + "-" + source.stem + ".o"
            obj = directory / name
            run(clang, "-c", f"-ffile-prefix-map={ROOT}=.", "-O2", "-fPIC", "-ffunction-sections", "-fdata-sections", *flags, source, "-o", obj)
            return obj

        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            return list(pool.map(compile_one, sorted(sources)))

    shadow_objects = compile_group("shadowhook", shadow_sources, [
        "-std=gnu11", *("-I" + str(path) for path in includes),
    ])
    backend = build / "libshadowhook_direct.a"
    backend.unlink(missing_ok=True)
    run(toolchain / "llvm-ar", "rcs", backend, *shadow_objects)
    loader_objects = compile_group("loader", loader_sources, [
        *(["-DML_GAME_8C2"] if args.game=="8c2" else []),
        *(["-DML_GAME_6B"] if args.game=="6B" else []),
        "-fvisibility=hidden", "-DML_ARMV7_HOOKS", "-DLUA_USE_LINUX",
        "-DMINIZ_NO_ZLIB_APIS", "-DMINIZ_NO_DEFLATE_APIS",
        "-I" + str(src), "-I" + str(ROOT), "-I" + str(lua), "-I" + str(miniz),
        "-I" + str(shadow / "include"),
    ])
    target = out / "libmodloader.so"
    run(clang, *shared, "-Wl,-soname,libmodloader.so,--exclude-libs,ALL",
        "-Wl,--wrap=sh_linker_init,--wrap=sh_task_init", *loader_objects, backend,
        "-ldl", "-llog", "-lm", "-o", target)
    data = target.read_bytes()
    for source in ("credit.lua", "netlib.lua", "error_console.lua", "mod_manager.lua"):
        assert (ROOT / "loader/builtin" / source).read_bytes() + b"\0" in data, source
    notices = out / "licenses"
    notices.mkdir(exist_ok=True)
    (notices / "CatLoader.txt").write_text(
        "Cat Loader — Copyright © 2026 Mister Cat\nGPL-3.0-only\n\n"
        + (ROOT / "LICENSE").read_text(encoding="utf-8"), encoding="utf-8")
    for dependency, filename in (("lua-5.5.0", "Lua.txt"), ("miniz", "miniz.txt")):
        shutil.copyfile(ROOT / "third_party" / dependency / "LICENSE", notices / filename)
    for name in ("LICENSE", "shadowhook/src/main/cpp/third_party/xdl/LICENSE",
                 "shadowhook/src/main/cpp/third_party/lss/LICENSE"):
        dest = out / "licenses" / ("ShadowHook.txt" if name == "LICENSE" else Path(name).parent.name + ".txt")
        shutil.copyfile(project / name, dest)
    # These BSD notices are in headers, outside ShadowHook's LICENSE.
    for header in ("queue.h", "tree.h"):
        text = (shadow / "third_party/bsd" / header).read_text()
        notice, end, _ = text.partition("*/")
        if not end or "Copyright" not in notice:
            raise ValueError("Missing notice in " + header)
        (notices / (header + ".txt")).write_text(notice + "*/\n")
    # xdl sources carry a newer copyright year than the packaged LICENSE.
    text = (shadow / "third_party/xdl/xdl.c").read_text()
    header = text.split("\n\n", 1)[0]
    if "Copyright" not in header or "Permission is hereby granted" not in header:
        raise ValueError("Missing xdl notice")
    (notices / "xdl-source.txt").write_text(header + "\n")
    assert data[:6] == b"\x7fELF\x01\x01" and data[18:20] == b"\x28\x00"
    dynamic = subprocess.check_output([toolchain / "llvm-readelf", "-d", target], text=True)
    assert {line.split("[")[1].split("]")[0] for line in dynamic.splitlines() if "(NEEDED)" in line} == {
        "libc.so", "libdl.so", "liblog.so", "libm.so",
    }
    for old_dependency in ("libshadowhook.so", "libshadowhook_nothing.so"):
        (out / old_dependency).unlink(missing_ok=True)
    print(json.dumps({"game": args.game, "target": "armeabi-v7a", "android_api": 24,
                      "sha256": {target.name: sha256(data).hexdigest()}}, indent=2))


if __name__ == "__main__":
    main()
