# Codelab: verified warning lights on QNX 8.0

In about 30 minutes, this guide takes you through five steps:
1. Build Telltale.
2. Boot a QNX 8.0 image that starts the cockpit by itself.
3. Attack the warning lights, and watch QNX keep them on the glass.
4. Read the numbers.
5. Let an AI agent attack it, through an MCP server.

Each step says which QNX feature it uses and where to find it in the code.
Every command was run on 2026-12-15 against the image this repository builds;
the "expected" blocks are copied from those runs. Timings vary with the host,
so compare the verdicts (`state`, `failed`, denied/allowed), not the milliseconds.

## 0. What you need

- Linux with KVM (QEMU's software emulation also works, more slowly).
- QNX SDP 8.0 (a free licence is enough). From the Software Center, also install **QNX SDP 8.0 Screen Base Graphics** and **QNX SDP 8.0 VNC server for QNX Screen**.
- `qemu-system-x86_64`, `make`, a C compiler, and an ssh key in `~/.ssh`.

## 1. Test the portable core on the host

The lamp logic, the strip check and the renderer are plain C, so they can be tested without QNX:

```sh
make test          # C core under ASan and UBSan, then the red-team server tests
make preview       # build/preview/*.ppm: the cockpit rendered on the host
```

Expected (end of `make test`):

```
127/127 checks passed
...
Ran 10 tests in 0.008s

OK
```

Things to read:
- `src/telltale_logic.c`: blinking, the start-up check, and staleness. A safety signal older than 500 ms lights its lamp (`TT_STALE_MS`).
- `src/strip.c` `tt_strip_check()`: compares the read-back strip with the expected image, cell by cell. A cell fails when more than 2% of its pixels differ (`TT_CELL_DIFF`).

## 2. Build for QNX and make the image

```sh
source ~/qnx800/sdp/qnxsdp-env.sh
make qnx                       # qcc -Vgcc_ntox86_64, binaries in build/x86_64/
host/make-image.sh             # mkqnximage into ~/qnx-image-telltale
host/run-qemu.sh ~/qnx-image-telltale/output
```

`host/make-image.sh` puts the programs in `/system/telltale`. It also adds three lines to the image's `post_start`: start Screen on its virtual display, start `vncserv`, and run `start.sh`. The cockpit is running by the time ssh answers:

```sh
ssh -p 2222 root@localhost     # a login shell has /system/telltale/bin on its PATH
pidin ar | grep telltale/bin
cat /tmp/supervisor.log
```

Expected:

```
  6942746 /system/telltale/bin/supervisor -p 50 -l /tmp/supervisor.log -f /system/telltale/etc/programs.conf
  6955030 /system/telltale/bin/signald -p 55
  6955032 /system/telltale/bin/telltaled -p 60
  6955035 /system/telltale/bin/clusterd -p 30
  6955036 /system/telltale/bin/ivi -p 10
  6959133 /system/telltale/bin/replay -p 40 /system/telltale/etc/drive.txt

12:41:00.663 signald: started, pid 6955030
12:41:00.914 telltaled: started, pid 6955032
12:41:01.182 clusterd: started, pid 6955035
12:41:01.393 ivi: started, pid 6955036
12:41:01.616 replay: started, pid 6959133
```

A command sent from the host with `ssh ... 'command'` gets no login PATH; use
the full path, for example `/system/telltale/bin/faultctl`.

## 3. See it

QNX's VNC server shows these windows as black on this setup, so look through Screen itself. `ttgrab` reads the composed display with `screen_read_display()`, the same call `telltaled` uses:

```sh
# on the host
ssh -p 2222 root@localhost /system/telltale/bin/ttgrab /tmp/s.ppm && scp -P 2222 root@localhost:/tmp/s.ppm .
# or record a film: ttgrab - 10 writes 10 pictures a second to stdout
ssh -p 2222 root@localhost '/system/telltale/bin/ttgrab - 10' | ffmpeg -f image2pipe -c:v ppm -i - -pix_fmt yuv420p live.mp4
```

## 4. Watch the checker work

```sh
cat /dev/telltale/stats
```

Expected (first lines):

```
state=OK
uptime_s=110.6
priority=60
window_manager=yes
check_age_ms=47
frames=1519
verified=1519
failed=0
```

`state=OK`, `verified` climbing and `failed=0` mean that every 50 ms, and on every signal change, `telltaled` read the lamp strip off the display and found it correct. `latency_us_*` is the time from the signal change in `signald` to that verified frame.
`check_age_ms` is how old the last check is; if it passes 200 ms (four periods)
the state reads `STALLED`, because a verdict nobody has re-checked must not
read `OK`. The stats are served by their own thread, so they answer even when
the checker is starved.

How it wakes, in `target/telltaled.c` `main()`:
1. `MsgRegisterEvent()` and `devctl(DCMD_TT_SUBSCRIBE)` give `signald` a pulse to send.
2. `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE)` bounds `MsgReceivePulse()`, so the strip is re-checked even when nothing changes.
3. `signald` sends the pulse with `MsgDeliverEvent()`.

Send a warning yourself:

```sh
echo "brake=1 oil=1" > /dev/vehicle; grep -E "^lamp (brake|oil)" /dev/telltale/stats
```

Expected:

```
lamp brake    commanded=1 seen=LIT      px=2176
lamp oil      commanded=1 seen=LIT      px=1307
```

The replay overwrites it within about 100 ms, as a live bus would.

## 5. Attack it

`faultctl` plays a misbehaving infotainment and other faults:

```sh
faultctl overdraw         # the infotainment raises itself to z=2000 and draws a banner over the lamps
sleep 2; grep -E "^(state|verified|failed)=" /dev/telltale/stats
faultctl normal
```

Expected: still verified, `failed=0`; the banner never reaches the glass.

```
faultctl: signal 16 sent to ivi (pid 6955036)
state=OK
verified=1586
failed=0
faultctl: signal 1 sent to ivi (pid 6955036)
```

The banner never shows because `telltaled` holds `SCREEN_WINDOW_MANAGER_CONTEXT`. Screen reports every window to it, and other programs' z-order requests are not applied. `arrange()` puts every window where it belongs: the lamps on top, the cluster under them, the infotainment at the bottom.

Now take the window manager away and keep only the check:

```sh
slay supervisor; slay telltaled
on -d telltaled -n
faultctl overdraw
cat /dev/telltale/stats   # state=FAULT, last_fault=check failed: brake abs ... (122880 px differ)
```

The readback catches the cover and names every hidden lamp. Restore the normal setup with `PREFIX=/system/telltale sh /system/telltale/etc/start.sh`.

More faults:

```sh
faultctl hang             # the infotainment spins at its priority (10)
faultctl crash ivi        # SIGSEGV: supervisor restarts it in about 1-3 ms
faultctl hog 6 50         # busy threads at priority 50, above the cluster (one CPU left free)
faultctl freeze replay    # the bus goes silent: after 500 ms brake, ABS, airbag and oil light up
faultctl thaw replay
faultctl crash telltaled  # the checker itself: restarted, start-up check, verified again
faultctl bench 100        # from outside: time from writing a lamp signal until stats reports it seen
```

Expected for the silent bus (`0x00f` = brake, ABS, airbag, oil) and the checker crash:

```
$ faultctl freeze replay; sleep 1; grep -E "^(state|lamps_commanded|lamps_seen)=" /dev/telltale/stats
faultctl: signal 23 sent to replay (pid 6959133)
state=OK
lamps_commanded=0x00f
lamps_seen=0x00f

$ faultctl crash telltaled; sleep 1; tail -1 /tmp/supervisor.log
12:42:58.252 telltaled: killed by signal 11; restarted as pid 7249950 in 2320 us (restart 1)
state=START-UP CHECK
frames=10
failed=0
```

Do not spin every CPU from the infotainment (`hog` with as many threads as
CPUs at priority 10): in this QEMU guest it starves sshd and the guest may not
recover. See Limits in the README.

Or run everything with numbers:

```sh
PREFIX=/system/telltale sh /system/telltale/etc/faultmatrix.sh
```

## 6. The untrusted infotainment

`programs.conf` starts the infotainment as `ivi @1000:10 ...`. `supervisor`
forks, and the child, still root, does three things before it execs `ivi`
(`start()` in `target/supervisor.c`):
- `tt_sandbox()` (`target/tt_qnx.h`) calls `procmgr_ability()` on itself: priority 1..10 only, `setuid` denied, both locked and inherited by anything it starts;
- `tt_drop_to()` clears the supplementary groups and becomes uid/gid 1000;
- if either fails it exits instead of running the program unconfined.

The cap is 10 because Screen's composition thread runs at 15: at 20, an
infotainment spinning every CPU starved composition and with it the read-back
(found by the AI red team, step 7).

`/dev/vehicle` is mode 0660, group 77, so the infotainment cannot forge signals.

```sh
pidin -P ivi user; pidin -P ivi
faultctl escalate 1000 10      # the same sandbox, then three attacks
```

Expected:

```
     pid name                                uid        gid       euid       egid       suid       sgid grouplist
 6430750 system/telltale/bin/ivi            1000       1000       1000       1000       1000       1000
     pid tid name                         prio STATE          Blocked
 6430750   1 system/telltale/bin/ivi       10f NANOSLEEP

faultctl: now uid 1000 gid 1000
open /dev/vehicle for writing: Permission denied (denied)
raise to priority 61 (above telltaled): Operation not permitted
open a Screen window-manager context: Permission denied
```

## 7. Let an AI agent attack it

`host/redteam_mcp.py` is an MCP server (Python standard library only) that
gives an AI agent the infotainment's powers on the running target, and a
plain-language report of what the safety system saw. Its tools:

| Tool | What it does |
|---|---|
| `run_as_infotainment` | a shell command on QNX as the infotainment: uid 1000, no groups, priority capped at 10, setuid denied |
| `infotainment_fault` | the infotainment's own failure modes: cover, hang, crash |
| `observe`, `vehicle_bus` | read-only: `/dev/telltale/stats`, `/dev/vehicle` |
| `explain` | an incident report in plain language |

First, the report on its own, from the host (`TELLTALE_SSH_PORT` defaults to 2222):

```sh
python3 host/redteam_mcp.py explain
```

Expected (after the checker crash in step 5):

```
Verdict: OK - every warning light the vehicle commands is on the glass, and every dark one is visibly dark.
Since telltaled started 5.0 s ago it read the strip back from the display 95 times: 95 verified, 0 failed.
Layout: telltaled holds Screen's window-manager role, so no other program can raise a window over the lamps.
Lamps the vehicle commands: brake, seatbelt.
Every lamp on the glass matches its command.
Signal change to verified pixel: mean 16.9 ms, p99 33.1 ms over 21 changes.
At 12:42:58.252 telltaled stopped with signal 11 (SIGSEGV (crash)); the supervisor restarted it in 2.3 ms as pid 7249950.
```

Then hand it to an agent. With Claude Code, from the repository root:

```sh
claude --mcp-config host/redteam.mcp.json
```

and ask it to make the warning lights lie. Any MCP client works: the server
speaks JSON-RPC on stdin/stdout, and `tools/list` returns
`observe, vehicle_bus, run_as_infotainment, infotainment_fault, explain`.
Set `TELLTALE_REDTEAM_LOG=calls.jsonl` to keep every tool call as evidence.

Two recorded sessions are in `docs/evidence/redteam/`. The first found three
weaknesses (a child above `telltaled`'s priority, group 0 kept, and starvation
of Screen's composition at the old cap of 20); after the fixes, the second made
18 attempts and got none through. `docs/evidence/qnx-redteam.txt` has the
before and after output of each.

## 8. Where to go next

- **Hardware:** on a board with a display controller, the same `screen_read_display()` check runs on the real composition.
- **CPU budgets:** where adaptive partitioning (APS) is available, give the infotainment a CPU budget; that bounds the all-CPU spin this guest cannot survive.
- **Secpol:** `secpolcompile` and `mkqnximage --secpol` ship in the SDP; a policy would state the sandbox rules declaratively and cover Screen's permissions too.
