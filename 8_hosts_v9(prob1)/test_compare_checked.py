"""Regression checks for byte-validation failures that can invalidate research."""

import csv
import tempfile
import unittest
from pathlib import Path

import compare_checked as analysis


class PayloadChecks(unittest.TestCase):
    def setUp(self):
        self.flow = dict(index=7, flow_id="f7", sn=0, dn=5, size=1500, start=1.0)
        self.row = {"TraceIndex": "7", "FlowID": "f7", "Src": "0", "Dst": "5",
                    "DestPort": "10007", "ExpectedBytes": "1500", "ReceivedBytes": "1500",
                    "Complete": "1", "StartTime(s)": "1", "CompletionTime(s)": "1.1", "FCT(s)": "0.1"}

    def check(self, **updates):
        return analysis.validate_payload(self.flow, [dict(self.row, **updates)], True)

    def test_exact_payload(self):
        self.assertEqual(self.check()["size_status"], "exact")
        self.assertEqual(self.check()["issues"], [])

    def test_short_and_excess_payload(self):
        for amount, status, error in [(1000, "undersized", -500), (3000, "oversized", 1500)]:
            result = self.check(ReceivedBytes=str(amount), Complete="0", **{"FCT(s)": "", "CompletionTime(s)": ""})
            self.assertEqual(result["size_status"], status)
            self.assertEqual(result["byte_error"], error)

    def test_missing_duplicate_and_old_outputs(self):
        for entries, exists, expected in [([], True, "missing"), ([self.row] * 2, True, "invalid"), ([], False, "unverified")]:
            self.assertEqual(analysis.validate_payload(self.flow, entries, exists)["size_status"], expected)

    def test_wrong_trace_and_false_completion(self):
        for updates in [{"ExpectedBytes": "999"}, {"FlowID": "wrong"}, {"Src": "4"},
                        {"Complete": "0"}, {"StartTime(s)": "2"}, {"FCT(s)": "nan"},
                        {"ReceivedBytes": "-1"}]:
            self.assertEqual(self.check(**updates)["size_status"], "invalid", updates)

    def test_zero_or_fractional_sizes_rejected(self):
        with self.assertRaises(ValueError):
            analysis.integer("1.5")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.csv"
            for size in ["0", "-1", "1.5"]:
                analysis.write_csv(path, [dict(index=0, flow_id="f", sn=0, dn=1, flow_size=size, event_time=0)])
                with self.assertRaises(ValueError):
                    analysis.read_trace(path)

    def test_matching_does_not_use_size(self):
        records = [dict(key=(0, 5, 10007), start=1.00001, raw={"TxBytes": "999999"}),
                   dict(key=(0, 5, 10007), start=1.2, raw={"TxBytes": "1500"})]
        best, count = analysis.match_flows([self.flow], records)[7]
        self.assertIs(best, records[0])
        self.assertEqual(count, 2)

    def test_optional_sink_audit(self):
        row = dict(ExpectedBytes="1500", SenderAcceptedBytes="1500", CallbackBytes="1500", SinkTotalBytes="1499")
        self.assertTrue(analysis.check_sink_audit(self.flow, self.check(), [row]))
        row["SinkTotalBytes"] = "1500"
        self.assertEqual(analysis.check_sink_audit(self.flow, self.check(), [row]), [])

    def test_time_units_and_port_mapping(self):
        self.assertAlmostEqual(analysis.seconds("+1250000000ns"), 1.25)
        self.assertAlmostEqual(analysis.seconds("+1.25e3ms"), 1.25)
        self.assertEqual(analysis.expected_port(40001), 10001)
        self.assertEqual(analysis.ip_to_node("10.1.2.8"), 7)

    def test_full_table_reader_stops_at_statistics(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "monitor.csv"
            with path.open("w", newline="") as stream:
                writer = csv.writer(stream)
                writer.writerow(["FlowID", "Src", "Dest", "SrcPort", "DestPort", "TimeFirstTxPacket", "FCT(s)"])
                for i in range(12003):
                    writer.writerow([i, "10.1.1.2", "10.1.2.4", 49000, 10000, "+0ns", .1])
                stream.write("\n=== Per-Node Packet Loss Summary ===\nNodeID,TotalTxPackets\n0,30000\n")
            records, problems = analysis.read_flowmonitor(path, 4)
            self.assertEqual(len(records), 12003)
            self.assertEqual(problems, [])

    def test_size_does_not_filter_default_comparison(self):
        flows = [self.flow, dict(self.flow, index=8, size=2500)]
        runs = {a: [dict(trace_index=f["index"], matched=True, verified=i == 0,
                         flowmonitor_fct_s=(i + 1) * scale, application_fct_s="",
                         size_status="exact" if i == 0 else "oversized", byte_error=i * 100)
                     for i, f in enumerate(flows)] for a, scale in [("ecmp", 2), ("conga", 1)]}
        stats, _, wide = analysis.summarize_comparison(flows, runs, list(runs), "flowmonitor_fct_s", "matched")
        self.assertEqual(len(wide), 2)
        self.assertEqual(next(s["normalized_mean"] for s in stats if s["algorithm"] == "conga"), .5)
        _, _, verified = analysis.summarize_comparison(flows, runs, list(runs), "flowmonitor_fct_s", "verified")
        self.assertEqual(len(verified), 1)

    def test_strict_missing_input_reports_failure_and_removes_stale_plot(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "reports"
            stale = output / "private_enterprise_load_1" / "fct_cdf.png"
            stale.parent.mkdir(parents=True)
            stale.write_bytes(b"old figure")
            status = analysis.main(["--input-dir", str(root), "--output", str(output),
                                    "--benchmarks", "private_enterprise", "--loads", "1",
                                    "--algorithms", "conga", "--strict"])
            self.assertEqual(status, 2)
            self.assertFalse(stale.exists())
            self.assertIn("private_enterprise_load_1.csv", (output / "file_issues.csv").read_text())

    def test_unexpected_sidecar_row_and_independent_audit_mismatch(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "run.csv"
            analysis.write_csv(path, [dict(FlowID=1, Src="10.1.1.2", Dest="10.1.2.4", SrcPort=49000,
                                           DestPort=10007, TimeFirstTxPacket="+1s", **{"FCT(s)": .1})])
            analysis.write_csv(Path(str(path) + ".flows.csv"), [self.row, dict(self.row, TraceIndex=8)])
            analysis.write_csv(Path(str(path) + ".flows.csv.audit.csv"),
                               [dict(TraceIndex=7, ExpectedBytes=1500, SenderAcceptedBytes=1500,
                                     CallbackBytes=1500, SinkTotalBytes=1499)])
            rows, issues = analysis.inspect_run([self.flow], path)
            self.assertIn("Unexpected TraceIndex 8", issues[0])
            self.assertFalse(rows[0]["verified"])
            self.assertIn("Independent sink", rows[0]["issues"])


if __name__ == "__main__":
    unittest.main()
