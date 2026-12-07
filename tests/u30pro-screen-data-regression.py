"""Six offline rounds for the screen WAN switch. No hardware access or releases."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

TOP = Path(__file__).resolve().parents[1]
OUT = TOP / 'out/build-logs/u30pro-screen-data-six-rounds'
commands = [
    ('1-policy-and-native-ui', [
        ['openwrt/tests/traffic-policy.py', '--section', 'unit'],
        ['-m', 'unittest', 'test_u30pro_screen_traffic.ScreenTraffic.test_data_toggle_layout_confirmation_and_stale_results']]),
    ('2-real-ubus-events-and-action-result', [
        ['-m', 'unittest', 'test_u30pro_screen_traffic.ScreenTraffic.test_actual_ubusd_accounting_and_feeder_lifecycle'],
        ['openwrt/tests/traffic-policy.py', '--section', 'worker']]),
    ('3-concurrency-and-faults', [
        ['openwrt/tests/traffic-policy.py', '--section', 'faults'],
        ['-m', 'unittest', 'test_u30pro_screen_traffic.ScreenTraffic.test_round3_lock_incoming_power_and_selection_faults']]),
    ('4-first-followup-update-and-rollback', [
        ['-m', 'unittest', 'test_u30pro_screen_traffic_delivery.OrdinaryTraffic.test_first_and_followup_preserve_both_ledgers_and_choices',
         'test_u30pro_screen_traffic_delivery.DifferentialTraffic']]),
    ('5-original-policy-and-screen-regression', [
        ['openwrt/tests/traffic-policy-compat.py', '--group', 'rules', '--baseline', '832c937'],
        ['openwrt/tests/traffic-policy-compat.py', '--group', 'clock', '--baseline', '832c937'],
        ['-m', 'unittest', 'test_u30pro_screen_traffic.ScreenTraffic.test_round1_projection_uses_existing_accounting_and_quota_semantics',
         'test_u30pro_screen_traffic.ScreenTraffic.test_round2_global_dialog_acknowledgement_and_every_wake',
         'test_u30pro_screen_traffic.ScreenTraffic.test_round4_layout_navigation_units_and_empty_state',
         'test_u30pro_screen_traffic.ScreenTraffic.test_round5_real_ucode_event_dispatch',
         'test_u30pro_screen_traffic.ScreenTraffic.test_wifi_sleep_native_layout_choices_and_back']]),
    ('6-sustained-execution', [
        ['openwrt/tests/traffic-policy.py', '--section', 'stress'],
        ['-m', 'unittest', 'test_u30pro_screen_traffic.ScreenTraffic.test_round6_sustained_events_and_no_duplicate_popup']]),
]


def fingerprint():
    paths = list((TOP / 'devices/u30pro/native/tools/ui').glob('*.h'))
    paths += [TOP / 'devices/u30pro/native/tools/u30pro_ui.c']
    paths += [TOP / 'devices/u30pro/overlay/usr/sbin' / p for p in ('u30pro-ui-feed', 'u30pro-panel-control')]
    paths += [TOP / 'openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem' / p
              for p in ('traffic-policy', 'traffic-policy.uc')]
    return {str(p.relative_to(TOP)): hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    report = dict(state='running', offline_only=True, sources=fingerprint(), rounds=[])
    def save():
        (OUT / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    save()
    try:
        for name, rows in commands:
            item = dict(round=name, state='running', commands=[])
            report['rounds'].append(item); save()
            for n, argv in enumerate(rows):
                log = OUT / f'{name}-{n}.log'
                print(f'{name}: {argv}', flush=True)
                with log.open('w') as stream:
                    rc = subprocess.run([sys.executable, *argv], cwd=TOP,
                        stdout=stream, stderr=subprocess.STDOUT,
                        env=dict(os.environ, PYTHONPATH=str(TOP / 'tests'),
                            PYTHONDONTWRITEBYTECODE='1')).returncode
                item['commands'].append(dict(argv=argv, returncode=rc, log=str(log))); save()
                if rc:
                    raise RuntimeError(f'Failed: {log}')
            item['state'] = 'complete'; save()
        assert fingerprint() == report['sources'], 'Production inputs changed during regression'
        report['state'] = 'complete'; save()
        print('PASS all six offline rounds; no hardware acceptance claimed', flush=True)
    except BaseException as error:
        report.update(state='failed', error=str(error)); save()
        raise


if __name__ == '__main__':
    main()
