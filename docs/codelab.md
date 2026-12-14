# Codelab: verified warning lights on QNX 8.0

In about 30 minutes, this guide takes you through four steps:
1. Build Telltale.
2. Boot a QNX 8.0 image that starts the cockpit by itself.
3. Attack the warning lights, and watch QNX keep them on the glass.
4. Read the numbers.

Each step says which QNX feature it uses and where to find it in the code.

## 0. What you need

- Linux with KVM (QEMU's software emulation also works, more slowly).
- QNX SDP 8.0 (a free licence is enough). From the Software Center, also install **QNX SDP 8.0 Screen Base Graphics** and **QNX SDP 8.0 VNC server for QNX Screen**.
- `qemu-system-x86_64`, `make`, a C compiler, and an ssh key in `~/.ssh`.

## 1. Test the portable core on the host

The lamp logic, the strip check and the renderer are plain C, so they can be tested without QNX:

```sh
make test          # 127/127 checks passed (built with ASan and UBSan)
make preview       # build/preview/*.ppm: the cockpit rendered on the host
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
pidin ar | grep telltale       # supervisor, signald, telltaled, clusterd, ivi, replay
cat /tmp/supervisor.log
```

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

`state=OK`, `verified` climbing and `failed=0` mean that every 50 ms, and on every signal change, `telltaled` read the lamp strip off the display and found it correct. `latency_us_*` is the time from the signal change in `signald` to that verified frame.

How it wakes, in `target/telltaled.c` `main()`:
1. `MsgRegisterEvent()` and `devctl(DCMD_TT_SUBSCRIBE)` give `signald` a pulse to send.
2. `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE)` bounds `MsgReceivePulse()`, so the strip is re-checked even when nothing changes.
3. `signald` sends the pulse with `MsgDeliverEvent()`.

Send a warning yourself:

```sh
echo "brake=1 oil=1" > /dev/vehicle
```

The replay overwrites it within about 100 ms, as a live bus would.

## 5. Attack it

`faultctl` plays a misbehaving infotainment and other faults:

```sh
faultctl overdraw         # the infotainment raises itself to z=2000 and draws a banner over the lamps
cat /dev/telltale/stats   # still verified, failed=0: the banner never reaches the glass
faultctl normal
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
faultctl crash ivi        # SIGSEGV: supervisor restarts it in under 2 ms
faultctl hog 6 50         # busy threads at priority 50, above the cluster
faultctl freeze replay    # the bus goes silent: after 500 ms brake, ABS, airbag and oil light up
faultctl thaw replay
faultctl crash telltaled  # the checker itself: restarted, start-up check, verified again
faultctl bench 100        # from outside: time from writing a lamp signal until stats reports it seen
```

Or run everything with numbers:

```sh
PREFIX=/system/telltale sh /system/telltale/etc/faultmatrix.sh
```

## 6. The untrusted infotainment

`programs.conf` starts the infotainment as `ivi @1000:20 ...`, which means two things:
- `supervisor` spawns it as uid 1000 (`posix_spawnattr_setcred()`);
- `tt_sandbox()` in `target/tt_qnx.h` calls `procmgr_ability()` on its pid. That caps its priority at 20 and denies `setuid`, and both are locked.

`/dev/vehicle` is mode 0660, group 77, so the infotainment cannot forge signals.

Try the attack with the same sandbox:

```sh
faultctl escalate 1000 20
# open /dev/vehicle for writing: Permission denied (denied)
# raise to priority 61 (above telltaled): Operation not permitted
```

## 7. Where to go next

- **Hardware:** on a board with a display controller, the same `screen_read_display()` check runs on the real composition.
- **CPU budgets:** where APS or `slm` is available, put the infotainment in its own partition.
- **Secpol:** with the secpol tools, close the short window between `posix_spawn()` and `procmgr_ability()` by applying a policy at spawn.
