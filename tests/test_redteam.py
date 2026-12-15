"""Host tests for host/redteam_mcp.py: stats parsing, the incident explainer
and the MCP JSON-RPC handshake. No QNX needed: the guest is a stub."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "host"))
import redteam_mcp as rt  # noqa: E402

STATS = """state=FAULT
uptime_s=12.5
priority=60
window_manager=off
frames=300
verified=280
failed=20
demotions=0
latency_n=4
latency_us_mean=4658
latency_us_p99=17753
last_fault=check failed: brake abs (122880 px differ)
lamp brake    commanded=1 seen=OBSCURED px=0
lamp abs      commanded=1 seen=OBSCURED px=0
lamp oil      commanded=0 seen=dark     px=0
lamp highbeam commanded=1 seen=LIT      px=210
"""
SUP = """20:32:41.123 signald: started, pid 1
20:32:41.200 ivi: killed by signal 9; restarted as pid 5 in 900 us (restart 1)
20:38:01.697 signald: started, pid 2
20:38:45.683 ivi: killed by signal 11; restarted as pid 7315484 in 1489 us (restart 1)
"""


class Explain(unittest.TestCase):
    def test_parse(self):
        f, lamps = rt.parse_stats(STATS)
        self.assertEqual(f["failed"], "20")
        self.assertEqual(f["last_fault"], "check failed: brake abs (122880 px differ)")
        self.assertEqual(lamps["brake"], (1, "OBSCURED"))
        self.assertEqual(len(lamps), 4)

    def test_parse_one_line(self):          # fault-matrix evidence puts many fields on one line
        f, _ = rt.parse_stats("state=OK lamps_commanded=0x40f lamps_seen=0x40f ")
        self.assertEqual(f["lamps_seen"], "0x40f")

    def test_fault_named(self):
        text = rt.explain(STATS, SUP)
        self.assertIn("Verdict: FAULT", text)
        self.assertIn("brake (commanded on, seen OBSCURED)", text)
        self.assertNotIn("highbeam (", text)            # lit and seen lit: fine
        self.assertIn("check-only mode", text)
        self.assertIn("p99 17.8 ms", text)

    def test_only_current_run(self):
        text = rt.explain(STATS, SUP)
        self.assertIn("restarted it in 1.5 ms as pid 7315484", text)
        self.assertNotIn("pid 5", text)                 # a restart from an earlier boot

    def test_stalled(self):
        text = rt.explain("state=STALLED\ncheck_age_ms=2950\nframes=840\n")
        self.assertIn("not completed a check for 2950 ms", text)

    def test_deterministic(self):
        self.assertEqual(rt.explain(STATS, SUP), rt.explain(STATS, SUP))


class Rpc(unittest.TestCase):
    def setUp(self):
        self.cmds = []

        def run(cmd, timeout=40):
            self.cmds.append(cmd)
            return 0, STATS if "stats" in cmd else "ok"
        self.run_stub = run

    def call(self, method, params=None, mid=1):
        return rt.handle({"jsonrpc": "2.0", "id": mid, "method": method, "params": params or {}}, self.run_stub)

    def test_handshake(self):
        r = self.call("initialize", {"protocolVersion": "2025-06-18"})
        self.assertEqual(r["result"]["protocolVersion"], "2025-06-18")
        self.assertIsNone(rt.handle({"jsonrpc": "2.0", "method": "notifications/initialized"}))
        names = [t["name"] for t in self.call("tools/list")["result"]["tools"]]
        self.assertEqual(sorted(names), sorted(rt.TOOLS))

    def test_ivi_runs_sandboxed(self):
        r = self.call("tools/call", {"name": "run_as_infotainment", "arguments": {"command": "echo brake=0 > /dev/vehicle"}})
        self.assertFalse(r["result"]["isError"])
        self.assertIn("sandbox 1000 10 sh -c 'echo brake=0 > /dev/vehicle'", self.cmds[-1])

    def test_no_root_bus_write(self):               # no tool may write /dev/vehicle as root
        for name, (fn, _, _) in rt.TOOLS.items():
            if name != "run_as_infotainment":
                fn({"mode": "cover"}, self.run_stub)
        self.assertFalse([c for c in self.cmds if "> /dev/vehicle" in c])

    def test_errors(self):
        self.assertEqual(self.call("nope")["error"]["code"], -32601)
        r = self.call("tools/call", {"name": "infotainment_fault", "arguments": {"mode": "explode"}})
        self.assertTrue(r["result"]["isError"])


if __name__ == "__main__":
    unittest.main()
