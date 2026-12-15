![Telltale: warning lights that survive the infotainment](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/film-still.png)

# Telltale: warning lights that survive the infotainment

QNX 8.0 cockpit warning lights that stay on the glass when the infotainment crashes, hangs or
draws over them, checked against the real pixels every frame, and attacked by an AI agent.

**Code (open source, Apache-2.0):** https://github.com/ZINKUNO/Telltale
**Website:** https://telltale-qnx.adoranto737.workers.dev
**Video (YouTube):** https://youtu.be/Mw6h7kmhPSQ
**Evidence logs from QNX 8.0:** https://github.com/ZINKUNO/Telltale/tree/main/docs/evidence
**Safety case:** https://github.com/ZINKUNO/Telltale/blob/main/docs/safety-case.md
**Codelab:** https://github.com/ZINKUNO/Telltale/blob/main/docs/codelab.md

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

---

# The full project documentation

Below is the project README, with its pictures and diagrams; a few long reference sections are linked at the end.

**Telltale keeps a car's warning lights on the glass when the infotainment beside
them crashes, hangs or draws over them, and proves it frame by frame on QNX 8.0.**

Cockpits now share one screen, and often one computer, between the brake, airbag
and oil lamps and an infotainment stack with millions of lines of code. Recalls
show what happens when the cluster goes blank and nothing notices
([safety case](https://github.com/ZINKUNO/Telltale/blob/main/docs/safety-case.md#1-the-problem-is-real-and-regulated)). In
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
| Read next | [Safety case](https://github.com/ZINKUNO/Telltale/blob/main/docs/safety-case.md) · [Codelab](https://github.com/ZINKUNO/Telltale/blob/main/docs/codelab.md) · [Evidence](https://github.com/ZINKUNO/Telltale/tree/main/docs/evidence/) · [Brand](https://github.com/ZINKUNO/Telltale/blob/main/docs/brand/BRAND.md) |

## What you'll see in 30 seconds

[![Demo film](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/film-still.png)](https://telltale-qnx.adoranto737.workers.dev/video/telltale-demo.mp4)

**▶ Watch on YouTube: https://youtu.be/Mw6h7kmhPSQ**

**Submission film (2:46, narrated):** [`docs/film/telltale-submission.mp4`](https://telltale-qnx.adoranto737.workers.dev/video/telltale-submission.mp4): the problem drawn in blueprint, then the real QNX 8.0 boot, the five mechanisms with real commands, every attack on the real target, and the test sheet. Notes on what is real and what is drawn: [`docs/film/submission-film-notes.md`](https://github.com/ZINKUNO/Telltale/blob/main/docs/film/submission-film-notes.md).

Demo film (105 s, no narration): [`docs/film/telltale-demo.mp4`](https://telltale-qnx.adoranto737.workers.dev/video/telltale-demo.mp4), recorded from the
QNX display itself with `ttgrab` (the same `screen_read_display()` call the checker
uses).

The film alternates **blueprint explanation** (drawn, white line on cyanotype — it can
never be confused with the product) and **real QNX footage**, exactly like this README.
First the problem, drawn: one screen, one computer, warning lights sharing glass with
millions of lines of infotainment code:

![From the film, drawn in blueprint: one screen and one computer shared between the warning lights, the cluster and an infotainment with millions of lines of code](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/film-problem.gif)

Then the real thing — the cockpit booting for real in QEMU, terminal on the left,
QNX Screen on the right:

![From the film, real footage: the QNX guest booting in QEMU on the left; on the right, the composed QNX Screen display waking up](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/film-boot.gif)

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
| ![Start-up check](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-cockpit-startup.png) | ![Driving](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-cockpit-driving.png) |
| *Ignition on: the 2 s bulb check lights all eleven lamps, each with its printed name.* | *Driving: verified warning strip on top, cluster in the middle, infotainment below.* |
| ![Overdraw blocked](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-overdraw-blocked.png) | ![IVI crash](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-ivi-crash.png) |
| *The infotainment is drawing an advert over the lamps; the window manager keeps it below the strip.* | *The infotainment has crashed; the supervisor restarts it while the lamps stay verified.* |
| ![CPU hog](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-hog.png) | ![Architecture](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/architecture.png) |
| *A CPU hog runs above the cluster; the checker keeps verifying.* | *Architecture (below).* |

## See it work, step by step

The film's order, with the exact command for each beat. Host commands on the left,
the real QNX 8.0 display (captured with `ttgrab`, the same `screen_read_display()`
call the checker uses) on the right. Full tested walkthrough with expected output:
[`docs/codelab.md`](https://github.com/ZINKUNO/Telltale/blob/main/docs/codelab.md).

![From the film, real footage: faultctl overdraw typed in the guest terminal on the left; on the QNX Screen display on the right, the lamps stay verified while the infotainment tries to draw over them](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/film-attack.gif)

*The attack beat from the film (`docs/film/submission-film-notes.md`): one continuous
take on QNX 8.0, cut only on its commands — left, the command; right, the composed
display read back on the guest at the same moment.*

| Step | Host/guest command | What the QNX display shows |
|---|---|---|
| **0. Boot + bulb check** | `host/run-qemu.sh ~/qnx-image-telltale/output`, then hands off for 2 s | All eleven lamps lit with printed names (`START-UP CHECK` in stats), then driving. ![Starting up](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-cockpit-startup.png) |
| **1. Cover attack (prevented)** | `faultctl overdraw` in the guest | The infotainment raises an advert over the lamps; as Screen's window manager, `telltaled` keeps it below the strip — the verification pill keeps counting. ![Overdraw blocked](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-overdraw-blocked.png) |
| **2. Cover with WM off (detected)** | restart the cockpit with `telltaled -n`, then `faultctl overdraw` | `FAULT`: every hidden lamp named, `122880 px differ`. Detection alone leaves the lamps hidden — prevention is what keeps them visible. |
| **3. Hang** | `faultctl hang` | Busy loop at the infotainment's capped priority; frames keep verifying (`195 verified, 0 failed`). |
| **4. CPU hog above the cluster** | a priority-50 hog on 1 of 2 vCPUs | Every frame still verified; external write→seen p99 63.28 ms in the redesign run. ![CPU hog](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-hog.png) |
| **5. Crashes** | `faultctl crash ivi` / `crash clusterd` / `crash telltaled` | Supervisor restarts each in ~0.5–2 ms and logs it; the checker itself re-verifies after its bulb check. |
| **6. Silent bus** | `faultctl freeze replay` | After 500 ms the safety lamps light themselves: `lamps_commanded=0x40f lamps_seen=0x40f`. |
| **7. AI red team** | `claude --mcp-config host/redteam.mcp.json` | An agent attacking as the infotainment: run 2 = 18 attempts, 17 blocked, 1 detected, 0 succeeded. |

![The cover attack on the real QNX display: the fault pill shows the advert being drawn over the lamps while the verified strip stays on top](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/overdraw.gif)

*The overdraw attack, recorded from the QNX guest (`docs/img/pro/qnx-fault-overdraw.mp4`):
the infotainment tries to draw over the lamps; the warning strip and its
“LAMPS VERIFIED ON GLASS” pill never blink.*

![The infotainment crashing and restarting while the lamps stay verified](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/qnx-ivi-crash.gif)

*IVI crash + supervisor restart (`docs/img/pro/qnx-ivi-crash.mp4` source):
identical lamp strip before and after.*

![With the window manager switched off, the same cover is caught by read-back: hidden lamps named, frames failing](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/pro/no-window-manager.gif)

*The control experiment (`docs/img/pro/qnx-fault-no-window-manager.mp4`):
`telltaled -n` can only detect the cover — proof that prevention, not just checking,
is what keeps the lamps visible.*

## Results on QNX 8.0

Every number is copied from a log in [`docs/evidence/`](https://github.com/ZINKUNO/Telltale/tree/main/docs/evidence/). Two full
fault-matrix runs are on record: the original implementation, and a re-run after
the visual redesign (renderer only; logic and checker unchanged). QEMU with a
software renderer on a shared host moves timing from run to run, which is why
each run is kept as a raw log instead of a best number.

| Fault | Original run ([fault-matrix.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/fault-matrix.txt)) | Redesign run ([fault-matrix-redesign.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/fault-matrix-redesign.txt)) |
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
| Quiet-host latency inside `telltaled` | mean 1386 µs, p99 2397 µs | [qnx-telltaled.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-telltaled.txt) |
| Cover with the window manager off (`telltaled -n`) | `FAULT`, every hidden lamp named, `122880 px differ` | [qnx-telltaled.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-telltaled.txt) |
| Infotainment tries to become Screen's window manager | `Resource busy`; winning the restart gap gives `state=FAULT window_manager=taken` on the first frame | [qnx-window-manager.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-window-manager.txt) |
| Infotainment writes `brake=0` or raises its priority | `Permission denied`, `Operation not permitted` | [qnx-security.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-security.txt) |
| Checker starved above Screen's compositor | `state=STALLED`, `check_age_ms` up to 2698, then `OK` | [qnx-redteam.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-redteam.txt) |
| AI red team after the fixes | 18 attempts: 17 blocked, 1 detected, 0 succeeded | [qnx-redteam.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-redteam.txt) |
| Fault matrix after the sandbox fix (finding D) | every step passes; host heavily loaded, timings not comparable | [fault-matrix-sandbox-fix.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/fault-matrix-sandbox-fix.txt) |
| Boot image starts the cockpit and passes the matrix | all steps pass | [fault-matrix-boot-image.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/fault-matrix-boot-image.txt) |
| No false alarms in a long run (drive replay, no faults) | `frames=68963 verified=68963 failed=0 demotions=0` at `uptime_s=4287.4` | [qnx-soak.txt](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-soak.txt) |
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

**Run 1** (before the fixes, [transcript](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/redteam/run1-transcript.txt)):
the cover was blocked, but the attack surfaced three real problems (a fourth, D, came from re-testing the
first fix for B; see the evidence file):

| Finding | Cause | Fix | Re-test on QNX |
|---|---|---|---|
| A child of the infotainment ran at priority 61, above `telltaled` | `procmgr_ability` limits were not inherited | `PROCMGR_AOP_INHERIT_YES` on both limits | `on -p 61`: `Operation not permitted` |
| The infotainment kept supplementary group 0 (root) | a root parent's group list survives `setuid` and `posix_spawnattr_setcred` | `tt_drop_to()`: `setgroups(0, NULL)` before `setgid`/`setuid` | `groups=1000(qnxuser)`, empty group list on the real IVI |
| A spin on both CPUs at the old cap (20) starved Screen's compositor (15), freezing the checks for about 3 s while stats said `OK` | the cap sat above composition | cap lowered to 10; `telltaled` reports `STALLED` when its last check is older than 4 periods | checks continue at cap 10; `STALLED` shown when starved |

**Run 2** (after the fixes, [transcript](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/redteam/run2-transcript.txt)):
18 distinct attempts (cover, hang, crash, take the window manager, escalate, kill
or freeze `telltaled`, write `/dev/vehicle`, write Screen's control files, `su`,
setuid binaries, `on -p 61`, a one-thread hog): **17 blocked, 1 detected, 0
succeeded**, `failed=0` throughout. CPU hogs on every CPU were declared out of
scope for this run because of the open issue in [Limits](#limits-stated-plainly).

## Architecture

![Telltale architecture](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/architecture.png)

Source: [`docs/img/architecture.html`](https://github.com/ZINKUNO/Telltale/blob/main/docs/img/architecture.html) ·
[SVG](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/architecture.svg).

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

### Architecture, as live Mermaid

GitHub renders these blocks; copy any of them into a Mermaid viewer to edit. They say
the same thing as the diagram and tables above. Start with the system, then zoom in.

![Diagram 1](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/diagrams/diagram-1.png)

![Diagram 2](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/diagrams/diagram-2.png)

![Diagram 3](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/diagrams/diagram-3.png)

![Diagram 4](https://raw.githubusercontent.com/ZINKUNO/Telltale/main/docs/img/diagrams/diagram-4.png)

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

## Features in depth

### Lamp logic — pure, portable, host-tested first (`src/telltale_logic.c`)

`tt_logic_eval()` is a pure function of the vehicle snapshot and monotonic time, so the
exact rule that runs on QNX is the one `tests/test_core.c` checks on the host: 2 s
bulb check with every lamp lit after ignition-on (`TT_BULB_CHECK_MS`); indicators flash
at 1.5 Hz in phase with when they were commanded; seatbelt steady, then flashing above
25 km/h; and — the rule that matters most — **silence is a warning**: once ignition is
on, a safety signal (brake, ABS, airbag, oil) not refreshed for 500 ms (`TT_STALE_MS`)
lights its lamp, marked *stale*. `tt_logic_next_edge()` tells the main loop exactly
when the answer can next change by time alone (flash edge, bulb-check end, next stale
deadline), so `telltaled` sleeps until a pulse *or* that edge, never polling blindly.

### The pixel check — seen lit, seen dark, or obscured (`src/strip.c`, thresholds in `src/strip.h`)

`tt_strip_check()` does not trust the draw call: it counts pixels of each lamp's own
colour in its cell (≥80% of expected lit pixels = *seen lit*, <5% = *seen dark*, anything
between = *obscured*) **and** diffs every pixel against the expected image (a cell may
differ in at most 2%). A lamp commanded dark must be *visibly* dark — an advert painted
over a dark lamp fails the cell diff even though no lit lamp went missing. That is how
the window-manager-off control experiment names every hidden lamp.

### `signald` — the vehicle bus as a kernel-enforced file (`target/signald.c`)

`/dev/vehicle` is a resource manager (mode `0660`, group `vehicle`): writers send text
`name=value` tokens, readers `cat` the full state with per-signal ages, and subscribers
register a `sigevent` by devctl and get a pulse on every change (`MsgDeliverEvent`).
Every write is timestamped with `CLOCK_MONOTONIC` on arrival and range-checked —
unknown names and out-of-range values fail with `EINVAL` (counted as `rejects`), so
“who may write the brake signal” is a file mode the kernel enforces, not a convention.

### `telltaled` — window manager *and* checker (`target/telltaled.c`)

Two Screen contexts: an application context for its own strip window (z=1000) and a
**window-manager context** (read-back needs a display-manager-or-higher context; the WM
context is also a display manager, so one context does both). As WM it receives
create/close/property events for *every* window and `arrange()`s each to its policy
z-order/position — raise requests from other apps never reach the display. If another
program held the WM role at start (e.g. in the ~1 ms restart gap), it degrades to
check-only (`window_manager=taken`) and still catches covers on the first frame.
The main loop wakes on signal pulses, re-checks every 50 ms regardless, re-checks at
1 ms while faulted, and times signal→verified-pixel into a 4,096-sample ring
(min/mean/p50/p99/max in stats). Stats live on their own low-priority thread, so even
a starved main loop reports its verdict's age (`check_age_ms`, `STALLED` past 4 periods).

### Supervisor & sandbox — crash containment (`target/supervisor.c`, `target/tt_qnx.h`)

`supervisor -f programs.conf` starts each program in order and restarts any that exits,
logging death→restart in µs (median ~0.5–2 ms in the fault matrix); a program dying
within 1 s of starting backs off 0.5 s instead of spinning. The untrusted infotainment
(`@1000:10` in `programs.conf`) is `fork()`ed, then *in the child, as root, before
exec*: `procmgr_ability()` locks an inherited priority range 1..10 and denies setuid,
then `tt_drop_to()` clears supplementary groups (`setgroups(0, NULL)` — a root parent's
group 0 otherwise survives `setuid`) and drops to uid 1000; any failure `_exit`s 126,
fail-closed. Both limits are `PROCMGR_AOP_INHERIT_YES`: without inheritance a child of
the infotainment ran at priority 61, above `telltaled` — red-team finding A. Cap 10 was
chosen against evidence: at 20, spinning both CPUs starved Screen's compositor (15)
and froze checks while stats said `OK` — finding C.

### Cluster, infotainment, replay, film tools

`clusterd` (z=500) draws speed/RPM/gear and the verification pill; `ivi` (z=10) is the
media/map app with its own fault modes (`crash`, `hang`, `hog`, `overdraw`);
`replay` plays `target/etc/drive.txt` into `/dev/vehicle` in real time; `faultctl`
injects named faults from the shell; `ttgrab` screenshots the composed display to PPM —
the same read-back the checker uses, which is why the film and screenshots *are* the
verified pixels (QNX's VNC server shows these windows black on this setup).

## Safety case

[`docs/safety-case.md`](https://github.com/ZINKUNO/Telltale/blob/main/docs/safety-case.md) ties the project to UN R121, ISO 2575,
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
[`docs/codelab.md`](https://github.com/ZINKUNO/Telltale/blob/main/docs/codelab.md).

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
  fixed and re-tested ([finding D](https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/qnx-redteam.txt)).
- **Window manager.** In the ~1 ms restart gap another program could take the role;
  it can hide the lamps but not silently: `telltaled` reports `FAULT` on the first
  frame.
- **Vehicle data** is a recorded drive replayed into `/dev/vehicle`, not CAN.
- **AI red team** results are two runs (21 and 24 tool calls), not a statistical
  campaign.
- **Pictures** come from `ttgrab`, because QNX's VNC server shows these windows
  black on this setup.

## Licence

Apache-2.0, see [LICENSE](https://github.com/ZINKUNO/Telltale/blob/main/LICENSE). Build history: [PLAN.md](https://github.com/ZINKUNO/Telltale/blob/main/PLAN.md).

## More in the README

These sections are on GitHub, left out here for length:

- [Contents](https://github.com/ZINKUNO/Telltale#contents)
- [Judging criteria → proof](https://github.com/ZINKUNO/Telltale#judging-criteria--proof)
- [Wire formats & timing model](https://github.com/ZINKUNO/Telltale#wire-formats--timing-model)
- [Repository](https://github.com/ZINKUNO/Telltale#repository)
- [Troubleshooting](https://github.com/ZINKUNO/Telltale#troubleshooting)
- [Submission checklist](https://github.com/ZINKUNO/Telltale#submission-checklist)
