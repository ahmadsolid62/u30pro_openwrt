// Whole-device, live NR0 indication. Never persist or infer a SIM from ingress.
// Require the match to cover the input: newer ucode may treat ^/$ as line anchors.
function whole(s, re) { let m = match(s, re); return m && m[0] === '' + s ? m : null; }

export function tracker(supported, notify) {
    let known=false, active=false;
    function snapshot() { return {supported:!!supported,known,active}; }
    function set(next_known,next_active) {
        if(known==next_known && active==next_active)return;
        known=next_known;active=next_active;
        notify(snapshot());
    }
    return {
        snapshot,
        reset:()=>set(false,false),
        ingest:(channel,line)=>{
            if(!supported || channel!='stty_nr0')return;
            let m=whole(line,/^\+SPHIGHRAILINFO:\s*([01])\s*$/);
            if(m)set(true,m[1]=='1');
        }
    };
};
