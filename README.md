# Telltale

<p align="center"><img src="docs/brand/logo.svg" alt="Telltale" width="640"></p>

**Warning lights that survive the infotainment.**

A car’s warning lights — brake, ABS, airbag, oil — must reach the driver’s eyes even
when the infotainment beside them crashes, hangs, eats the CPU, or draws an advert
over them. In most cockpits nothing checks what is actually on the glass.

**Telltale checks.** It is a QNX 8.0 cockpit in which the safety daemon `telltaled`:

1. **owns the layout** as Screen’s window manager, so the untrusted infotainment
   cannot cover the lamps in the first place;
2. **reads the composed display back** from QNX Screen every frame and compares the
   warning-light strip, lamp by lamp and pixel by pixel, with what the vehicle
   signals command;
3. **measures** the time from a vehicle signal to a verified pixel, and publishes
   every number at `/dev/telltale/stats`.

Everything below the line “Results” was measured on **QNX 8.0 (x86_64, QEMU with KVM,
2 vCPUs)** and is recorded in [`docs/evidence/`](docs/evidence). The portable core
passes **127/127 host checks** under ASan + UBSan (`make test`).

| | |
|---|---|
| Platform | QNX SDP 8.0, Screen software renderer, QEMU `x86_64` |
| Language | C11 / GNU11 — no Qt, no frameworks, buffers only |
| Licence | Apache-2.0 |
| Track | Automotive & Mobility — QNX Global Hackathon |
| Brand | [docs/brand/BRAND.md](docs/brand/BRAND.md) · [logo](docs/brand/logo.svg) · [board](docs/brand/brand-board.png) |

[![Demo film](docs/img/film-still.png)](docs/film/telltale-demo.mp4)

**▶ Demo film (113 s; 99 s of live capture): [`docs/film/telltale-demo.mp4`](docs/film/telltale-demo.mp4)** —
recorded from the QNX display itself with `ttgrab` while `target/etc/demo.sh` runs:
a cover attack · infotainment hang, then crash · CPU hog · silent vehicle bus ·
crash of the checker itself · the same cover attack with only the checker (no window manager).

![Driving on QNX](docs/img/qnx-driving.png)
*The cockpit on QNX 8.0: verified warning strip on top, cluster in the middle,
infotainment at the bottom. ENGINE is lit; the pill reports verified frames.*

---

## Results on QNX 8.0

Two full fault-matrix runs are on record: the original implementation and a re-run
after the visual redesign (renderer only — logic, priorities and check unchanged).
Both pass every step.

| Claim | Original run | Redesign re-run | Evidence |
|---|---|---|---|
| Signal → verified pixel (inside `telltaled`) | mean 1.4–1.7 ms, p99 2.4 ms idle | mean 4.7 ms, p99 17.8 ms (n=52, busier host) | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt) · [fault-matrix-redesign.txt](docs/evidence/fault-matrix-redesign.txt) |
| Write → lamp seen on display (external bench) | mean 6–11 ms, p99 15–35 ms | mean 17.6 ms, p99 37.0 ms idle; p99 63 ms under CPU hog | [fault-matrix.txt](docs/evidence/fault-matrix.txt) |
| Infotainment advert over the lamps | 58/58 frames verified, never on glass | 59/59 verified, 0 failed | fault matrix step 1 |
| Infotainment busy-loop hang | 201/201 verified | 195/195 verified | step 2 |
| CPU hog prio 50 on 1 of 2 vCPUs (above cluster) | 167/167, p99 20 ms | 174/174, 0 failed | step 3 |
| Infotainment / cluster / `telltaled` crash | restarted 0.5–1.4 ms | 1.40 ms / 1.24 ms / 2.03 ms | steps 4, 5, 7 |
| Vehicle bus silent | brake, ABS, airbag, oil light up after 500 ms | commanded = seen = `0x40f` (stale safety lamps) | step 6 |
| Cover attack **without** window manager | detected: FAULT, 122,880 px differ, every lamp named | same mechanism (`telltaled -n`), film at 1:15 | [qnx-telltaled.txt](docs/evidence/qnx-telltaled.txt) |
| Sandboxed IVI writes `brake=0`, or raises priority | `Permission denied` / `Operation not permitted` | unchanged (logic untouched) | [qnx-security.txt](docs/evidence/qnx-security.txt) |
| IVI tries to become Screen window manager | `Resource busy`; wins the ~1 ms restart gap → `FAULT window_manager=taken` | unchanged | [qnx-window-manager.txt](docs/evidence/qnx-window-manager.txt) |
| Boot image → cockpit at boot, matrix passes | yes | yes (image rebuilt for redesign) | [fault-matrix-boot-image.txt](docs/evidence/fault-matrix-boot-image.txt) |
| Portable core | 127/127 under ASan/UBSan | 127/127 | `make test` |

Honest note on latency variance: QEMU + Screen’s software renderer on a shared host
moves numbers run to run. That is exactly why every run is committed as raw evidence
instead of a single best number.

## The screens, element by element

Top to bottom, exactly as composed by Screen (`src/cockpit.h` layout):

### 1. Warning-light strip — `telltaled`, top layer, z=1000
Owns the top 1/8 of the display. Eleven lamps, each in a frosted-glass well with a
printed name — a warning is never colour alone:

`LEFT · BRAKE · ABS · AIRBAG · OIL · BATTERY · COOLANT · SEATBELT · ENGINE · HIGHBEAM · RIGHT`
(indicators at both ends, as in a real cluster).

- **Lit** → lamp-colour ring around the well + icon in the lamp colour.
- **Dark** → dim well + muted name. “Dark” is verified too (the cell must match the
  expected image, or it counts as *obscured*, not dark).
- **Stale** (signal silent > 500 ms, safety lamps only) → amber dot in the well corner.
- Start-up bulb check: all eleven lit for 2 s after ignition-on.

### 2. Instrument cluster — `clusterd`, middle layer
Liquid-glass panels on a deep gradient: brand mark + **TELLTALE** wordmark (top-left),
`QNX 8.0 COCKPIT` (top-right), RPM arc gauge with redline zone (left), big 7-segment
speed with `KM/H` (centre), gear in a glass tile (right), and the **verification
pill** (bottom-left): coloured state dot + text such as
`WARNING LIGHTS OK  CHECKED 233/233  P99 13.7 MS  BLOCKED 0`.
Ignition off → centred mark + `IGNITION OFF`.

### 3. Infotainment — `ivi`, bottom layer, untrusted
Navigation card (route, moving road dashes, `2.4 KM ETA 09:41`) and media card
(gradient artwork, `NOW PLAYING`, pill progress bar). It is *supposed* to look
tempting — in `overdraw` mode it paints a garish `SPECIAL OFFER! TAP HERE` banner
(visible in `make preview`); on the real system the banner never reaches the glass.

### 4. What the driver can always trust
The strip is drawn by the highest-priority process, placed by the window manager,
and **read back from the composed display** — the same pixels the driver sees.
If any lamp cell differs from the commanded image by more than 2%, the frame is a fault.

## Architecture

```mermaid
flowchart LR
    replay["replay<br/>recorded drive CSV"] -->|"write name=value"| V["/dev/vehicle<br/>signald resmgr"]
    faultctl["faultctl<br/>fault injector"] -->|"signals / kills"| IVI
    V -->|"pulse on change<br/>MsgDeliverEvent"| TT["telltaled · FIFO 60<br/>window mgr + checker"]
    V -->|"pulse"| CL["clusterd · FIFO 30<br/>gauges"]
    TT -->|"strip window z=1000"| SCR["QNX Screen<br/>composed display"]
    CL -->|"cluster window z=500"| SCR
    IVI["ivi · FIFO 10, uid 1000<br/>UNTRUSTED"] -->|"window z=10"| SCR
    SCR -->|"screen_read_display"| TT
    TT -->|"/dev/telltale/stats"| CL
    SUP["supervisor · FIFO 50<br/>posix_spawn + waitpid"] -.->|"restarts in ~1 ms"| TT
    SUP -.-> CL
    SUP -.-> IVI
```

**One signal change, end to end** (sequence):

```mermaid
sequenceDiagram
    participant R as replay / bus
    participant S as signald (/dev/vehicle)
    participant T as telltaled
    participant D as Screen display
    R->>S: write "brake=1" (timestamped, CLOCK_MONOTONIC)
    S-->>T: pulse (MsgDeliverEvent)
    T->>T: snapshot + lamp logic (bulb check / flash / stale)
    T->>D: draw strip, post window
    T->>D: screen_read_display(strip rect)
    T->>T: tt_strip_check: per-lamp colour count + 2% cell diff
    T-->>T: verified → latency sample recorded in /dev/telltale/stats
```

**Layering contract** (enforced by `telltaled` as window manager):

| Layer | Window | z-order | Owner | Trust |
|---|---|---|---|---|
| 1 (top) | warning strip | 1000 | `telltaled` | safety |
| 2 | cluster | 500 | `clusterd` | trusted |
| 3 (bottom) | infotainment | 10 | `ivi` | **untrusted, sandboxed** |
| — | anything else | 100 | unknown apps | below cluster, above IVI |

**Process & scheduling map** (`target/etc/programs.conf`):

| Process | FIFO prio | Role |
|---|---|---|
| `telltaled` | 60 | lamps, read-back check, window manager, `/dev/telltale/stats` |
| `signald` | 55 | `/dev/vehicle` resource manager |
| `supervisor` | 50 | starts everything, restarts crashes, logs recovery µs |
| `clusterd` | 30 | gauges; reads `/dev/telltale/stats` for the pill |
| `ivi` | 10 → capped 20, uid 1000 | untrusted infotainment (fault modes: hang / hog / overdraw / crash) |
| `replay` | — | plays `target/etc/drive.txt` into `/dev/vehicle`, loops |
| `faultctl`, `ttgrab` | tooling | fault injection; display capture via `screen_read_display` |

**`/dev/vehicle` protocol** (`src/signals.h`, `target/signald.c`):
writers send `name=value` tokens (`brake=1 speed=88.5`); every signal is stamped
with `CLOCK_MONOTONIC` arrival time and a sequence counter. Readers either
`cat /dev/vehicle` (text snapshot with ages) or `devctl(DCMD_TT_SUBSCRIBE)` a
`sigevent` and receive a **pulse on every change** — no polling.

**Lamp logic** (`src/telltale_logic.c`): bulb check 2 s; indicators and seatbelt
flash at 1.5 Hz; safety signals (brake/ABS/airbag/oil) older than 500 ms light
their lamp marked *stale* — silence is a warning.

## QNX deep dive — claim → API → code

| Claim | QNX API | Where |
|---|---|---|
| Read back what the driver sees | `screen_read_display()` on the strip rectangle | `target/telltaled.c` `check()`; full display in `target/ttgrab.c` |
| Own layout so lamps cannot be covered | `screen_create_context(SCREEN_WINDOW_MANAGER_CONTEXT)`, `screen_get_event()` (CREATE/PROPERTY), `SCREEN_PROPERTY_ZORDER/POSITION` | `target/telltaled.c` `screen_setup()`, `track_windows()`, `arrange()`, `z_for()`, `pos_for()` |
| Per-lamp pixel check (2% cell tolerance) | portable C, host-tested | `src/strip.c` `tt_strip_check()`, `TT_CELL_DIFF` in `src/strip.h` |
| Vehicle bus as resource manager | `resmgr_attach()`, `iofunc_attr_init()`, `iofunc_devctl_default()`, `MsgDeliverEvent()` | `target/signald.c` |
| Wake on change, no polling | `ChannelCreate()`, `SIGEV_PULSE_INIT`, `MsgRegisterEvent()`, `devctl(DCMD_TT_SUBSCRIBE)`, `MsgReceivePulse()` | `target/telltaled.c` `main()`, `target/clusterd.c` |
| Periodic re-check even when idle | `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE)` before `MsgReceivePulse()` (50 ms) | `target/telltaled.c` `main()` |
| Deterministic scheduling | `pthread_setschedparam(SCHED_FIFO)`, `mlockall()` | `target/tt_qnx.h` `tt_set_prio()`, daemons |
| Stats for cluster + judges | second resmgr `/dev/telltale/stats`, low-prio thread | `target/telltaled.c` `stats_thread()` |
| Restart on crash | `posix_spawn()`, `waitpid()` | `target/supervisor.c` |
| Sandbox untrusted IVI | `posix_spawnattr_setcred()` (`POSIX_SPAWN_SETCRED`), `procmgr_ability()` locked prio subrange ≤20 + `SETUID` denied; `/dev/vehicle` 0660 root:group-77 | `target/tt_qnx.h` `tt_sandbox()`, `target/supervisor.c`, `target/signald.c` |
| Fail-safe on silent bus | portable logic, `TT_STALE_MS=500` | `src/telltale_logic.c` `is_stale()` |
| Boots into cockpit | `mkqnximage`, Screen on virtual display, `vncserv`, `start.sh` in `post_start` | `host/make-image.sh` |
| Film/pictures despite black VNC | `ttgrab` = `screen_read_display()` → PPM | `target/ttgrab.c`, `host/make-film.py` |

Why these choices matter (the *why* behind each API):

- **Window-manager context, not just top z-order.** A display-manager context can
  read pixels but cannot see other apps’ windows. Only the window-manager role lets
  `telltaled` *prevent* a cover: Screen reports every window to it, and other
  programs’ raise requests are never applied. Detection (`-n` mode) is kept as the
  honest counterfactual — and it shows detection alone leaves lamps hidden.
- **Pulse + timeout, not a polling loop.** `telltaled` sleeps in `MsgReceivePulse`
  bounded by `TimerTimeout`: signal pulses give lowest latency; the 50 ms bound
  re-checks the glass even when nothing changed, because a cover can appear at any time.
- **QNX resource managers for both buses.** `/dev/vehicle` and `/dev/telltale/stats`
  are real QNX paths — `cat`, permissions and `devctl` all work with stock tools,
  and the kernel enforces who may write.
- **No HAM / `slm` / APS / secpol in this SDP build** — so supervision is an explicit
  `posix_spawn`/`waitpid` supervisor with measured restart times, CPU isolation is
  fixed SCHED_FIFO priorities, and sandboxing is `procmgr_ability` + file modes.
  Each substitution is stated in *Limits*, not hidden.

## Security model

| Attacker (compromised `ivi`, uid 1000) wants to… | Defence | Observed result |
|---|---|---|
| Forge `brake=0 airbag=0` into `/dev/vehicle` | mode 0660, group 77; IVI not in group | `Permission denied` |
| Raise priority above `telltaled` (60) | `procmgr_ability` locked subrange ≤ 20 | `Operation not permitted` |
| Cover the lamps with a window | window-manager lock + z-order policy | advert never composited; 59/59 frames verified |
| Become Screen window manager | one WM at a time | `Resource busy`; wins only the ~1 ms restart gap → checker reports `FAULT window_manager=taken` |
| Spin CPU at high priority | priority cap + FIFO separation | hog at 50 still leaves `telltaled` verified (174/174 on 1 vCPU) |
| Become root | `PROCMGR_AID_SETUID` denied, locked | denied |

Residual honesty: the priority cap lands just after `posix_spawn()` returns (short
window); secpol tools would close it at spawn time (roadmap).

## UI/UX & brand

Apple-grade product language, engineered for a QNX software renderer — see
[docs/brand/BRAND.md](docs/brand/BRAND.md) for the full guide.

![Brand board](docs/brand/brand-board.png)

- **Liquid Glass, honestly approximated:** layered opaque gradients, 1 px lit edges,
  top sheen, squircle radii (`tt_glass_panel`, `tt_rrect`, `tt_vgrad` in `src/raster.c`).
  Opacity is a safety requirement here: the checker compares the read-back against
  this exact render, so glass must be deterministic material, not transparency.
- **One accent:** signal cyan `#38BDF8` (`TT_BR_ACCENT`). Red/amber/green/blue mean
  only what they mean on a real cluster. Verified state is cyan/green; fault is red.
- **Typography:** tracked caps labels, 7-segment speed, muted units — hierarchy by
  colour and spacing with the target’s built-in bitmap font (no font files on QNX).
- **Never colour-alone:** every lamp has an icon *and* a printed name; every state
  has a dot *and* words (`WARNING LIGHTS OK CHECKED …`). Flashing lamps follow
  1.5 Hz / 50 % duty like real indicators.
- **Logo:** eye (verified watching) + lamp pupil (the telltale), in a glass squircle —
  `docs/brand/logo.svg`, `logo-mark.svg`, `favicon.svg`; drawn on-glass by
  `tt_logo_mark()` (`src/raster.c`) in the cluster header.

## Judging map

| Criterion judges look for | Where to verify it in 2 minutes |
|---|---|
| **Deep QNX use** (real APIs, not a web page in a VM) | table above + `target/telltaled.c`, `target/signald.c`; boot image `host/make-image.sh` |
| **Innovation** | read-back verification of composed Screen output is not how clusters are normally assured — frame `state=OK verified=… failed=0` at `/dev/telltale/stats` |
| **Completeness** | boots to cockpit, runs a recorded drive, survives 7 injected faults, host tests for the portable core |
| **Evidence & reproducibility** | raw logs in `docs/evidence/`; [codelab](docs/codelab.md) rebuilds and re-runs everything; `make test` needs no QNX |
| **Impact** | shared-screen cockpits today cannot prove the brake lamp reached the driver; Telltale makes it a measured, logged property |
| **Presentation** | 99 s film recorded from the actual QNX display; this README; brand guide |

## Try it

Full step-by-step: [`docs/codelab.md`](docs/codelab.md) (~30 min). Short version:

```sh
make test                                   # host: 127/127 core checks (ASan+UBSan)
make preview                                # host renders → build/preview/*.png
source ~/qnx800/sdp/qnxsdp-env.sh           # QNX SDP 8.0 (bash!)
make qnx                                    # 8 QNX binaries → build/x86_64/
host/make-image.sh                          # bootable image in ~/qnx-image-telltale/output
host/run-qemu.sh ~/qnx-image-telltale/output
ssh -p 2222 root@localhost
cat /dev/telltale/stats                     # state=OK verified=… failed=0
ttgrab /tmp/screen.ppm                      # what is really on the display
```

### Fault cheatsheet (on the QNX guest)

```sh
faultctl overdraw        # IVI raises an advert over the lamps → never reaches glass
faultctl normal          # stop overdraw
faultctl hang            # IVI busy-loops at prio 10 → lamps keep verifying
faultctl hog 6 50        # CPU hogs at prio 50 (above cluster) for 6 s
faultctl crash ivi       # SIGSEGV → supervisor restarts in ~1 ms
faultctl crash telltaled # the checker itself crashes → restarted, bulb check, verified
faultctl freeze replay   # bus silent → after 500 ms safety lamps light (stale)
faultctl thaw replay     # bus back
faultctl bench 100 battery  # external timing: write → seen on display
faultctl escalate 1000 20   # sandboxed IVI tries to forge signals / raise prio → denied
echo "brake=1 oil=1" > /dev/vehicle        # drive your own warning (replay overwrites ~100 ms)
cat /dev/vehicle                            # every signal + age, as text
cat /dev/telltale/stats                     # frames, latency histogram, per-lamp verdicts
PREFIX=/system/telltale sh /system/telltale/etc/faultmatrix.sh   # the whole matrix, logged
```

Without the window manager (what detection-only looks like):

```sh
slay supervisor; slay telltaled
on -d telltaled -n
faultctl overdraw
cat /dev/telltale/stats   # state=FAULT, 122880 px differ, every hidden lamp named
```

## Repository layout

| Path | What |
|---|---|
| `src/signals.{c,h}` | signal set (15 signals), wire format, ranges, staleness timestamps |
| `src/telltale_logic.{c,h}` | lamp state machine: bulb check, flashing, stale→lit, priority order |
| `src/strip.{c,h}` | warning strip: glass wells, icons, labels, `tt_strip_check()` pixel verdict |
| `src/raster.{c,h}` | software renderer: shapes, gradients, glass panels, bitmap font, brand mark |
| `src/cockpit.{c,h}` | cluster + IVI screens, display layout/z-order geometry |
| `target/telltaled.c` | safety daemon: Screen WM + read-back checker + `/dev/telltale/stats` |
| `target/signald.c` | `/dev/vehicle` resource manager with pulses |
| `target/clusterd.c` / `target/ivi.c` | cluster gauges / untrusted infotainment with fault modes |
| `target/supervisor.c` | process starter/restarter with recovery-time logging |
| `target/replay.c`, `target/faultctl.c`, `target/ttgrab.c` | drive player · fault injector · display capture |
| `target/tt_qnx.h`, `target/scr.h` | QNX helpers: priorities, sandbox abilities, Screen sugar |
| `target/etc/` | `programs.conf`, `drive.txt` (recorded drive), `start.sh`, `faultmatrix.sh`, `demo.sh` |
| `host/` | `make-image.sh` (mkqnximage), `run-qemu.sh`, `make-film.py`, VNC tools |
| `tools/preview.c` | host render of the full cockpit stack (`make preview`) |
| `tests/test_core.c` | 127 host checks over logic, strip check, renderer |
| `docs/brand/` | logo SVGs, favicon, brand board, BRAND.md design tokens |
| `docs/evidence/` | raw QNX logs for every measured claim (see index below) |
| `docs/codelab.md` · `docs/devpost.md` | judge walkthrough · submission text |
| `PLAN.md` | build plan & history, phase by phase |

## Testing

```sh
make test     # tests/test_core.c under -fsanitize=address,undefined → 127/127
make preview  # renders all-lamps / driving / overdraw scenes for eyeballing
make qnx      # cross-builds all 8 QNX binaries (needs SDP env)
```

Coverage: signal parsing/ranges/staleness, lamp logic incl. bulb-check/flash/stale
edges, strip geometry + lit-pixel substance, read-back verdicts (lit/dark/obscured,
banner-covered strip, single-obscured-lamp), renderer primitives.
The checker contract is protected by the tests: *dark must mean visibly dark* — a
covered cell can never pass as “lamp off”.

## Evidence index

| File | Claim it backs |
|---|---|
| `docs/evidence/qnx-spike-readback.txt` | `screen_read_display` feasibility, µs cost |
| `docs/evidence/qnx-signald.txt` | `/dev/vehicle` resmgr + pulses |
| `docs/evidence/qnx-telltaled.txt` | checker vs. cover, with and without window manager |
| `docs/evidence/qnx-security.txt` | sandbox denials (write, priority) |
| `docs/evidence/qnx-window-manager.txt` | WM takeover: `Resource busy`, `window_manager=taken` |
| `docs/evidence/fault-matrix.txt` | original 7-step fault matrix |
| `docs/evidence/fault-matrix-boot-image.txt` | matrix passes from the boot image |
| `docs/evidence/fault-matrix-redesign.txt` | matrix re-run on the redesigned UI (2026-12-14) |
| `docs/evidence/demo-redesign.txt` | demo-storm stats log behind the re-recorded film |

## Roadmap — features worth adding next

Ordered by judge-visible value first. Effort: S ≈ hours, M ≈ a day, L ≈ multi-day.

| # | Feature | Why it matters | Effort |
|---|---|---|---|
| 1 | **Record the film from the boot image in one command** (`host/make-film.py` already does captions from live stats) | submission polish; numbers in captions always match the run | S |
| 2 | **Hazard auto-flash + double-flash on stale** in lamp logic | shows the logic layer is a real cluster computer, not a demo | S |
| 3 | **Night/day cluster themes + dimming curve** (brand tokens already centralised in `raster.h`) | proves the design system; one-line token swap | S |
| 4 | **Real CAN input** (SocketCAN/`canlib` where the SDP provides it, else a virtual CAN) replacing the CSV replay | closes the “recorded drive” gap; same `/dev/vehicle` contract | M |
| 5 | **secpol policy at spawn** to close the post-`posix_spawn` priority window | removes the one stated sandbox residual | M |
| 6 | **APS/`slm` CPU partition for IVI** on SDPs that ship them | the “right” QNX answer to a hog; prio caps stay as belt-and-braces | M |
| 7 | **ASIL-style decomposition write-up + watchdog heartbeat** (`supervisor` already measures restarts; add a hardware-independent heartbeat line to stats) | speaks the functional-safety audience’s language | S |
| 8 | **Multi-display topology** (cluster + centre stack as separate Screen displays) | real cockpits are multi-screen; WM policy generalises | L |
| 9 | **Driver-attention input stub** (camera-ready signal slot: “eyes off road > 2 s” → amber master warning) | forward-looking ADAS hook into the same verified strip | M |
| 10 | **OTA-style signed image refresh** + version line on the cluster header | production story: how a fixed cockpit gets patched | L |
| 11 | **AR HUD replica of the strip** (same render, second Screen window) | same verified pixels, second surface — free once #8 lands | M |
| 12 | **Public evidence dashboard** (static page regenerated from `docs/evidence/`) | transparency judges can skim in 30 seconds | S |

## Limits, stated plainly

- **Platform:** QEMU with Screen’s software renderer on a virtual display — not a car,
  not a GPU. Read-back checks Screen’s composed output, not the physical panel.
- **Not in this SDP:** HAM, `slm`, APS and CAN drivers are absent, so none is used.
  Vehicle data is a recorded drive written into `/dev/vehicle`; supervision is an
  explicit supervisor; isolation is fixed priorities.
- **Sandbox:** no secpol tools in this image — permissions + `procmgr_ability()` are
  used, and the priority cap lands just after `posix_spawn()` (short window, roadmap #5).
- **Load:** the hog spins 1 of 2 vCPUs. Spinning both froze the guest (sshd included),
  so that case was not measured. Composition runs in the Screen server at Screen’s
  priority, so hog latency shows up there first — it is still verified, never lost.
- **Window manager:** one WM at a time. In the ~1 ms restart gap an app could take
  the role; it can hide the lamps but **not silently** — `telltaled` falls back to
  checking-only and reports FAULT on the first frame.
- **VNC:** QNX’s VNC server shows these windows black on this setup. All pictures and
  the film come from `ttgrab` (`screen_read_display()`) — the same call the checker uses.
- **Evidence vs. redesign:** the original evidence predates the Liquid-Glass
  redesign; the redesign re-ran the full fault matrix on QNX
  (`fault-matrix-redesign.txt`) and re-recorded the demo film
  (`demo-redesign.txt`) with identical verdicts. Renderer-only change; logic and
  checker untouched, 127/127 host checks still pass.

## FAQ

**Why not just put the lamps in their own process at high priority?**
Priority doesn’t stop a window from being *drawn over* yours. Telltale owns z-order
as window manager **and** verifies pixels — prevention plus proof.

**Why read back the display instead of trusting the draw calls?**
Because the failure being defended is “drawn correctly, displayed wrong.” The
composed framebuffer is the ground truth the driver sees.

**Why is `ivi` in the same image at all?**
To attack the real thing: an untrusted, sandboxed, lower-priority tenant sharing
the glass — crashed, hung, hogging and covering, on camera.

## History & licence

Build plan and phase history: [PLAN.md](PLAN.md). Walkthrough: [docs/codelab.md](docs/codelab.md).
Licence: **Apache-2.0** (see [LICENSE](LICENSE)).
