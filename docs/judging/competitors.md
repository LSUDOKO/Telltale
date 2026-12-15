# Automotive & Mobility track: where Telltale stands

A scan of public Devpost entries in the QNX Global Hackathon (Automotive &
Mobility track, plus two close neighbours), made on 2026-12-15 from each
project's Devpost page and repository. Scores are our own estimates against
the four equally weighted judging criteria, 1 to 5. They are a planning aid,
not a verdict on anyone's work: every project below did real engineering on
QNX, and several are excellent.

## Scores

| Project | Repo | Tech | Design | Impact | Innovation | Total | What stands out |
|---|---|---|---|---|---|---|---|
| Amber | luvudeshi/amber-qnx | 5 | 5 | 5 | 5 | 20 | Polished end-to-end story, strong evidence |
| Lifeline | nirvikpatel/lifeline-qnx | 5 | 5 | 5 | 5 | 20 | Clear safety outcome, measured results |
| CoDriver RT | codewarriorGeek/codriver-rt | 5 | 5 | 5 | 5 | 20 | Real-time AI on QNX with numbers |
| Telltale (another entry with the same name) | edycutjong/telltale | 5 | 4 | 5 | 4 | 18 | Read-back of speed digits and lamps, safe-layer takeover, secpol and slm, real CAN replay, 200 injected faults with 0 missed |
| Rearview Guard | Yeahoon-Kim/rearview-guard | 5 | 4 | 5 | 4 | 18 | Camera-path integrity with attack campaign counts |
| Pull Over | StephenSook/pull-over | 4 | 5 | 5 | 5 | 19 | Strong human story and demo |
| SDV QNX Demonstrator | jmrnunes/sdv_qnx_demonstrator | 5 | 4 | 4 | 5 | 18 | Broad SDV architecture |
| Tether | error-20/tether | 4 | 4 | 5 | 5 | 18 | Novel idea, clear impact |
| QNX Zonal Gateway | Abbosbek00107 | 4 | 5 | 4 | 5 | 18 | Zonal architecture, good visuals |
| Crumple Zone | chinesepowered/hack-qnx-crumplezone | 5 | 4 | 4 | 4 | 17 | Deep QNX mechanisms, ablations |
| canxl | srgian/canxl | 5 | 4 | 4 | 4 | 17 | Low-level bus work |
| SAFE-CUT | Srinivasan-001/safe-cut | 4 | 3 | 4 | 5 | 16 | Original concept |
| RearGuard | its-janghoon/rearguard | 4 | 4 | 5 | 3 | 16 | Practical safety feature |
| AegisQNX (Dev Tooling track) | pauljones0/aegis-qnx | 4 | 4 | 3 | 4 | 15 | Tooling for QNX safety work |
| Break My Cockpit | aryanmashalkar/crashproof-cockpit | 3 | 4 | 3 | 3 | 13 | Same problem space, lighter evidence |
| Failsafe Digital Cockpit | (Devpost) | 3 | 4 | 3 | 3 | 13 | Same problem space |
| Foresight Q8 | jahedul-haque/ForeSight-q8 | 3 | 3 | 3 | 3 | 12 | |
| AegisSDV | Shijas786/aegis-sdv | 3 | 3 | 2 | 2 | 10 | |
| GhosTech | (Devpost) | 1 | 2 | 2 | 2 | 7 | |

Other automotive entries seen but not scored in depth: BrakeBox,
QNX-BrakeLink, CANary, Attention Gate, Wrong Hands, Orange Lockout, Hold to
Park, BrakeLab.

## Telltale, before and after today's work

| | Tech | Design | Impact | Innovation | Total | Estimated place |
|---|---|---|---|---|---|---|
| Telltale at the start of 2026-12-15 | 4 | 4 | 4 | 4 | 16 | about 12th to 14th of 19 |
| Telltale after this branch | 5 | 4 | 5 | 5 | 19 | about 4th to 6th of 19 |

What moved the scores:

- **Tech 4 → 5.** An AI agent attacked the real system through an MCP server
  and found two sandbox escapes and a starvation path; all three are fixed
  and re-tested on QNX 8.0, with before and after output
  ([qnx-redteam.txt](../evidence/qnx-redteam.txt)). The checker now reports a
  stale verdict as `STALLED` instead of `OK`.
- **Impact 4 → 5.** [The safety case](../safety-case.md) ties the problem to UN
  R121, ISO 2575 and FMVSS 101, cites NHTSA recalls where clusters failed to
  show required telltales, and maps every hazard to a mechanism and a
  measured result.
- **Innovation 4 → 5.** AI used as an adversary of a safety system, with its
  findings turned into fixes, is rare in this field of entries; most AI use
  in the track is driver assistance.
- **Design stays 4 here.** The visual redesign happens on another branch;
  this estimate does not count it.

## Gaps the strongest entries still cover better

- **Attack campaigns with counts.** Several leaders report N/N attempts
  blocked. Telltale has one AI run of 21 calls and a fault matrix; a larger,
  repeated campaign would make the claim statistical.
- **secpol and slm.** The other Telltale entry and some leaders run under a
  compiled security policy. Telltale's limits come from `procmgr_ability`
  and file modes; secpol ships in the SDP but is not used in this image.
- **Real vehicle data.** The other Telltale entry replays real CAN logs;
  Telltale replays a scripted drive.
- **Hardware.** A few entries run on boards. Telltale runs in QEMU only.

## How the two Telltale entries differ

Both read the composed display back to check warning lights; they differ in
what they do about a bad frame.

- This Telltale **prevents** the cover: `telltaled` owns Screen's
  window-manager role, so the infotainment's window is kept below the lamps
  and its z-order requests are never applied. The read-back then confirms it.
  The other entry detects a bad frame and switches to a safe layer.
- This Telltale verifies that a commanded-dark lamp is **visibly dark**: an
  obscured lamp never passes as "off".
- The untrusted infotainment runs sandboxed (uid 1000, no groups, locked and
  inherited priority cap), and each denial is measured on target.
- It reports how old its verdict is (`check_age_ms`, `STALLED`).
