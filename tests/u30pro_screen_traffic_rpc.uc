// Disposable container only: fake devices/WAN, real ubusd + feeder + accounting.
import * as fs from 'fs';
import * as uloop from 'uloop';
import { connect } from 'ubus';
uloop.init();
const bus=connect(null,2), ROOT='/tmp/screen-traffic-rpc';
if(!bus)die('test bus unavailable');
function write(path,value){fs.writefile(path,sprintf('%J',value));}
function view(slot,up,autostart) {
    return {modem:{alive:true,data_sim:slot,sims:[{slot:0,state:'ready'},{slot:1,state:'ready'}]},
        wan:{up,autostart,device:slot?'fake1':'fake0',ip4:'10.0.0.2'},lan:{ip:'192.0.2.1'},
        wifi:{ssid:'test',clients:[]},net:{},kernel:'fixture'};
}
if(ARGV[0]=='owner') {
    let current=view(0,1,true), check=11, frames=[];
    write(ROOT+'/view.json',current);
    const panel=bus.publish('u30pro.panel',{
        data_toggle_result:{args:{token:'',result:{}},call:req=>{write(ROOT+'/data-result.json',req.args);return {};}},
        status:{call:()=>({screen_on:true,traffic_check:check})},
        feed:{args:{data:{},partial:false},call:req=>{
            if(req.args.data?.traffic_ready!=null)push(frames,req.args.data);
            if(length(frames)>100)shift(frames);
            return {};
        }},
        capture:{args:{clear:false},call:req=>{let value={frames};if(req.args.clear)frames=[];return value;}},
        fixture:{args:{slot:0,up:1,autostart:true,check:11},call:req=>{
            check=req.args.check;current=view(req.args.slot,req.args.up,req.args.autostart);
            write(ROOT+'/view.json',current);return {};
        }}
    });
    const modem=bus.publish('mu300dash',{
        sim_get:{call:()=>({physical:{ready:true,active_card:current.modem.data_sim}})},
        sms_list:{args:{page:'1',slot:'0'},call:()=>({msgs:[],total:0,unread:0})}
    });
    const network=bus.publish('network.interface.wan',{
        status:{call:()=>({up:current.wan.up==1,autostart:current.wan.autostart,pending:false})},
        up:{call:()=>{current.wan.up=1;current.wan.autostart=true;write(ROOT+'/view.json',current);return {};}},
        down:{call:()=>{current.wan.up=0;current.wan.autostart=false;write(ROOT+'/view.json',current);return {};}}
    });
    const term=uloop.signal(15,()=>uloop.end());uloop.run();exit(0);
}
let step=0, failures=0, stable;
function check(ok,label) {if(!ok){warn('FAIL: '+label+'\n');failures++;}else print('PASS '+label+'\n');}
function latest(){let frames=bus.call('u30pro.panel','capture',{})?.frames;return frames?.[-1] || {};}
function configure(slot,up,autostart,n) {bus.call('u30pro.panel','fixture',{slot,up,autostart,check:n});}
let timer;
timer=uloop.timer(300,()=>{
    if(step==0) {
        check(latest().traffic_ready=='1','initial screen projection');
        check(latest().traffic_check=='11','recover wake number from real panel status RPC');
        let reply=bus.call('unisoc.traffic','set',{slot:0,payload:sprintf('%J',{
            monthly_gb:190,used_gb:190,plan_name:'test plan'})});
        check(reply?.ok==1,'real accounting configuration RPC');
    } else if(step==1) {
        check(latest().traffic_alert=='1','successful config emits event to actual feeder');
        configure(0,1,true,12);
        bus.event('u30pro.panel.request',{request:'traffic_wake',check:12});
    } else if(step==2) {
        check(latest().traffic_check=='12','real ubus wake event dispatch');
        stable=length(bus.call('u30pro.panel','capture',{}).frames);
    } else if(step==3) {
        check(length(bus.call('u30pro.panel','capture',{}).frames)==stable,'no self-rearming traffic polling');
        write('/etc/unisoc-modem/traffic/policy.json',{slots:{'0':{enabled:true,limit_gb:190}}});
        bus.event('unisoc.traffic',{policy:true});
    } else if(step==4) {
        check(latest().traffic_alert=='2','connected WAN does not claim cutoff complete');
        write('/run/unisoc-modem-traffic/policy-status.json',{active_slot:0,blocked:true});
        configure(0,0,false,12);bus.event('network.interface',{interface:'wan',action:'ifdown'});
    } else if(step==5) {
        check(latest().traffic_alert=='3','real network event shows confirmed cutoff');
        bus.call('u30pro.panel','capture',{clear:true});
        configure(1,1,true,12);bus.event('mu300.sim-state',{});
    } else if(step==6) {
        let frames=bus.call('u30pro.panel','capture',{}).frames;
        check(length(filter(frames,f=>f.traffic_ready=='0'))>0,'SIM event withdraws old card immediately');
        check(latest().traffic_slot=='1' && latest().traffic_alert=='0','new card does not inherit old cutoff');
        write('/etc/unisoc-modem/traffic/policy.json',{});
        stable=length(frames);
        step++;timer.set(10500);return;
    } else {
        check(length(bus.call('u30pro.panel','capture',{}).frames)>stable,'existing accounting tick emits refresh event');
        check(bus.call('unisoc.traffic','get',{slot:0})?.status?.cycle_used==190e9,'original ledger retained');
        uloop.end();return;
    }
    step++;timer.set(220);
});
uloop.run();exit(failures?1:0);
