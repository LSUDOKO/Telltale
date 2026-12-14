# Devpost submission text

**Name:** Telltale
**Tagline:** Warning lights that survive the infotainment: QNX 8.0 checks the real pixels.
**Artwork:** ![Telltale logo](brand/logo.svg) · brand board: `docs/brand/brand-board.png`; the cockpit UI was redesigned (Liquid-Glass panels, labelled lamp wells, verification pill) and the full fault matrix plus demo film were re-recorded on QNX afterwards — see `docs/evidence/fault-matrix-redesign.txt`.
**Track:** Automotive & Mobility
**Repo:** https://github.com/ZINKUNO/Telltale
**Video:** docs/film/telltale-demo.mp4 (upload to YouTube and paste the link here)

## Inspiration

Cockpits now share one screen, and often one computer, between safety warning lights and an infotainment system with millions of lines of code. When the infotainment crashes, hangs or draws over the warning lamps, does the brake warning still reach the driver? Most systems cannot say, because nothing checks what is actually on the glass.

## What it does

Telltale is a QNX 8.0 cockpit:
- a vehicle-signal server;
- an instrument cluster;
- an untrusted infotainment;
- `telltaled`, the safety warning lights.

Every frame, and within about 2 ms of a signal change on average, `telltaled` reads the composed display back from QNX Screen and compares each warning lamp with what the vehicle signals command. It is also Screen's window manager, so the infotainment cannot cover the lamps. And it reports how long each lamp took to appear.

We attacked it on QNX, and kept the numbers:

| Attack | Result |
|---|---|
| The infotainment raises an advert over the lamps | 58/58 frames verified; the advert never reaches the screen |
| The same advert with the window manager off | caught by the readback: 122,880 pixels differ, every hidden lamp named |
| The infotainment hangs, or a CPU hog runs above the cluster (on 1 of 2 vCPUs) | every frame verified, p99 15–35 ms from signal write to seen |
| The infotainment tries to become Screen's window manager | `Resource busy`; if it wins the ~1 ms restart gap, the checker reports FAULT on the first frame |
| The infotainment, cluster or checker crashes | restarted in 0.5–1.4 ms |
| The vehicle bus goes silent | brake, ABS, airbag and oil light up after 500 ms |
| The infotainment tries to forge `brake=0` or raise its priority | `Permission denied`, `Operation not permitted` |

## How we built it

Everything is C on QNX SDP 8.0, tested in QEMU from an image that boots straight into the cockpit. The QNX features behind each claim:
- `screen_read_display()`, for the readback;
- `SCREEN_WINDOW_MANAGER_CONTEXT`, with z-order and position control;
- `resmgr_attach()` and `MsgDeliverEvent()`, for `/dev/vehicle`;
- pulses with `MsgRegisterEvent()`, plus `TimerTimeout()`, so the checker wakes on change and still re-checks periodically;
- `SCHED_FIFO` and `mlockall()`;
- `posix_spawn()` and `waitpid()`, for restarts;
- `posix_spawnattr_setcred()` and `procmgr_ability()`, to sandbox the infotainment.

The README maps every claim to its file and function. The portable core (lamp logic, strip check, renderer) has 127 host tests under ASan and UBSan.

## Challenges

- A display-manager Screen context can read pixels, but cannot see other apps' windows. Ownership of the layout needed the window-manager context, and with it, positioning every window ourselves.
- QNX's VNC server shows our windows as black, so we wrote `ttgrab` to record the film from Screen itself.
- A CPU hog on every vCPU froze the whole guest (sshd included). The fault matrix now leaves one CPU free, and the evidence says so.

## What we learned

- Detection alone is not enough: without the window manager, a cover kept the lamps hidden for 9 s until it went away.
- Owning the layout, plus checking the pixels, is what keeps the lamps on the glass.

## What's next

- Real display hardware, so the check reads the panel's composition.
- APS or `slm` partitions for the infotainment.
- A secpol policy, to close the short window between spawn and the priority cap.
