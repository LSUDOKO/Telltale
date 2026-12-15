<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/brand/logo-on-dark.svg">
    <img src="docs/brand/logo.svg" alt="Telltale" width="560">
  </picture>
</p>

<h3 align="center">Warning lights that survive the infotainment</h3>

<p align="center">
  <a href="https://github.com/ZINKUNO/Telltale/actions/workflows/ci.yml"><img src="https://github.com/ZINKUNO/Telltale/actions/workflows/ci.yml/badge.svg" alt="ci"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue" alt="license"></a>
  <img src="https://img.shields.io/badge/QNX-8.0-orange" alt="QNX 8.0">
  <img src="https://img.shields.io/badge/QNX-Screen%20window%20manager-orange" alt="Screen window manager">
  <img src="https://img.shields.io/badge/track-Automotive%20%26%20Mobility-12B76A" alt="Automotive and Mobility track">
</p>

<p align="center">
  <a href="#what-youll-see-in-30-seconds">Watch it</a> ·
  <a href="#quickstart">Quickstart</a> ·
  <a href="#architecture">Architecture</a> ·
  <a href="#see-it-work-step-by-step">Step by step</a> ·
  <a href="#judging-criteria--proof">Judging</a> ·
  <a href="#results-on-qnx-80">Results</a> ·
  <a href="docs/codelab.md">Codelab</a> ·
  <a href="docs/evidence/">Evidence</a>
</p>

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

## Contents

- [What you'll see in 30 seconds](#what-youll-see-in-30-seconds) — the film, and the seven beats it shows
- [Screenshots from QNX 8.0](#screenshots-from-qnx-80) — real captures via `ttgrab`
- [See it work, step by step](#see-it-work-step-by-step) — boot → bulb check → cover → hang → hog → crashes → silent bus → checker crash → window-manager-off → AI red team
- [Results on QNX 8.0](#results-on-qnx-80) — every number copied from a log in `docs/evidence/`
- [Architecture](#architecture) — live Mermaid diagrams + layer/process tables
- [QNX-specific technologies, and why](#qnx-specific-technologies-and-why) — every claim mapped to its API and function
- [Features in depth](#features-in-depth) · [Wire formats & timing model](#wire-formats--timing-model)
- [Judging criteria → proof](#judging-criteria--proof) + [how Telltale fits each criterion, in detail](#how-telltale-fits-each-judging-criterion--in-detail) + [judge's verification checklist](#judges-verification-checklist)
- [AI red team](#ai-red-team) · [Safety case](#safety-case) · [Quickstart](#quickstart)
- [Repository](#repository) · [complete tree](#complete-repository-tree) · [Troubleshooting](#troubleshooting) · [Limits, stated plainly](#limits-stated-plainly) · [Submission checklist](#submission-checklist) · [Licence](#licence)

**In a hurry?** `make test` (127/127 + 10/10, ~seconds) → watch the [film](#what-youll-see-in-30-seconds) →
open [fault-matrix watching steps](#see-it-work-step-by-step). Full build/run: [Quickstart](#quickstart).

## What you'll see in 30 seconds

[![Demo film](docs/img/film-still.png)](docs/film/telltale-demo.mp4)

**▶ Watch on YouTube: https://youtu.be/Mw6h7kmhPSQ**

**Submission film (2:46, narrated):** [`docs/film/telltale-submission.mp4`](docs/film/telltale-submission.mp4): the problem drawn in blueprint, then the real QNX 8.0 boot, the five mechanisms with real commands, every attack on the real target, and the test sheet. Notes on what is real and what is drawn: [`docs/film/submission-film-notes.md`](docs/film/submission-film-notes.md).

Demo film (105 s, no narration): [`docs/film/telltale-demo.mp4`](docs/film/telltale-demo.mp4), recorded from the
QNX display itself with `ttgrab` (the same `screen_read_display()` call the checker
uses).

The film alternates **blueprint explanation** (drawn, white line on cyanotype — it can
never be confused with the product) and **real QNX footage**, exactly like this README.
First the problem, drawn: one screen, one computer, warning lights sharing glass with
millions of lines of infotainment code:

![From the film, drawn in blueprint: one screen and one computer shared between the warning lights, the cluster and an infotainment with millions of lines of code](docs/img/pro/film-problem.gif)

Then the real thing — the cockpit booting for real in QEMU, terminal on the left,
QNX Screen on the right:

![From the film, real footage: the QNX guest booting in QEMU on the left; on the right, the composed QNX Screen display waking up](docs/img/pro/film-boot.gif)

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

## See it work, step by step

The film's order, with the exact command for each beat. Host commands on the left,
the real QNX 8.0 display (captured with `ttgrab`, the same `screen_read_display()`
call the checker uses) on the right. Full tested walkthrough with expected output:
[`docs/codelab.md`](docs/codelab.md).

![From the film, real footage: faultctl overdraw typed in the guest terminal on the left; on the QNX Screen display on the right, the lamps stay verified while the infotainment tries to draw over them](docs/img/pro/film-attack.gif)

*The attack beat from the film (`docs/film/submission-film-notes.md`): one continuous
take on QNX 8.0, cut only on its commands — left, the command; right, the composed
display read back on the guest at the same moment.*

| Step | Host/guest command | What the QNX display shows |
|---|---|---|
| **0. Boot + bulb check** | `host/run-qemu.sh ~/qnx-image-telltale/output`, then hands off for 2 s | All eleven lamps lit with printed names (`START-UP CHECK` in stats), then driving. ![Starting up](docs/img/pro/qnx-cockpit-startup.png) |
| **1. Cover attack (prevented)** | `faultctl overdraw` in the guest | The infotainment raises an advert over the lamps; as Screen's window manager, `telltaled` keeps it below the strip — the verification pill keeps counting. ![Overdraw blocked](docs/img/pro/qnx-overdraw-blocked.png) |
| **2. Cover with WM off (detected)** | restart the cockpit with `telltaled -n`, then `faultctl overdraw` | `FAULT`: every hidden lamp named, `122880 px differ`. Detection alone leaves the lamps hidden — prevention is what keeps them visible. |
| **3. Hang** | `faultctl hang` | Busy loop at the infotainment's capped priority; frames keep verifying (`195 verified, 0 failed`). |
| **4. CPU hog above the cluster** | a priority-50 hog on 1 of 2 vCPUs | Every frame still verified; external write→seen p99 63.28 ms in the redesign run. ![CPU hog](docs/img/pro/qnx-hog.png) |
| **5. Crashes** | `faultctl crash ivi` / `crash clusterd` / `crash telltaled` | Supervisor restarts each in ~0.5–2 ms and logs it; the checker itself re-verifies after its bulb check. |
| **6. Silent bus** | `faultctl freeze replay` | After 500 ms the safety lamps light themselves: `lamps_commanded=0x40f lamps_seen=0x40f`. |
| **7. AI red team** | `claude --mcp-config host/redteam.mcp.json` | An agent attacking as the infotainment: run 2 = 18 attempts, 17 blocked, 1 detected, 0 succeeded. |

![The cover attack on the real QNX display: the fault pill shows the advert being drawn over the lamps while the verified strip stays on top](docs/img/pro/overdraw.gif)

*The overdraw attack, recorded from the QNX guest (`docs/img/pro/qnx-fault-overdraw.mp4`):
the infotainment tries to draw over the lamps; the warning strip and its
“LAMPS VERIFIED ON GLASS” pill never blink.*

![The infotainment crashing and restarting while the lamps stay verified](docs/img/pro/qnx-ivi-crash.gif)

*IVI crash + supervisor restart (`docs/img/pro/qnx-ivi-crash.mp4` source):
identical lamp strip before and after.*

![With the window manager switched off, the same cover is caught by read-back: hidden lamps named, frames failing](docs/img/pro/no-window-manager.gif)

*The control experiment (`docs/img/pro/qnx-fault-no-window-manager.mp4`):
`telltaled -n` can only detect the cover — proof that prevention, not just checking,
is what keeps the lamps visible.*

## Judging criteria → proof

| Criterion | What to look at | Proof |
|---|---|---|
| **Technological implementation** | Screen window-manager context, `screen_read_display()` read-back, two resource managers, pulses + `TimerTimeout`, `SCHED_FIFO`, `procmgr_ability` sandbox with inherited limits, `posix_spawn` supervisor, boot image | [QNX deep dive](#qnx-specific-technologies-and-why) · [fault-matrix-redesign.txt](docs/evidence/fault-matrix-redesign.txt) · [qnx-redteam.txt](docs/evidence/qnx-redteam.txt) |
| **Design** | Eleven lamps, each with icon *and* printed name; a verification pill that says what was checked; one accent colour; checker-safe opaque "glass" | [Screens](#screenshots-from-qnx-80) · [BRAND.md](docs/brand/BRAND.md) |
| **Potential impact** | Warning-light and cluster recalls (Kia EV9, Jeep, Fisker, Ford Maverick); UN R121, ISO 2575, FMVSS 101; ISO 26262 freedom from interference | [Safety case](docs/safety-case.md) |
| **Innovation & AI creativity** | AI as the *adversary*: Claude attacks the cockpit as the infotainment through an MCP server and explains each verdict in plain language. Its findings became three fixes. | [AI red team](#ai-red-team) · [run 1](docs/evidence/redteam/run1-transcript.txt) · [run 2](docs/evidence/redteam/run2-transcript.txt) |
| Best use of QNX-specific technologies | Every claim mapped to the API and the function | [Table](#qnx-specific-technologies-and-why) |
| Best codelab | Tested steps with the expected output for each | [docs/codelab.md](docs/codelab.md) |

### Judge's verification checklist

Every row runs or reads in minutes. *Pass signal* is what success looks like.

| Criterion | Do this | Pass signal |
|---|---|---|
| Technological implementation | `make test && make preview` | `127/127 checks passed` + 10 red-team tests OK; preview renders land in `build/preview/` |
| Technological implementation | `source ~/qnx800/sdp/qnxsdp-env.sh && make qnx && host/make-image.sh && host/run-qemu.sh ~/qnx-image-telltale/output` | cockpit boots; `ssh -p 2222 root@localhost cat /dev/telltale/stats` shows `state=OK` |
| Technological implementation | in the guest: `faultctl overdraw`, `faultctl hang`, `faultctl crash ivi` | advert never covers the lamps; verified frames keep counting; supervisor log shows µs restarts |
| Design | open the [screenshots](#screenshots-from-qnx-80) + [step-by-step GIFs](#see-it-work-step-by-step) | eleven lamps each with icon *and* printed name; verification pill states what was checked |
| Potential impact | read [`docs/safety-case.md`](docs/safety-case.md) §1 and §4 | recalls + UN R121/FMVSS 101/ISO 2575 requirements tied to eleven hazards, each mapped to mechanism + evidence |
| Innovation & AI | `python3 host/redteam_mcp.py explain` (target on :2222) | plain-language incident report from live stats; run transcripts in `docs/evidence/redteam/` |
| Completeness | `ls docs/evidence/` | 16 evidence logs incl. two full fault matrices, red-team run 1+2 transcripts, 4,287 s soak with 0 failures |

### How Telltale fits each judging criterion — in detail

The QNX Global Hackathon judges four equally weighted criteria, plus bonus prizes.
Here is the strongest honest case for each, with the exact file a judge can check.
Our own scan of the Automotive & Mobility field ([`docs/judging/competitors.md`](docs/judging/competitors.md),
2026-12-15) estimates Telltale at **19/20, about 4th–6th of 19** scored entries —
below three 20/20 leaders (Amber, Lifeline, CoDriver RT), above the other Telltale
entry (18) and 15 others. The gaps it names are stated in [Limits](#limits-stated-plainly),
not hidden: no compiled secpol in this image, scripted drive replay instead of real
CAN logs, QEMU only (no board), and one AI red-team campaign rather than a repeated
statistical one. Everything below is checkable in the repo.

#### 1. Technological implementation — a complete, non-trivial QNX system that genuinely runs

This criterion asks how well the project is built and how effectively it uses QNX 8.0.
Telltale is not a demo app with a QNX badge: it is **five cooperating QNX processes**
(`signald`, `telltaled`, `clusterd`, `ivi`, `supervisor`, plus `replay`/`faultctl`)
built with `qcc` from SDP 8.0 into a bootable image (`host/make-image.sh`) that boots
straight into the cockpit in QEMU — the same image the fault matrices ran on
([`fault-matrix-boot-image.txt`](docs/evidence/fault-matrix-boot-image.txt)).

- **Screen as a safety mechanism, not just a display:** `telltaled` is Screen's
  *window manager* (`SCREEN_WINDOW_MANAGER_CONTEXT`), so it decides every window's
  z-order/position and an infotainment raise-request never reaches the glass — then it
  *proves* it every frame with `screen_read_display()`, including that a commanded-dark
  lamp is visibly dark (`target/telltaled.c: screen_setup/check/arrange`,
  `src/strip.c: tt_strip_check`). The window-manager-off control run shows the
  detection-only baseline honestly: `FAULT`, 122,880 px differ, every hidden lamp named.
- **Kernel-enforced trust boundaries:** `/dev/vehicle` is a resource manager at mode
  `0660` with devctl snapshot/subscribe and pulses on change (`target/signald.c`);
  `/dev/telltale/stats` is a second resource manager on its own thread, so a starved
  checker reports `STALLED` + `check_age_ms` instead of a stale `OK`.
- **Real-time discipline:** fixed `SCHED_FIFO` priorities (`telltaled` 60 > `signald` 55 >
  `supervisor` 50 > `clusterd` 30 > `ivi` ≤10, compositor at 15), `mlockall()`, pulses +
  `TimerTimeout(50 ms)` re-checks, and next-edge wakeups from the lamp logic.
- **Measured, not asserted:** two full fault-matrix runs kept as raw logs (original +
  redesign: baseline signal→verified-pixel mean 4658 µs/p99 17753 µs; overdraw 59 frames
  verified 0 failed; hang 195/0; hog 174/0; si­lent-bus lamps 0x40f/0x40f), a 68,963-frame
  soak with 0 failures, and µs-scale supervisor restarts (1396/1240/2025 µs). Host logic:
  127/127 checks under ASan+UBSan plus 10 MCP-server tests, in CI on every push.

#### 2. Design — a complete product experience, legible at a glance

The criterion asks for a coherent product, not a proof of concept. Every lamp carries
**both its ISO 2575 icon and its printed name** (colour-blind-safe, legible in
peripheral vision), the strip is visually separated from cluster and infotainment by
layout *and* by the window-manager policy, and the verification pill says what was
checked (“LAMPS VERIFIED ON GLASS”, frame count, p99) instead of a bare green tick.
One accent (emerald) means “verified”; red means fault; the brand system
([`docs/brand/BRAND.md`](docs/brand/BRAND.md): tokens, lockups, OFL fonts) is carried
through the cockpit, film, site and this README. Honest self-score: **4/5** — the
field scan rates design below the 20/20 leaders; the cockpit is deliberately utilitarian
where a concept car would be theatrical.

#### 3. Potential impact — a regulated, recalled, real-world failure

Warning-light visibility is not a metaphor: UN R121, FMVSS 101 and ISO 2575 *require*
these telltales, and NHTSA recalls (Kia EV9 — 14,162 vehicles; Jeep Wrangler/Gladiator
— ~32,863; Ford Maverick Hybrid — 62,813; Fisker Ocean) show clusters going blank with
nothing noticing ([safety case §1](docs/safety-case.md)). As cockpits consolidate onto
one screen and one computer, “can the infotainment hide the brake lamp?” becomes a
certification question (ISO 26262 freedom from interference between ASIL and QM
software on shared hardware). Telltale is a credible, specific answer: a small safety
daemon that owns the layout, verifies the composed pixels, and fails loudly — and it
shows *why QNX*: microkernel process isolation (a crash is a ~1 ms restart, not a
reboot), fixed priorities that bound the untrusted side below the compositor, a
resource-manager bus whose permissions the kernel enforces, and Screen window-manager
semantics that make prevention (not just detection) possible. A production version is
a hardenable pattern — the safety case maps eleven hazards to mechanism + evidence so a
reviewer can see exactly what would still need secpol/hardware to certify.

#### 4. Innovation & AI creativity — the AI is the adversary, and it won rounds

Most entries use AI to *help* (assistance, generation). Telltale uses AI to **attack a
safety system**: `host/redteam_mcp.py` gives any MCP client a compromised
infotainment's exact powers (shell as uid 1000, no groups, priority capped, setuid
denied) plus a read-only verdict view and an `explain` incident report. Claude's first
campaign could not cover the lamps — but found **three real weaknesses**: non-inherited
priority limits (a child at priority 61, above the checker), root's supplementary
group 0 surviving `setuid`, and both-CPU spinning at cap 20 starving Screen's
compositor while stats still said `OK` for ~3 s. All three were fixed
(`PROCMGR_AOP_INHERIT_YES`, `tt_drop_to()` before exec, cap 10 + `STALLED`) and
re-tested on target; re-testing the fix surfaced a fourth finding (D: the group fix
had silently dropped the real IVI's cap — now fork→limit→drop→exec, fail-closed).
Run 2: **18 distinct attempts, 17 blocked, 1 detected, 0 succeeded, `failed=0`
throughout** — full transcripts in [`docs/evidence/redteam/`](docs/evidence/redteam/).
Two further ideas are genuinely non-obvious in this field: **prevention + proof**
(own the window manager *and* read the glass back, vs. the other Telltale entry's
detect-and-safe-layer at 18/20) and a **verdict with an age** (`check_age_ms`/`STALLED`).

#### Bonus prizes this fits

- **Best use of QNX-specific technologies:** nearly every mechanism is a QNX idiom used
  for its designed purpose — window-manager context, display read-back, two resource
  managers, pulses + `TimerTimeout`, `SCHED_FIFO` + `mlockall`, `procmgr_ability`,
  `posix_spawn` supervision, Screen z-order policy — each mapped to file/function in
  [QNX-specific technologies, and why](#qnx-specific-technologies-and-why).
- **Best Codelab:** [`docs/codelab.md`](docs/codelab.md) rebuilds and re-runs everything
  with the expected output of each step (host tests → QNX build/image → watch the checker
  → attack it → sandbox → AI red team).

**Really built with QNX SDP 8.0** — the film's licence card is this screenshot (real
myQNX licence, serial/user blurred), the same environment that built every binary in
`build/x86_64/` and every evidence log:

![myQNX Licence Manager: QNX SDP 8.0 developer licence, deployed — the licence Telltale was built and run under (serial number and account blurred)](docs/img/pro/qnx-licence.png)

![From the film, drawn test sheet: soak 68,963/68,963 verified; AI red team 18 attempts — 17 blocked, 1 detected, 0 succeeded, each row ticked in the checker's red pencil](docs/img/pro/film-test-sheet.gif)

*The film's closing test sheet: every figure ticked there comes from `docs/evidence/`
(soak, red-team run 2, fault matrix) — the same logs in [Results](#results-on-qnx-80).*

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

### Architecture, as live Mermaid

GitHub renders these blocks; copy any of them into a Mermaid viewer to edit. They say
the same thing as the diagram and tables above. Start with the system, then zoom in.

```mermaid
flowchart LR
    subgraph VEH["Vehicle side"]
        RP[replay<br/>recorded drive CSV]
        FC[faultctl<br/>fault injection]
    end
    SD["signald — prio 55 FIFO<br/>/dev/vehicle resource manager<br/>0660 root:vehicle · pulses on change"]
    subgraph QNX["QNX 8.0 guest — one screen, three trust levels"]
        TT["telltaled — prio 60 FIFO<br/>Screen window manager, strip z=1000<br/>draws + reads display back<br/>/dev/telltale/stats"]
        CL["clusterd — prio 30<br/>gauges, pill · z=500"]
        IV["ivi — uid 1000, cap prio 10<br/>untrusted infotainment · z=10"]
    end
    SUP["supervisor — prio 50<br/>starts all, restarts crashes<br/>logs restart time in µs"]
    RP -->|speed=88 brake=1| SD
    FC -->|FAULT overdraw/hang/crash| IV
    SD -->|pulse + snapshot devctl| TT
    SD -->|snapshot| CL
    TT -->|owns z-order and position| CL
    TT -->|owns z-order and position| IV
    SUP -.->|posix_spawn / waitpid restart| TT
    SUP -.-> CL
    SUP -.-> IV
    SUP -.-> SD
```

```mermaid
sequenceDiagram
    participant W as Writer (replay)
    participant S as signald /dev/vehicle
    participant T as telltaled prio 60
    participant D as Screen composed display
    participant V as /dev/telltale/stats
    W->>S: write brake=1 (stamped CLOCK_MONOTONIC)
    S->>T: pulse via MsgDeliverEvent
    T->>S: DCMD_TT_SNAPSHOT
    S-->>T: vehicle snapshot + last_change_ns
    T->>D: draw strip, post window
    T->>D: screen_read_display() on strip rect
    D-->>T: composed pixels (ground truth)
    T->>T: tt_strip_check per lamp: lit / dark / obscured + 2% cell diff
    alt mismatch with enforcement on
        T->>D: arrange() pushes covering window below, redraw
        T->>D: check again at once (1 ms loop)
    end
    T->>V: frames, verified, latency ring, check_age_ms
    Note over T: no pulse within 50 ms → re-check anyway<br/>check older than 4 periods → STALLED, never stale OK
```

```mermaid
flowchart TD
    A[Infotainment wants prio 61 / setuid / write brake=0] --> B{tt_sandbox + tt_drop_to<br/>applied before exec?}
    B -->|no sandbox → _exit 126, fail closed| X[Never runs unconfined]
    B -->|yes: procmgr_ability locked + inherited<br/>setgroups 0, setgid/setuid 1000| C{Kernel check}
    C -->|priority above cap| D1[Operation not permitted]
    C -->|setuid| D2[Operation not permitted]
    C -->|write /dev/vehicle 0660| D3[Permission denied]
    C -->|take Screen window-manager role| D4[Resource busy → telltaled check-only, FAULT on first frame]
    C -->|spin both CPUs at cap 10| D5[Compositor at 15 still runs<br/>checker reports STALLED if starved]
```

```mermaid
flowchart LR
    H1["Portable core tests<br/>make test — ASan + UBSan<br/>127/127 checks"] --> H2["MCP server tests<br/>tests/test_redteam.py<br/>10/10"]
    H2 --> Q1["QNX build + boot image<br/>make qnx · host/make-image.sh"]
    Q1 --> Q2["Fault matrix on QNX 8.0<br/>docs/evidence/fault-matrix-*.txt<br/>two full runs kept as raw logs"]
    Q2 --> Q3["AI red team, 2 sessions<br/>docs/evidence/redteam/<br/>run 2: 18 attempts, 0 succeeded"]
    Q3 --> Q4["Soak<br/>68,963 frames, 0 failed<br/>uptime_s=4287.4"]
```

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

## Wire formats & timing model

| Surface | Format | Where |
|---|---|---|
| → `/dev/vehicle` | text tokens `name=value` separated by spaces/commas/newlines; unknown name or out-of-range value → `EINVAL`, tokens before the bad one stay applied | `src/signals.c: tt_apply()` |
| ← `/dev/vehicle` | one `name=value age_ms` line per signal + `writes= rejects= subscribers=` | `src/signals.c: tt_format()`, `target/signald.c` |
| snapshot | `devctl DCMD_TT_SNAPSHOT` → `struct tt_snapshot` (vehicle state, `last_change_ns`, `writes`, `rejects`); `DCMD_TT_SUBSCRIBE` registers the pulse | `target/tt_qnx.h` |
| ← `/dev/telltale/stats` | key=value lines: `state, uptime_s, priority, window_manager, check_age_ms, frames/verified/failed/redraws/demotions/recoveries, lamps_commanded/seen (hex), diff_px, readback_us_*, recover_us_*, latency_us_* (min/mean/p50/p99/max), last_fault`, per-lamp `commanded/seen/px` | `target/telltaled.c: stats_text()` |
| timing | pulse on change (immediate) → snapshot → draw → `screen_read_display()` → per-lamp check; idle re-check every 50 ms; fault re-check every 1 ms; `STALLED` when the last completed check is older than 4 periods (≥200 ms) | `target/telltaled.c: main()` |

Priorities are the timing model: `telltaled` 60 > `signald` 55 > `supervisor` 50 >
`clusterd` 30 > `ivi` ≤10 (Screen's compositor sits at 15, above the infotainment cap),
all `SCHED_FIFO` with `mlockall()`. See [Architecture](#architecture) for the table.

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

### Complete repository tree

```
src/          portable core: signals · telltale_logic · strip (check) · raster/font · cockpit layout
              assets.h (baked ISO 2575 icons + fonts, generated by tools/mkassets.py)
target/       telltaled · signald · clusterd · ivi · supervisor · replay · faultctl · ttgrab
              tt_qnx.h (sandbox + devctl interface) · etc/ (programs.conf, drive.txt, start/fault scripts)
host/         make-image.sh · run-qemu.sh · redteam_mcp.py (+ .mcp.json) · make-film.py · vncshot/vncrec
tests/        test_core.c (127 checks) · test_redteam.py (10 tests)
tools/        preview.c · spike-readback.c · mkassets.py · mkboard.py · icons/
docs/         safety-case.md · codelab.md · devpost.md · judging/competitors.md · evidence/ (16 logs + redteam/)
docs/img/     architecture.{html,svg,png} · film-still.png · pro/ (QNX screenshots, fault mp4s + gifs)
docs/film/    telltale-submission.mp4 (2:46) · telltale-demo.mp4 (105 s) · submission-film-notes.md
docs/brand/   BRAND.md · logo lockups · tokens.json · fonts/ (OFL) · brand-board.png
site/         launch site (build script + wrangler.jsonc) · .github/workflows/ci.yml · Makefile · PLAN.md
```

## Troubleshooting

| Symptom | Check | Fix |
|---|---|---|
| `make` / `qcc: command not found` | SDP sourced? | `source ~/qnx800/sdp/qnxsdp-env.sh` (bash), then `make qnx` |
| Cockpit boots but windows are black in VNC | known setup limit | use `ttgrab` PPM captures / the film — VNC shows these windows black here; the checker reads Screen directly |
| `cat /dev/telltale/stats` shows `state=STALLED` | main loop starved (see `check_age_ms`) | something is spinning at/above the checker's effective priority — check the infotainment cap (10) and hogs; `STALLED` is the honest verdict, not a bug |
| `window_manager=taken` in stats | another program held Screen's WM role at `telltaled` start | restart `telltaled` first (supervisor does this after a crash); check-only still catches covers as `FAULT` |
| Cover detected but lamps stay hidden | enforcement off (`-n`) or WM taken | rerun without `-n`; see [step 2](#see-it-work-step-by-step) — detection alone cannot move the window |
| Infotainment can write `/dev/vehicle` | uid/groups on the guest | it must run `@1000:10` via `programs.conf` (job 0660 root:vehicle); check `groups` on the real IVI is empty |
| Guest unresponsive after both-CPU spin | known open issue (see Limits) | fault matrix hogs 1 of 2 vCPUs by design; reboot the guest — cause unfound, stated plainly below |
| `make test` fails on a clean tree | compiler/sanitizer support | needs a C11 compiler with ASan+UBSan; CI (`.github/workflows/ci.yml`) runs the same `make test` + `make preview` |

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

## Submission checklist

- [x] Track declared: **Automotive & Mobility**, QNX Global Hackathon (`docs/devpost.md`)
- [x] Runs on QNX 8.0 in QEMU with a bootable image (`host/make-image.sh`); numbers in 16 evidence logs
- [x] Demo film < 3 min, no third-party music: [`docs/film/telltale-submission.mp4`](docs/film/telltale-submission.mp4) (2:46) + [notes](docs/film/submission-film-notes.md)
- [x] Codelab with expected output per step: [`docs/codelab.md`](docs/codelab.md)
- [x] CI green on every push/PR: `make test` + `make preview` (`.github/workflows/ci.yml`)
- [x] Safety case tying hazards to UN R121 / ISO 2575 / FMVSS 101 / ISO 26262: [`docs/safety-case.md`](docs/safety-case.md)
- [x] Landing site live via `site/` + `wrangler.jsonc`
- [x] Film on YouTube: [youtu.be/Mw6h7kmhPSQ](https://youtu.be/Mw6h7kmhPSQ) (also linked in `docs/devpost.md`)

## Licence

Apache-2.0, see [LICENSE](LICENSE). Build history: [PLAN.md](PLAN.md).
