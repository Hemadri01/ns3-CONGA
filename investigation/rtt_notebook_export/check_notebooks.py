"""Exercise the new notebooks using synthetic data, never simulation results."""

import ast
import csv
import hashlib
import io
import json
import math
import os
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
NOTEBOOKS = ROOT / "8_hosts_v9(prob1)"
ARTIFACTS = Path(__file__).resolve().parent
os.chdir(ROOT)
os.environ["MPLCONFIGDIR"] = str(ARTIFACTS / "matplotlib")


def notebook(name):
    data = json.loads((NOTEBOOKS / name).read_text())
    assert data["nbformat"] == 4
    assert len({cell["id"] for cell in data["cells"]}) == len(data["cells"])
    for i, cell in enumerate(data["cells"]):
        if cell["cell_type"] == "code":
            ast.parse("".join(cell["source"]), filename=f"{name}:cell{i}")
            assert cell["execution_count"] is None and cell["outputs"] == []
    return data


def write_csv(path, rows, fields=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields or list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def csv_text(rows, fields=None):
    stream = io.StringIO()
    writer = csv.DictWriter(stream, fieldnames=fields or list(rows[0]))
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def expect_rejection(action):
    try:
        action()
    except RuntimeError as error:
        print("Expected rejection:", error)
    else:
        raise AssertionError("Invalid input was accepted")


def main():
    original = NOTEBOOKS / "compare_rtt_available_cdf_10gbps_5s.ipynb"
    original_hash = hashlib.sha256(original.read_bytes()).hexdigest()
    exporter = notebook("compare_rtt_readme_cdf_10gbps_5s.ipynb")
    gallery = notebook("rtt_cdf_10gbps_5s_results.ipynb")
    fixture = Path(tempfile.mkdtemp(prefix="synthetic_", dir=ARTIFACTS))
    namespace = {"__name__": "__synthetic_notebook_check__"}
    for cell in exporter["cells"]:
        if cell["cell_type"] != "code":
            continue
        source = "".join(cell["source"])
        # Load the entry point without launching it against the real workspace.
        source = source.replace("\nresult = export_comparison()\n", "\n")
        exec(compile(source, "<exporter>", "exec"), namespace)
    namespace.update(
        SIM_ROOT=fixture,
        INPUT_DIR=fixture / "cdf_traffic_10gbps_5s",
        EXPORT_ROOT=fixture / "readme_figures/rtt_cdf_10gbps_5s",
        SCENARIOS=["sym", "asym"],
        LOADS={"sym": [1], "asym": [1]},
        SHOW_FIGURES=False,
        PNG_DPI=100,
        display=lambda *args, **kwargs: None,
    )
    sizes = [1024, 1200, 200000, 300000, 1048576, 2097152]
    trace_rows = [
        dict(index=i, flow_id=f"f{i}", sn=0, dn=4, flow_size=size, event_time=(i + 1) / 10)
        for i, size in enumerate(sizes)
    ]
    trace = namespace["INPUT_DIR"] / "ENT_load_1.csv"
    write_csv(trace, trace_rows)
    input_manifest = dict(
        CDF="ENT", Seed=1, TargetLoad=.1, ServerCount=4, SpineCount=2, LeafCount=2,
        LinkCount=1, SpineLeafCapacityGbps=10, LeafServerCapacityGbps=10,
        LaunchStartS=0, LaunchEndS=5, GeneratedFlows=len(sizes), GeneratedBytes=sum(sizes),
        RealizedAggregateBps=sum(sizes) * 8 / 5, ExpectedAggregateBps=4e9,
    )
    write_csv(Path(str(trace) + ".manifest.csv"), [input_manifest])

    scales = dict(ecmp=2, conga=1, weighted_fixed=1.5, weighted_adaptive=1.2, random_two_adaptive=.8)
    for scenario in namespace["SCENARIOS"]:
        for algorithm in namespace["ALGORITHMS"]:
            path = namespace["report_path"](scenario, 1, algorithm)
            records, payloads, audits = [], [], []
            for row in trace_rows:
                i, size, start = row["index"], row["flow_size"], row["event_time"]
                fct = (i + 1) * .001 * scales[algorithm]
                records.append(dict(
                    FlowID=i + 1, Src="10.1.1.2", Dest="10.1.2.2", SrcPort=49000,
                    DestPort=10000 + i, TimeFirstTxPacket=start, TxPackets=100,
                    LostPackets=2, **{"FCT(s)": fct},
                ))
                payloads.append(dict(
                    TraceIndex=i, FlowID=row["flow_id"], Src=0, Dst=4, DestPort=10000 + i,
                    ExpectedBytes=size, ReceivedBytes=size, Complete=1,
                    **{"StartTime(s)": start, "CompletionTime(s)": start + fct, "FCT(s)": fct},
                ))
                audits.append(dict(
                    TraceIndex=i, ExpectedBytes=size, SenderAcceptedBytes=size,
                    CallbackBytes=size, SinkTotalBytes=size,
                ))
            root_rows = [
                dict(NodeId=i // 2, DeviceId=i % 2 + 1, **{"IP Address": f"10.99.{i}.1"},
                     QueueDiscType="FqCoDel", DroppedPackets=1, DroppedBeforeEnqueue=0,
                     DroppedAfterDequeue=1, DroppedBytes=1500)
                for i in range(24)
            ]
            utils = []
            for link in range(4):
                capacity = 5 if scenario == "asym" and link == 0 else 10
                # Reproduce the known RTT reporting error without changing the true byte count.
                reported_capacity = 10 if algorithm not in ("ecmp", "conga") else capacity
                utils.append(dict(
                    NodeId=link // 2, DeviceId=link % 2 + 1, **{"IP Address": f"10.1.{link + 3}.1"},
                    Bytes=1000000000, UtilisationPercent=100 * 8e9 / (reported_capacity * 1e9 * 5),
                ))
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(
                csv_text(records) + "\n" + namespace["ROOT_MARKER"] + "\n" + csv_text(root_rows) +
                "\n" + namespace["DEVICE_MARKER"] + "\n" +
                csv_text([], ["NodeId", "DeviceId", "IP Address", "DroppedPackets"]) +
                "\n" + namespace["REASON_MARKER"] + "\n" +
                csv_text([], ["NodeId", "DeviceId", "IP Address", "Stage", "Reason", "DroppedPackets"]) +
                "\n" + namespace["UTIL_MARKER"] + "\n" + csv_text(utils)
            )
            write_csv(Path(str(path) + ".flows.csv"), payloads)
            write_csv(Path(str(path) + ".flows.csv.audit.csv"), audits)

    result = namespace["export_comparison"]()
    output = namespace["OUTPUT_DIR"]
    assert len(result["runs"]) == 10
    assert all(r["shared_flows"] == 6 and r["excluded_flows"] == 0 for r in result["cohorts"])
    row = next(r for r in result["metrics"] if r["scenario"] == "sym" and
               r["algorithm"] == "conga" and r["size_group"] == "All flows")
    assert math.isclose(row["mean_fct_ms"], 3.5)
    assert math.isclose(row["p99_fct_ms"], 5.95)
    assert math.isclose(row["mean_relative_to_ecmp"], .5)
    assert math.isclose(row["p99_relative_to_ecmp"], .5)
    assert result["summaries"][0]["forward_loss_percent"] == 2
    assert result["summaries"][0]["root_queue_disc_drops"] == 24
    corrected = result["runs"]["asym", 1, "weighted_fixed"]["utilization"][0]
    assert corrected["utilization_percent"] == 32
    assert corrected["reported_utilization_percent"] == 16
    figures = json.loads((output / "figure_manifest.json").read_text())["figures"]
    assert len(figures) == 23
    assert all((output / r["png"]).is_file() and (output / r["svg"]).is_file() for r in figures)
    # Two distinct samples must draw the surviving half across their interval.
    # Simply dropping a zero endpoint from a step plot would leave no visible line.
    captured = []
    save_figure = namespace["save_figure"]
    namespace["save_figure"] = lambda fig, *args: captured.append(fig)
    namespace["plot_tail"](result, "sym", 1, output / "tail_check")
    tail_data = captured[0].axes[1].patches[0].get_data()
    assert list(tail_data.values) == [.5]
    assert list(tail_data.edges) == [2, 4]  # ECMP FCT in ms for the two small flows.
    namespace["plt"].close(captured[0])
    namespace["save_figure"] = save_figure
    pointer = namespace["EXPORT_ROOT"] / "ENT/latest.json"
    selected_before = pointer.read_bytes()

    # A missing output set cannot replace the previous successful snapshot.
    broken_run = namespace["report_path"]("sym", 1, "weighted_fixed")
    audit = Path(str(broken_run) + ".flows.csv.audit.csv")
    parked_audit = audit.with_suffix(".held")
    audit.rename(parked_audit)
    expect_rejection(namespace["export_comparison"])
    assert pointer.read_bytes() == selected_before
    parked_audit.rename(audit)

    # One short flow must stop FCT publication, even with every output file present.
    sidecar = Path(str(broken_run) + ".flows.csv")
    with sidecar.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    rows[0].update(ReceivedBytes="1023", Complete="0", **{"FCT(s)": "", "CompletionTime(s)": ""})
    write_csv(sidecar, rows)
    expect_rejection(namespace["export_comparison"])
    assert pointer.read_bytes() == selected_before
    diagnostics = (namespace["OUTPUT_DIR"] / "sym/summary/flow_issues.csv").read_text()
    assert "undersized" in diagnostics
    assert not (namespace["OUTPUT_DIR"] / "figure_manifest.json").exists()

    # Exercise the reader using only the successful export; all 23 images are embedded.
    gallery_namespace = {"__name__": "__synthetic_gallery_check__"}
    shown = []
    for cell in gallery["cells"]:
        if cell["cell_type"] != "code":
            continue
        source = "".join(cell["source"])
        source = source.replace('SNAPSHOT_DIR = None', f'SNAPSHOT_DIR = Path({str(output)!r})')
        source = source.replace(
            "from IPython.display import HTML, Image, Markdown, display",
            "from IPython.display import HTML, Image, Markdown\n"
            "display = lambda *items, **kwargs: SHOWN.extend(items)",
        )
        gallery_namespace["SHOWN"] = shown
        exec(compile(source, "<gallery>", "exec"), gallery_namespace)
    assert len(gallery_namespace["DISPLAYED"]) == 23
    assert sum(type(item).__name__ == "Image" for item in shown) == 23
    assert hashlib.sha256(original.read_bytes()).hexdigest() == original_hash
    print("PASS: metrics, full delivery gate, missing-file gate, corrected utilization, "
          "snapshot selection, PNG/SVG inventory, and complete embedded gallery.")
    print("Synthetic assets:", output)


if __name__ == "__main__":
    main()
