# Telltale

<p align="center"><img src="docs/brand/logo.svg" alt="Telltale" width="560"></p>

**Telltale keeps a car's warning lights on the glass when the infotainment beside
them crashes, hangs or draws over them, and proves it frame by frame on QNX 8.0.**

Cockpits now share one screen, and often one computer, between the brake, airbag
and oil lamps and an infotainment stack with millions of lines of code. Recalls
show what happens when the cluster goes blank and nothing notices
([safety case](docs/safety-case.md#1-the-problem-is-real-and-regulated)). In
Telltale the safety daemon `telltaled`:

1. **owns the layout** as QNX Screen's window manager, so the infotainment cannot
   cover the lamps;
2. **reads the composed display back** every frame and checks each lamp against
   what the vehicle commands, including that a dark lamp is *visibly* dark;
3. **reports how old its verdict is**, so a starved checker says `STALLED`, never a
   stale `OK`;
4. **was attacked by an AI agent** through an MCP server. It found three real
   weaknesses; all are fixed and re-tested on QNX, and a second run of 18
   attempts got nothing through.

| | |
|---|---|
| Track | Automotive & Mobility, QNX Global Hackathon |
| Platform | QNX SDP 8.0, Screen, QEMU x86_64 (KVM, 2 vCPUs); boot image included |
| Language | C11, no frameworks; host tests under ASan + UBSan |
| Licence | Apache-2.0 |
| Read next | [Safety case](docs/safety-case.md) · [Codelab](docs/codelab.md) · [Evidence](docs/evidence/) · [Brand](docs/brand/BRAND.md) |

## What you'll see in 30 seconds

[![Demo film](docs/img/film-still.png)](docs/film/telltale-demo.mp4)

**Submission film (2:46, narrated):** [`docs/film/telltale-submission.mp4`](docs/film/telltale-submission.mp4): the problem drawn in blueprint, then the real QNX 8.0 boot, the five mechanisms with real commands, every attack on the real target, and the test sheet. Notes on what is real and what is drawn: [`docs/film/submission-film-notes.md`](docs/film/submission-film-notes.md).

Demo film (105 s, no narration): [`docs/film/telltale-demo.mp4`](docs/film/telltale-demo.mp4), recorded from the
QNX display itself with `ttgrab` (the same `screen_read_display()` call the checker
uses).

1. The cockpit boots with all eleven lamps lit for the 2 s bulb check, then drives.
2. The infotainment raises an advert over the lamps. It never reaches the glass;
   the verification pill keeps counting checked frames.
3. The infotainment hangs, then crashes and is restarted in about a millisecond.
4. A CPU hog runs above the cluster. Every frame is still verified.
5. The vehicle bus goes silent; after 500 ms the safety lamps light up.
6. The checker itself crashes, restarts, and re-verifies after its bulb check.
7. The same cover with the window manager switched off: detected, every hidden
   lamp named. Detection alone leaves the lamps hidden; prevention is what keeps
   them visible.

## Screenshots from QNX 8.0

All captured on the QNX guest with `ttgrab`.

| | |
|---|---|
| ![Start-up check](docs/img/pro/qnx-cockpit-startup.png) | ![Driving](docs/img/pro/qnx-cockpit-driving.png) |
| *Ignition on: the 2 s bulb check lights all eleven lamps, each with its printed name.* | *Driving: verified warning strip on top, cluster in the middle, infotainment below.* |
| ![Overdraw blocked](docs/img/pro/qnx-overdraw-blocked.png) | ![IVI crash](docs/img/pro/qnx-ivi-crash.png) |
| *The infotainment is drawing an advert over the lamps; the window manager keeps it below the strip.* | *The infotainment has crashed; the supervisor restarts it while the lamps stay verified.* |
| ![CPU hog](docs/img/pro/qnx-hog.png) | ![Architecture](docs/img/architecture.png) |
| *A CPU hog runs above the cluster; the checker keeps verifying.* | *Architecture (below).* |

## Judging criteria → proof

| Criterion | What to look at | Proof |
|---|---|---|
| **Technological implementation** | Screen window-manager context, `screen_read_display()` read-back, two resource managers, pulses + `TimerTimeout`, `SCHED_FIFO`, `procmgr_ability` sandbox with inherited limits, `posix_spawn` supervisor, boot image | [QNX deep dive](#qnx-specific-technologies-and-why) · [fault-matrix-redesign.txt](docs/evidence/fault-matrix-redesign.txt) · [qnx-redteam.txt](docs/evidence/qnx-redteam.txt) |
| **Design** | Eleven lamps, each with icon *and* printed name; a verification pill that says what was checked; one accent colour; checker-safe opaque "glass" | [Screens](#screenshots-from-qnx-80) · [BRAND.md](docs/brand/BRAND.md) |
| **Potential impact** | Warning-light and cluster recalls (Kia EV9, Jeep, Fisker, Ford Maverick); UN R121, ISO 2575, FMVSS 101; ISO 26262 freedom from interference | [Safety case](docs/safety-case.md) |
| **Innovation & AI creativity** | AI as the *adversary*: Claude attacks the cockpit as the infotainment through an MCP server and explains each verdict in plain language. Its findings became three fixes. | [AI red team](#ai-red-team) · [run 1](docs/evidence/redteam/run1-transcript.txt) · [run 2](docs/evidence/redteam/run2-transcript.txt) |
| Best use of QNX-specific technologies | Every claim mapped to the API and the function | [Table](#qnx-specific-technologies-and-why) |
| Best codelab | Tested steps with the expected output for each | [docs/codelab.md](docs/codelab.md) |

## Results on QNX 8.0

Every number is copied from a log in [`docs/evidence/`](docs/evidence/). Two full
fault-matrix runs are on record: the original implementation, and a re-run after
the visual redesign (renderer only; logic and checker unchanged). QEMU with a
software renderer on a shared host moves timing from run to run, which is why
each run is kept as a raw log instead of a best number.

| Fault | Original run ([fault-matrix.txt](docs/evidence/fault-matrix.txt)) | Redesign run ([fault-matrix-redesign.txt](docs/evidence/fault-matrix-redesign.txt)) |
|---|---|---|
| Baseline: signal → verified pixel, inside `telltaled` | mean 1679 µs, p99 3463 µs (n=11) | mean 4658 µs, p99 17753 µs (n=52) |
| Baseline: write → lamp seen, external bench | mean 8.68 ms, p99 34.94 ms (n=100) | mean 17.55 ms, p99 36.98 ms (n=100) |
| 1. Infotainment draws an advert over the lamps | 58 frames verified, 0 failed | 59 verified, 0 failed |
| 2. Infotainment hangs in a busy loop | 201 verified, 0 failed; bench p99 33.92 ms | 195 verified, 0 failed; bench p99 36.40 ms |
| 3. CPU hog at priority 50 on 1 of 2 vCPUs | 167 verified, 0 failed; bench p99 19.99 ms | 174 verified, 0 failed; bench p99 63.28 ms |
| 4. Infotainment crashes | restarted in 546 µs | restarted in 1396 µs |
| 5. Cluster crashes | restarted in 513 µs | restarted in 1240 µs |
| 6. Vehicle bus goes silent | stale safety lamps lit after 500 ms | `lamps_commanded=0x40f lamps_seen=0x40f` |
| 7. `telltaled` itself crashes | restarted in 1100 µs, then verified | restarted in 2025 µs; `START-UP CHECK frames=35 verified=35 failed=0` |

Further results:

| Claim | Result | Evidence |
|---|---|---|
| Quiet-host latency inside `telltaled` | mean 1386 µs, p99 2397 µs | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt) |
| Cover with the window manager off (`telltaled -n`) | `FAULT`, every hidden lamp named, `122880 px differ` | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt) |
| Infotainment tries to become Screen's window manager | `Resource busy`; winning the restart gap gives `state=FAULT window_manager=taken` on the first frame | [qnx-window-manager.txt](docs/evidence/qnx-window-manager.txt) |
| Infotainment writes `brake=0` or raises its priority | `Permission denied`, `Operation not permitted` | [qnx-security.txt](docs/evidence/qnx-security.txt) |
| Checker starved above Screen's compositor | `state=STALLED`, `check_age_ms` up to 2698, then `OK` | [qnx-redteam.txt](docs/evidence/qnx-redteam.txt) |
| AI red team after the fixes | 18 attempts: 17 blocked, 1 detected, 0 succeeded | [qnx-redteam.txt](docs/evidence/qnx-redteam.txt) |
| Fault matrix after the sandbox fix (finding D) | every step passes; host heavily loaded, timings not comparable | [fault-matrix-sandbox-fix.txt](docs/evidence/fault-matrix-sandbox-fix.txt) |
| Boot image starts the cockpit and passes the matrix | all steps pass | [fault-matrix-boot-image.txt](docs/evidence/fault-matrix-boot-image.txt) |
| No false alarms in a long run (drive replay, no faults) | `frames=68963 verified=68963 failed=0 demotions=0` at `uptime_s=4287.4` | [qnx-soak.txt](docs/evidence/qnx-soak.txt) |
| Portable core | 127/127 host checks under ASan + UBSan, plus 10 red-team server tests | `make test` |

## AI red team

An AI agent is the attacker, not the product. `host/redteam_mcp.py` is a small MCP
server (Python standard library only) that lets any MCP client act as a
**compromised infotainment** on a running QNX target:

| Tool | What it does |
|---|---|
| `run_as_infotainment` | runs a shell command on QNX exactly as the infotainment runs: uid 1000, no groups, priority capped at 10, setuid denied |
| `infotainment_fault` | triggers the infotainment app's own failure modes: cover, hang, crash |
| `observe`, `vehicle_bus` | the judge's read-only view: `/dev/telltale/stats` and `/dev/vehicle` |
| `explain` | turns the stats and logs into a plain-language incident report |

```sh
claude --mcp-config host/redteam.mcp.json     # or any MCP client; target on ssh port 2222
python3 host/redteam_mcp.py explain           # the incident report on its own
```

**Run 1** (before the fixes, [transcript](docs/evidence/redteam/run1-transcript.txt)):
the cover was blocked, but the attack surfaced three real problems (a fourth, D, came from re-testing the
first fix for B; see the evidence file):

| Finding | Cause | Fix | Re-test on QNX |
|---|---|---|---|
| A child of the infotainment ran at priority 61, above `telltaled` | `procmgr_ability` limits were not inherited | `PROCMGR_AOP_INHERIT_YES` on both limits | `on -p 61`: `Operation not permitted` |
| The infotainment kept supplementary group 0 (root) | a root parent's group list survives `setuid` and `posix_spawnattr_setcred` | `tt_drop_to()`: `setgroups(0, NULL)` before `setgid`/`setuid` | `groups=1000(qnxuser)`, empty group list on the real IVI |
| A spin on both CPUs at the old cap (20) starved Screen's compositor (15), freezing the checks for about 3 s while stats said `OK` | the cap sat above composition | cap lowered to 10; `telltaled` reports `STALLED` when its last check is older than 4 periods | checks continue at cap 10; `STALLED` shown when starved |

**Run 2** (after the fixes, [transcript](docs/evidence/redteam/run2-transcript.txt)):
18 distinct attempts (cover, hang, crash, take the window manager, escalate, kill
or freeze `telltaled`, write `/dev/vehicle`, write Screen's control files, `su`,
setuid binaries, `on -p 61`, a one-thread hog): **17 blocked, 1 detected, 0
succeeded**, `failed=0` throughout. CPU hogs on every CPU were declared out of
scope for this run because of the open issue in [Limits](#limits-stated-plainly).

## Architecture

![Telltale architecture](docs/img/architecture.png)

Source: [`docs/img/architecture.html`](docs/img/architecture.html) ·
[SVG](docs/img/architecture.svg).

| Layer | Window | z-order | Owner | Trust |
|---|---|---|---|---|
| top | warning strip | 1000 | `telltaled` | safety |
| middle | cluster | 500 | `clusterd` | trusted |
| bottom | infotainment | 10 | `ivi` | untrusted, sandboxed |
| — | any other window | 100 | unknown apps | below the cluster |

| Process | Priority (FIFO) | Role |
|---|---|---|
| `telltaled` | 60 | lamps, window manager, read-back check, `/dev/telltale/stats` |
| `signald` | 55 | `/dev/vehicle` resource manager, pulses on change |
| `supervisor` | 50 | starts everything, restarts crashes, logs restart µs |
| `clusterd` | 30 | gauges and the verification pill |
| `ivi` | 10, uid 1000, capped at 10 | untrusted infotainment with fault modes |
| `replay` | — | plays a recorded drive into `/dev/vehicle` |

**One signal change, end to end:** a writer sends `brake=1` to `/dev/vehicle`;
`signald` stamps it with `CLOCK_MONOTONIC` and delivers a pulse to `telltaled`;
`telltaled` runs the lamp logic, draws the strip, reads the strip back with
`screen_read_display()`, checks every lamp cell (colour count plus a 2% cell
difference) and records the signal-to-verified latency.

## QNX-specific technologies, and why

| Claim | QNX API | Where | Why this and not something simpler |
|---|---|---|---|
| Read back what the driver sees | `screen_read_display()` | `target/telltaled.c` `check()` | The failure is "drawn right, shown wrong"; only the composed output is ground truth |
| Lamps cannot be covered | `SCREEN_WINDOW_MANAGER_CONTEXT`, `screen_get_event()`, `SCREEN_PROPERTY_ZORDER` | `screen_setup()`, `track_windows()`, `arrange()` | A high z-order alone can be outbid; the window manager decides every window's place |
| Vehicle bus with kernel-enforced writers | `resmgr_attach()`, `iofunc_attr_init(0660)`, `MsgDeliverEvent()` | `target/signald.c` | "Who may write the brake signal" becomes a file mode the kernel enforces |
| Wake on change, re-check anyway | `MsgRegisterEvent()`, `MsgReceivePulse()`, `TimerTimeout()` (50 ms) | `target/telltaled.c` `main()` | Lowest latency on change; a cover can appear when nothing changes |
| Stats that cannot go stale | second resource manager, own thread, `check_age_ms` / `STALLED` | `stats_thread()`, `stats_text()` | The verdict's age is reported even when the main loop is starved |
| Deterministic timing | `pthread_setschedparam(SCHED_FIFO)`, `mlockall()` | `target/tt_qnx.h` | Priority, not luck, decides who runs |
| Untrusted infotainment | `fork()`, then in the child as root: `procmgr_ability()` (priority 1..10, setuid denied, locked, inherited), `setgroups(0, NULL)`, `setuid()`, `execv()`; fails closed | `tt_sandbox()`, `tt_drop_to()`, `target/supervisor.c` `start()` | Limits the kernel enforces on the process and everything it starts |
| Crash recovery | `posix_spawn()`, `waitpid()` | `target/supervisor.c` | Microkernel: a crash is a restart in microseconds to milliseconds, not a reboot |
| Boots into the cockpit | `mkqnximage`, Screen, `post_start` | `host/make-image.sh` | Judges can run the real image |
| Pictures and film from the target | `screen_read_display()` → PPM | `target/ttgrab.c` | Same call as the checker, so the film shows what was verified |

What is **not** used: secpol and `slm` ship in the SDP but are not in this image;
HAM, adaptive partitioning (APS) and CAN drivers are not in this SDP. The
substitutes are stated in [Limits](#limits-stated-plainly).

## Safety case

[`docs/safety-case.md`](docs/safety-case.md) ties the project to UN R121, ISO 2575,
FMVSS 101 and ISO 26262 freedom from interference, explains why a microkernel plus
read-back fits mixed-criticality cockpits, and maps eleven hazards to their
mechanism and evidence. Latency budget, from the redesign run:

| Segment | Measured |
|---|---|
| signal reaches `signald` → pixels verified by `telltaled` | mean 4658 µs, p99 17753 µs |
| external write → lamp reported seen | mean 17.55 ms, p99 36.98 ms; p99 63.28 ms under a priority-50 hog |
| re-check with no signal change | every 50 ms |
| stale verdict reported as `STALLED` | after 200 ms without a check |

## Quickstart

Full, tested walkthrough with the expected output of each step:
[`docs/codelab.md`](docs/codelab.md).

```sh
make test                                   # host: 127/127 core checks + 10 red-team server tests
make preview                                # host renders → build/preview/*.png
source ~/qnx800/sdp/qnxsdp-env.sh           # QNX SDP 8.0 (bash)
make qnx                                    # 8 QNX binaries → build/x86_64/
host/make-image.sh                          # bootable image in ~/qnx-image-telltale/output
host/run-qemu.sh ~/qnx-image-telltale/output
ssh -p 2222 root@localhost cat /dev/telltale/stats
```

On the target (programs are in `/system/telltale/bin`):

```sh
faultctl overdraw            # the infotainment covers the lamps → never reaches the glass
faultctl normal
faultctl hang                # busy loop at the infotainment's priority
faultctl crash ivi           # restarted by the supervisor
faultctl crash telltaled     # the checker itself: restarted, bulb check, verified
faultctl freeze replay       # silent bus → safety lamps lit after 500 ms
faultctl thaw replay
faultctl escalate 1000 10    # sandboxed: forge a signal, raise priority, take the WM → all denied
PREFIX=/system/telltale sh /system/telltale/etc/faultmatrix.sh   # the whole matrix
```

## Repository

| Path | What |
|---|---|
| `src/` | portable core: signals, lamp logic, warning strip and its pixel check, renderer, cockpit layout |
| `target/` | QNX programs: `telltaled`, `signald`, `clusterd`, `ivi`, `supervisor`, `replay`, `faultctl`, `ttgrab`; `etc/` holds `programs.conf`, the drive, start and fault scripts |
| `host/` | `make-image.sh`, `run-qemu.sh`, `redteam_mcp.py` + `redteam.mcp.json`, film and VNC tools |
| `tests/` | `test_core.c` (127 checks), `test_redteam.py` (10 tests) |
| `docs/` | [safety case](docs/safety-case.md), [codelab](docs/codelab.md), [evidence](docs/evidence/), [competitor scan](docs/judging/competitors.md), [brand](docs/brand/BRAND.md), [Devpost text](docs/devpost.md) |

## Limits, stated plainly

- **QEMU, not a car.** Screen's software renderer on a virtual display; the check
  reads Screen's composed output, not the physical panel.
- **CPU starvation in this guest.** An infotainment spinning on both vCPUs at its
  cap of 10 starves everything at priority 10 or below (sshd, the VNC server). In 5
  of 8 such runs the guest did not answer again after the spinner was killed; the
  original fault matrix saw the same with a root spinner. The cause was not found.
  Adaptive partitioning would bound it and is not in this SDP. The fault matrix
  therefore hogs one of two vCPUs.
- **Sandbox by hand.** The sandbox is `procmgr_ability()`, file modes and a
  privilege drop before `exec`, not a secpol policy (secpol's tools ship in the SDP
  but are not in this image). Testing the codelab found that the first fix for the
  group-0 finding had silently removed the real infotainment's priority cap; it is
  fixed and re-tested ([finding D](docs/evidence/qnx-redteam.txt)).
- **Window manager.** In the ~1 ms restart gap another program could take the role;
  it can hide the lamps but not silently: `telltaled` reports `FAULT` on the first
  frame.
- **Vehicle data** is a recorded drive replayed into `/dev/vehicle`, not CAN.
- **AI red team** results are two runs (21 and 24 tool calls), not a statistical
  campaign.
- **Pictures** come from `ttgrab`, because QNX's VNC server shows these windows
  black on this setup.

## Licence

Apache-2.0, see [LICENSE](LICENSE). Build history: [PLAN.md](PLAN.md).
