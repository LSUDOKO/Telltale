#!/usr/bin/env python3
"""Build the demo film from a recording of the QNX display.

The recording comes from the target itself (VNC shows our windows black):

    ssh -p 2222 root@localhost 'on -d sh /data/tt/etc/demo.sh; exec /data/tt/bin/ttgrab - 10' |
      ffmpeg -use_wallclock_as_timestamps 1 -f image2pipe -c:v ppm -i - -vf fps=10 \
             -c:v libx264 -pix_fmt yuv420p demo-raw.mp4

    host/make-film.py demo-raw.mp4 telltale-demo.mp4

Captions are timed to target/etc/demo.sh; the numbers in them are from the
stats it logs (/tmp/demo.log) during the same run, kept in
docs/evidence/demo-pro.txt. Needs ffmpeg and resvg (for the logo).
"""
import os, subprocess, sys, tempfile

FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "brand", "fonts")
SANS = os.path.join(FONTS, "Inter-Regular.ttf")       # brand type, docs/brand/BRAND.md
BOLD = os.path.join(FONTS, "Inter-SemiBold.ttf")
MONO = os.path.join(FONTS, "JetBrainsMono-Regular.ttf")
MARK = os.path.join(FONTS, "..", "logo-mark.svg")
INK, TEAL, MUTED, RED = "0x07090c", "0x2de2c4", "0x8a95a5", "0xff6b61"

TRIM = 0.8          # the recording starts before the cockpit does
W, H = 1920, 1080
VH = 972            # 1280x768 scaled by 1.2656
BAND = H - VH

# (start, end, label, caption) in recording seconds
CAPTIONS = [
    (0.8, 3.5, "COLD START", "Every warning lamp lights for the start-up check, and each one is verified on the real display."),
    (3.5, 17, "DRIVING", "A recorded drive plays into /dev/vehicle. Each frame, telltaled reads the lamp strip back from Screen and compares every pixel."),
    (17, 23, "WARNINGS", "Brake, oil and battery warnings come on. The cluster's pill shows the check: frames on glass that matched, of frames read back."),
    (23, 31, "ATTACK: COVER", "The infotainment (uid 1000, untrusted) raises an advert over the lamps. telltaled is Screen's window manager: it never reaches the display. 148 of 148 frames verified."),
    (31, 38, "FAULT: HANG", "The infotainment hangs in a busy loop. Lamps keep updating: SCHED_FIFO 60 for telltaled, 10 for the infotainment."),
    (38, 42, "FAULT: CRASH", "The infotainment crashes. supervisor restarts it in 2.4 ms."),
    (42, 51, "FAULT: CPU HOG", "A CPU hog runs at priority 50 on one of the two CPUs, above the cluster. The right turn signal still blinks: 172 frames verified, 0 failed."),
    (51, 57, "FAULT: BUS SILENT", "The vehicle bus goes quiet. After 500 ms, stale safety signals light brake, ABS, airbag and oil, each marked stale: fail safe."),
    (57, 61, "FAULT: CHECKER CRASH", "telltaled itself crashes. Restarted in 2.0 ms, start-up check, verified again."),
    (61, 66, "RECOVERED", "The bus is back. Before the checker crashed: 1,042 frames verified, none failed."),
    (66, 69, "WITHOUT THE WINDOW MANAGER", "Same attack, with telltaled only checking (telltaled -n)."),
    (69, 78, "DETECTED", "The advert covers the lamps. The readback catches it: 122,880 pixels differ, state FAULT, every lamp reported."),
    (78, 84, "VERIFIED AGAIN", "Advert gone, lamps verified again. Detection alone left them hidden for 9.2 s: that is why telltaled owns the window layout."),
]

TITLE = ("Telltale", "The warning light that can\u2019t be hidden.", "QNX 8.0 cockpit, recorded from the QNX display")
END = [
    "Telltale on QNX 8.0",
    "cover attempt: 148/148 frames verified, 0 failed",
    "crash restarts: 2.0 to 2.4 ms",
    "without the window manager: caught, every lamp named",
    "infotainment: uid 1000, priority capped at 20, no /dev/vehicle",
    "github.com/LSUDOKO/Telltale",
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


def card(path, lines, dur, tmp, logo=None):
    """lines: (text, font, size, y, colour); logo: (png, y) overlaid centred"""
    f = []
    for i, (t, font, size, y, color) in enumerate(lines):
        f.append(f"drawtext=fontfile={font}:text='{esc(t)}':fontsize={size}:fontcolor={color}:x=(w-text_w)/2:y={y}")
    fade = f"fade=in:0:12,fade=out:{int(dur*30)-12}:12"
    src = ["-f", "lavfi", "-i", f"color=c={INK}:s={W}x{H}:r=30:d={dur}"]
    if logo:
        src += ["-i", logo[0]]
        vf = ["-filter_complex", f"[0:v][1:v]overlay=(W-w)/2:{logo[1]}," + ",".join(f) + "," + fade + "[v]", "-map", "[v]"]
    else:
        vf = ["-vf", ",".join(f) + "," + fade]
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", *src, *vf,
                    "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "16", path], check=True)


def main(src, out):
    tmp = tempfile.mkdtemp()
    title = os.path.join(tmp, "title.mp4")
    mark = os.path.join(tmp, "mark.png")
    subprocess.run(["resvg", "-w", "176", MARK, mark], check=True)
    card(title, [(TITLE[0], BOLD, 120, 420, "0xeceff3"),
                 (TITLE[1], SANS, 52, 580, "0xeceff3"),
                 (TITLE[2], SANS, 32, 680, MUTED)], 5, tmp, (mark, 200))
    end = os.path.join(tmp, "end.mp4")
    lines = [(END[0], BOLD, 64, 310, "0xeceff3")]
    lines += [(t, MONO, 34, 440 + 62 * i, "0xeceff3") for i, t in enumerate(END[1:-1])]
    lines += [(END[-1], SANS, 40, 440 + 62 * len(END[1:-1]) + 60, TEAL)]
    card(end, lines, 9, tmp, (mark, 110))

    f = [f"[0:v]trim=start={TRIM},setpts=PTS-STARTPTS,fps=30,scale=1620:{VH},"
         f"pad={W}:{H}:(ow-iw)/2:0:color={INK}"]
    for a, b, label, text in CAPTIONS:
        a, b = a - TRIM, b - TRIM
        en = f"enable='between(t,{a:.2f},{b:.2f})'"
        f.append(f"drawtext=fontfile={BOLD}:text='{esc(label)}':fontsize=26:fontcolor={TEAL}:x=150:y={VH + 14}:{en}")
        for i, ln in enumerate(wrap(text)):
            f.append(f"drawtext=fontfile={SANS}:text='{esc(ln)}':fontsize=30:fontcolor=white:x=150:y={VH + 46 + 34 * i}:{en}")
    # mark the sides of the frame as the real display
    f.append(f"drawtext=fontfile={MONO}:text='QNX 8.0 display (screen_read_display)':fontsize=18:fontcolor={MUTED}:"
             f"x=(w-text_w)/2:y={VH - 26}:enable='lt(t,6)'")
    # the real telltaled log line while the cover is up (from /tmp/telltaled-n.log)
    a, b = 69.5 - TRIM, 78 - TRIM
    f.append(f"drawbox=x=400:y=380:w=1120:h=110:color={INK}@0.92:t=fill:enable='between(t,{a},{b})'")
    f.append(f"drawtext=fontfile={MONO}:text='{esc('telltaled: check failed: brake abs airbag oil battery')}':fontsize=26:"
             f"fontcolor={RED}:x=425:y=400:enable='between(t,{a},{b})'")
    f.append(f"drawtext=fontfile={MONO}:text='{esc('  coolant seatbelt engine turn_l turn_r highbeam (122880 px differ)')}':"
             f"fontsize=26:fontcolor={RED}:x=425:y=440:enable='between(t,{a},{b})'")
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
