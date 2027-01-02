#!/bin/bash
# Internet play between two homes, on one Linux PC: each player sits in a network of their own behind a router that translates addresses
# and lets nothing in that wasn't asked for (network namespaces, iptables), and a third network holds the relay server (tools/relay.py).
# Needs root, iproute2, iptables, python3 and a Headless build.
#   sudo bash tools/nat_test.sh [--exe build/linux/Headless/bin/coop_headless] [--ticks 900] [--lag 0] [--jitter 0] [--loss 0]
# Checks that: a direct join to the host's home address is stopped by the router (so the networks are really closed), and a join by room
# code through the relay plays the whole match with the same state hash on both sides.
# --loss is the percentage of packets each home's line loses in each direction (the system's TCP then sends them again, as on a real line).
# --lag and --jitter are added by the two games (--net-lag, --net-jitter), ms.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
exe="$root/build/linux/Headless/bin/coop_headless"; ticks=900; lag=0; jitter=0; loss=0
while [ $# -gt 1 ]; do
    case "$1" in
    --exe) exe=$(realpath "$2") ;; --ticks) ticks=$2 ;; --lag) lag=$2 ;; --jitter) jitter=$2 ;; --loss) loss=$2 ;;
    *) echo "unknown option $1"; exit 2 ;;
    esac
    shift 2
done
[ "$(id -u)" = 0 ] || { echo "needs root (network namespaces)"; exit 2; }
[ -x "$exe" ] || { echo "no $exe: build Headless first"; exit 2; }
id=mknat$$; logs=$(mktemp -d); failures=0
cleanup() {
    for n in net ra rb a b; do
        ip netns pids "$id-$n" 2>/dev/null | xargs -r kill 2>/dev/null
        ip netns del "$id-$n" 2>/dev/null
    done
}
trap cleanup EXIT
inside() { local n=$1; shift; ip netns exec "$id-$n" "$@"; }
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; failures=$((failures + 1)); fi; }

for n in net ra rb a b; do ip netns add "$id-$n" && inside $n ip link set lo up || exit 2; done
inside net ip link add wan type bridge && inside net ip link set wan up && inside net ip addr add 203.0.113.1/24 dev wan || exit 2
k=10
for home in a b; do
    router=r$home; k=$((k + 1))
    ip -n "$id-$router" link add wan type veth peer name "to$home" netns "$id-net"
    ip -n "$id-$router" link add lan type veth peer name eth0 netns "$id-$home"
    inside net ip link set "to$home" master wan up
    inside $router ip addr add "203.0.113.$k/24" dev wan; inside $router ip link set wan up
    inside $router ip addr add 192.168.0.1/24 dev lan; inside $router ip link set lan up
    inside $home ip addr add 192.168.0.10/24 dev eth0; inside $home ip link set eth0 up # both homes use the same addresses, as real ones do
    inside $home ip route add default via 192.168.0.1
    inside $router sysctl -qw net.ipv4.ip_forward=1
    inside $router iptables -t nat -A POSTROUTING -o wan -j MASQUERADE
    inside $router iptables -P FORWARD DROP
    inside $router iptables -A FORWARD -i lan -j ACCEPT
    inside $router iptables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    inside $router iptables -A INPUT -i wan -m conntrack --ctstate NEW -j DROP
    if [ "$loss" != 0 ]; then # both directions of this home's line
        inside $router iptables -I FORWARD 1 -m statistic --mode random --probability "$(awk -v p="$loss" 'BEGIN { print p / 100 }')" -j DROP
    fi
done

play="--headless --bot --exit-tick $ticks --fps 120 --net-lag $lag --net-jitter $jitter"
# 1. Direct join from the other home
inside a "$exe" --host 27015 --players 2 --auto-start 2 --seed 7 $play >"$logs/direct_host" 2>&1 &
sleep 1
timeout 15 ip netns exec "$id-b" "$exe" --join 203.0.113.11:27015 $play >"$logs/direct_join" 2>&1
! grep -q "^FINAL.*tick=$ticks " "$logs/direct_join"; check $? "a direct join without port forwarding doesn't get in"
ip netns pids "$id-a" | xargs -r kill 2>/dev/null; wait 2>/dev/null

# 2. By room code
inside net python3 -u "$root/tools/relay.py" --bind 203.0.113.1 >"$logs/relay" 2>&1 &
for _ in $(seq 50); do grep -q "relay on" "$logs/relay" && break; sleep 0.1; done
relay=ws://203.0.113.1:27020
start=$(date +%s.%N)
inside a "$exe" --host --relay $relay --players 2 --auto-start 2 --seed 7 --hash-log "$logs/host.hashes" $play >"$logs/host" 2>&1 & host=$!
code=""
for _ in $(seq 100); do code=$(grep -oa "in room [0-9]*" "$logs/host" | grep -o "[0-9]*$"); [ -n "$code" ] && break; sleep 0.1; done
[ -n "$code" ]; check $? "the host gets a room code ($code)"
timeout $((ticks / 10 + 30)) ip netns exec "$id-b" "$exe" --join "${code:-0}" --relay $relay --hash-log "$logs/join.hashes" $play >"$logs/join" 2>&1
( sleep 10; kill $host 2>/dev/null ) & killer=$!
wait $host; kill $killer 2>/dev/null
grep -h "^FINAL" "$logs/host" "$logs/join"
awk -v s="$start" -v e="$(date +%s.%N)" -v t="$ticks" 'BEGIN { printf "%d ticks in %.1f s with the join\n", t, e - s }'
grep -q "^FINAL.*tick=$ticks .*desync=0" "$logs/host" && grep -q "^FINAL.*tick=$ticks .*desync=0" "$logs/join"; check $? "both play to tick $ticks by room code"
[ -s "$logs/host.hashes" ] && cmp -s "$logs/host.hashes" "$logs/join.hashes"; check $? "the same state hash on every tick"
if [ $failures = 0 ]; then echo PASS; rm -rf "$logs"; else echo "FAIL: logs in $logs"; fi
exit $((failures > 0))
