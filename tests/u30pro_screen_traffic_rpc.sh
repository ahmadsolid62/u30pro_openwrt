#!/bin/sh
# Disposable --network none container. No production devices or WAN are mounted.
set -eu
root=/tmp/screen-traffic-rpc
mkdir -p "$root/modules/mu300" "$root/disk/sim1" "$root/ram/sim1" "$root/net" /var/run/ubus /etc/config /etc/unisoc-modem/traffic /run/unisoc-modem-traffic
cat > "$root/modules/mu300/dash.uc" <<'UC'
import * as fs from 'fs';
export function info(){return json(fs.readfile('/tmp/screen-traffic-rpc/view.json'));};
export function status(){return {cell:{cfun:1,operator:'test'},sig:{}};};
UC
printf 'export function status(){return {};};\n' > "$root/modules/mu300/wifi-native.uc"
printf 'export function carrier_name(v){return v || "";};\n' > "$root/modules/mu300/carrier.uc"
cat > /etc/config/unisoc_modem <<'CFG'
config unisoc_modem 'main'
 option sim_slots '2'
 option data_sim '0'
 option data_interface 'wan'
 option sim0_device 'fake0'
 option sim1_device 'fake1'
CFG
for n in 0 1; do
 mkdir -p "$root/net/fake$n/statistics"
 echo 1000 > "$root/net/fake$n/statistics/rx_bytes"
 echo 1000 > "$root/net/fake$n/statistics/tx_bytes"
 echo "$((10+n))" > "$root/net/fake$n/ifindex"
done
ubusd > "$root/ubus.log" 2>&1 & bus_pid=$!
trap 'kill ${feed_pid:-} ${account_pid:-} ${owner_pid:-} "$bus_pid" 2>/dev/null || true' EXIT
for i in 1 2 3 4 5; do [ ! -S /var/run/ubus/ubus.sock ] || break; sleep 1; done
ucode /src/tests/u30pro_screen_traffic_rpc.uc owner > "$root/owner.log" 2>&1 & owner_pid=$!
MU300_TRAFFIC_DIR="$root/disk" MU300_TRAFFIC_RUN="$root/ram" MU300_TRAFFIC_SYS="$root/net" \
ucode /src/openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/traffic > "$root/account.log" 2>&1 & account_pid=$!
for i in 1 2 3 4 5; do
 [ "$(ubus -S list unisoc.traffic)" != unisoc.traffic ] || break
 sleep 1
done
ucode -L "$root/modules/*.uc" -L '/src/devices/u30pro/overlay/usr/share/ucode/*.uc' \
 /src/devices/u30pro/overlay/usr/sbin/u30pro-ui-feed > "$root/feed.log" 2>&1 & feed_pid=$!
if ! ucode /src/tests/u30pro_screen_traffic_rpc.uc; then
 cat "$root/owner.log" "$root/account.log" "$root/feed.log"
 exit 1
fi
# Actual shell adapter -> production ucode worker -> ubus result, no modem/RF.
kill "$feed_pid" "$account_pid"
wait "$feed_pid"; wait "$account_pid"
mkdir -p /usr/libexec/unisoc-modem
cp /src/openwrt/luci-app-mu300/root/usr/libexec/unisoc-modem/traffic-policy* /usr/libexec/unisoc-modem/
export MU300_TRAFFIC_DIR="$root/disk" MU300_TRAFFIC_RUN="$root/ram" MU300_RADIO_ALLOWED=/bin/true
printf '1\n' > /run/mu300-data-sim-actual
printf '{"slots":{"0":{"enabled":true,"limit_gb":8},"1":{"enabled":true,"limit_gb":190}}}\n' > "$root/disk/policy.json"
printf '{"clock_ok":true,"cycle_used":190000000000}\n' > "$root/ram/view-sim1.json"
ucode /usr/libexec/unisoc-modem/traffic-policy tick
control=/src/devices/u30pro/overlay/usr/sbin/u30pro-panel-control
sh "$control" data-toggle 1 1 0 123
jsonfilter -i "$root/data-result.json" -e '@.token' | grep -qx 123
jsonfilter -i "$root/data-result.json" -e '@.result.needs_confirm' | grep -qx true
ubus call network.interface.wan status | jsonfilter -e '@.up' | grep -qx false
sh "$control" data-toggle 1 1 1 124
jsonfilter -i "$root/data-result.json" -e '@.result.ok' | grep -qx true
jsonfilter -i "$root/disk/policy.json" -e '@.slots["1"].enabled' | grep -qx false
jsonfilter -i "$root/disk/policy.json" -e '@.slots["0"].enabled' | grep -qx true
ucode /usr/libexec/unisoc-modem/traffic-policy tick
ubus call network.interface.wan status | jsonfilter -e '@.up' | grep -qx true
sh "$control" data-toggle 0 1 1 125
jsonfilter -i "$root/data-result.json" -e '@.result.error' | grep -qx selection_changed
sh "$control" data-toggle 1 0 0 126
ucode /usr/libexec/unisoc-modem/traffic-policy tick
ubus call network.interface.wan status | jsonfilter -e '@.up' | grep -qx false
if sh "$control" data-toggle '1;exit' 1 1 127; then exit 1; fi
echo 'PASS real screen action/result RPC, quota consent, peer preservation and manual off'
