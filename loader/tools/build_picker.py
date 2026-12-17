#!/usr/bin/env python3
"""Compile the storage picker to DEX for embedding in the Android library."""
import argparse
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('android', 'ecj', 'r8'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='mods-picker-') as tmp:
        out = Path(tmp)
        source = ROOT / 'loader/android/ModsPicker.java'
        subprocess.run(['java', '-jar', str(args.ecj), '-source', '8', '-target', '8',
                        '-warn:none', '-classpath', str(args.android), '-d', tmp, str(source)], check=True)
        classes = sorted(str(path) for path in out.rglob('*.class'))
        subprocess.run(['java', '-cp', str(args.r8), 'com.android.tools.r8.D8', '--release', '--min-api', '24',
                        '--lib', str(args.android), '--output', tmp, *classes], check=True)
        dex = (out / 'classes.dex').read_bytes()
        assert dex.startswith(b'dex\n') and b'Lmodloader/android/ModsPicker;' in dex
        body = ',\n'.join(','.join(map(str, dex[i:i+32])) for i in range(0, len(dex), 32))
        (ROOT / 'loader/src/mods_picker_dex.h').write_text(
            '/* Generated from loader/android/ModsPicker.java by tools/build_picker.py. */\n'
            + 'static const unsigned char mm_picker_dex[] = {\n' + body + '\n};\n')
        print(f'Embedded Android picker DEX: {len(dex)} bytes')


if __name__ == '__main__':
    main()
