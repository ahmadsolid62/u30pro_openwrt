"""Compile the real screen and check on/unlock edges without hardware."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from helpers import TOP


@unittest.skipUnless(os.name == 'posix', 'native screen fixture')
class WifiWake(unittest.TestCase):
    def test_screen_soft_pin_unlock_idempotence_and_charger_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            code=r'''#define UI_HOST
#define UI_RUN "TEST_RUN"
#define main simulator_main
#include "u30pro_ui.c"
#undef main
int main(void) {
 ui_init_canvases(); g_ms=vclock=10000; last_act=g_ms;
 state_write(); for(int i=0;i<20;i++)state_write();
 puts("INITIAL_DONE");
 go_sleep(); wake(); wake(); for(int i=0;i<20;i++)state_write();
 puts("SCREEN_DONE");
 soft_unlock(); soft_unlock(); for(int i=0;i<20;i++)state_write();
 puts("SOFT_DONE");
 pin_store("1234"); lock_on=1; go_sleep(); wake();
 pin_open(PIN_UNLOCK); pin_press(1); pin_press(2); pin_press(3); pin_press(4);
 for(int i=0;i<20;i++)state_write();
 puts("PIN_DONE");
 charger_only=1; go_sleep(); wake(); soft_unlock(); state_write();
 puts("CHARGER_DONE"); return 0;
}'''.replace('TEST_RUN',tmp)
            (root/'test.c').write_text(code)
            binary=root/'test'
            subprocess.run(['cc','-std=gnu11','-O1','-Wall','-Wextra','-Werror',
                            '-fsanitize=undefined','-fno-sanitize-recover=all',
                            '-I',str(TOP/'devices/u30pro/native/tools'),str(root/'test.c'),
                            '-lm','-o',str(binary)],check=True)
            result=subprocess.run([str(binary)],capture_output=True,text=True,timeout=20)
            self.assertEqual(result.returncode,0,result.stderr)
            start=0
            for marker,expected in [('INITIAL_DONE',1),('SCREEN_DONE',1),('SOFT_DONE',1),('PIN_DONE',2),('CHARGER_DONE',0)]:
                end=result.stdout.index(marker,start)
                self.assertEqual(result.stdout[start:end].count('WIFI_WAKE\n'),expected,marker)
                start=end+len(marker)


if __name__=='__main__': unittest.main(verbosity=2)
