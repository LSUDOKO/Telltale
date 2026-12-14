#!/bin/sh
# Inject each fault into the running cockpit and record what the warning
# lights did. Run on the QNX target after start.sh. Output: plain text.
B=${PREFIX:-/data/tt}/bin
S=/dev/telltale/stats
stat() { grep -E "^($1)=" $S | tr '\n' ' '; echo; }
hdr() { echo; echo "== $1"; }
mark() { V0=$(grep ^verified= $S | cut -d= -f2); F0=$(grep ^failed= $S | cut -d= -f2); }
delta() { V1=$(grep ^verified= $S | cut -d= -f2); F1=$(grep ^failed= $S | cut -d= -f2);
          echo "frames verified during fault: $((V1-V0)), failed: $((F1-F0))"; }

echo "Telltale fault matrix on $(uname -a)"
echo "date: $(date -u)"
sleep 3
hdr "0. baseline: drive replay running"
stat "state|frames|verified|failed|latency_n|latency_us_mean|latency_us_p99|latency_us_max|readback_us_max"
$B/faultctl bench 100 battery

hdr "1. infotainment tries to cover the warning lights (overdraw)"
mark; $B/faultctl overdraw; sleep 3; delta
stat "state|lamps_commanded|lamps_seen"
$B/ttgrab /tmp/fm-overdraw.ppm
$B/faultctl normal; sleep 1

hdr "2. infotainment hangs in a busy loop at its priority (10)"
mark; $B/faultctl hang; sleep 1
$B/faultctl bench 50 battery
sleep 1; delta
$B/faultctl crash ivi; sleep 1

hdr "3. CPU hog: busy threads at priority 50 on all CPUs but one, 6 s (above cluster, IVI and replay)"
mark; $B/faultctl hog 6 50 & sleep 0.5
$B/faultctl bench 50 battery
wait; delta
stat "state|latency_us_p99|latency_us_max"

hdr "4. infotainment crashes (SIGSEGV); supervisor restarts it"
$B/faultctl crash ivi; sleep 1.5
tail -1 /tmp/supervisor.log
stat "state"

hdr "5. cluster crashes; supervisor restarts it"
$B/faultctl crash clusterd; sleep 1.5
tail -1 /tmp/supervisor.log

hdr "6. vehicle bus goes silent (replay frozen): safety lamps must come on"
$B/faultctl freeze replay; sleep 1.2
stat "state|lamps_commanded|lamps_seen"
cat /dev/vehicle | head -10
$B/faultctl thaw replay; sleep 1

hdr "7. telltaled itself crashes; supervisor restarts it"
$B/faultctl crash telltaled; sleep 2
tail -1 /tmp/supervisor.log
grep "verified again\|windows on" /tmp/telltaled.log | tail -2
stat "state|frames|verified|failed|uptime_s"

hdr "end: totals since the last telltaled start"
stat "state|frames|verified|failed|demotions|recoveries|latency_n|latency_us_mean|latency_us_p99|latency_us_max"
