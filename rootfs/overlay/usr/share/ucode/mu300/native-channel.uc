// MU5358 banks provide independent owners; firmware still needs SPACTCARD. No I/O.
// Require the match to cover the input: newer ucode may treat ^/$ as line anchors.
function whole(s, re) { let m = match(s, re); return m && m[0] === '' + s ? m : null; }

export function slot(device) {
    let m=whole(device || '',/^\/dev\/stty_nr([0-5])$/);
    return m?int(int(m[1])/3):null;
};
export function wire(device,command) {
    let card=slot(device), scoped=match(command || '',/^AT\+SPACTCARD=([01]);/);
    // Extra engineering AT ports are shared. Their number is not a SIM ID;
    // only an explicit firmware SPACTCARD prefix selects the target card.
    if (device=='/dev/stty_nr6' || device=='/dev/stty_nr7') return scoped ? command : null;
    if(card==null || (scoped && int(scoped[1])!=card))return null;
    return command;
};
