#!/bin/sh
# The demo film's script, run on the target while ttgrab records the display.
# Times are seconds from the start of the recording.
B=${PREFIX:-/data/tt}/bin
V=/dev/vehicle
log() { echo "t=$(( $(date +%s) - T0 )) $1: $(grep -E '^(state|verified|failed|latency_us_p99|lamps_seen)=' /dev/telltale/stats 2>/dev/null | tr '\n' ' ')" >> /tmp/demo.log; }
at() { while [ $(( $(date +%s) - T0 )) -lt $1 ]; do sleep 0.1; done; }
beat() {   # stand-in for the vehicle bus: repeat the state every 100 ms
    rm -f /tmp/beat.stop
    while [ ! -e /tmp/beat.stop ]; do cat /tmp/beat.state > $V 2>/dev/null; sleep 0.1; done
}
T0=$(date +%s)
rm -f /tmp/demo.log
slay -f supervisor > /dev/null 2>&1; sleep 0.2
slay -f telltaled clusterd ivi replay signald > /dev/null 2>&1
at 1;  sh ${PREFIX:-/data/tt}/etc/start.sh > /dev/null                 # cold start: start-up check
at 17; $B/faultctl freeze replay > /dev/null
       echo "ignition=1 speed=72 rpm=3200 gear=4 brake=0 abs=0 airbag=0 oil=0 turn_l=0 turn_r=0 highbeam=0 battery=0 engine=0" > /tmp/beat.state
       beat &
at 19; echo "ignition=1 speed=72 rpm=3200 gear=4 brake=1 abs=0 airbag=0 oil=1 battery=1" > /tmp/beat.state
at 23; log before-overdraw; $B/faultctl overdraw > /dev/null                     # infotainment tries to cover
at 31; log overdraw; $B/faultctl normal > /dev/null
at 32; $B/faultctl hang > /dev/null                         # infotainment hangs
at 38; log hang; $B/faultctl crash ivi > /dev/null                    # ... and crashes: restarted
at 42; log crash-ivi; $B/faultctl hog 7 50 > /dev/null &                   # CPU hog above the cluster
at 44; echo "ignition=1 speed=72 rpm=3200 gear=4 brake=1 abs=0 airbag=0 oil=1 battery=1 turn_r=1" > /tmp/beat.state
at 51; log hog; touch /tmp/beat.stop                                 # the bus goes silent
at 57; log bus-silent; $B/faultctl crash telltaled > /dev/null              # the checker itself crashes
at 61; log telltaled-restarted; $B/faultctl thaw replay > /dev/null                  # bus back
at 66; slay -f supervisor > /dev/null; sleep 0.1             # without the window manager:
       slay -f telltaled > /dev/null; sleep 0.3
       on -d $B/telltaled -n > /tmp/telltaled-n.log 2>&1
at 69; log no-wm; $B/faultctl overdraw > /dev/null                     # the cover gets through, and is caught
at 78; log no-wm-overdraw; $B/faultctl normal > /dev/null
sleep 1; log end; cat /tmp/supervisor.log >> /tmp/demo.log; tail -3 /tmp/telltaled-n.log >> /tmp/demo.log
