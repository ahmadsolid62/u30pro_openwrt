// Screen projection only. The existing traffic owner counts bytes and controls WAN.
// Require the match to cover the input: newer ucode may treat ^/$ as line anchors.
function whole(s, re) { let m = match(s, re); return m && m[0] === '' + s ? m : null; }

function bytes(n) {
    return type(n) in ['int','double'] && n>=0 && n<=1e17;
}
export function project(snapshot,quota,runtime,wan,slot,label) {
    let s=snapshot?.status;
    if (!(slot in ['0','1']) || s?.slot!==+slot || s?.clock_ok!==true ||
        s.mapping_error || !bytes(s.cycle_used) || !bytes(s.monthly_limit) ||
        !bytes(s.daily_limit) || !bytes(s.today_used) || !bytes(s.month_used) ||
        !whole(s.cycle_start || '',/^\d{4}-\d{2}-\d{2}$/) ||
        !whole(s.cycle_end || '',/^\d{4}-\d{2}-\d{2}$/)) return {traffic_ready:0};
    let cutoff=quota?.enabled===true && bytes(quota.limit_gb) && quota.limit_gb>0 &&
        s.cycle_used>=quota.limit_gb*1e9;
    let stopped=cutoff && !runtime?.error && runtime?.active_slot===+slot && runtime?.blocked===true &&
        wan?.autostart===false && wan.up in [0,false] && wan.pending===false;
    let monthly=s.monthly_limit>0 && s.cycle_used>=s.monthly_limit;
    let daily=s.daily_limit>0 && s.today_used>=s.daily_limit;
    let kind=cutoff ? (stopped?3:2) : monthly || daily ? 1 : 0;
    let today=localtime(time());
    let key=kind ? join(':',[slot,cutoff?'cutoff':monthly?'cycle':'day',
        !cutoff && !monthly ? sprintf('%04d-%02d-%02d',today.year,today.mon,today.mday) : s.cycle_start,
        cutoff?quota.limit_gb*1e9:monthly?s.monthly_limit:s.daily_limit,kind]) : '';
    return {traffic_ready:1,traffic_slot:+slot,traffic_label:label || 'SIM '+(+slot+1),
        traffic_plan:s.plan_name || '',traffic_used:int(s.cycle_used),traffic_limit:int(s.monthly_limit),
        traffic_today:int(s.today_used),traffic_month:int(s.month_used),traffic_end:s.cycle_end,
        traffic_alert:kind,traffic_key:key,traffic_alert_used:int(!cutoff && !monthly && daily?s.today_used:s.cycle_used),
        traffic_daily:kind==1 && !monthly && daily?1:0};
};
