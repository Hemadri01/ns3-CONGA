"""Create an unexecuted notebook for inspecting available RTT result files."""

import json
from pathlib import Path
from textwrap import dedent

ROOT = Path(__file__).resolve().parents[2]
cells = []


def add(kind, source):
    cell = {"cell_type": kind, "metadata": {},
            "source": dedent(source).strip().splitlines(keepends=True)}
    if kind == "code":
        cell.update(execution_count=None, outputs=[])
    cell["id"] = f"rtt-partial-{len(cells):02d}"
    cells.append(cell)


add("markdown", r'''
# Available RTT results versus CONGA and ECMP

Compare the **completed output files currently available** for the 5-second,
10 Gb/s CDF experiments. ENT is selected by default; change `WORKLOAD` to `"DM"`
to use the same notebook for DM. Both topologies are handled separately.

This notebook reads saved results only. It does not launch simulations or alter
input traces, simulator output files, or the existing comparison notebooks.

1. Review the configuration and run all cells.
2. Check **availability**, then **delivery and validation issues**, before FCT.
3. Inspect mean/p99 FCT, normalized FCT, packet loss, queue drops, and utilization.

Missing RTT policies or later loads are pending, not zero-valued results and not
payload failures. A load is analyzed when at least one RTT output set is available.
FCT comparison also requires CONGA and ECMP for that same topology and load.
Rerunning after more simulations finish discovers the new outputs automatically.

Dependencies: Python 3, NumPy, Matplotlib, IPython, and the existing
`compare_checked.py` in this directory. Each execution writes to a new timestamped
folder, so earlier figures cannot be mistaken for the latest selection.
''')

add("code", r'''
from pathlib import Path
from datetime import datetime, timezone
from collections import Counter, defaultdict
import csv
import io
import json
import math
import os
import sys
from html import escape

# Works when Jupyter starts in the ns-3 root or in this notebook's directory.
NOTEBOOK_DIR = Path.cwd().resolve()
if not (NOTEBOOK_DIR / "compare_checked.py").is_file():
    NOTEBOOK_DIR = NOTEBOOK_DIR / "8_hosts_v9(prob1)"
if not (NOTEBOOK_DIR / "compare_checked.py").is_file():
    raise RuntimeError("Open Jupyter from the ns-3 root or 8_hosts_v9(prob1).")
SIM_ROOT = NOTEBOOK_DIR.parent
os.environ["MPLCONFIGDIR"] = str(NOTEBOOK_DIR / ".matplotlib")
sys.path.insert(0, str(NOTEBOOK_DIR))

import numpy as np
import compare_checked as checked
import matplotlib.pyplot as plt
from IPython import get_ipython
from IPython.display import HTML, Markdown, display

# compare_checked also supports command-line use and selects a file backend.
# Restore inline display for this notebook, without changing that helper file.
if get_ipython() is not None:
    get_ipython().run_line_magic("matplotlib", "inline")

# -------------------------- User configuration --------------------------
WORKLOAD = "ENT"                         # "ENT" or "DM"
SCENARIOS = ["sym", "asym"]              # Or just ["sym"] / ["asym"]
LOADS = {"sym": list(range(1, 10)), "asym": list(range(1, 8))}
RTT_POLICIES = ["weighted_fixed", "weighted_adaptive", "random_two_adaptive"]
MAKE_PER_LOAD_FIGURES = True              # FCT CDF and uplink heatmap for each load
SHOW_FIGURES = True                       # False still saves every figure

SERVER_COUNT, LEAF_COUNT, SPINE_COUNT = 4, 2, 2
UTIL_START_S, UTIL_END_S = 0.0, 5.0
FABRIC_CAPACITY_GBPS = 10.0
ASYM_LINK = (0, 0)                        # Leaf 0 -> Spine 0
ASYM_CAPACITY_GBPS = 5.0
INPUT_DIR = SIM_ROOT / "cdf_traffic_10gbps_5s"
RUN_LABEL = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S_%fZ")
OUTPUT_DIR = NOTEBOOK_DIR / "analysis_rtt_available_cdf_10gbps_5s" / WORKLOAD / RUN_LABEL

# Fixed and adaptive Weighted RTT use different colors as well as line styles.
POLICIES = {
    "ecmp": dict(family="conga", suffix="ECMP", label="ECMP", color="#555555", marker="o", linestyle="-"),
    "conga": dict(family="conga", suffix="Conga", label="CONGA", color="#0072B2", marker="s", linestyle="-"),
    "weighted_fixed": dict(family="rtt", suffix="WEIGHTED_ECMP_timeout_true_RTT", label="Weighted RTT / fixed", color="#009E73", marker="^", linestyle="-"),
    "weighted_adaptive": dict(family="rtt", suffix="WEIGHTED_ECMP_timeout_false_RTT", label="Weighted RTT / adaptive", color="#8B5FC7", marker="D", linestyle="--"),
    "random_two_adaptive": dict(family="rtt", suffix="POWER_OF_2_RANDOM_timeout_false_RTT", label="Random-Two / adaptive", color="#D55E00", marker="v", linestyle="-."),
}
BASELINES = ["ecmp", "conga"]
ALGORITHMS = BASELINES + RTT_POLICIES
GROUPS = ["All flows", "Small (<100 KiB)", "Medium (100 KiB-1 MiB)", "Large (>=1 MiB)"]
assert WORKLOAD in ("ENT", "DM")
assert SCENARIOS and set(SCENARIOS) <= {"sym", "asym"}
assert RTT_POLICIES and set(RTT_POLICIES) <= set(POLICIES) - set(BASELINES)
assert len(ALGORITHMS) == len(set(ALGORITHMS))
assert UTIL_END_S > UTIL_START_S and min(FABRIC_CAPACITY_GBPS, ASYM_CAPACITY_GBPS) > 0
assert all(LOADS[s] and len(LOADS[s]) == len(set(LOADS[s])) and all(1 <= n <= 9 for n in LOADS[s]) for s in SCENARIOS)

plt.rcParams.update({"axes.spines.top": False, "axes.spines.right": False,
                    "axes.grid": True, "grid.alpha": 0.18, "axes.axisbelow": True,
                    "figure.facecolor": "white", "font.size": 10})
print("Workload:", WORKLOAD, "| Topologies:", ", ".join(SCENARIOS))
print("Results will be saved in:", OUTPUT_DIR)
''')

add("markdown", r'''
## How partial results are handled

`timeout_true` is the fixed **flowlet** timeout; `timeout_false` is the
RTT-derived flowlet timeout. Neither is the TCP connection timeout.

An available run needs its FlowMonitor CSV, `.flows.csv`, and
`.flows.csv.audit.csv`. The report must reach its final utilization table.
Files that change while being read are skipped. These are file-read checks, not
a process-status monitor: rerun after a simulation has finished if its export is
still being written. Missing files appear in `availability.csv`; existing broken
or incomplete files also appear in `issues.csv`.

The flow match remains the existing source/destination/port plus nearest-start
rule. **Flow size never selects the match.** Application delivery is checked
against every input row and against independent receiver counters. IP-level
FlowMonitor byte counts are not treated as application payload.

FCT uses the **same verified, exact-size completed flows across the policies
available at that load**. Excluded-flow counts are printed and saved. If any
flows are excluded, the FCT plots are labelled diagnostic; a quick average among
the survivors does not establish that a policy with unfinished flows is better.
Structural file errors withhold that run's FCT. Missing algorithm/load points
remain gaps in lines; they are never filled with zeros or interpolated.
''')

add("code", r'''
ROOT_MARKER = "=== Per Link Root Queue Disc Drop ==="
DEVICE_MARKER = "=== Per Link Queue Drop ==="
REASON_MARKER = "=== Root Queue Disc Drop Reasons ==="
UTIL_MARKER = "=== Per Link Utilization ==="


def report_path(scenario, load, algorithm):
    policy = POLICIES[algorithm]
    return SIM_ROOT / f"{policy['family']}_{scenario}_cdf_10gbps_5s" / f"{WORKLOAD}_load_{load}_{policy['suffix']}.csv"


def file_set(path):
    return [path, Path(str(path) + ".flows.csv"), Path(str(path) + ".flows.csv.audit.csv")]


def snapshot(paths):
    """Detect a report being replaced or appended to during a read."""
    return tuple((p.stat().st_ino, p.stat().st_size, p.stat().st_mtime_ns) for p in paths)


def report_sections(path):
    """Read the appended tables, preserving absent versus empty sections."""
    sections, current, lines = {}, None, []
    for line in path.read_text().splitlines():
        if line.startswith("==="):
            if current is not None:
                sections[current] = list(csv.DictReader(io.StringIO("\n".join(lines))))
            current, lines = line.strip(), []
        elif current is not None and line.strip():
            lines.append(line)
    if current is not None:
        sections[current] = list(csv.DictReader(io.StringIO("\n".join(lines))))
    return sections


def available_file_set(path):
    """A missing future run is different from a partly written output set."""
    paths = file_set(path)
    present = [p.is_file() for p in paths]
    if not any(present):
        return "pending", "No output files yet"
    missing = [p.name for p, exists in zip(paths, present) if not exists or p.stat().st_size == 0]
    if missing:
        return "incomplete", "Missing or empty: " + ", ".join(missing)
    try:
        before = snapshot(paths)
        with path.open("rb") as stream:
            stream.seek(max(0, path.stat().st_size - 16384))
            tail = stream.read().decode("utf-8")
        tail_lines = tail.splitlines()
        final = next((line for line in reversed(tail_lines) if line.strip()), "")
        columns = next(csv.reader([final]))
        if UTIL_MARKER not in tail or not tail.endswith("\n") or len(columns) != 5:
            return "incomplete", "Report has not reached a complete final utilization row"
        if not all(checked.integer(columns[i]) >= 0 for i in (0, 1, 3)):
            return "incomplete", "Invalid final utilization row"
        if not math.isfinite(float(columns[4])):
            return "incomplete", "Invalid final utilization value"
        if snapshot(paths) != before:
            return "changing", "Output files changed during discovery"
    except (OSError, ValueError, TypeError, ArithmeticError, UnicodeError) as error:
        return "incomplete", str(error)
    return "available", "Report and both delivery files are present; validation follows"


def csv_write(path, rows, fields=None):
    """Always write a header, including when an issues table is empty."""
    rows = list(rows)
    fields = list(dict.fromkeys([*(fields or []), *(key for row in rows for key in row)])) or ["message"]
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)


def show_table(rows, columns, limit=30):
    rows = list(rows)
    if not rows:
        display(Markdown("No entries."))
        return
    def cell(value):
        if isinstance(value, float):
            return "n/a" if not math.isfinite(value) else f"{value:.5g}"
        return str(value)
    header = "".join(f"<th>{escape(c)}</th>" for c in columns)
    body = "".join("<tr>" + "".join(f"<td>{escape(cell(r.get(c, '')))}</td>" for c in columns) + "</tr>" for r in rows[:limit])
    display(HTML(f"<div style='overflow-x:auto'><table><thead><tr>{header}</tr></thead><tbody>{body}</tbody></table></div>"))
    if len(rows) > limit:
        print(f"Showing {limit} of {len(rows)} rows; the CSV contains all rows.")


def issue_row(scenario, load, algorithm, category, detail, trace_index=""):
    return dict(scenario=scenario, workload=WORKLOAD, load=load, algorithm=algorithm,
                category=category, trace_index=trace_index, issue=detail)


def nonnegative(value):
    value = checked.integer(value)
    if value < 0:
        raise ValueError("Negative counter")
    return value


def queue_total(sections, marker, expected_rows=None):
    """Absent/malformed counters stay unavailable; a present empty event table is zero."""
    if marker not in sections:
        return np.nan, "Queue table is absent: " + marker
    rows = sections[marker]
    try:
        identities = [(nonnegative(r["NodeId"]), nonnegative(r["DeviceId"])) for r in rows]
        if len(set(identities)) != len(identities):
            raise ValueError("Duplicate node/device counter")
        if expected_rows is not None and len(rows) != expected_rows:
            raise ValueError(f"Expected {expected_rows} interface rows; found {len(rows)}")
        return sum(nonnegative(r["DroppedPackets"]) for r in rows), ""
    except (KeyError, ValueError, TypeError, ArithmeticError) as error:
        return np.nan, f"{marker}: {error}"


def uplink_info(address, scenario):
    """Leaf-facing .1 addresses identify uplinks independently of node numbering."""
    parts = address.split(".")
    if len(parts) != 4 or parts[:2] != ["10", "1"] or parts[3] != "1":
        return None
    link = int(parts[2]) - LEAF_COUNT - 1
    if not 0 <= link < LEAF_COUNT * SPINE_COUNT:
        return None
    leaf, spine = divmod(link, SPINE_COUNT)
    capacity = ASYM_CAPACITY_GBPS if scenario == "asym" and (leaf, spine) == ASYM_LINK else FABRIC_CAPACITY_GBPS
    return f"Leaf {leaf} -> Spine {spine}", capacity


def inspect_available_run(scenario, load, algorithm, flows):
    """Validate all input flows and retain diagnostic counts even when FCT fails."""
    path = report_path(scenario, load, algorithm)
    before = snapshot(file_set(path))
    rows, file_problems = checked.inspect_run(flows, path, SERVER_COUNT)
    records, parse_problems = checked.read_flowmonitor(path, SERVER_COUNT)
    sections = report_sections(path)
    if snapshot(file_set(path)) != before:
        raise RuntimeError("Files changed during analysis; skipped until the next notebook run")
    problems = [issue_row(scenario, load, algorithm, "file", p) for p in dict.fromkeys(file_problems + parse_problems)]
    for marker, table in list(sections.items()):
        if any(None in row or any(value is None for value in row.values()) for row in table):
            problems.append(issue_row(scenario, load, algorithm, "logging table", "Malformed CSV row in " + marker))
            # A malformed table is unavailable, never an empty zero-drop table.
            del sections[marker]
    prefix = dict(scenario=scenario, workload=WORKLOAD, load=load, algorithm=algorithm)
    for row in rows:
        row.update(prefix)
        if row["issues"]:
            problems.append(issue_row(scenario, load, algorithm, "flow", row["issues"], row["trace_index"]))

    by_id = {str(r["raw"]["FlowID"]): r["raw"] for r in records}
    matched_ids = {str(r["flowmonitor_id"]) for r in rows if r["matched"]}
    # Missing or reused matches make a total misleading. Do not double count.
    loss_valid = len(matched_ids) == len(flows) and all(r["candidates"] == 1 for r in rows)
    tx = lost = np.nan
    if loss_valid:
        try:
            tx = sum(nonnegative(by_id[i]["TxPackets"]) for i in matched_ids)
            lost = sum(nonnegative(by_id[i]["LostPackets"]) for i in matched_ids)
            if lost > tx or tx == 0:
                raise ValueError("Invalid lost/transmitted packet counters")
        except (KeyError, ValueError, TypeError, ArithmeticError) as error:
            tx = lost = np.nan
            problems.append(issue_row(scenario, load, algorithm, "loss", str(error)))
    else:
        problems.append(issue_row(scenario, load, algorithm, "loss", "Forward loss withheld: missing, ambiguous, or reused FlowMonitor matches"))

    root_count, error = queue_total(sections, ROOT_MARKER, 2 * (SERVER_COUNT * LEAF_COUNT + LEAF_COUNT * SPINE_COUNT))
    if error:
        problems.append(issue_row(scenario, load, algorithm, "queue", error))
    device_count, error = queue_total(sections, DEVICE_MARKER)
    if error:
        problems.append(issue_row(scenario, load, algorithm, "queue", error))

    utilization = []
    seen_links = set()
    duplicate_links = set()
    for raw in sections.get(UTIL_MARKER, []):
        try:
            info = uplink_info(raw["IP Address"], scenario)
            if info is None:
                continue
            link, capacity = info
            if link in seen_links:
                duplicate_links.add(link)
                raise ValueError("Duplicate utilization row for " + link)
            seen_links.add(link)
            byte_count = nonnegative(raw["Bytes"])
            value = 100 * byte_count * 8 / (capacity * 1e9 * (UTIL_END_S - UTIL_START_S))
            reported = float(raw["UtilisationPercent"])
            utilization.append(dict(**prefix, link=link, bytes=byte_count, capacity_gbps=capacity,
                                    utilization_percent=value, reported_utilization_percent=reported))
            if not math.isfinite(reported) or abs(value - reported) > 0.06:
                problems.append(issue_row(scenario, load, algorithm, "utilization", f"{link}: CSV reports {reported:g}%; calculated {value:.4g}% using {capacity:g} Gb/s and the configured window"))
        except (KeyError, ValueError, TypeError, ArithmeticError) as error:
            problems.append(issue_row(scenario, load, algorithm, "utilization", str(error)))
    utilization = [row for row in utilization if row["link"] not in duplicate_links]

    unknown = sum(not isinstance(r["received_bytes"], int) for r in rows)
    missing = sum(max(0, r["expected_bytes"] - r["received_bytes"]) for r in rows if isinstance(r["received_bytes"], int))
    received = sum(r["received_bytes"] for r in rows if isinstance(r["received_bytes"], int))
    counts = Counter(r["size_status"] for r in rows)
    summary = dict(**prefix, label=POLICIES[algorithm]["label"], input_flows=len(flows),
                   exact_flows=counts["exact"], verified_flows=sum(r["verified"] for r in rows),
                   undersized_flows=counts["undersized"], oversized_flows=counts["oversized"],
                   missing_flows=counts["missing"], invalid_flows=counts["invalid"],
                   flows_with_issues=sum(bool(r["issues"]) for r in rows), unknown_received_flows=unknown,
                   exact_percent=100 * counts["exact"] / len(flows),
                   missing_payload_bytes=missing if not unknown else np.nan,
                   known_missing_payload_bytes=missing,
                   forward_tx_packets=tx, forward_lost_packets=lost,
                   forward_loss_percent=100 * lost / tx if tx > 0 else np.nan,
                   root_queue_disc_drops=root_count, device_queue_drops=device_count,
                   root_drops_per_delivered_mib=root_count / (received / 1024**2) if received > 0 and not unknown else np.nan,
                   file_issue_count=len(file_problems) + len(parse_problems),
                   report=str(path))
    # Do not use a partially readable file's apparently healthy rows for FCT.
    eligible = not file_problems and not parse_problems
    fcts = {r["trace_index"]: r["application_fct_s"] * 1000 for r in rows
            if eligible and r["verified"] and isinstance(r["application_fct_s"], (int, float))
            and math.isfinite(r["application_fct_s"]) and r["application_fct_s"] > 0}
    return dict(rows=rows, summary=summary, issues=problems, fcts=fcts, eligible=eligible,
                utilization=utilization, sections=sections)
''')

add("code", r'''
def group_for_size(size):
    return GROUPS[1] if size < 100 * 1024 else GROUPS[2] if size < 1024**2 else GROUPS[3]


def common_fct_metrics(scenario, load, flows, runs):
    """Use one cohort per case, shared by every available, eligible policy."""
    names = [a for a in ALGORITHMS if a in runs and runs[a]["eligible"]]
    cohort = dict(scenario=scenario, workload=WORKLOAD, load=load,
                  available_algorithms=";".join(runs), compared_algorithms=";".join(names),
                  input_flows=len(flows), shared_flows=0, excluded_flows=len(flows), status="withheld")
    if not set(BASELINES).issubset(names) or not any(a in RTT_POLICIES for a in names):
        cohort["reason"] = "Needs both baselines and at least one structurally valid RTT run"
        return cohort, [], {}
    indices = set.intersection(*(set(runs[a]["fcts"]) for a in names))
    cohort.update(shared_flows=len(indices), excluded_flows=len(flows) - len(indices),
                  status="complete cohort" if len(indices) == len(flows) else "diagnostic subset",
                  reason="" if indices else "No common verified completed flows")
    metrics, series = [], {}
    for group in GROUPS:
        chosen = sorted(f["index"] for f in flows if f["index"] in indices and
                        (group == GROUPS[0] or group_for_size(f["size"]) == group))
        arrays = {a: np.array([runs[a]["fcts"][i] for i in chosen], dtype=float) for a in names}
        series[group] = arrays
        if not chosen:
            continue
        for a, values in arrays.items():
            metrics.append(dict(scenario=scenario, workload=WORKLOAD, load=load, algorithm=a,
                                size_group=group, n=len(chosen), mean_fct_ms=float(values.mean()),
                                p99_fct_ms=float(np.quantile(values, 0.99)),
                                mean_relative_to_ecmp=float(values.mean() / arrays["ecmp"].mean()),
                                mean_relative_to_conga=float(values.mean() / arrays["conga"].mean()),
                                p99_relative_to_ecmp=float(np.quantile(values, .99) / np.quantile(arrays["ecmp"], .99)),
                                p99_relative_to_conga=float(np.quantile(values, .99) / np.quantile(arrays["conga"], .99)),
                                excluded_input_flows=cohort["excluded_flows"]))
    return cohort, metrics, series


def collect_available_results():
    """Discover RTT cases first; validate only their matching baseline loads."""
    inventory, issues, runs, summaries, metrics, cohorts, series = [], [], {}, [], [], [], {}
    for scenario in SCENARIOS:
        for load in sorted(LOADS[scenario]):
            states = {}
            for a in ALGORITHMS:
                state, detail = available_file_set(report_path(scenario, load, a))
                item = dict(scenario=scenario, workload=WORKLOAD, load=load, algorithm=a,
                            availability=state, detail=detail, analyzed=False,
                            report=str(report_path(scenario, load, a)))
                inventory.append(item)
                states[a] = item
            if not any(states[a]["availability"] != "pending" for a in RTT_POLICIES):
                continue
            for a, state in states.items():
                if state["availability"] not in ("available", "pending"):
                    issues.append(issue_row(scenario, load, a, "file availability", state["detail"]))
            if not any(states[a]["availability"] == "available" for a in RTT_POLICIES):
                continue
            trace = INPUT_DIR / f"{WORKLOAD}_load_{load}.csv"
            try:
                before = snapshot([trace])
                flows = checked.read_trace(trace)
                if snapshot([trace]) != before:
                    raise ValueError("Input trace changed while being read")
            except (OSError, ValueError, TypeError, ArithmeticError) as error:
                issues.append(issue_row(scenario, load, "input", "trace", str(error)))
                continue
            case_runs = {}
            for a in ALGORITHMS:
                if states[a]["availability"] != "available":
                    continue
                try:
                    run = inspect_available_run(scenario, load, a, flows)
                except (OSError, ValueError, TypeError, KeyError, ArithmeticError, RuntimeError) as error:
                    states[a].update(availability="unreadable or changing", detail=str(error))
                    issues.append(issue_row(scenario, load, a, "file", str(error)))
                    continue
                states[a]["analyzed"] = True
                runs[scenario, load, a] = run
                case_runs[a] = run
                summaries.append(run["summary"])
                issues.extend(run["issues"])
            cohort, case_metrics, case_series = common_fct_metrics(scenario, load, flows, case_runs)
            cohorts.append(cohort)
            metrics.extend(case_metrics)
            series[scenario, load] = case_series
    return dict(inventory=inventory, issues=issues, runs=runs, summaries=summaries,
                metrics=metrics, cohorts=cohorts, series=series)
''')

add("markdown", r'''
## Figures and interpretation

- **Delivery:** exact-size flow percentage, missing payload bytes, and flows with
  validation issues. Unknown receive counts stay unavailable rather than becoming zero.
- **FCT:** overall mean, mean/p99 by size, ECMP-normalized mean by size,
  CONGA-normalized overall mean, and per-load CDFs. The same common cohort feeds
  all FCT figures at a given load; `cohorts.csv` records its size.
- **Loss and queues:** forward FlowMonitor loss, total root FqCoDel drops,
  root drops per delivered MiB, and device queue drops. These counters measure
  different stages; do not add them as if they were disjoint losses. Queue tables
  and drop reasons are also exported for diagnosis.
- **Utilization:** bytes sent during **0–5 s**, divided by each directed link's
  configured capacity. The reduced link uses **5 Gb/s** for both drivers. This
  avoids RTT's existing nominal-capacity reporting error. Reported and recalculated
  values are both saved; a mismatch is a logging issue, not a payload failure.

A higher mean or p99 is a performance observation, not by itself a routing bug.
Check missing bytes, validation errors, loss, and queue drops together. A filename
does not prove that TCP settings, routing seed, or source-code revision matched;
these should be the corresponding five-second runs. This notebook cannot infer
unrecorded command-line overrides or the cause of a failure from aggregate counters.
''')

add("code", r'''
def style(a):
    return {k: POLICIES[a][k] for k in ("label", "color", "marker", "linestyle")}


def save_figure(fig, directory, name):
    directory.mkdir(parents=True, exist_ok=True)
    fig.savefig(directory / f"{name}.png", dpi=200, bbox_inches="tight")
    fig.savefig(directory / f"{name}.svg", bbox_inches="tight")
    if SHOW_FIGURES:
        plt.show()
    plt.close(fig)


def finish_figure(fig, axes, directory, name, title):
    handles, labels = {}, {}
    for ax in np.asarray(axes, dtype=object).flat:
        hs, ls = ax.get_legend_handles_labels()
        for h, label in zip(hs, ls):
            handles[label], labels[label] = h, label
    if handles:
        # One-row figures need more space below their x-axis labels. Their
        # legends otherwise overlap the labels in the saved PNG/SVG exports.
        legend_y = -0.20 if np.asarray(axes, dtype=object).ndim == 1 else -0.08
        fig.legend(list(handles.values()), list(labels.values()), loc="lower center",
                   bbox_to_anchor=(0.5, legend_y), ncol=3, fontsize=8)
    fig.suptitle(title, weight="bold")
    save_figure(fig, directory, name)


def draw_series(ax, rows, loads, field):
    """NaN at missing loads prevents a line from bridging absent results."""
    for a in ALGORITHMS:
        indexed = {r["load"]: r for r in rows if r["algorithm"] == a}
        values = [indexed.get(load, {}).get(field, np.nan) for load in loads]
        if any(math.isfinite(v) for v in values):
            ax.plot(np.array(loads) / 10, values, **style(a), linewidth=1.8)
    ax.set_xlabel("Target offered load")
    ax.set_xticks(np.array(loads) / 10)


def plot_scenario(result, scenario, directory):
    summaries = [r for r in result["summaries"] if r["scenario"] == scenario]
    if not summaries:
        return
    # Include intervening absent loads as gaps, but no empty future-load tail.
    loads = list(range(min(r["load"] for r in summaries), max(r["load"] for r in summaries) + 1))
    metrics = [r for r in result["metrics"] if r["scenario"] == scenario]
    diagnostic = any(r["excluded_flows"] for r in result["cohorts"] if r["scenario"] == scenario)
    title = f"{scenario.upper()} / {WORKLOAD}"
    fct_title = title + (" / diagnostic: see excluded flows in cohorts.csv" if diagnostic else " / common verified flows")

    fig, axes = plt.subplots(1, 3, figsize=(15, 4.2), layout="constrained")
    for ax, field, label in zip(axes, ["exact_percent", "missing_payload_bytes", "flows_with_issues"],
                               ["Exact-size flows (%)", "Missing application bytes", "Flows with validation issues"]):
        draw_series(ax, summaries, loads, field)
        ax.set_ylabel(label)
    axes[0].set_ylim(0, 101)
    axes[1].set_yscale("symlog", linthresh=1)
    axes[2].set_yscale("symlog", linthresh=1)
    finish_figure(fig, axes, directory, "payload_delivery_vs_load", title + ": delivery checks")

    fig, axes = plt.subplots(2, 2, figsize=(12, 8), layout="constrained")
    fields = [("forward_loss_percent", "Forward TCP loss (%)"), ("root_queue_disc_drops", "Root queue-disc drops"),
              ("root_drops_per_delivered_mib", "Root drops / delivered MiB"), ("device_queue_drops", "Device queue drops")]
    for ax, (field, label) in zip(axes.flat, fields):
        draw_series(ax, summaries, loads, field)
        ax.set_ylabel(label)
        ax.set_ylim(bottom=0)
    finish_figure(fig, axes, directory, "packet_loss_and_queue_drops", title + ": loss and queues")
    if not metrics:
        return

    fig, axes = plt.subplots(1, 2, figsize=(12, 4.2), layout="constrained")
    all_rows = [r for r in metrics if r["size_group"] == GROUPS[0]]
    draw_series(axes[0], all_rows, loads, "mean_fct_ms")
    draw_series(axes[1], all_rows, loads, "mean_relative_to_conga")
    axes[0].set(ylabel="Mean application FCT (ms)", title="Overall mean FCT", yscale="log")
    axes[1].set(ylabel="Mean FCT / CONGA mean FCT", title="Overall mean normalized to CONGA")
    axes[1].axhline(1, color="#222222", linestyle=":", linewidth=1)
    axes[1].set_ylim(bottom=0)
    finish_figure(fig, axes, directory, "overall_mean_fct_vs_load", fct_title)

    fig, axes = plt.subplots(2, 3, figsize=(15, 7), layout="constrained")
    for col, group in enumerate(GROUPS[1:]):
        rows = [r for r in metrics if r["size_group"] == group]
        for ax, field, label in [(axes[0, col], "mean_fct_ms", "Mean application FCT (ms)"),
                                 (axes[1, col], "p99_fct_ms", "p99 application FCT (ms)")]:
            draw_series(ax, rows, loads, field)
            ax.set(ylabel=label, yscale="log")
        axes[0, col].set_title(group)
    finish_figure(fig, axes, directory, "fct_vs_load", fct_title)

    fig, axes = plt.subplots(1, 3, figsize=(15, 4.2), layout="constrained")
    for ax, group in zip(axes, GROUPS[1:]):
        draw_series(ax, [r for r in metrics if r["size_group"] == group], loads, "mean_relative_to_ecmp")
        ax.axhline(1, color="#222222", linestyle=":", linewidth=1)
        ax.set(title=group, ylabel="Mean FCT / ECMP mean FCT", ylim=(0, None))
    finish_figure(fig, axes, directory, "normalized_mean_fct_vs_load", fct_title)


def plot_case(result, scenario, load, directory):
    groups = result["series"].get((scenario, load), {})
    cohort = next((r for r in result["cohorts"] if r["scenario"] == scenario and r["load"] == load), {})
    title = f"{scenario.upper()} / {WORKLOAD} / load {load / 10:g}"
    if any(len(values) for arrays in groups.values() for values in arrays.values()):
        fig, axes = plt.subplots(1, 3, figsize=(15, 4.2), layout="constrained")
        for ax, group in zip(axes, GROUPS[1:]):
            arrays = groups.get(group, {})
            n = 0
            for a, values in arrays.items():
                n = len(values)
                if n:
                    ax.step(np.sort(values), np.arange(1, n + 1) / n, where="post",
                            **{k: v for k, v in style(a).items() if k != "marker"})
            ax.set(xlabel="Application FCT (ms)", ylabel="Cumulative fraction",
                   title=f"{group}\nn = {n:,} per policy", xscale="log", ylim=(0, 1.02))
        finish_figure(fig, axes, directory, "fct_cdf",
                      title + f" / {cohort.get('status', '')}; excluded {cohort.get('excluded_flows', 0):,} input flows")

    names = [a for a in ALGORITHMS if (scenario, load, a) in result["runs"]]
    links = [f"Leaf {leaf} -> Spine {spine}" for leaf in range(LEAF_COUNT) for spine in range(SPINE_COUNT)]
    matrix = np.full((len(links), len(names)), np.nan)
    for col, a in enumerate(names):
        for row in result["runs"][scenario, load, a]["utilization"]:
            matrix[links.index(row["link"]), col] = row["utilization_percent"]
    if names and np.isfinite(matrix).any():
        fig, ax = plt.subplots(figsize=(max(8, 2 * len(names)), 4.5), layout="constrained")
        cmap = plt.get_cmap("YlGnBu").copy()
        cmap.set_bad("#eeeeee")
        im = ax.imshow(np.ma.masked_invalid(matrix), cmap=cmap, vmin=0, vmax=max(100, np.nanmax(matrix)))
        ax.set(xticks=range(len(names)), xticklabels=[POLICIES[a]["label"] for a in names],
               yticks=range(len(links)), yticklabels=links, title="Leaf-to-spine utilization, 0-5 s")
        ax.tick_params(axis="x", rotation=25)
        for row in range(len(links)):
            for col in range(len(names)):
                value = matrix[row, col]
                ax.text(col, row, f"{value:.1f}%" if np.isfinite(value) else "n/a", ha="center", va="center",
                        color="white" if np.isfinite(value) and value > 65 else "black", fontsize=8)
        fig.colorbar(im, ax=ax, label="Individual link utilization (%)")
        fig.suptitle(title, weight="bold")
        save_figure(fig, directory, "uplink_utilization")
''')

add("markdown", r'''
## Read available outputs, validate, and export

Run the next cell after reviewing the configuration. It creates:

```text
analysis_rtt_available_cdf_10gbps_5s/<ENT-or-DM>/<timestamp>/
    configuration.json
    availability.csv          # Includes pending policies and loads
    issues.csv                # File, flow, queue, and utilization findings
    run_summary.csv
    cohorts.csv               # Shared and excluded flow counts per case
    fct_summary.csv           # Mean/p99 and ratios to both baselines
    sym/ or asym/
        summary/              # Per-flow checks, faulty rows, queues, and utilization
        <figures spanning available loads>
        load_1/, load_2/, ...  # CDFs and utilization heatmaps
```

Read `flow_issues.csv` to identify a short flow by its original trace index,
expected/received byte counts, and source/destination. `issues.csv` also retains
the category, so a utilization calculation warning is not confused with failed
payload delivery. FCT values include completions during the drain period.
''')

add("code", r'''
result = collect_available_results()
OUTPUT_DIR.mkdir(parents=True, exist_ok=False)
configuration = dict(workload=WORKLOAD, scenarios=SCENARIOS, loads=LOADS, algorithms=ALGORITHMS,
                     servers_per_leaf=SERVER_COUNT, leaves=LEAF_COUNT, spines=SPINE_COUNT,
                     input_dir=str(INPUT_DIR), sim_root=str(SIM_ROOT), run_label_utc=RUN_LABEL,
                     utilization_window_s=[UTIL_START_S, UTIL_END_S], fabric_capacity_gbps=FABRIC_CAPACITY_GBPS,
                     asymmetric_link=list(ASYM_LINK), asymmetric_capacity_gbps=ASYM_CAPACITY_GBPS,
                     fct_metric="application", cohort="common verified completed flows per available case")
(OUTPUT_DIR / "configuration.json").write_text(json.dumps(configuration, indent=2) + "\n")
csv_write(OUTPUT_DIR / "availability.csv", result["inventory"])
csv_write(OUTPUT_DIR / "issues.csv", result["issues"],
          ["scenario", "workload", "load", "algorithm", "category", "trace_index", "issue"])
csv_write(OUTPUT_DIR / "run_summary.csv", result["summaries"])
csv_write(OUTPUT_DIR / "cohorts.csv", result["cohorts"])
csv_write(OUTPUT_DIR / "fct_summary.csv", result["metrics"])

display(Markdown("### Availability"))
availability_rows = []
for scenario in SCENARIOS:
    for load in sorted(LOADS[scenario]):
        row = dict(scenario=scenario, load=load / 10)
        for item in result["inventory"]:
            if item["scenario"] == scenario and item["load"] == load:
                row[item["algorithm"]] = "analyzed" if item["analyzed"] else item["availability"]
        availability_rows.append(row)
show_table(availability_rows, ["scenario", "load", *ALGORITHMS], limit=30)

display(Markdown("### Delivery and validation"))
show_table(result["summaries"], ["scenario", "load", "algorithm", "input_flows", "exact_flows",
                               "verified_flows", "undersized_flows", "oversized_flows", "missing_flows",
                               "missing_payload_bytes", "flows_with_issues", "forward_lost_packets",
                               "root_queue_disc_drops"], limit=60)
if result["issues"]:
    counts = Counter(r["category"] for r in result["issues"])
    print("Findings by category:", dict(counts))
    show_table(result["issues"], ["scenario", "load", "algorithm", "category", "trace_index", "issue"])
else:
    print("No validation issues found in the runs analyzed." if result["summaries"] else "No complete RTT output sets available yet. No comparisons were made.")

display(Markdown("### FCT populations and comparisons"))
show_table(result["cohorts"], ["scenario", "load", "compared_algorithms", "input_flows", "shared_flows", "excluded_flows", "status", "reason"])
show_table([r for r in result["metrics"] if r["size_group"] == GROUPS[0]],
           ["scenario", "load", "algorithm", "n", "mean_fct_ms", "p99_fct_ms",
            "mean_relative_to_ecmp", "mean_relative_to_conga", "p99_relative_to_conga"], limit=60)

for scenario in SCENARIOS:
    directory = OUTPUT_DIR / scenario
    selected = [(key, run) for key, run in result["runs"].items() if key[0] == scenario]
    if not selected:
        continue
    flow_rows = [r for _, run in selected for r in run["rows"]]
    csv_write(directory / "summary/flow_checks.csv", flow_rows)
    csv_write(directory / "summary/flow_issues.csv", [r for r in flow_rows if r["issues"]], list(flow_rows[0]))
    csv_write(directory / "summary/uplink_utilization.csv", [r for _, run in selected for r in run["utilization"]],
              ["scenario", "workload", "load", "algorithm", "link", "bytes", "capacity_gbps",
               "utilization_percent", "reported_utilization_percent"])
    for marker, name, fields in [
        (ROOT_MARKER, "root_queue_disc_drops", ["NodeId", "DeviceId", "IP Address", "QueueDiscType", "DroppedPackets", "DroppedBeforeEnqueue", "DroppedAfterDequeue", "DroppedBytes"]),
        (DEVICE_MARKER, "device_queue_drops", ["NodeId", "DeviceId", "IP Address", "DroppedPackets"]),
        (REASON_MARKER, "root_drop_reasons", ["NodeId", "DeviceId", "IP Address", "Stage", "Reason", "DroppedPackets"]),
    ]:
        table = [dict(scenario=scenario, workload=WORKLOAD, load=key[1], algorithm=key[2], **r)
                 for key, run in selected for r in run["sections"].get(marker, [])]
        csv_write(directory / f"summary/{name}.csv", table,
                  ["scenario", "workload", "load", "algorithm", *fields])
    plot_scenario(result, scenario, directory)
    if MAKE_PER_LOAD_FIGURES:
        for load in sorted({key[1] for key, _ in selected}):
            plot_case(result, scenario, load, directory / f"load_{load}")

print(f"Analyzed {len(result['runs'])} available runs. Reports and figures: {OUTPUT_DIR}")
print("After more simulations finish, rerun all cells to create a fresh comparison snapshot.")
''')

notebook = dict(cells=cells, metadata={"kernelspec": {"display_name": "Python 3", "language": "python", "name": "python3"},
                                     "language_info": {"name": "python", "version": "3.12.3"}}, nbformat=4, nbformat_minor=5)
destination = ROOT / "8_hosts_v9(prob1)/compare_rtt_available_cdf_10gbps_5s.ipynb"
destination.write_text(json.dumps(notebook, indent=1, ensure_ascii=False) + "\n")
print(destination)
