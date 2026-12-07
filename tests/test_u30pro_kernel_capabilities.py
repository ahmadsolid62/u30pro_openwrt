"""Pro portable capabilities: strict build closure, compact ELF and delivery."""
import gzip
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest

from helpers import TOP

api = runpy.run_path(str(TOP / 'tools/u30pro-kernel-capabilities.py'))


class KernelCapabilities(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pro-capabilities-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.config = api['settings'](api['FRAGMENT'])
        self.config.update({
            'CONFIG_UNISOC_USB_MUSB_DUAL_ROLE': 'y', 'CONFIG_UNISOC_AIC8800': 'm',
            'CONFIG_UNISOC_TRUSTY': 'y', 'CONFIG_UNISOC_TRUSTY_VIRTIO': 'y',
            'CONFIG_UNISOC_SIPA_V3': 'y', 'CONFIG_UNISOC_PD_TCPM': 'y',
            'CONFIG_DMADEVICES': 'n', 'CONFIG_KEXEC_FILE': 'n',
            'CONFIG_CRASH_DUMP': 'n', 'CONFIG_MODULE_ALLOW_BTF_MISMATCH': 'n',
            'CONFIG_U30PRO_KEXEC_BASE': 'y',
        })
        self.path = self.root / '.config'
        self.write_config()

    def write_config(self):
        self.path.write_text(''.join(key + '=' + value + '\n'
                                     for key, value in sorted(self.config.items())))

    def test_production_command_selects_portable_fragment_for_both_products(self):
        builder = runpy.run_path(str(TOP / 'tools/u30pro-build.py'))
        command = builder['kernel_command']({'kernel_objects': Path('/objects/release')}, 2)
        self.assertIn('native-capabilities.config', command)
        self.assertIn('--jobs', command)
        # U30 Pro and F50 Pro share this one hardware build, with separate product data.
        import json
        profile = json.loads((TOP/'devices/f50pro/profile.json').read_text())
        self.assertEqual(profile['kernel_profile'], 'u30pro-6.12')

    def test_missing_virtualization_btf_or_transport_stops_delivery(self):
        api['check_config'](self.path)
        for key in ('CONFIG_KVM', 'CONFIG_DEBUG_INFO_BTF', 'CONFIG_DEBUG_INFO_BTF_MODULES',
                    'CONFIG_VHOST_NET', 'CONFIG_USBIP_CORE', 'CONFIG_NFS_V4_1'):
            with self.subTest(option=key):
                saved = self.config.pop(key)
                self.write_config()
                with self.assertRaisesRegex(ValueError, key):
                    api['check_config'](self.path)
                self.config[key] = saved

    def test_native_platform_and_reboot_policy_are_not_replaced(self):
        for key, bad in (
                ('CONFIG_UNISOC_USB_MUSB_DUAL_ROLE', 'n'), ('CONFIG_UNISOC_PD_TCPM', 'n'),
                ('CONFIG_UNISOC_TRUSTY_VIRTIO', 'n'), ('CONFIG_DMADEVICES', 'y'),
                ('CONFIG_KEXEC_FILE', 'y'), ('CONFIG_MODULE_ALLOW_BTF_MISMATCH', 'y'),
                ('CONFIG_BOOTPARAM_SOFTLOCKUP_PANIC', 'y'),
                ('CONFIG_BOOTPARAM_HARDLOCKUP_PANIC', 'y'), ('CONFIG_BOOTPARAM_HUNG_TASK_PANIC', 'y')):
            with self.subTest(option=key):
                saved = self.config[key]
                self.config[key] = bad
                self.write_config()
                with self.assertRaisesRegex(ValueError, key):
                    api['check_config'](self.path)
                self.config[key] = saved
        keys = api['settings'](api['FRAGMENT'])
        for key in keys:
            self.assertFalse(key.startswith(('CONFIG_UNISOC_', 'CONFIG_U30PRO_',
                                            'CONFIG_CHARGER_', 'CONFIG_PINCTRL_', 'CONFIG_CPU_FREQ')))

    def test_modules_order_requires_real_safe_complete_outputs(self):
        (self.root/'modules.order').write_text('drivers/a.o\n')
        with self.assertRaisesRegex(ValueError, 'Missing'):
            api['modules'](self.root)
        (self.root/'drivers').mkdir()
        (self.root/'drivers/a.ko').write_bytes(b'fixture')
        self.assertEqual(api['modules'](self.root), [self.root/'drivers/a.ko'])
        for order in ('../a.ko\n', '/tmp/a.ko\n', 'drivers/a.c\n', '',
                      'drivers/a.o\ndrivers/a.ko\n'):
            (self.root/'modules.order').write_text(order)
            with self.subTest(order=order), self.assertRaises(ValueError):
                api['modules'](self.root)

    def test_resolved_config_must_equal_actual_image_config(self):
        image = self.root/'arch/arm64/boot/Image'
        image.parent.mkdir(parents=True)
        image.write_bytes(b'fixtureIKCFG_ST' + gzip.compress(b'old config') + b'IKCFG_ED')
        with self.assertRaisesRegex(ValueError, 'embedded configuration'):
            api['check_objects'](self.root)

    @unittest.skipUnless(shutil.which('cc') and shutil.which('llvm-strip') and shutil.which('llvm-readelf'),
                         'host ELF build tools required')
    def test_strip_debug_preserves_btf_and_loader_metadata(self):
        # Synthetic host ELF tests section preservation, not validity of kernel BTF types.
        source = self.root/'module.c'
        source.write_text('''int example;
__attribute__((section(".BTF"),used)) const char btf[]="fixture";
__attribute__((section(".modinfo"),used)) const char info[]="vermagic=fixture";
''')
        output = self.root/'module.ko'
        subprocess.run(['cc', '-g', '-c', str(source), '-o', str(output)], check=True)
        with self.assertRaisesRegex(ValueError, 'Unstripped'):
            api['check_elf'](output, module=True)
        subprocess.run(['llvm-strip', '--strip-debug', str(output)], check=True)
        api['check_elf'](output, module=True)
        self.assertIn(b'vermagic=fixture', output.read_bytes())

    def test_receipt_and_staging_keep_the_new_guard(self):
        package = (TOP/'tools/u30pro-package.py').read_text()
        self.assertIn("u30pro-kernel-capabilities.py'))['check_objects'](KERNEL)", package)
        builder = (TOP/'devices/u30pro/native/kernel/ums9632/build_linux.py').read_text()
        self.assertNotIn("assert 'CONFIG_KVM=y' not in cfg", builder)
        self.assertNotIn("['llvm-strip','--strip-debug'", builder)
        self.assertIn("['llvm-strip', '--strip-debug'", package)

    def test_pahole_parallel_limit_retains_kbuild_flags_and_version_query(self):
        wrapper = runpy.run_path(str(TOP/'tools/u30pro-pahole.py'))
        flags = ['-J', '-j', '--btf_gen_floats', '--btf_gen_optimized', 'vmlinux']
        self.assertEqual(wrapper['command'](flags), ['pahole', *flags, '--jobs=1'])
        self.assertEqual(wrapper['command'](['--version']), ['pahole', '--version'])
        self.assertEqual(wrapper['command'](['-J', 'module.ko']), ['pahole', '-J', 'module.ko'])


if __name__ == '__main__':
    unittest.main()
