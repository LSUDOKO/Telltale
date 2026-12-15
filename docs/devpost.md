# Devpost submission text

**Name:** Telltale
**Tagline:** Warning lights that survive the infotainment: QNX 8.0 checks the real pixels, and an AI agent tries to make them lie.
**Track:** Automotive & Mobility
**Repo:** https://github.com/ZINKUNO/Telltale
**Video:** https://youtu.be/REPLACE_WITH_VIDEO_ID (file: `docs/film/telltale-submission.mp4`, 2:46; upload to YouTube and paste the link here)
**Artwork:** `docs/brand/logo.svg` · gallery: `docs/img/pro/qnx-cockpit-startup.png`, `qnx-cockpit-driving.png`, `qnx-overdraw-blocked.png`, `qnx-ivi-crash.png`, `qnx-hog.png`, `docs/img/architecture.png`

## One line

Telltale keeps a car's warning lights on the glass when the infotainment beside them crashes, hangs or draws over them, and proves it frame by frame on QNX 8.0.

## Inspiration

Cockpits now share one screen, and often one computer, between the brake, airbag and oil lamps and an infotainment system with millions of lines of code. Regulators require those lamps (UN R121, FMVSS 101, ISO 2575), and recalls show what happens when a cluster goes blank and nothing notices: Kia EV9 (14,162 vehicles), Jeep Wrangler and Gladiator (about 32,863), Ford Maverick Hybrid (62,813), Fisker Ocean. When the infotainment crashes, hangs or draws over the lamps, does the brake warning still reach the driver? Most systems cannot say, because nothing checks what is actually on the glass.

## What it does

Telltale is a QNX 8.0 cockpit: a vehicle-signal server, an instrument cluster, an untrusted infotainment, and `telltaled`, the safety warning lights. `telltaled`:

- **owns the layout** as Screen's window manager, so the infotainment cannot cover the lamps;
- **reads the composed display back** every frame and on every signal change, and checks each lamp against what the vehicle commands, including that a dark lamp is visibly dark;
- **reports how old its verdict is**: a starved checker says `STALLED`, never a stale `OK`;
- **measures** the time from a signal to a verified pixel, and publishes everything at `/dev/telltale/stats`.

Then we attacked it on QNX and kept every number (redesign run, `docs/evidence/fault-matrix-redesign.txt`, unless noted):

| Attack | Result |
|---|---|
| The infotainment raises an advert over the lamps | 59 frames verified, 0 failed; the advert never reaches the glass |
| The same advert with the window manager off (`qnx-telltaled.txt`) | caught by the read-back: `FAULT`, 122880 px differ, every hidden lamp named |
| The infotainment hangs in a busy loop | 195 verified, 0 failed |
| A CPU hog at priority 50 on 1 of 2 vCPUs (above the cluster) | 174 verified, 0 failed; write-to-seen p99 63.28 ms |
| The infotainment, cluster or checker crashes | restarted in 1396 µs, 1240 µs, 2025 µs |
| The vehicle bus goes silent | brake, ABS, airbag, oil lit after 500 ms: `lamps_commanded=0x40f lamps_seen=0x40f` |
| The infotainment forges `brake=0`, raises its priority, or takes the window manager (`qnx-redteam.txt`) | `Permission denied`, `Operation not permitted`, `Permission denied` |
| 4287.4 s of driving, no faults (`qnx-soak.txt`) | 68963 frames verified, 0 failed |

Signal to verified pixel: mean 4658 µs, p99 17753 µs. External write to lamp seen: mean 17.55 ms, p99 36.98 ms.

## The AI part: an agent as the attacker

The AI in Telltale is the adversary, not the product. `host/redteam_mcp.py` is an MCP server that gives any AI agent the powers of a compromised infotainment on the running QNX target (a shell as uid 1000 with no groups and a priority cap, and the infotainment's own failure modes), plus a read-only view of the verdicts and a plain-language incident report.

We let Claude attack it. In the first session it could not cover the lamps, but it found three real weaknesses:

1. a child of the infotainment could run at priority 61, above `telltaled` (the `procmgr_ability` limits were not inherited);
2. the infotainment kept supplementary group 0 (root);
3. spinning both CPUs at the old cap of 20 starved Screen's compositor (priority 15), freezing the checks for about 3 s while the stats still said `OK`.

We fixed all three: inherited and locked limits, a privilege drop with no groups before `exec`, a cap of 10 below the compositor, and the `STALLED` state. In a second session after the fixes, Claude made 18 distinct attempts (cover, hang, crash, take the window manager, escalate, kill or freeze `telltaled`, write the vehicle bus, write Screen's control files, `su`, setuid binaries, `on -p 61`): 17 blocked, 1 detected (a crash, restarted in 2949 µs), none succeeded. Re-testing for the codelab then showed that our first fix for the group finding had silently removed the real infotainment's priority cap; we fixed that too (fork, limit, drop, exec, fail closed) and recorded it as a fourth finding. Both transcripts and every tool call are in `docs/evidence/redteam/`.

## How we built it

Everything is C11 on QNX SDP 8.0, tested in QEMU from an image that boots straight into the cockpit. The QNX features, and why each:

- `screen_read_display()`: the failure is "drawn right, shown wrong", so only the composed output is ground truth;
- `SCREEN_WINDOW_MANAGER_CONTEXT` with z-order and position control: a high z-order alone can be outbid;
- `resmgr_attach()`, `iofunc_attr_init(0660)`, `MsgDeliverEvent()` for `/dev/vehicle`: who may write the brake signal becomes a file mode the kernel enforces;
- pulses with `MsgRegisterEvent()` plus `TimerTimeout()`: wake on change, and re-check every 50 ms anyway;
- a second resource manager on its own thread for `/dev/telltale/stats`, so the verdict's age is reported even when the checker starves;
- `SCHED_FIFO` and `mlockall()`;
- `posix_spawn()`, `fork()` and `waitpid()` for a supervisor that restarts crashes in milliseconds;
- `procmgr_ability()` (a locked, inherited priority range and setuid denial) and `setgroups()`/`setuid()` before `exec`, to sandbox the infotainment.

The README maps every claim to its file and function. The portable core (lamp logic, strip check, renderer) has 127 host checks under ASan and UBSan; the MCP server has 10 tests. `docs/safety-case.md` ties hazards to mechanisms and evidence; `docs/codelab.md` rebuilds and re-runs everything, with the expected output of each step.

## Challenges

- A display-manager Screen context can read pixels but cannot see other apps' windows; owning the layout needed the window-manager context, and with it, positioning every window ourselves.
- QNX's VNC server shows our windows as black on this setup, so we wrote `ttgrab` to take pictures and the film from Screen itself.
- The AI red team taught us that priority caps interact with Screen's own threads: a cap above the compositor lets an untrusted app freeze the very thing the checker reads.
- An infotainment spinning on every vCPU at its cap still starves everything at priority 10 or below in this QEMU guest, and in 5 of 8 runs the guest did not recover. We did not find the cause; adaptive partitioning would bound it and is not in this SDP. The fault matrix therefore leaves one CPU free, and the README says so.

## What we learned

- Detection alone is not enough: without the window manager, a cover kept the lamps hidden until it went away. Prevention plus proof is what keeps the lamps on the glass.
- A verdict needs an age. "OK" from a checker that has stopped checking is worse than no answer.
- An adversarial agent finds things a fault list does not, and a fix has to be re-tested on the real path, not only in the test harness.

## What's next

- Real display hardware, so the check reads the panel's composition (or a display-controller CRC).
- Adaptive partitioning for the infotainment, to bound an all-CPU spin.
- A secpol policy (`secpolcompile` and `mkqnximage --secpol` ship in the SDP) to state the sandbox rules declaratively.
- CAN input in place of the recorded drive.
