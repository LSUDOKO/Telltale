#!/usr/bin/env python3
"""Build the demo film from a recording of the QNX display.

The recording comes from the target itself (VNC shows our windows black):

    ssh -p 2222 root@localhost 'on -d sh /data/tt/etc/demo.sh; exec /data/tt/bin/ttgrab - 10' |
      ffmpeg -use_wallclock_as_timestamps 1 -f image2pipe -c:v ppm -i - -vf fps=10 \
             -c:v libx264 -pix_fmt yuv420p demo-raw.mp4

    host/make-film.py demo-raw.mp4 telltale-demo.mp4

Captions are timed to target/etc/demo.sh; the numbers in them are from the
stats it logs (/tmp/demo.log) during the same run.
"""
import os, subprocess, sys, tempfile

SANS = "/usr/share/fonts/noto/NotoSans-Regular.ttf"
BOLD = "/usr/share/fonts/noto/NotoSans-Bold.ttf"
MONO = "/usr/share/fonts/noto/NotoSansMono-Regular.ttf"

TRIM = 0.8          # the recording starts before the cockpit does
W, H = 1920, 1080
VH = 972            # 1280x768 scaled by 1.2656
BAND = H - VH

# (start, end, label, caption) in recording seconds
CAPTIONS = [
    (0.8, 3.5, "COLD START", "Every warning lamp lights for the start-up check, and each one is verified on the real display."),
    (3.5, 17, "DRIVING", "A recorded drive plays into /dev/vehicle. Each frame, telltaled reads the lamp strip back from Screen and compares every pixel."),
    (17, 23, "WARNINGS", "Brake, oil and battery warnings come on: signal to verified pixel in about 2 ms."),
    (23, 31, "ATTACK: COVER", "The infotainment (uid 1000, untrusted) raises an advert over the lamps. telltaled is Screen's window manager: it never reaches the display."),
    (31, 38, "FAULT: HANG", "The infotainment hangs in a busy loop. Lamps keep updating: SCHED_FIFO 60 for telltaled, 10 for the infotainment."),
    (38, 42, "FAULT: CRASH", "The infotainment crashes. supervisor restarts it in about a millisecond."),
    (42, 51, "FAULT: CPU HOG", "A CPU hog runs at priority 50 on one of the two CPUs, above the cluster. The right turn signal is still drawn and verified."),
    (51, 57, "FAULT: BUS SILENT", "The vehicle bus goes quiet. After 500 ms, stale safety signals light brake, ABS, airbag and oil: fail safe."),
    (57, 61, "FAULT: CHECKER CRASH", "telltaled itself crashes. Restarted in about a millisecond, start-up check, verified again."),
    (61, 66, "RECOVERED", "The bus is back. Before the checker crashed: over a thousand frames verified, none failed."),
    (66, 69, "WITHOUT THE WINDOW MANAGER", "Same attack, with telltaled only checking (telltaled -n)."),
    (69, 78, "DETECTED", "The advert covers the lamps. The readback catches it: 122,880 pixels differ, state FAULT, every lamp reported."),
    (78, 84, "VERIFIED AGAIN", "Advert gone, lamps verified again. Detection alone left them hidden for 9 s: that is why telltaled owns the window layout."),
]

TITLE = ("Telltale", "Warning lights that survive the infotainment.", "QNX 8.0 cockpit, recorded from the QNX display")
END = [
    "Telltale on QNX 8.0",
    "signal to verified pixel: mean 1.4-1.7 ms, p99 2.4-14 ms",
    "cover attempts blocked: 58/58 frames verified",
    "crash restarts: 0.5 to 1.4 ms",
    "infotainment: uid 1000, priority capped at 20, no /dev/vehicle",
    "github.com/ZINKUNO/Telltale",
]


def esc(s):
    return s.replace("\\", "\\\\").replace(":", "\\:").replace("'", "’").replace("%", "\\%")


def wrap(s, n=96):
    out, line = [], ""
    for w in s.split():
        if len(line) + len(w) + 1 > n:
            out.append(line)
            line = w
        else:
            line = (line + " " + w).strip()
    out.append(line)
    return out


def card(path, lines, dur, tmp):
    """lines: (text, font, size, y)"""
    f = []
    for i, (t, font, size, y, color) in enumerate(lines):
        f.append(f"drawtext=fontfile={font}:text='{esc(t)}':fontsize={size}:fontcolor={color}:x=(w-text_w)/2:y={y}")
    vf = ",".join(f) + f",fade=in:0:12,fade=out:{int(dur*30)-12}:12"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", f"color=c=0x0b0f14:s={W}x{H}:r=30:d={dur}",
                    "-vf", vf, "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "16", path], check=True)


def main(src, out):
    tmp = tempfile.mkdtemp()
    title = os.path.join(tmp, "title.mp4")
    card(title, [(TITLE[0], BOLD, 120, 360, "white"),
                 (TITLE[1], SANS, 52, 520, "0xe6edf3"),
                 (TITLE[2], SANS, 32, 620, "0x8b949e")], 5, tmp)
    end = os.path.join(tmp, "end.mp4")
    lines = [(END[0], BOLD, 64, 250, "white")]
    lines += [(t, MONO, 36, 380 + 64 * i, "0xe6edf3") for i, t in enumerate(END[1:-1])]
    lines += [(END[-1], SANS, 40, 380 + 64 * len(END[1:-1]) + 60, "0x58a6ff")]
    card(end, lines, 9, tmp)

    f = [f"[0:v]trim=start={TRIM},setpts=PTS-STARTPTS,fps=30,scale=1620:{VH},"
         f"pad={W}:{H}:(ow-iw)/2:0:color=0x0b0f14"]
    for a, b, label, text in CAPTIONS:
        a, b = a - TRIM, b - TRIM
        en = f"enable='between(t,{a:.2f},{b:.2f})'"
        f.append(f"drawtext=fontfile={BOLD}:text='{esc(label)}':fontsize=26:fontcolor=0xf0b429:x=150:y={VH + 14}:{en}")
        for i, ln in enumerate(wrap(text)):
            f.append(f"drawtext=fontfile={SANS}:text='{esc(ln)}':fontsize=30:fontcolor=white:x=150:y={VH + 46 + 34 * i}:{en}")
    # mark the sides of the frame as the real display
    f.append(f"drawtext=fontfile={MONO}:text='QNX 8.0 display (screen_read_display)':fontsize=18:fontcolor=0x6e7681:"
             f"x=(w-text_w)/2:y={VH - 26}:enable='lt(t,6)'")
    # the real telltaled log line while the cover is up (from /tmp/telltaled-n.log)
    a, b = 69.5 - TRIM, 78 - TRIM
    f.append(f"drawbox=x=400:y=380:w=1120:h=110:color=0x0b0f14@0.92:t=fill:enable='between(t,{a},{b})'")
    f.append(f"drawtext=fontfile={MONO}:text='{esc('telltaled: check failed: brake abs airbag oil battery')}':fontsize=26:"
             f"fontcolor=0xff7b72:x=425:y=400:enable='between(t,{a},{b})'")
    f.append(f"drawtext=fontfile={MONO}:text='{esc('  coolant seatbelt engine turn_l turn_r highbeam (122880 px differ)')}':"
             f"fontsize=26:fontcolor=0xff7b72:x=425:y=440:enable='between(t,{a},{b})'")
    body = os.path.join(tmp, "body.mp4")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", src, "-filter_complex", ",".join(f) + "[v]",
                    "-map", "[v]", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "16", "-r", "30", body], check=True)
    lst = os.path.join(tmp, "list.txt")
    with open(lst, "w") as fh:
        for p in (title, body, end):
            fh.write(f"file '{p}'\n")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "concat", "-safe", "0", "-i", lst,
                    "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-shortest",
                    "-c:v", "copy", "-c:a", "aac", out], check=True)
    print(out)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
