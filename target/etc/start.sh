#!/bin/sh
# Start the Telltale cockpit on a QNX 8.0 guest. Screen must be running.
# Logs: /tmp/supervisor.log (restarts), /tmp/<program>.log
# the supervisor first, or it restarts what we stop
slay -f supervisor > /dev/null 2>&1
sleep 0.2
slay -f mtouch telltaled clusterd ivi replay signald > /dev/null 2>&1
sleep 0.3
P=${PREFIX:-/data/tt}
$P/bin/supervisor -p 50 -l /tmp/supervisor.log -f $P/etc/programs.conf < /dev/null > /dev/null 2>&1 &
echo "telltale: started (watch: cat /dev/telltale/stats; tail /tmp/supervisor.log)"
