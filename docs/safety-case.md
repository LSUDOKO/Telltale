# Safety case: why Telltale, why QNX

This is an engineering argument for a hackathon prototype, not a certification
claim. Telltale is not certified to anything. It shows which mechanisms a
production cockpit could use, and measures each one on QNX 8.0.

## 1. The problem is real, and regulated

Warning lights ("tell-tales") are not decoration. Their position, symbol,
colour and illumination are regulated:

| Source | What it says that matters here |
|---|---|
| [UN Regulation No. 121](https://eur-lex.europa.eu/eli/reg/2016/18/oj/eng) (UNECE) | Uniform provisions for the approval of vehicles with regard to the *location and identification of hand controls, tell-tales and indicators*. |
| [ISO 2575:2021](https://www.iso.org/standard/68409.html) (amended by [Amd 1:2024](https://www.iso.org/standard/85034.html)) | *Road vehicles: symbols for controls, indicators and tell-tales.* Telltale draws every lamp with an icon **and** a printed name, never colour alone. |
| [US FMVSS No. 101, 49 CFR 571.101](https://www.ecfr.gov/current/title-49/subtitle-B/chapter-V/part-571/subpart-B/section-571.101) | Performance requirements for the location, identification, colour and illumination of controls, telltales and indicators. |

When a cluster fails to show them, cars are recalled. A few NHTSA campaigns
(the recall documents are linked):

| Campaign | Vehicles | Failure, in the maker's words |
|---|---|---|
| [24V-757](https://static.nhtsa.gov/odi/rcl/2024/RCMN-24V757-8688.pdf) | Kia EV9, 14,162 units | "Due to a software logic error, the instrument cluster screen may become intermittently blank at vehicle start up resulting in the driver's inability to see certain telltales and indicators required by Federal Motor Vehicle Safety Standards" |
| [24V-652](https://static.nhtsa.gov/odi/rcl/2024/RCRIT-24V652-5480.pdf) | Jeep Wrangler / Gladiator, about 32,863 | "The Instrument Panel Cluster (IPC) … may become blank. An IPC that fails to display critical safety information, such as the speedometer or warning lights can cause a vehicle crash without prior warning." |
| [24V-405](https://static.nhtsa.gov/odi/rcl/2024/RCONL-24V405-6489.pdf) | Fisker Ocean 2023 | Cluster telltales fail to conform to FMVSS 101, 135, 138 and 208. |
| [24V-140](https://ford.oemdtc.com/12986/24c01-instrument-panel-cluster-ipc-illumination-2022-2023-ford-maverick-hybrid/) | Ford Maverick Hybrid, 62,813 | "Instrument Panel Not Illuminated/FMVSS 101." |

These are software and display failures, in the field, in recent cars. Telltale
targets the class they belong to: **the lamp is commanded, but the driver
cannot see it**, and nothing on board notices.

## 2. Why the architecture is hard: mixed criticality on one screen

Modern cockpits put the cluster and the infotainment on one SoC and often one
display. ISO 26262 allows software of different integrity to share hardware
only with **freedom from interference**: per [ISO 26262-1:2018](https://www.iso.org/standard/68383.html)
(as summarised by [Infineon](https://community.infineon.com/t5/Knowledge-Base-Articles/Functional-safety-freedom-from-interference-FFI/ta-p/799699)),
the absence of cascading failures from one element to another that could lead
to the violation of a safety requirement. In practice that means three
interference channels have to be argued: **timing** (CPU), **memory/space**
and **communication**. On a shared display there is a fourth, which no
textbook channel names well: **the pixels themselves** — a lower-integrity
program drawing over a higher-integrity one.

Telltale treats the infotainment as QM (untrusted, millions of lines) and the
warning-light path as the safety function, and addresses each channel with a
QNX mechanism plus a measurement.

## 3. Why QNX is the right foundation

- **Microkernel.** Drivers, the graphics server, the vehicle bus and the safety
  daemon are separate processes. A crash in one is a restart, not a kernel
  panic. Measured: the infotainment restarts in 1396 µs, the cluster in 1240 µs
  and `telltaled` itself in 2025 µs (`fault-matrix-redesign.txt` steps 4, 5, 7).
- **Deterministic priority scheduling, with priority inheritance on message
  passing.** `telltaled` runs SCHED_FIFO 60 and talks to Screen by message, so
  the request is served at the client's priority, not the infotainment's.
  The red team showed the limit of this: Screen's own composition thread
  (priority 15) is not boosted, so an infotainment allowed to run above 15 on
  every CPU could freeze the read-back (H5).
- **Resource managers.** `/dev/vehicle` and `/dev/telltale/stats` are real
  paths with POSIX permissions enforced by the kernel's path manager, so "who
  may write the brake signal" is a file mode, not a convention.
- **Screen's window-manager context.** Exactly one process may own layout;
  `telltaled` takes it, so other programs' z-order requests are never applied.
- **`procmgr_ability`.** Per-process, lockable, inheritable limits on what a
  non-root process may do (priority range, setuid).
- **Certified lineage.** The same OS family ships as QNX OS for Safety, which
  the vendor states is certified to ISO 26262 ASIL D
  ([product brief](https://qnx.software/content/dam/qnx-xwalk/pdf/product-briefs/qnx-os-for-safety-product-brief.pdf)).
  Telltale runs on the non-safety SDP 8.0; the design maps onto the certified one.

A monolithic-kernel IVI stack can do much of this with cgroups and
compositors, but the graphics server, input and drivers then live in or next
to one large kernel, and "the compositor drew it" is usually where assurance
stops. Telltale's point is that the check closes on **the composed pixels**.

## 4. Hazard → mechanism → evidence

All evidence files are in [`docs/evidence/`](evidence/), captured on QNX 8.0 in QEMU.

| # | Hazard (what the driver would experience) | Mechanism | Evidence on QNX 8.0 |
|---|---|---|---|
| H1 | Infotainment draws over the lamps | `telltaled` holds `SCREEN_WINDOW_MANAGER_CONTEXT` and keeps the IVI window below the strip | 58 frames verified, 0 failed during the overdraw (`fault-matrix.txt`); 59 verified, 0 failed in the redesign run (`fault-matrix-redesign.txt` step 1); the AI red team's cover attempt: state OK, 0 failed (`qnx-redteam.txt`) |
| H2 | The cover succeeds anyway (window manager lost, a bug) | Read-back of the composed strip with `screen_read_display`: per-lamp colour count plus a cell diff; a commanded-dark lamp must be *visibly* dark, an obscured one never passes | Ablation with the window manager off (`telltaled -n`): FAULT, every hidden lamp named, `122880 px differ` (`qnx-telltaled.txt`) |
| H3 | Infotainment takes Screen's window-manager role | One window manager per Screen; `telltaled` falls back to check-only and says `window_manager=taken` | Second WM context: `Resource busy`; taking the role in the restart gap gives `state=FAULT window_manager=taken verified=0 failed=262` (`qnx-window-manager.txt`); as uid 1000: `Permission denied` (`qnx-redteam.txt`) |
| H4 | Infotainment hangs or crashes | Separate process; supervisor `posix_spawn`/`waitpid` restart | 195 frames verified, 0 failed while it hung; restarted in 1396 µs after SIGSEGV (`fault-matrix-redesign.txt` steps 2, 4) |
| H5 | Infotainment starves the compositor, so nothing is checked | IVI priority capped at 10 with `procmgr_ability` (locked, inherited by children), below Screen's composition thread at 15; `telltaled` FIFO 60 | At the old cap of 20 a two-CPU spin froze the checks for about 3 s (frames stuck at 840). At cap 10 the checks kept going, 0 failed (`qnx-redteam.txt`) |
| H6 | The checker is starved and its last "OK" goes stale | `/dev/telltale/stats` is served by its own thread; a check older than 4 periods reads `state=STALLED` | Root spinner at 20 for 3 s: `state=STALLED`, `check_age_ms` up to 2698, then OK again (`qnx-redteam.txt`) |
| H7 | Forged signal: the infotainment writes `brake=0` | `/dev/vehicle` is mode 0660, group 77; the IVI is uid 1000 with an empty group list | `Permission denied` (`qnx-security.txt`, `qnx-redteam.txt`) |
| H8 | Infotainment runs code above `telltaled` | Locked priority range, inherited by every child | Before the fix a child ran at `61r`; after: `Operation not permitted` (`qnx-redteam.txt`) |
| H9 | Vehicle bus goes silent and the lamps freeze off | Staleness: safety signals older than 500 ms light their lamp | Replay frozen: `lamps_commanded=0x40f lamps_seen=0x40f` (`fault-matrix-redesign.txt` step 6) |
| H10 | `telltaled` crashes | Supervisor restart, then a 2 s bulb check, verified | Restarted in 2025 µs; `START-UP CHECK frames=35 verified=35 failed=0` (`fault-matrix-redesign.txt` step 7) |
| H11 | False alarms train the driver to ignore lamps | Deterministic per-cell tolerance, unit-tested on the host | Soak: `failed=0` over every frame checked (`qnx-soak.txt`) |

## 5. Latency budget (measured, not assumed)

| Segment | How it is measured | Redesign run (`fault-matrix-redesign.txt`) |
|---|---|---|
| signal reaches `signald` → `telltaled` has verified the pixels | `CLOCK_MONOTONIC` stamp in `signald`, verified frame in `telltaled` | mean 4658 µs, p99 17753 µs (n=52) |
| external write to `/dev/vehicle` → lamp reported seen | `faultctl bench`, from outside the system | mean 17.55 ms, p99 36.98 ms idle; p99 63.28 ms under a priority-50 CPU hog |
| re-check when nothing changes | `TimerTimeout` on `MsgReceivePulse` | every 50 ms |
| stale verdict reported | stats thread, independent of the main loop | after 200 ms without a check (4 periods) |

The path from command to verified glass takes tens of milliseconds. The
larger risk the recalls above show is not delay but silent absence, which
H1 to H6 address.

## 6. Residual risks, stated

- Read-back checks what Screen composed, not the photons on the panel; a
  display-controller CRC or a camera loop would close that last step.
- The sandbox is built by hand: `supervisor` forks, and the child applies the
  `procmgr_ability()` limits and drops to uid 1000 with no groups before
  `exec`, failing closed. A secpol policy (`secpolcompile`, `secpollaunch`
  and `mkqnximage --secpol` ship in the SDP but are not used in this image)
  would state the same rules declaratively and cover Screen's permissions too.
- While the IVI spins every CPU at its cap of 10, everything else at
  priority 10 or below starves (sshd, the VNC server). In 5 of 8 such runs the
  QEMU guest did not answer again after the spinner was killed. The original
  fault matrix saw the same with a root spinner on both vCPUs
  (`fault-matrix.txt` notes), so it looks like a property of this 2-vCPU QEMU
  guest rather than of the sandbox, but the cause was not found. CPU budgets
  (adaptive partitioning) would bound this; they are not in this SDP.
- `telltaled` trusts `/dev/vehicle`: a compromised **root** writer is out of scope.
