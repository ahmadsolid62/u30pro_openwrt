#!/usr/bin/env python3
"""Keep Kbuild's BTF flags, bounding pahole's own parallel DWARF readers."""
import subprocess
import sys


def command(arguments):
    flags = list(arguments)
    # Kbuild adds -j from pahole 1.22 onward. Its default ignores make -jN
    # and can exceed the host's memory cap. Last option wins in pahole/argp.
    if any(arg.startswith('-j') or arg.startswith('--jobs') for arg in flags):
        flags.append('--jobs=1')
    return ['pahole', *flags]


if __name__ == '__main__':
    sys.exit(subprocess.call(command(sys.argv[1:])))
