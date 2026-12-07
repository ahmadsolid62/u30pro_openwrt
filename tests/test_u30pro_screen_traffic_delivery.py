"""Real first/follow-up ordinary and differential screen updates, no devices."""
import hashlib
import io
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

from helpers import TOP
from test_update import Update
from test_u30pro_charge_delivery import release
from backend.ota_engine import Engine, Patch
from backend.ota_package import analyze

SOURCES = {
    'usr/sbin/u30pro-ui-feed': 'devices/u30pro/overlay/usr/sbin/u30pro-ui-feed',
    'usr/share/ucode/u30pro/traffic-screen.uc': 'devices/u30pro/overlay/usr/share/ucode/u30pro/traffic-screen.uc',
    'usr/libexec/unisoc-modem/traffic': 'openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/traffic',
    'usr/libexec/unisoc-modem/traffic-policy': 'openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/traffic-policy',
    'usr/libexec/unisoc-modem/traffic-policy.uc': 'openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/traffic-policy.uc',
}
for name in ('wifi-sleep','wifi-sleep.uc','wifi-sleep-input.uc'):
    SOURCES['usr/libexec/unisoc-modem/'+name]='openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/'+name
SOURCES['usr/sbin/u30pro-panel-control']='devices/u30pro/overlay/usr/sbin/u30pro-panel-control'
for name in ('power_supply','extcon'):
    path='etc/hotplug.d/'+name+'/90-unisoc-wifi-sleep'
    SOURCES[path]='openwrt/luci-app-mu300/root/'+path
SAVED = {
    'etc/u30pro/game-scores.kv': b'2048=1024\nsnake=42\n',
    'etc/config/u30pro_native_control': b"config display 'display'\n option theme '2'\n option lock '1'\n",
    'etc/config/unisoc_modem': b"config modem 'main'\n option data_sim '1'\n",
    'etc/config/wireless': b"config wifi-iface 'user_ap'\n option ssid 'My AP'\n",
    'etc/unisoc-modem/traffic/state.json': b'{"user":"SIM 1 ledger and calibrated usage"}',
    'etc/unisoc-modem/traffic/sim1/state.json': b'{"user":"SIM 2 ledger"}',
    'etc/unisoc-modem/traffic/policy.json': b'{"slots":{"1":{"enabled":true,"limit_gb":190}}}',
    'root/my-screen-plugin/config': b'plugin and wallpaper user settings',
}


def files():
    result = {name: (TOP / src).read_bytes() for name, src in SOURCES.items()}
    runtime = runpy.run_path(str(TOP / 'tools/u30pro-runtime.py'))
    out = runtime['OUT']
    row = json.loads((out / 'runtime.json').read_text())['files']['u30pro-panel']
    for source, digest in row['inputs']['sources'].items():
        if hashlib.sha256((TOP / source).read_bytes()).hexdigest() != digest:
            raise AssertionError('Build the changed screen through u30pro-runtime.py first: ' + source)
    panel = (out / 'u30pro-panel').read_bytes()
    assert hashlib.sha256(panel).hexdigest() == row['sha256']
    assert panel[:6] == b'\x7fELF\x02\x01' and int.from_bytes(panel[18:20], 'little') == 183
    result['opt/u30pro/bin/u30pro-panel'] = panel
    return result


@unittest.skipUnless(os.name == 'posix', 'POSIX ordinary updater')
class OrdinaryTraffic(Update):
    def test_first_and_followup_preserve_both_ledgers_and_choices(self):
        current = files()
        for shell in self.each_shell():
            old, _ = self.vendor_update_fixture()
            for name, data in SAVED.items():
                p = old / name
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(data)
            for iteration in (0, 1):
                content = dict(current)
                content['usr/share/ucode/u30pro/traffic-screen.uc'] += b'\n' * iteration
                content['sbin/init'] = b'#!/bin/sh\n'
                with tarfile.open(self.disk / '.mu300-update/mu300-openwrt-rootfs.tar.gz', 'w:gz') as tar:
                    for name, data in content.items():
                        entry = tarfile.TarInfo(name)
                        entry.size = len(data)
                        entry.mode = 0o755
                        tar.addfile(entry, io.BytesIO(data))
                result = self.up(shell, 'sync() { :; }; is_root() { false; }; apply_one openwrt traffic-screen')
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                for name, data in dict(content, **SAVED).items():
                    self.assertEqual((old / name).read_bytes(), data)
                shutil.rmtree(self.disk / 'openwrt.old')
            shutil.rmtree(old)


@unittest.skipUnless(os.name == 'posix' and os.geteuid() == 0, 'actual OTA ownership requires POSIX root')
class DifferentialTraffic(unittest.TestCase):
    def test_tracked_overlay_staging_includes_module_and_preserves_model_gate(self):
        builder = runpy.run_path(str(TOP / 'tools/u30pro-package.py'))
        with tempfile.TemporaryDirectory(prefix='screen-overlay-stage-') as tmp:
            root = Path(tmp)
            builder['copy_tree'](TOP / 'devices/u30pro/overlay', root)
            builder['copy_tree'](TOP / 'openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem',
                                 root / 'usr/libexec/unisoc-modem')
            builder['copy_tree'](TOP / 'openwrt/luci-app-mu300/root/etc/hotplug.d', root / 'etc/hotplug.d')
            for name, source in SOURCES.items():
                data = (TOP / source).read_bytes()
                if data.startswith(b'#!'):
                    data = data.replace(b'\r\n', b'\n')
                self.assertEqual((root / name).read_bytes(), data)
            service = (root / 'etc/init.d/u30pro-panel').read_text()
            self.assertIn('!= f50pro ] || return 0', service)
            self.assertIn('command /usr/sbin/u30pro-ui-feed', service)

    def test_introduction_followup_rollback_and_reapply_preserve_data(self):
        current = files()
        old = {'opt/u30pro/bin/u30pro-panel': b'previous screen', 'usr/sbin/u30pro-ui-feed': b'previous feed'}
        following = dict(current)
        following['usr/share/ucode/u30pro/traffic-screen.uc'] += b'\n// next screen update\n'
        with tempfile.TemporaryDirectory(prefix='traffic-screen-delivery-') as tmp:
            base = Path(tmp)
            live = base / 'live'
            for name, data in dict(old, **SAVED).items():
                p = live / name
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(data)
            (live / 'etc/mu300').mkdir(parents=True)
            (live / 'etc/mu300/release.json').write_text(json.dumps(dict(profile='u30pro',
                image_version='u30pro-r1', kernel_release='6.12.94-u30pro-p1')))
            for i, payload in enumerate((old, current, following), 1):
                release(base / str(i), 'u30pro-r' + str(i), payload)
                path = base / str(i) / 'desktop/release.json'
                meta = json.loads(path.read_text())
                meta.update(profile='u30pro', kernel_release='6.12.94-u30pro-p1')
                path.write_text(json.dumps(meta))
            for i, before, after in ((1, old, current), (2, current, following)):
                patch = base / (str(i) + '.ota')
                report = analyze(base / str(i), base / str(i + 1), patch)
                self.assertTrue(report['can_export'], report['blockers'])
                for reapply in (False, True):
                    with Patch(patch) as package:
                        self.assertEqual(Engine(live).apply(package)['status'], 'complete')
                    for name, data in dict(after, **SAVED).items():
                        self.assertEqual((live / name).read_bytes(), data)
                    if not reapply:
                        script = TOP / 'installer/runtime/luci-app-unisoc-ota/root/usr/lib/unisoc-ota/engine.py'
                        result = subprocess.run([sys.executable, str(script), 'rollback', '--root', str(live)],
                                                capture_output=True, text=True)
                        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                        for name, data in dict(before, **SAVED).items():
                            self.assertEqual((live / name).read_bytes(), data)
                        if i == 1:
                            self.assertFalse((live / 'usr/share/ucode/u30pro/traffic-screen.uc').exists())


def load_tests(loader, tests, pattern):
    return unittest.TestSuite([
        OrdinaryTraffic('test_first_and_followup_preserve_both_ledgers_and_choices'),
        DifferentialTraffic('test_tracked_overlay_staging_includes_module_and_preserves_model_gate'),
        DifferentialTraffic('test_introduction_followup_rollback_and_reapply_preserve_data')])


if __name__ == '__main__':
    unittest.main(verbosity=2)
