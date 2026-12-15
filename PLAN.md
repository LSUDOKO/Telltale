# Telltale build plan

**Goal:** a car cockpit on QNX 8.0 whose safety warning lights ("telltales": brake, ABS, airbag, oil, seatbelt and others) stay on screen and correct, even when the infotainment crashes, the CPU is saturated, or the instrument cluster hangs. Telltale checks the pixels that are actually on the display, measures signal-to-pixel time on QNX, and logs every number.

**Category:** Automotive & Mobility, QNX Global Hackathon.

**Rule:** every phase lands as one pull request: a branch on the LSUDOKO fork, opened against `ZINKUNO/Telltale`, and merged by ZINKUNO. A phase is done only when its check passes, and a QNX check counts only once its log is in `docs/evidence/`.

**Legend:** `[x]` done and checked · `[~]` code written, waiting for a QNX run · `[ ]` not started.

## Architecture

```
 replay / faultctl ──write──▶ /dev/vehicle (signald, resource manager)
                                   │ pulse on change (MsgDeliverEvent)
           ┌───────────────────────┼─────────────────────────┐
           ▼                       ▼                         ▼
  telltaled (prio 60, FIFO)  clusterd (prio 30)       ivi (prio 10, untrusted)
  top Screen layer           middle layer: gauges     bottom layer: media/map
  draws + reads back pixels  speed, rpm, gear         can crash, hang, hog CPU
  /dev/telltale/stats
           ▲
  supervisor (prio 50): starts the three, restarts any that die, logs recovery time
```

## Phase 0: setup
- [x] 0.1 Repo, Apache-2.0 licence, this plan, README stub.
- [x] 0.2 Host CI: GitHub Actions runs `make test` and `make preview`.

## Phase 1: test the QNX features the pitch depends on, early (results in `docs/evidence/`)
- [x] 1.1 Screen readback: `screen_read_display()` from a display-manager context reads the composed display back on the `screen-sw` virtual display. 200/200 frames matched; mean 44 µs, worst 104 µs per 240×120 read. Log: `docs/evidence/qnx-spike-readback.txt`.
- [x] 1.2 Restarts: neither HAM nor `slm` is in the QEMU image, so Telltale uses its own `supervisor` (Phase 6).
- [x] 1.3 CPU isolation: fixed SCHED_FIFO priorities (no APS in this SDP); tested under a CPU hog in the fault matrix.
- [x] 1.4 secpol tools on the guest: not present (only `libsecpol.so`), so Phase 7 uses permissions and `procmgr_ability`.

## Phase 2: portable core (host-tested C, no QNX needed)
- [x] 2.1 `src/signals.c`: vehicle signal set, frame encode and decode, range checks, staleness.
- [x] 2.2 `src/telltale_logic.c`: warning-light state machine. Start-up bulb check, flashing at a fixed rate (turn signals, seatbelt), stale signal turns into a warning, fixed priority order.
- [x] 2.3 `src/raster.c`: software renderer. Icons as vector shapes and a 7-segment digit font, drawn into an RGBA buffer.
- [x] 2.4 `src/strip.c` `tt_strip_check()`: per lamp, counts pixels in the lamp's own colour in its cell (seen lit, seen dark, or obscured), and counts pixels that differ from the expected image.
- [x] 2.5 Unit tests for all four modules, run by `make test`.

## Phase 3: signal server `/dev/vehicle` (QNX resource manager)
- [x] 3.1 `resmgr_attach`, `write()` of signal frames, `read()` of the full state as text (`cat /dev/vehicle`).
- [x] 3.2 Subscribers register an event with `devctl`, and get a pulse on every change (`MsgDeliverEvent`).
- [x] 3.3 Every change stamped with `CLOCK_MONOTONIC` on arrival, for end-to-end timing.

## Phase 4: `telltaled`, the safety warning lights
- [x] 4.1 Own Screen context, top z-order window over the strip at the top of the display.
- [x] 4.2 Redraw on pulse; post; read back the pixels; compare against the model.
- [x] 4.3 Mismatch: redraw and count. Changed on QNX: telltaled is the Screen window manager, so it sets every window's z-order and position and other programs cannot cover the lights at all. With `-n` it is only a display manager and reports covers it cannot remove.
- [x] 4.4 `/dev/telltale/stats`: frames, verified frames, mismatches, and a latency histogram from signal arrival to verified pixel.
- [x] 4.5 SCHED_FIFO priority 60, memory locked (`mlockall`).

## Phase 5: `clusterd` and `ivi`
- [x] 5.1 Cluster: speed with 7-segment digits, rpm bar, gear; middle layer.
- [x] 5.2 Infotainment: media and map placeholder, bottom layer. Fault modes: `crash`, `hang`, `hog` (busy loop), `overdraw` (tries to cover the warning lights).

## Phase 6: supervisor and fault injection
- [x] 6.1 `supervisor`: start the processes, `waitpid`, restart on death, log recovery time.
- [x] 6.2 `faultctl`: inject each fault by name; `replay`: play a recorded drive CSV into `/dev/vehicle` in real time.
- [x] 6.3 Fault matrix on QNX: each fault × measured warning-light latency and recovery time, in `docs/evidence/fault-matrix.txt`.

## Phase 7: security policy
- [x] 7.1 Infotainment runs as uid 1000 with priority capped at 20 (`procmgr_ability`); `/dev/vehicle` is 0660 root:vehicle.
- [x] 7.2 Denials shown on QNX: `docs/evidence/qnx-security.txt`.

## Phase 8: submission
- [x] 8.1 README: judging map, and evidence of QNX use (files and functions).
- [x] 8.1b Boot image (`host/make-image.sh`): the cockpit starts at boot; fault matrix re-run on it.
- [x] 8.2 Codelab (`docs/codelab.md`).
- [x] 8.3 Demo film (99 s), recorded from the QNX display with `ttgrab - 10` (VNC shows our windows black): `docs/film/telltale-demo.mp4`, built by `host/make-film.py`.
- [x] 8.5 Window-manager takeover tested on QNX (`docs/evidence/qnx-window-manager.txt`); telltaled falls back to checking only.
- [x] 8.4 Devpost text (`docs/devpost.md`). Submitting it on Devpost is left to the owner.

## Phase 9: brand and UI redesign (submission polish)
- [x] 9.1 Brand system: logo mark (eye + lamp pupil), wordmark, favicon, palette tokens, `docs/brand/BRAND.md`, brand board (`docs/brand/brand-board.png`).
- [x] 9.2 Liquid-Glass renderer: gradient canvas, glass panels/wells, lit lamp rings, printed lamp labels, stale dot, cluster header + verification pill, glass IVI cards (`src/raster.c`, `src/strip.c`, `src/cockpit.c`). Logic and checker untouched; `make test` still 127/127.
- [x] 9.3 Re-verified on QNX 8.0: image rebuilt, full fault matrix re-run (`docs/evidence/fault-matrix-redesign.txt`), demo film re-recorded from the real display (`docs/evidence/demo-redesign.txt`).
- [x] 9.4 README rewritten: architecture + sequence diagrams, QNX API map, security model, screen-by-screen guide, judging map, roadmap.

## Phase 10: professional brand and cockpit (lamp-and-check identity)
- [x] 10.1 Brand: lamp-ring-plus-tick mark, Inter wordmark, favicon, dark/light lockups, `tokens.json`, vendored OFL fonts, new board (`tools/mkboard.py`), `docs/brand/BRAND.md`.
- [x] 10.2 Renderer: anti-aliased coverage rasterizer, blur glows, Inter and JetBrains Mono baked into `src/assets.h` with the ISO 2575 icons (`tools/mkassets.py`).
- [x] 10.3 Cockpit: icon telltale strip (cached expected image for the check), cluster with RPM and range dials, verified pill, map and media cards. `make test` 127/127, `make qnx` 0 warnings.
- [x] 10.4 Re-verified on QNX 8.0: fault matrix (`docs/evidence/fault-matrix-pro.txt`), window-manager checks (`docs/evidence/qnx-window-manager-pro.txt`), screenshots and clips in `docs/img/pro/` (`docs/evidence/screenshots-pro.txt`), demo film re-recorded (`docs/evidence/demo-pro.txt`).

## Tools
- QNX SDP 8.0 at `~/qnx800/sdp`, used inside the `qnx` distrobox.
- Image: `host/make-image.sh`; boot: `host/run-qemu.sh`; display: VNC at localhost:5900.
