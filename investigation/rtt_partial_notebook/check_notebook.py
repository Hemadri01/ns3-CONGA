"""Exercise the notebook with synthetic fixtures only, never real run outputs."""

import contextlib
import csv
import io
import json
import math
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
os.chdir(ROOT)
NOTEBOOK = ROOT / "8_hosts_v9(prob1)/compare_rtt_available_cdf_10gbps_5s.ipynb"
notebook = json.loads(NOTEBOOK.read_text())
code = ["".join(c["source"]) for c in notebook["cells"] if c["cell_type"] == "code"]
scope = {"__name__": "notebook_synthetic_check"}
for source in code[:-1]:
    with contextlib.redirect_stdout(io.StringIO()):
        exec(compile(source, str(NOTEBOOK), "exec"), scope)

fixture = ROOT / "investigation/rtt_partial_notebook/fixtures"
fixture.mkdir(parents=True, exist_ok=True)
input_dir = fixture / "cdf_traffic_10gbps_5s"
input_dir.mkdir(exist_ok=True)
output = fixture / "checks" / scope["RUN_LABEL"]
scope.update(SIM_ROOT=fixture, INPUT_DIR=input_dir, OUTPUT_DIR=output,
             LOADS={"sym": [1, 2, 3], "asym": [1, 2, 3]}, SHOW_FIGURES=False)


def write_csv(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def make_run(scenario, load, algorithm, trace, short=False, bad_audit=False):
    path = scope["report_path"](scenario, load, algorithm)
    monitor, payload, audit = [], [], []
    for i, flow in enumerate(trace):
        size, start = flow["flow_size"], flow["event_time"]
        received = size - 50 if short and i == 0 else size
        duration = 0.002 * (i + 1) * (1.2 if algorithm in scope["RTT_POLICIES"] else 1)
        monitor.append(dict(FlowID=i + 1, Src="10.1.1.2", Dest="10.1.2.2", SrcPort=49153 + i,
                            DestPort=10000 + i, TimeFirstTxPacket=start,
                            **{"FCT(s)": duration}, TxPackets=10, LostPackets=0, TxBytes=size + 300,
                            RxBytes=received + 300))
        payload.append(dict(TraceIndex=i, FlowID=flow["flow_id"], Src=0, Dst=4, DestPort=10000 + i,
                            ExpectedBytes=size, ReceivedBytes=received, Complete=int(received == size),
                            **{"StartTime(s)": start,
                               "CompletionTime(s)": start + duration if received == size else "",
                               "FCT(s)": duration if received == size else ""}))
        audit.append(dict(TraceIndex=i, ExpectedBytes=size, SenderAcceptedBytes=size,
                          CallbackBytes=received, SinkTotalBytes=received + (1 if bad_audit and i == 1 else 0)))
    write_csv(path, monitor)
    write_csv(Path(str(path) + ".flows.csv"), payload)
    write_csv(Path(str(path) + ".flows.csv.audit.csv"), audit)
    with path.open("a") as stream:
        stream.write("\n=== Per Link Queue Drop ===\nNodeId,DeviceId,IP Address,DroppedPackets\n")
        stream.write("\n=== Per Link Root Queue Disc Drop ===\nNodeId,DeviceId,IP Address,QueueDiscType,DroppedPackets,DroppedBeforeEnqueue,DroppedAfterDequeue,DroppedBytes\n")
        for device in range(24):
            stream.write(f"{device},1,10.1.3.1,ns3::FqCoDelQueueDisc,0,0,0,0\n")
        stream.write("\n=== Root Queue Disc Drop Reasons ===\nNodeId,DeviceId,IP Address,Stage,Reason,DroppedPackets\n")
        stream.write("\n=== Per Link Utilization ===\nNodeId,DeviceId,IP Address,Bytes,UtilisationPercent\n")
        for link in range(4):
            # 3.125 GB over five seconds is 100% on 5 Gb/s, 50% on 10 Gb/s.
            reduced = scenario == "asym" and link == 0
            reported = 100 if reduced and algorithm in scope["BASELINES"] else 50
            stream.write(f"{link},1,10.1.{link + 3}.1,3125000000,{reported}\n")
    return path


for load in [1, 2]:
    trace = [dict(index=i, flow_id=f"flow_{i}", sn=0, dn=4, flow_size=size,
                  event_time=0.1 * (i + 1)) for i, size in enumerate([1000, 200000, 2000000])]
    write_csv(input_dir / f"ENT_load_{load}.csv", trace)
    for scenario in scope["SCENARIOS"]:
        for algorithm in scope["ALGORITHMS"]:
            if load == 2 and algorithm == "weighted_adaptive":
                continue  # A future run must be pending, not a validation failure.
            make_run(scenario, load, algorithm, trace,
                     short=load == 2 and algorithm == "random_two_adaptive",
                     bad_audit=load == 2 and algorithm == "weighted_fixed")

# An export still missing its delivery files must not enter the comparisons.
partial = scope["report_path"]("asym", 3, "weighted_fixed")
partial.parent.mkdir(exist_ok=True)
partial.write_text("FlowID,Src,Dest\n1,10.1.1.2,10.1.2.2\n")

# Execute the notebook's final cell against only the fixtures created above.
captured = io.StringIO()
scope["display"] = lambda *args, **kwargs: None
with contextlib.redirect_stdout(captured):
    exec(compile(code[-1], "synthetic_export_cell", "exec"), scope)

result = scope["result"]
assert len(result["runs"]) == 18
assert not any(r["category"] == "file" for r in result["issues"])
assert not any(r["algorithm"] == "weighted_adaptive" and r["load"] == 2 for r in result["metrics"])
assert not any(r["algorithm"] == "weighted_adaptive" and r["load"] == 2 for r in result["issues"])
assert all(r["shared_flows"] == (3 if r["load"] == 1 else 1) for r in result["cohorts"])
assert all(r["excluded_flows"] == (0 if r["load"] == 1 else 2) for r in result["cohorts"])
assert all(r["undersized_flows"] == 1 and r["missing_payload_bytes"] == 50 for r in result["summaries"]
           if r["load"] == 2 and r["algorithm"] == "random_two_adaptive")
assert all(r["exact_flows"] == 3 and r["verified_flows"] == 2 for r in result["summaries"]
           if r["load"] == 2 and r["algorithm"] == "weighted_fixed")
assert not any(key[1] == 3 for key in result["runs"])
assert any(r["category"] == "utilization" for r in result["issues"])
util = result["runs"]["asym", 1, "weighted_fixed"]["utilization"][0]
assert util["utilization_percent"] == 100 and util["reported_utilization_percent"] == 50
assert math.isnan(scope["queue_total"]({}, scope["ROOT_MARKER"])[0])
assert scope["queue_total"]({scope["DEVICE_MARKER"]: []}, scope["DEVICE_MARKER"])[0] == 0

# Loss cannot be summed over ambiguous / reused IP records.
flow_rows = scope["checked"].read_trace(input_dir / "ENT_load_1.csv")
candidate = scope["report_path"]("sym", 1, "ecmp")
text = candidate.read_text()
head, tables = text.split("\n===", 1)
candidate.write_text(head + head.splitlines()[1] + "\n\n===" + tables)
bad = scope["inspect_available_run"]("sym", 1, "ecmp", flow_rows)
assert math.isnan(bad["summary"]["forward_loss_percent"])
candidate.write_text(text)

# A changed file snapshot is rejected instead of producing a partial result.
real_snapshot = scope["snapshot"]
calls = [0]
def changed_snapshot(paths):
    calls[0] += 1
    return (calls[0],)
scope["snapshot"] = changed_snapshot
try:
    scope["inspect_available_run"]("sym", 1, "ecmp", flow_rows)
    raise AssertionError("Changed export was accepted")
except RuntimeError:
    pass
finally:
    scope["snapshot"] = real_snapshot

# A graph should visibly break at a missing middle load.
fig, axis = scope["plt"].subplots()
scope["draw_series"](axis, [dict(algorithm="ecmp", load=1, value=1),
                           dict(algorithm="ecmp", load=3, value=2)], [1, 2, 3], "value")
assert math.isnan(axis.lines[0].get_ydata()[1])
scope["plt"].close(fig)

assert len(list(output.rglob("*.png"))) == 18
assert len(list(output.rglob("*.svg"))) == 18
assert all(c.get("execution_count") is None and c.get("outputs") == []
           for c in json.loads(NOTEBOOK.read_text())["cells"] if c["cell_type"] == "code")
print("PASS: availability, incomplete/changing files, short payloads, receiver audit failures,")
print("      common cohorts, pending-policy gaps, loss matching, asymmetric utilization,")
print("      CSV exports, and all 18 synthetic figure pairs.")
print("No real simulation outputs were analyzed. The delivered notebook remains unexecuted.")
print("Synthetic figures:", output)
