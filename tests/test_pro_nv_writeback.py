"""Exercise the production NV owner over a PTY, using synthetic files only."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import pty
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import tty
import unittest

TOP = Path(__file__).resolve().parents[1]
OWNER = TOP / 'devices/u30pro/native/tools/u30pro_nvsyncd.c'
SIZE = 71680 * 512
MAGIC = 0x524d4e56


def checksum(data):
    total = sum(struct.unpack('<%dH' % (len(data) // 2), data[:len(data) & ~1]))
    if len(data) & 1:
        total += data[-1]
    total = (total >> 16) + (total & 65535)
    return ~(total + (total >> 16)) & 65535


def fragment(number, value):
    data = struct.pack('<IHH', 1, number, len(value)) + value + b'\xff\xff\x00\x00'
    header = bytearray(512)
    struct.pack_into('<III', header, 0, 0x4e56, len(data), checksum(data))
    return bytes(header) + data


def transaction(group=1, value=b'new!', bad_checksum=False):
    token = lambda kind, seq, a=0, b=0: struct.pack('<4I', kind, seq, a, b)
    item = struct.pack('<HHIHH', 16 + group, 4, 32,
                       checksum(value) ^ int(bad_checksum), group)
    return token(0, 0, group, 1) + token(1, 1, 1) + item + token(2, 2)


@unittest.skipUnless(os.name == 'posix', 'POSIX PTYs')
class NativeWriteback(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory(prefix='pro-nv-owner-')
        cls.binary = Path(cls.build.name) / 'nvsyncd'
        compiler = shutil.which('clang') or shutil.which('cc')
        if not compiler:
            raise RuntimeError('A native C compiler is required')
        subprocess.run([compiler, '-std=gnu11', '-O2', '-Wall', '-Wextra',
                        str(OWNER), '-o', str(cls.binary)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.build.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pro-nv-fixture-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.image = fragment(17, b'old!') + fragment(18, b'old!')
        self.parts = [self.root / 'mmcblk0p19', self.root / 'mmcblk0p20']
        self.lbas = (10000, 200000)  # Not the reference machine's partition offsets.
        for index, path in enumerate(self.parts):
            with path.open('wb') as f:
                f.write(self.image + b'KEEP-TAIL')
                f.truncate(SIZE)
            sys = self.root / 'sys/class/block' / path.name
            sys.mkdir(parents=True)
            (sys / 'uevent').write_text('PARTNAME=nr_runtimenv%d\n' % (index + 1))
            (sys / 'start').write_text(str(self.lbas[index]))
            (sys / 'size').write_text('71680')
        (self.root / 'out').mkdir()
        (self.root / 'ram').write_bytes(bytes(32) + b'new!' + bytes(32))
        (self.root / 'cmdline').write_text('u30pro_rwx=' + ','.join(
            '%d+71680' % lba for lba in self.lbas))

    def head(self, path):
        with path.open('rb') as f:
            return f.read(len(self.image) + 9)

    @contextmanager
    def owner(self, mode='on'):
        master, slave = pty.openpty()
        tty.setraw(slave)
        with (self.root / 'log').open('w') as log:
            command = [str(self.binary), '--port', os.ttyname(slave),
                       '--writeback=' + mode, '--out-dir', str(self.root / 'out'),
                       '--runtimenv1', str(self.parts[0]), '--runtimenv2', str(self.parts[1]),
                       '--sysfs', str(self.root / 'sys'), '--cmdline', str(self.root / 'cmdline'),
                       '--fixnv-ram', str(self.root / 'ram'), '--status', str(self.root / 'status')]
            process = subprocess.Popen(command, stdout=log, stderr=log)
            try:
                end = time.monotonic() + 5
                while ' open ' not in (self.root / 'log').read_text():
                    if process.poll() is not None or time.monotonic() >= end:
                        self.fail((self.root / 'log').read_text())
                    time.sleep(0.01)
                self.master = master
                yield process
            finally:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                os.close(master)
                os.close(slave)
            self.assertEqual(process.returncode, 0, (self.root / 'log').read_text())

    def send(self, payload, sub=0, chunk=4093):
        message = struct.pack('<5I', MAGIC, 0, 7, sub, len(payload))
        message += payload + bytes(0x40000 - len(payload))
        view = memoryview(message)
        while view:
            n = os.write(self.master, view[:chunk])
            view = view[n:]
        reply = b''
        end = time.monotonic() + 5
        while len(reply) < 36 and time.monotonic() < end:
            if select.select([self.master], [], [], 0.1)[0]:
                reply += os.read(self.master, 36 - len(reply))
        self.assertEqual(len(reply), 36, (self.root / 'log').read_text())
        self.assertEqual(struct.unpack_from('<5I', reply), (MAGIC, 0, 7, sub, 1))
        return reply[20]

    def test_persistence_survives_owner_restart(self):
        for group in (1, 2):
            with self.owner():
                self.assertEqual(self.send(transaction(group)), 1)
            copies = [self.head(path) for path in self.parts]
            self.assertEqual(copies[0], copies[1])
            self.assertEqual(copies[0][520:524], b'new!')
            self.assertEqual(copies[0][-9:], b'KEEP-TAIL')
        self.assertEqual(copies[0][1048:1052], b'new!')

    def test_explicit_off_and_dry_preserve_original_partitions(self):
        before = [self.head(path) for path in self.parts]
        for mode in ('off', 'dry'):
            with self.owner(mode):
                self.assertEqual(self.send(transaction()), 1)
            self.assertEqual([self.head(path) for path in self.parts], before)
        self.assertEqual((self.root / 'out/runtimenv1.img').read_bytes()[520:524], b'new!')

    def test_missing_window_or_invalid_container_cannot_write(self):
        (self.root / 'cmdline').write_text('u30pro_rwx=10000+71680')
        before = [self.head(path) for path in self.parts]
        with self.owner():
            self.assertEqual(self.send(transaction()), 1)
        self.assertEqual([self.head(path) for path in self.parts], before)
        self.assertTrue(json.loads((self.root / 'status').read_text())['stopped'])
        for path in self.parts:
            with path.open('r+b') as f:
                f.write(b'BAD!')
        before = [self.head(path) for path in self.parts]
        with self.owner():
            self.assertEqual(self.send(transaction()), 1)
        self.assertEqual([self.head(path) for path in self.parts], before)
        self.assertEqual(json.loads((self.root / 'status').read_text())['writeback'], 'off')

    def test_factory_group_and_bad_checksum_do_not_change_runtime_items(self):
        before = [self.head(path) for path in self.parts]
        with self.owner():
            self.assertEqual(self.send(transaction(group=0)), 1)
            self.assertEqual(self.send(transaction(bad_checksum=True)), 1)
        self.assertEqual([self.head(path) for path in self.parts], before)

    def test_fragmented_and_repeated_events_preserve_both_copies(self):
        payload = transaction()
        with self.owner():
            self.assertEqual(self.send(payload[:23]), 1)
            self.assertEqual(self.send(payload[23:], sub=1), 1)
            for _ in range(32):
                self.assertEqual(self.send(payload), 1)
        self.assertEqual(self.head(self.parts[0]), self.head(self.parts[1]))
        self.assertEqual(self.head(self.parts[0])[520:524], b'new!')

    def test_first_copy_failure_preserves_second_and_next_request_recovers(self):
        with self.owner():
            saved = self.parts[0].with_suffix('.saved')
            self.parts[0].rename(saved)
            self.parts[0].mkdir()
            before = self.head(self.parts[1])
            self.assertEqual(self.send(transaction()), 0)
            self.assertEqual(self.head(self.parts[1]), before)
            self.parts[0].rmdir()
            saved.rename(self.parts[0])
            self.assertEqual(self.send(transaction()), 1)
        self.assertEqual(self.head(self.parts[0]), self.head(self.parts[1]))


@unittest.skipUnless(sys.platform == 'linux' and os.geteuid() == 0,
                     'Linux root for actual update ownership metadata')
class Delivery(unittest.TestCase):
    def test_default_change_and_followup_diff_preserve_saved_policy_and_rollback(self):
        sys.path[:0] = [str(TOP / 'installer'), str(TOP / 'installer/tests')]
        from test_ota import mu_release
        from backend.ota_package import analyze
        from backend.ota_engine import Engine, Patch
        target = 'etc/init.d/mu300-vendor'
        current = (TOP / 'devices/u30pro/overlay' / target).read_bytes()
        old = current.replace(b"'') wb=on", b"'') wb=off")
        self.assertNotEqual(old, current)
        for model in ('u30pro', 'f50pro'):
            for policy in (b'', b"config nvsync 'nvsync'\n option writeback 'off'\n"):
                with self.subTest(model=model, policy=policy), tempfile.TemporaryDirectory() as folder:
                    root = Path(folder)
                    live = root / 'live'
                    saved = {'etc/config/u30pro_native_control': policy,
                             'etc/config/wireless': b'user AP and client settings',
                             'etc/config/unisoc_modem': b'user SIM/RF settings',
                             'etc/mu300/model': (model + '\n').encode(),
                             'root/user-data': b'keep'}
                    for name, data in dict(saved, **{target: old}).items():
                        path = live / name
                        path.parent.mkdir(parents=True, exist_ok=True)
                        path.write_bytes(data)
                    (live / 'etc/mu300/release.json').write_text(json.dumps(
                        dict(profile='mu300', image_version='mu300-r1', kernel_release='7.2.8')))
                    versions = (old, current, current + b'\n# subsequent firmware update\n')
                    for n, code in enumerate(versions, 1):
                        mu_release(root / str(n), 'mu300-r%d' % n, {target: code})
                    engine = TOP / 'installer/runtime/luci-app-unisoc-ota/root/usr/lib/unisoc-ota/engine.py'
                    for n in (1, 2):
                        ota = root / ('%d.ota' % n)
                        result = analyze(root / str(n), root / str(n + 1), ota)
                        self.assertTrue(result['can_export'], result['blockers'])
                        with Patch(ota) as patch:
                            self.assertEqual(Engine(live).apply(patch)['status'], 'complete')
                        self.assertEqual((live / target).read_bytes(), versions[n])
                        for name, data in saved.items():
                            self.assertEqual((live / name).read_bytes(), data)
                        result = subprocess.run([sys.executable, str(engine), 'rollback', '--root', str(live)],
                                                capture_output=True, text=True)
                        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                        self.assertEqual((live / target).read_bytes(), versions[n - 1])
                        for name, data in saved.items():
                            self.assertEqual((live / name).read_bytes(), data)
                        with Patch(ota) as patch:
                            self.assertEqual(Engine(live).apply(patch)['status'], 'complete')

    def test_ordinary_source_staging_preserves_existing_configuration(self):
        import runpy
        copy_tree = runpy.run_path(str(TOP / 'tools/u30pro-package.py'))['copy_tree']
        overlay = TOP / 'devices/u30pro/overlay'
        source = overlay / 'etc/init.d/mu300-vendor'
        for model in ('u30pro', 'f50pro'):
            with self.subTest(model=model), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                config = root / 'etc/config/u30pro_native_control'
                config.parent.mkdir(parents=True)
                saved = b"config nvsync 'nvsync'\n option writeback 'dry'\n"
                config.write_bytes(saved)
                copy_tree(overlay / 'etc/init.d', root / 'etc/init.d')
                self.assertEqual((root / 'etc/init.d/mu300-vendor').read_bytes(),
                                 source.read_bytes().replace(b'\r\n', b'\n'))
                self.assertEqual(config.read_bytes(), saved)


if __name__ == '__main__':
    unittest.main()
