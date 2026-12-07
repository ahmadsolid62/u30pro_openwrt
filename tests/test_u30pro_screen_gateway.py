"""Live LAN projection and the real screen's management QR, without devices."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from helpers import TOP, ucode

NATIVE = TOP / 'devices/u30pro/native/tools'


@unittest.skipUnless(os.name == 'posix', 'POSIX screen simulator')
class ScreenGateway(unittest.TestCase):
    def test_live_addresses_qr_pixels_empty_state_and_client_labels(self):
        with tempfile.TemporaryDirectory(prefix='screen-gateway-') as directory:
            base = Path(directory)
            source = r'''#define UI_HOST
#define UI_RUN "TEST_RUN"
#define main simulator_main
#include "u30pro_ui.c"
#undef main
#include <assert.h>

static int admin_hit(void) {
 nhits=0;g_reg=1;page_about(&scr);g_reg=0;
 for(int i=0;i<nhits;i++)if(hits[i].id==H_QR_ADMIN)return 1;
 return 0;
}
static void expect_qr(const char *payload) {
 QrCode expected;assert(qr_encode(&expected,payload,(int)strlen(payload)));
 ov_arg=1;ov_qr(&scr);
 int mod=146/(expected.size+2);if(mod<2)mod=2;
 int side=(expected.size+2)*mod,x0=120-side/2,y0=105-side/2;
 for(int y=0;y<expected.size;y++)for(int x=0;x<expected.size;x++) {
  int px=x0+(x+1)*mod+mod/2,py=y0+(y+1)*mod+mod/2;
  assert(((scr.p[py*240+px]&0xffffff)==0x0b1220)==!!expected.dark[y*expected.size+x]);
 }
}
int main(void) {
 ui_init_canvases();g_ms=vclock=10000;D.admin_wifi=1;
 assert(gx_has_all(FN14,"网络未就绪管理页面"));
 assert(!admin_hit());
 const char *ips[]={"192.168.77.1","10.23.4.1","192.168.0.1","172.20.30.254","192.168.25.1"};
 uint32_t previous[240*240];
 for(unsigned i=0;i<sizeof ips/sizeof *ips;i++) {
  feed_set("lan_ip",(char *)ips[i]);assert(!strcmp(D.lan_ip,ips[i]));
  memset(scr.p,0,sizeof previous);assert(admin_hit());
  if(i)assert(memcmp(previous,scr.p,sizeof previous));
  memcpy(previous,scr.p,sizeof previous);
  char url[64];snprintf(url,sizeof url,"http://%s/",ips[i]);expect_qr(url);
 }
 feed_set("lan_ip","");assert(!admin_hit());ov_arg=1;ov_qr(&scr);
 assert(!strcmp(short_client_ip("10.23.4.77","10.23.4.1"),".77"));
 assert(!strcmp(short_client_ip("192.168.77.22","192.168.77.1"),".22"));
 assert(!strcmp(short_client_ip("192.168.7.22","192.168.77.1"),"192.168.7.22"));
 assert(!strcmp(short_client_ip("10.23.5.77","10.23.4.1"),"10.23.5.77"));
 assert(!strcmp(short_client_ip("10.23.4.77",""),"10.23.4.77"));
 FILE *f=fopen(UI_RUN "/feed.kv","w");assert(f);fputs("lan_ip=10.23.4.1\n",f);fclose(f);
 assert(feed_load() && !strcmp(D.lan_ip,"10.23.4.1"));
 f=fopen(UI_RUN "/feed.kv","w");assert(f);fputs("ssid=retained\n",f);fclose(f);
 assert(feed_load() && !D.lan_ip[0] && !strcmp(D.ssid,"retained"));
 return 0;
}
'''.replace('TEST_RUN', str(base))
            (base / 'test.c').write_text(source)
            subprocess.run(['gcc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror',
                            '-I', str(NATIVE), str(base / 'test.c'), '-lm',
                            '-o', str(base / 'test')], check=True, capture_output=True, text=True)
            result = subprocess.run([str(base / 'test')], capture_output=True, text=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_real_feeder_projects_live_lan_and_dispatches_network_events(self):
        command = ucode()
        if not command:
            self.skipTest('ucode interpreter required')
        source = (TOP / 'devices/u30pro/overlay/usr/sbin/u30pro-ui-feed').read_text()
        body = source[source.index('let requested='):source.index('uloop.run();')]
        program = r'''
let callbacks={},scheduled=[],frames=[],tick;
const fs={readfile:()=>'',stat:()=>null,mkdir:()=>true,writefile:()=>true,rename:()=>true};
const config={unload:()=>true,load:()=>true,get:(pkg,section,key)=>
    pkg=='network' && section=='lan' && key=='ipaddr'?'192.168.25.1':null};
let view={modem:{alive:true,data_sim:0,sims:[{slot:0,state:'ready'}]},
    wan:{up:true,autostart:true,device:'sipa_eth0',ip4:'100.64.0.2'},
    lan:{ip:'10.23.4.1'},net:{},wifi:{ssid:'test',clients:[]},kernel:'test'};
function info() {return view;}
function status() {return {};}
function carrier_name(s) {return s || '';}
const client={status:()=>({})};
const bus={listener:(event,callback)=>{callbacks[event]=callback;return {};},
    call:(object,method,args)=>{
        if(object=='u30pro.panel' && method=='feed')frames[ length(frames) ]=args;
        return {};
    }};
let timer_count=0;
const uloop={timer:(delay,callback)=>{let main=false;return {set:delay=>{if(main)scheduled[length(scheduled)]=delay;}};},
    signal:()=>({}),end:()=>true};
BODY
tick=run;timer.set=delay=>{scheduled[length(scheduled)]=delay;};
tick();if(frames[-1].data.lan_ip!='10.23.4.1')die('LAN was replaced by saved config or WAN');
scheduled=[];callbacks['network.interface']('network.interface',{interface:'guest'});
if(length(scheduled))die('unrelated interface refreshed screen');
callbacks['network.interface']('network.interface',{interface:'wan'});
if(length(scheduled)!=1 || scheduled[0]!=1)die('WAN data-toggle event did not schedule refresh');
view.wan.autostart=false;tick();
if(frames[-1].data.data_enabled!=0 || frames[-1].data.lan_ip!='10.23.4.1')die('WAN off affected LAN or left stale data toggle');
scheduled=[];
callbacks['network.interface']('network.interface',{interface:'lan',action:'ifupdate'});
if(length(scheduled)!=1 || scheduled[0]!=1)die('LAN event did not schedule refresh');
for(let ip in ['192.168.77.1','192.168.0.1','172.20.30.254',null,'10.23.4.1']) {
    view.lan={ip};tick();if(frames[-1].data.lan_ip!=(ip || ''))die('stale LAN frame');
}
view.lan=null;tick();if(frames[-1].data.lan_ip!='')die('missing LAN retained old address');
callbacks['mu300.modem.high_rail']('mu300.modem.high_rail',{supported:true,known:true,active:true});
if(!frames[-1].partial || frames[-1].data.lan_ip!=null)die('unrelated partial feed changed LAN');
print('PASS live LAN projection, ifupdate dispatch, withdrawal, recovery and partial feed\n');
'''.replace('BODY', body)
        result = subprocess.run(command + ['-e', program], capture_output=True, text=True, timeout=25)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main(verbosity=2)
