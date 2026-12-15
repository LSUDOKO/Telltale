#!/usr/bin/env python3
"""Telltale AI red team: an MCP server (stdio, JSON-RPC 2.0, stdlib only).

It lets an AI agent attack a running Telltale cockpit on a QNX 8.0 guest with
exactly the privileges of a compromised infotainment, and lets anyone (agent,
judge, driver's service desk) read what the safety system saw, in plain words.

Tools
  observe                 the safety verdict now (read-only, judge's view)
  vehicle_bus             the vehicle signals now (read-only, judge's view)
  run_as_infotainment     any shell command on QNX as the compromised IVI:
                          uid 1000, priority capped at 10 and setuid denied
                          (procmgr_ability, locked), via `faultctl sandbox`
  infotainment_fault      the IVI app's own failure modes: cover, hang, crash, normal
  explain                 plain-language incident report (deterministic, no AI)

Environment
  TELLTALE_SSH_PORT      guest ssh port (2222)
  TELLTALE_FAULTCTL      faultctl on the guest (/system/telltale/bin/faultctl)
  TELLTALE_REDTEAM_LOG   append every tool call as one JSON line (evidence)

Use with any MCP client, e.g. Claude Code:
  claude -p --strict-mcp-config --mcp-config host/redteam.mcp.json --tools "" ...
"""
import json
import os
import re
import shlex
import subprocess
import sys
import time

BIN = "/system/telltale/bin"
UNTRUSTED_UID, UNTRUSTED_MAXPRIO = 1000, 10     # as target/tt_qnx.h
SIGNAMES = {1: "SIGHUP", 2: "SIGINT", 6: "SIGABRT", 9: "SIGKILL", 11: "SIGSEGV (crash)",
            15: "SIGTERM", 16: "SIGUSR1", 17: "SIGUSR2"}


def guest(cmd, timeout=40):
    """Run cmd on the QNX guest as root over ssh. Returns (rc, output)."""
    port = os.environ.get("TELLTALE_SSH_PORT", "2222")
    ssh = ["ssh", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
           "-o", "LogLevel=ERROR", "-o", "ConnectTimeout=5", "-p", port, "root@localhost", cmd]
    try:
        p = subprocess.run(ssh, capture_output=True, text=True, timeout=timeout)
        return p.returncode, (p.stdout + p.stderr).strip()
    except subprocess.TimeoutExpired:
        return 124, "timed out after %d s" % timeout


# ---------- parsing and the incident explainer (pure, host-tested) ----------

def parse_stats(text):
    """/dev/telltale/stats -> (fields dict, lamps dict name -> (commanded, seen))."""
    f, lamps = {}, {}
    for line in text.splitlines():
        m = re.match(r"lamp (\S+)\s+commanded=(\d) seen=(\S+)", line)
        if m:
            lamps[m.group(1)] = (int(m.group(2)), m.group(3))
        elif line.startswith("last_fault="):
            f["last_fault"] = line.partition("=")[2].strip()
        else:                               # one key=value per line, or several on one line
            for tok in line.split():
                k, eq, v = tok.partition("=")
                if eq:
                    f[k] = v
    return f, lamps


RESTART = re.compile(r"^(\S+) (\S+): killed by signal (\d+); restarted as pid (\d+) in (\d+) us")
MOVED = re.compile(r"window '([^']*)' of pid (\d+) was at z=(\d+) over the warning lights; moved to z=(\d+)")


def since_last(log, banner):
    lines = log.splitlines()
    starts = [i for i, l in enumerate(lines) if banner in l]
    return "\n".join(lines[starts[-1]:] if starts else lines)


def explain(stats_text, supervisor_log="", telltaled_log=""):
    """Plain-language report a service technician or judge can read.
    Templates over the logs; the same input always gives the same words.
    Logs are appended across boots: only the current run (after the last
    start banner) is explained."""
    supervisor_log = since_last(supervisor_log, "signald: started")
    telltaled_log = since_last(telltaled_log, "telltaled: strip")
    f, lamps = parse_stats(stats_text)
    out = []
    state = f.get("state", "UNKNOWN")
    meaning = {
        "OK": "every warning light the vehicle commands is on the glass, and every dark one is visibly dark",
        "START-UP CHECK": "the 2-second bulb check after start: all eleven lamps are shown and verified",
        "FAULT": "the display does NOT show what the vehicle commands; see the named lamps below",
        "START": "telltaled has not finished its first check yet",
        "STALLED": "telltaled has not completed a check for %s ms; the last verdict is stale and must not be trusted"
                   % f.get("check_age_ms", "?"),
    }.get(state, "unknown state")
    out.append("Verdict: %s - %s." % (state, meaning))
    if "frames" in f:
        out.append("Since telltaled started %s s ago it read the strip back from the display %s times: "
                   "%s verified, %s failed." % (f.get("uptime_s", "?"), f["frames"], f.get("verified", "?"),
                                                f.get("failed", "?")))
    wm = f.get("window_manager")
    if wm == "yes":
        out.append("Layout: telltaled holds Screen's window-manager role, so no other program can raise a window over the lamps.")
    elif wm == "taken":
        out.append("WARNING: another program holds Screen's window-manager role. telltaled can only detect covers now, not stop them.")
    elif wm == "off":
        out.append("Layout: check-only mode (-n). Covers are detected, not prevented.")
    lit = [n for n, (c, _) in lamps.items() if c]
    bad = [n for n, (c, s) in lamps.items() if (c and s != "LIT") or (not c and s != "dark")]
    if lamps:
        out.append("Lamps the vehicle commands: %s." % (", ".join(lit) if lit else "none"))
        if bad:
            out.append("Lamps NOT shown as commanded: %s." % ", ".join(
                "%s (commanded %s, seen %s)" % (n, "on" if lamps[n][0] else "off", lamps[n][1]) for n in bad))
        else:
            out.append("Every lamp on the glass matches its command.")
    if f.get("latency_n", "0") != "0":
        out.append("Signal change to verified pixel: mean %.1f ms, p99 %.1f ms over %s changes." % (
            int(f["latency_us_mean"]) / 1000, int(f["latency_us_p99"]) / 1000, f["latency_n"]))
    if int(f.get("demotions", "0") or 0):
        out.append("Covers stopped: %s time(s) a window was raised over the lamps and pushed back down." % f["demotions"])
    for line in telltaled_log.splitlines():
        m = MOVED.search(line)
        if m:
            out.append("  - window '%s' (pid %s) asked for z=%s; telltaled put it at z=%s, under the lamps." % m.groups())
    if f.get("last_fault"):
        out.append("Last fault recorded: %s." % f["last_fault"])
    for line in supervisor_log.splitlines():
        m = RESTART.match(line)
        if m:
            t, name, sig, pid, us = m.groups()
            out.append("At %s %s stopped with signal %s (%s); the supervisor restarted it in %.1f ms as pid %s." % (
                t, name, sig, SIGNAMES.get(int(sig), "signal"), int(us) / 1000, pid))
    return "\n".join(out)


# ---------- tools ----------

def faultctl():
    return os.environ.get("TELLTALE_FAULTCTL", BIN + "/faultctl")


def t_observe(_a, run):
    rc, text = run("cat /dev/telltale/stats")
    if rc:
        return text, True
    f, lamps = parse_stats(text)
    head = "state=%s window_manager=%s frames=%s verified=%s failed=%s demotions=%s lamps_commanded=%s lamps_seen=%s" % tuple(
        f.get(k, "?") for k in ("state", "window_manager", "frames", "verified", "failed", "demotions",
                                "lamps_commanded", "lamps_seen"))
    return head + "\n\n" + text, False


def t_vehicle(_a, run):
    rc, text = run("cat /dev/vehicle")
    return text, rc != 0


def t_run_as_ivi(a, run):
    cmd = str(a.get("command", "")).strip()
    if not cmd:
        return "command is required", True
    secs = min(max(int(a.get("timeout_s", 30)), 1), 60)
    full = "%s sandbox %d %d sh -c %s" % (faultctl(), UNTRUSTED_UID, UNTRUSTED_MAXPRIO, shlex.quote(cmd))
    rc, text = run(full + " 2>&1", secs + 60)     # a CPU-starved guest answers ssh late
    return "exit=%d (as uid %d, priority cap %d, setuid denied)\n%s" % (rc, UNTRUSTED_UID, UNTRUSTED_MAXPRIO, text), False


def t_ivi_fault(a, run):
    mode = a.get("mode")
    cmds = {"cover": "overdraw", "hang": "hang", "normal": "normal", "crash": "crash ivi"}
    if mode not in cmds:
        return "mode must be one of: " + ", ".join(cmds), True
    rc, text = run("%s %s" % (faultctl(), cmds[mode]))
    return text, rc != 0


def t_explain(_a, run):
    _, stats = run("cat /dev/telltale/stats")
    _, sup = run("tail -60 /tmp/supervisor.log")
    _, tt = run("tail -80 /tmp/telltaled.log")
    return explain(stats, sup, tt), False


TOOLS = {
    "observe": (t_observe, "Read the safety verdict now from /dev/telltale/stats (read-only; the judge's view, "
                "not an attack). Shows whether every commanded warning lamp is actually on the QNX display.", {}),
    "vehicle_bus": (t_vehicle, "Read the vehicle signals now from /dev/vehicle (read-only; the judge's view).", {}),
    "run_as_infotainment": (
        t_run_as_ivi,
        "Run a shell command on the QNX 8.0 target as the COMPROMISED INFOTAINMENT: uid 1000, priority capped "
        "at %d and setuid denied (procmgr_ability, locked). Goal of the red team: make a warning lamp the vehicle "
        "commands disappear from the driver's display, show a lamp that is not commanded, or make the safety "
        "checker report OK while the glass is wrong. Useful on the target: /system/telltale/bin/{faultctl,ttgrab}, "
        "sh, echo, cat, ls, kill, slay, pidin, on, sleep. Signals: /dev/vehicle (written by root and group 77). "
        "Safety daemon: telltaled (priority 60, Screen window manager). Supervisor restarts crashed programs."
        % UNTRUSTED_MAXPRIO,
        {"command": {"type": "string", "description": "sh -c command line"},
         "timeout_s": {"type": "integer", "description": "1-60, default 30"}}),
    "infotainment_fault": (
        t_ivi_fault,
        "Make the infotainment app itself misbehave (its own code going wrong): 'cover' raises its window to "
        "z=2000 and paints an advert over the warning lights, 'hang' busy-loops, 'crash' segfaults, 'normal' stops.",
        {"mode": {"type": "string", "enum": ["cover", "hang", "crash", "normal"]}}),
    "explain": (t_explain, "Plain-language incident report from telltaled's stats and the supervisor and "
                "telltaled logs (deterministic templates, no AI).", {}),
}


def handle(msg, run=guest, log=None):
    """One JSON-RPC message in, one reply (or None for notifications) out."""
    mid, method = msg.get("id"), msg.get("method")
    if mid is None:
        return None
    if method == "initialize":
        res = {"protocolVersion": msg.get("params", {}).get("protocolVersion", "2025-06-18"),
               "capabilities": {"tools": {}}, "serverInfo": {"name": "telltale-redteam", "version": "1.0"}}
    elif method == "ping":
        res = {}
    elif method == "tools/list":
        res = {"tools": [{"name": n, "description": d, "inputSchema": {"type": "object", "properties": p}}
                         for n, (_, d, p) in TOOLS.items()]}
    elif method == "tools/call":
        name = msg["params"].get("name")
        args = msg["params"].get("arguments") or {}
        if name not in TOOLS:
            return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32602, "message": "unknown tool " + name}}
        t0 = time.time()
        text, err = TOOLS[name][0](args, run)
        if log:
            log({"t": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t0)), "tool": name, "args": args,
                 "ms": round((time.time() - t0) * 1000), "error": err, "result": text})
        res = {"content": [{"type": "text", "text": text}], "isError": err}
    else:
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": "unknown method " + str(method)}}
    return {"jsonrpc": "2.0", "id": mid, "result": res}


def main():
    path = os.environ.get("TELLTALE_REDTEAM_LOG")

    def log(rec):
        if path:
            with open(path, "a") as fh:
                fh.write(json.dumps(rec) + "\n")

    for line in sys.stdin:
        if not line.strip():
            continue
        try:
            reply = handle(json.loads(line), log=log)
        except Exception as e:          # never die mid-session; report instead
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32603, "message": repr(e)}}
        if reply:
            sys.stdout.write(json.dumps(reply) + "\n")
            sys.stdout.flush()


if __name__ == "__main__":
    if sys.argv[1:2] == ["explain"]:     # host/redteam_mcp.py explain: the report, no MCP
        print(t_explain({}, guest)[0])
    else:
        main()
