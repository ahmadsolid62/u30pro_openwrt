#!/usr/bin/env python3
"""Build-time Pro capability and ELF checks; never used as a runtime gate."""
import argparse
import gzip
from pathlib import Path
import re
import subprocess

TOP = Path(__file__).resolve().parents[1]
FRAGMENT = TOP / 'devices/u30pro/native/kernel/ums9632/native-capabilities.config'


def settings(path):
    result = {}
    for line in Path(path).read_text().splitlines():
        if re.fullmatch(r'CONFIG_\w+=.+', line):
            key, value = line.split('=', 1)
            result[key] = value
        else:
            match = re.fullmatch(r'# (CONFIG_\w+) is not set', line)
            if match:
                result[match[1]] = 'n'
    return result


def check_config(path):
    config = settings(path)
    missing = [key + '=' + value for key, value in settings(FRAGMENT).items()
               if config.get(key, 'n') != value]
    # These are platform invariants, not MU300 hardware settings.
    for key, value in {
            'CONFIG_UNISOC_USB_MUSB_DUAL_ROLE': 'y', 'CONFIG_UNISOC_AIC8800': 'm',
            'CONFIG_UNISOC_TRUSTY': 'y', 'CONFIG_UNISOC_TRUSTY_VIRTIO': 'y',
            'CONFIG_UNISOC_SIPA_V3': 'y', 'CONFIG_UNISOC_PD_TCPM': 'y',
            'CONFIG_DMADEVICES': 'n', 'CONFIG_KEXEC_FILE': 'n',
            'CONFIG_CRASH_DUMP': 'n', 'CONFIG_MODULE_ALLOW_BTF_MISMATCH': 'n',
            'CONFIG_U30PRO_KEXEC_BASE': 'y',
    }.items():
        if config.get(key, 'n') != value:
            missing.append(key + '=' + value)
    if missing:
        raise ValueError('Pro kernel capabilities/platform settings differ: ' + ', '.join(missing))
    return config


def modules(objects):
    objects = Path(objects).resolve()
    result = []
    for name in (objects / 'modules.order').read_text().splitlines():
        if name.endswith('.o'):
            name = name[:-2] + '.ko'
        path = Path(name)
        if path.is_absolute() or '..' in path.parts or path.suffix != '.ko':
            raise ValueError('Invalid native module output: ' + name)
        output = objects / path
        if output.is_symlink() or not output.is_file() or not output.resolve().is_relative_to(objects):
            raise ValueError('Missing/unsafe native module output: ' + name)
        result.append(output)
    if not result or len({p.name for p in result}) != len(result):
        raise ValueError('Empty or colliding native module set')
    return result


def check_elf(path, *, module=False):
    sections = subprocess.check_output(['llvm-readelf', '-SW', str(path)], text=True)
    if not re.search(r'\s\.BTF\s+PROGBITS\b', sections):
        raise ValueError('Missing BTF: ' + str(path))
    if module and re.search(r'\s\.debug_info\s', sections):
        raise ValueError('Unstripped module DWARF: ' + str(path))


def check_objects(objects):
    objects = Path(objects)
    config = objects / '.config'
    check_config(config)
    image = (objects / 'arch/arm64/boot/Image').read_bytes()
    start = image.find(b'IKCFG_ST')
    end = image.find(b'IKCFG_ED', start + 8)
    if start < 0 or end < 0 or gzip.decompress(image[start + 8:end]) != config.read_bytes():
        raise ValueError('Image embedded configuration differs from resolved Pro config')
    check_elf(objects / 'vmlinux')
    outputs = modules(objects)
    for path in outputs:
        check_elf(path)
    return outputs


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('objects', type=Path)
    args = parser.parse_args()
    outputs = check_objects(args.objects)
    print(f'Pro capability/config/Image/BTF checks passed: {len(outputs)} modules')
