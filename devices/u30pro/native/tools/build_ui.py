#!/usr/bin/env python3
"""Build the on-device screen UI (tools/u30pro_ui.c + tools/ui/*.h) as the aarch64-musl binary u30pro-panel, linked against the image's
libubus, libubox and libuci (the ubus object u30pro.panel, the settings in UCI: tools/ui/bus.h; tools/ubus_sysroot.py).
usage: build_ui.py <new-out-dir> [--font NotoSansSC-VF.ttf] [--arabic-font NotoSansArabic-VF.ttf]

The binary keeps the old program's name and command line (probe | test | run) so the existing service, packager and
control-center code pick it up unchanged; pass the output directory's u30pro-panel to package_native_control_root.py
with --panel-binary.  Pass --font and --arabic-font to regenerate the bitmap font with Arabic/Persian SMS glyphs."""
import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

from build_native_panel import cached_zig
from build_static import SYSROOT, verify_dynamic_aarch64

REPO = Path(__file__).resolve().parents[1]
SRC = REPO / 'tools' / 'u30pro_ui.c'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out_dir', type=Path)
    parser.add_argument('--font', type=Path, help='Noto Sans SC variable font used for the existing UI glyphs')
    parser.add_argument('--arabic-font', type=Path, help='Noto Sans Arabic variable font for SMS Arabic/Persian glyphs')
    args = parser.parse_args()
    out = args.out_dir.resolve()
    if out.exists():
        raise SystemExit(f'output already exists; choose a new directory: {out}')
    if args.arabic_font or args.font:
        generator = REPO / 'tools' / 'gen_ui_font.py'
        font_out = REPO / 'tools' / 'ui' / 'font.h'
        cmd_font = [sys.executable, str(generator), '--out', str(font_out)]
        if args.font:
            cmd_font += ['--font', str(args.font)]
        if args.arabic_font:
            cmd_font += ['--arabic-font', str(args.arabic_font)]
        subprocess.run(cmd_font, check=True)
    zig = cached_zig()
    if not (SYSROOT / 'lib' / 'libubus.so').is_file():
        subprocess.run([sys.executable, str(REPO / 'tools' / 'ubus_sysroot.py'), str(SYSROOT)], check=True)
    out.mkdir(parents=True)
    binary = out / 'u30pro-panel'
    cmd = [str(zig), 'cc', '-target', 'aarch64-linux-musl', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-O2',
           '-dynamic', '-I', str(SYSROOT / 'include'), '-L', str(SYSROOT / 'lib'), '-s', str(SRC), '-o', str(binary),
           '-lubus', '-lubox', '-luci', '-lm']
    result = subprocess.run(cmd, capture_output=True, timeout=600)
    (out / 'compile.log').write_bytes(result.stdout + result.stderr)
    if result.returncode:
        sys.stderr.write((out / 'compile.log').read_text(errors='replace'))
        raise SystemExit('build failed')
    data = binary.read_bytes()
    elf = verify_dynamic_aarch64(data)
    sources = [SRC] + sorted((REPO / 'tools' / 'ui').glob('*.h'))
    # the root carries this manifest (etc/u30pro/native-build.json): the source path relative to the repository, not the build host's
    man = {'source': SRC.relative_to(REPO).as_posix(), 'source_sha256': hashlib.sha256(SRC.read_bytes()).hexdigest(),
           'headers_sha256': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sources[1:]},
           'binary': 'u30pro-panel', 'binary_sha256': hashlib.sha256(data).hexdigest(), 'binary_bytes': len(data),
           'libc': 'musl', 'target': 'aarch64-linux-musl', 'linkage': 'dynamic', 'needed': elf['needed'], 'elf': elf, 'ui': 'rich'}
    (out / 'manifest.json').write_text(json.dumps(man, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'output': str(binary), 'sha256': man['binary_sha256'], 'bytes': len(data)}))


if __name__ == '__main__':
    main()
