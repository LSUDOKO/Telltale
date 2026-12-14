# Telltale

**Warning lights that survive the infotainment.**

A car's warning lights (brake, airbag, oil, ABS) must reach the driver's eyes even when the infotainment beside them crashes, hangs, eats the CPU or draws over them. In most cockpits nothing checks what is actually on the glass.

Telltale is a QNX 8.0 cockpit that checks. Every frame, `telltaled` reads the composed display back from QNX Screen and compares the warning-light strip with what the vehicle signals command, pixel by pixel. It also owns the window layout, so the untrusted infotainment cannot cover the lamps in the first place. It measures the time from a vehicle signal to a verified pixel.

Everything below was measured on QNX 8.0 (x86_64, QEMU with KVM, 2 vCPUs) and is recorded in [`docs/evidence/`](docs/evidence).

[![The demo film](docs/img/film-still.png)](docs/film/telltale-demo.mp4)

**Demo film (99 s):** [`docs/film/telltale-demo.mp4`](docs/film/telltale-demo.mp4). It was recorded from the QNX display itself with `ttgrab`, while [`target/etc/demo.sh`](target/etc/demo.sh) ran these faults in turn:
- a cover attack;
- an infotainment hang, then a crash;
- a CPU hog;
- a silent vehicle bus;
- a crash of the checker itself;
- the same cover attack without the window manager.

## Results on QNX 8.0

| What | Result | Evidence |
|---|---|---|
| Signal to verified pixel, inside `telltaled` | mean 1.4–1.7 ms; p99 2.4 ms idle, up to 14 ms while the drive replays (n = 12–52 per run) | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt), [fault-matrix-boot-image.txt](docs/evidence/fault-matrix-boot-image.txt) |
| Write to `/dev/vehicle` until the lamp is seen on the display, measured from outside | 6–11 ms mean, 15–35 ms p99 | [fault-matrix.txt](docs/evidence/fault-matrix.txt) |
| Infotainment raises an advert over the lamps | 58/58 frames verified; the advert never reaches the screen | fault matrix, step 1 |
| Infotainment hangs in a busy loop | 201/201 frames verified | step 2 |
| CPU hog at priority 50 on 1 of the 2 vCPUs, above the cluster | 167/167 frames verified, p99 20 ms | step 3 |
| Infotainment, cluster or `telltaled` crashes | restarted by `supervisor` in 0.5–1.4 ms | steps 4, 5, 7 |
| Vehicle bus goes silent | after 500 ms, brake, ABS, airbag and oil light up as stale | step 6 |
| Without the window manager (`telltaled -n`), the advert is drawn over the lamps | detected: state FAULT, 122,880 px differ, every lamp named | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt), film at 1:15 |
| Sandboxed infotainment tries to write `brake=0 airbag=0`, or to raise itself above `telltaled` | `Permission denied`, `Operation not permitted` | [qnx-security.txt](docs/evidence/qnx-security.txt) |
| Infotainment tries to become Screen's window manager | `Resource busy` while `telltaled` runs; if it takes the role during a restart, `telltaled` reports `state=FAULT window_manager=taken` on the first frame | [qnx-window-manager.txt](docs/evidence/qnx-window-manager.txt) |
| Boot image | the cockpit starts at boot, and the whole fault matrix passes again | [fault-matrix-boot-image.txt](docs/evidence/fault-matrix-boot-image.txt) |
| Portable core (logic, strip check, renderer) | 127/127 host checks under ASan and UBSan | `make test` |

## How it works

```mermaid
flowchart LR
    replay["replay (FIFO 40)<br/>recorded drive"] -->|write| signald
    faultctl -->|faults| ivi
    signald["signald (FIFO 55)<br/>/dev/vehicle resmgr"] -->|pulse| telltaled
    signald -->|pulse| clusterd
    telltaled["telltaled (FIFO 60)<br/>window manager + checker"] -->|lamp strip| Screen
    clusterd["clusterd (FIFO 30)<br/>gauges"] --> Screen
    ivi["ivi (FIFO 10, uid 1000)<br/>untrusted"] --> Screen
    Screen["QNX Screen<br/>composed display"] -->|screen_read_display| telltaled
    telltaled -->|/dev/telltale/stats| clusterd
    supervisor["supervisor (FIFO 50)<br/>posix_spawn, waitpid"] -.restarts.-> telltaled
```

1. **`signald`** is a resource manager at `/dev/vehicle`. Writers send `name=value` lines. Readers either `devctl` for a snapshot or register a pulse, which `signald` delivers with `MsgDeliverEvent` on every change.
2. **`telltaled`** wakes on that pulse and turns signals into lamp states (blinking, staleness, start-up check). It draws the strip in its own window, reads the strip back from the composed display and checks every lamp cell. Even when nothing changes, it re-checks every 50 ms, because anything can cover the lamps at any moment.
3. As **Screen's window manager**, `telltaled` owns z-order and position: its own window on top, the cluster under it, the infotainment at the bottom. Requests from other programs to raise themselves are not applied.
4. **`supervisor`** starts everything and restarts whatever dies. The infotainment runs untrusted: as uid 1000, with its priority capped at 20.

## Where the QNX work is (for the judges)

The **Technological Implementation** criterion asks for the QNX files and functions behind each claim:

| Claim | QNX API | Where |
|---|---|---|
| Read back what the driver sees | `screen_read_display()` on the lamp-strip rectangle | `target/telltaled.c` `check()`; full display in `target/ttgrab.c` |
| Own the layout so the lamps cannot be covered | `screen_create_context(SCREEN_WINDOW_MANAGER_CONTEXT)`, `screen_get_event()` (window CREATE/PROPERTY), `SCREEN_PROPERTY_ZORDER`, `SCREEN_PROPERTY_POSITION` | `target/telltaled.c` `screen_setup()`, `track_windows()`, `arrange()`, `z_for()`, `pos_for()` |
| Per-lamp pixel check (2% tolerance per cell) | portable C, host-tested | `src/strip.c` `tt_strip_check()`, `TT_CELL_DIFF` in `src/strip.h` |
| Vehicle signals as a QNX resource manager | `resmgr_attach()`, `iofunc_attr_init()`, `iofunc_devctl_default()`, `MsgDeliverEvent()` | `target/signald.c` |
| Wake on change, without polling | `ChannelCreate()`, `SIGEV_PULSE_INIT`, `MsgRegisterEvent()`, `devctl(DCMD_TT_SUBSCRIBE)`, `MsgReceivePulse()` | `target/telltaled.c` `main()`, `target/clusterd.c` |
| Periodic re-check | `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE)` before `MsgReceivePulse()` | `target/telltaled.c` `main()` |
| Deterministic scheduling | `pthread_setschedparam(SCHED_FIFO)`, `mlockall()` | `target/tt_qnx.h` `tt_set_prio()`, `target/telltaled.c`, `target/signald.c` |
| Stats for the cluster and for tests | a second resource manager, `/dev/telltale/stats`, in a low-priority thread | `target/telltaled.c` |
| Restart on crash | `posix_spawn()`, `waitpid()` | `target/supervisor.c` |
| Untrusted infotainment | `posix_spawnattr_setcred()` with `POSIX_SPAWN_SETCRED`; `procmgr_ability()` with a locked `PROCMGR_AID_PRIORITY` subrange and `PROCMGR_AID_SETUID` denied; `/dev/vehicle` mode 0660, group 77 | `target/tt_qnx.h` `tt_sandbox()`, `target/supervisor.c`, `target/signald.c` |
| Fail safe when the bus goes quiet | safety signals older than 500 ms light their lamp | `src/telltale_logic.c` `is_stale()`, `TT_STALE_MS` |
| Boots into the cockpit | `mkqnximage`, with Screen on the virtual display, `vncserv`, and `start.sh` in `post_start` | `host/make-image.sh` |

## Try it

You need QNX SDP 8.0 (a free licence is enough) and QEMU. The step-by-step guide is [`docs/codelab.md`](docs/codelab.md). In short:

```sh
make test                                  # host: 127 checks of the portable core
source ~/qnx800/sdp/qnxsdp-env.sh
make qnx                                   # QNX binaries into build/x86_64/
host/make-image.sh                         # an image that boots into the cockpit
host/run-qemu.sh ~/qnx-image-telltale/output

ssh -p 2222 root@localhost
cat /dev/telltale/stats                    # state=OK verified=... failed=0
faultctl overdraw                          # the infotainment tries to cover the lamps
PREFIX=/system/telltale sh /system/telltale/etc/faultmatrix.sh
ttgrab /tmp/screen.ppm                     # what is really on the display
```

## Layout

| Path | What |
|---|---|
| `src/` | portable core: signal table, lamp logic, strip check, software renderer |
| `tests/test_core.c` | host tests of the core |
| `target/` | QNX programs: `signald`, `telltaled`, `clusterd`, `ivi`, `replay`, `supervisor`, `faultctl`, `ttgrab` |
| `target/etc/` | `programs.conf`, the recorded drive, `start.sh`, `faultmatrix.sh`, `demo.sh` |
| `host/` | `make-image.sh`, `run-qemu.sh`, `make-film.py` |
| `docs/evidence/` | raw output of every measurement on QNX |

## Limits, stated plainly

- **Platform:** this runs in QEMU, with Screen's software renderer on a virtual display, not in a car or on a GPU. The readback checks Screen's composed output, not the panel.
- **Not in this SDP:** HAM, `slm`, APS and CAN drivers are not available, so none of them is used. Vehicle data is a recorded drive written into `/dev/vehicle`.
- **Sandbox:** there are no secpol tools in this image, so the sandbox uses permissions and `procmgr_ability()`. The priority cap is applied just after `posix_spawn()` returns, which leaves a short window before it takes effect.
- **Load:** the CPU hog spins 1 of the 2 vCPUs. With both spun at priority 50, the guest stopped answering (sshd and the network stack run lower), so that case was not measured. Under the 1-vCPU hog, `telltaled`'s own latency p99 rose from about 3 ms to about 29 ms, because composition runs in the Screen server, at Screen's priority.
- **Window manager:** Screen allows one window manager, so nothing else can take the role while `telltaled` runs. In the ~1 ms restart gap, an infotainment could take it. It can then hide the lamps, but not silently: `telltaled` falls back to checking only, and reports FAULT.
- **VNC:** QNX's VNC server shows our windows as black on this setup. Pictures and the film come from `ttgrab`, which uses `screen_read_display()`.

Plan and history: [PLAN.md](PLAN.md). Licence: Apache-2.0.
