# Telltale submission film: notes

`telltale-final.mp4`: 2:46 (166.2 s), 1920x1080, 30 fps, H.264 + AAC, measured -16.2 LUFS integrated
(ebur128). Stills of every shot: `stills/shot00.png` ... `stills/shot26.png`, `stills/contact-sheet.jpg`.
Narration in the owner's own voice (cloned with Chatterbox from `~/.local/share/myvoice/me.wav`);
no face. Script: `script.md`. Captions are burned in (Inter SemiBold, bottom).

## Style: anidoodle "blueprint" (cyanotype)

Every drawn part of the film uses one anidoodle style, **blueprint**: white technical-drawing line
on a cyanotype ground, drawn stroke by stroke, with a title block and sheet number on every sheet.

Why this one:

- **It explains machines.** Telltale is a mechanism: five processes, a resource manager, a pulse,
  a read-back, a window manager, priorities. A technical drawing that builds itself one stroke at
  a time is how an engineer explains a mechanism, and it lets each QNX step arrive exactly when the
  narration names it (every cue comes from the narration timings in `tt-timing.json`).
- **Drawn and real can never be confused.** The real footage is the product's dark cockpit and a
  dark terminal. A blue sheet with white line looks nothing like it, so a viewer always knows
  which shots are illustration and which are QNX running.
- **One token carries the story.** The only colour on the sheets besides white is the checker's
  red pencil: it lights the brake lamp in the first shot, marks what can vanish, crosses out
  what the sandbox forbids, and ticks every verified lamp and every row of the test sheet.
- It reads as automotive engineering paperwork, which suits a safety argument (UN R121,
  ISO 26262) better than a cartoon style would.

The drawn films are `doodle/src/canvas-core/tt.ts` (films `ttProblem`, `ttExplain`, `ttNumbers`),
rendered with anidoodle's own `tools/render.mjs`. anidoodle's sound pack was **not** downloaded
(`soundfetch.mjs get` was not run); the score and effects are synthesised locally.

## What is real and what is drawn

| Part | Real or drawn | Source |
|---|---|---|
| Hook, problem, UN R121 / ISO 26262 | drawn | blueprint sheets 1-3 |
| Title, licence, close | cards (the close also shows the live site, telltale-qnx.adoranto737.workers.dev) | `cards.py`, brand files from the Telltale repo snapshot |
| Boot | **real** | the serial console of this exact image booting in QEMU, replayed at its own timestamps (`qnx/boot-image-ui.log`); beside it the QNX Screen display read back on the guest. For the first seconds the right panel reads "waiting for QNX Screen ...": that placeholder is drawn by `assemble.py`, not output from the guest. After "Startup complete" it shows the cockpit from the steps take on the same image, not frames of this boot. |
| How QNX does it | drawn, with **real** inserts | the inserts are the real terminal and display: `pidin` with real priorities, `ls -l /dev/vehicle`, the safety lamps commanded, `/dev/telltale/stats` |
| Attack it | **real** | one continuous take on QNX 8.0, cut on its commands |
| Window manager off | **real** | one take: `telltaled -n`, `faultctl overdraw`, `state=FAULT` |
| Test sheet | drawn | every figure quoted exactly from `docs/evidence/`: soak (`qnx-soak.txt`), AI red team run 2 (`qnx-redteam.txt`), and the fault and window-manager rows from `fault-matrix-pro.txt` and `qnx-window-manager-pro.txt`, the runs on the same build as the footage (file named in `tt.ts` next to each row) |
| Licence | **real** screenshot | `~/Desktop/tactile-qnx/docs/img/screens/qnx-licence.png`, already blurred (serial, user, manager). Nothing from any `private/` folder was used. |

How the real shots were made:

- The guest is this film's own QEMU (QNX 8.0, x86_64, 2 vCPUs, KVM), ssh on `localhost:2261`,
  VNC on `:5961`, booted from an image built here with QNX SDP 8.0 from a snapshot of the Telltale
  source (`src-ui/SNAPSHOT.txt` names the commit: 129a266, the new UI rebased onto main d161129, so
  the footage shows the new cockpit and the fixed sandbox: IVI priority cap 10, supervisor dropping
  privileges). Merged main (4eeef42) differs from that snapshot in the product only by one line, the
  "LAMP CHECK STALLED" pill label, a state that never occurs in these takes; the rest is the website.
- The terminal is a real ssh session driven by `capture/director.py` (it types the commands; the
  output is QNX's) and drawn from the asciicast by `capture/render_cast.py`.
- The display is QNX Screen's composed display, read on the guest with `screen_read_display` by a
  small streamer (`capture/ttcap`) and recorded on the host clock, so terminal and display are in
  sync (both carry the host time of their first frame).
- The vehicle bus in the fault take is a shell loop on the guest that writes the full signal state
  to `/dev/vehicle` every 100 ms (the replay is frozen so the lamps hold still); it runs at priority
  55, as a real bus would not be starved by a guest hog. `slay vehiclebus` stops it: that is the
  "bus goes silent" fault.
- Edits: the attack take is cut on its commands. Waits between a command and its output are
  removed (jump cuts); nothing shown is sped up, reordered or retouched.
- The supervisor restart in the attack take printed 2112 us; the test sheet quotes the evidence run
  instead (1457, 15461, 1952 us for infotainment, cluster, checker, all under the same host load).
- The host was heavily loaded by other agents' builds and QEMU guests while recording, so the
  live latency pill on the cockpit (P99) is higher than on a quiet machine. The narration quotes
  only verdicts and counts from the evidence files, not the live pill.

## Narration

25 lines, `audio/vo.txt` (spoken form: numbers as words, "Q N X", "Q emu") and `captions.txt`
(written form). `audio/vo.py` generates each line with Chatterbox (CPU, fixed seed 7,
exaggeration 0.45, cfg 0.5), caps the speech tokens so a line cannot run away, and retries with
another seed if it does. Every line was transcribed back with `whisper-ctranslate2` and compared
with the script. Lines are trimmed of silence and paced with `atempo` 1.15 (`VO_TEMPO` in `assemble.py`; the brief allowed up to
1.3). Takes whisper heard wrong were regenerated with another seed (`SEED_<line>`); "brake" is
spelled "break" in `vo.txt` (same sound) because the voice clone kept saying "brick". `audio/check_vo.sh`
re-runs the check. All voice checks were done by whisper only; no human has listened yet. Known
residuals from whisper: line 02 heard "Is the car's", 08 "Qemium" for "Q emu", 24 "developed in platform".

## Sound

`audio/make_audio.py` (adapted from the Tactile film's synth, re-harmonised in D minor) writes a
music bed and a few effects (whoosh on each section change, ticks on fault commands, a chime on the
brake lamp and at the close) from `audio/plan.json`, which `assemble.py` writes from the cut. The
music ducks under the voice; the mix is normalised with two-pass loudnorm to -16 LUFS, true peak
-1.5 dBTP.

## Rebuild

```
./rebuild.sh                                        # everything, skipping finished steps
UI=~/Desktop/telltale-wt-ui-brand-pro ./rebuild.sh  # take a new source snapshot first, rebuild
                                                    # the image, re-record every take
```

Display capture: QNX's VNC shows Screen windows black, so the display is read on the guest with
`screen_read_display` (`capture/ttcap`), never from VNC.

Pieces: `qnx/boot.sh` (guest), `capture.sh` (all real takes), `audio/vo.py` (narration),
`python3 assemble.py --timing` then `node tools/render.mjs <film>` in `doodle/` (drawn films),
`cards.py` (cards), `python3 assemble.py` (cut, captions, score, mix, final file).
Stop the guest afterwards: `kill $(cat qnx/qemu.pid)`.
