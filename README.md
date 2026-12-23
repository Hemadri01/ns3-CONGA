# CONGA and RTT routing experiments in ns-3.48

This is my modified ns-3.48 source tree for multipath routing experiments in a
small data-center leaf-spine network. It contains my CONGA and RTT-routing
implementations, a per-flow ECMP baseline, traffic generators, batch scripts,
analysis notebooks, and investigation notes.

This work extends my master's thesis, *Load Balancing in Data Center Networks*.
The thesis mainly studied whether Power of Two Choices could improve CONGA.
It did not show a consistent improvement. Near the end, I proposed RTT-based
path selection as another direction. This repository implements and evaluates
that idea in ns-3. The CDF experiments use a smaller topology than the CONGA
paper and do not reproduce its full evaluation. The results need further
testing across workloads, seeds, and larger topologies.

> **CSV files:** Generated workload and simulation CSVs are not included. The
> DM and ENT CDF definitions are included as text files, and the generator here
> can create those workloads. Run the simulations to create the CSV results
> needed by the analysis notebooks. The earlier TrafPy-derived traces are
> separate: this generator does not create them. The [TrafPy fork](https://github.com/Hemadri01/trafpy)
> has the associated generation notebooks, but not the original generated
> CSVs. Re-running those notebooks may generate new traces, but it will not
> restore the exact historical runs.

## What is in this repository

| Path | Contents |
| --- | --- |
| `src/conga-routing/` | CONGA routing model and supporting code |
| `src/rtt-routing/` | RTT-aware routing model, RTT tag, and tests |
| `scratch/Conga_ECMP.cc` | CONGA and ECMP experiment driver |
| `scratch/rtt_1.cc` | RTT-routing experiment driver |
| `scratch/cdf_generator.cc` | DM/ENT CDF workload generator |
| `scratch/DM_CDF.txt`, `scratch/ENT_CDF.txt` | CDF definitions used by the traffic generator |
| `scratch/trace-delivery.h` | Per-flow application-payload measurement shared by the drivers |
| `investigation/` | Debugging reports, focused reproductions, and retained diagnostic material |
| `8_hosts_v9(prob1)/` | Analysis notebooks and, when retained, the original workload traces and figures |
| `conga_*_cdf_10gbps_5s*.sh`, `rtt_*_cdf_10gbps_5s*.sh` | Batch runners for generated 10 Gbit/s workloads |

## Related repositories

- [RTT-aware routing showcase](https://github.com/Hemadri01/rtt-aware-routing)
  describes the research motivation, routing design, implementation, results,
  and limitations. This repository contains the full ns-3.48 implementation
  and experiment code.
- [TrafPy fork](https://github.com/Hemadri01/trafpy) contains the TrafPy fork
  and notebooks used to generate the earlier TrafPy-derived traffic traces.

## Algorithms

### Per-flow ECMP

The ECMP baseline hashes a flow's TCP/IP tuple onto an equal-cost route. The
path remains stable for that flow. ECMP is useful as a simple baseline, but it
does not use congestion feedback when choosing a route.

### CONGA

CONGA uses congestion information measured at a leaf and feedback from the
destination leaf to select paths for flowlets. A flowlet is a burst separated
from the next burst by an idle interval. The experiment driver exposes CONGA
and comparison modes through `Conga_ECMP.cc`; the automation scripts use
`Conga` and `ECMP` for the main comparisons. CONGA uses a 500 microsecond
flowlet timeout in the CDF batch scripts.

**Operating-rate note:** In this project, CONGA did not behave reliably in the
100 Mbps experiments. Its flowlet and queueing parameters were intended for a
gigabit-rate data-center fabric; scaling the links down while retaining those
timing assumptions produced long queues, packet drops, unfinished flows, and
misleading FCT comparisons. The current CDF comparison uses 10 Gbps links,
which matches the intended operating scale much better. The earlier 100 Mbps
results are useful for diagnosing the setup, but should not be read as a fair
test of CONGA at its intended scale.

For an asymmetric fabric, the CONGA congestion metric must use the physical
capacity of each link. The scripts set `congaAwareAsym=true`. If a 50 Mbps link
is described to the metric as 100 Mbps, its congestion is underreported.
That specific configuration also caused queue overload and unfinished flows
in the social-media load-0.7 test. The asymmetric scripts now enable capacity
awareness. This separate configuration bug was fixed in addition to moving
the main comparisons to gigabit-rate links. Results produced with the old
capacity-unaware setting should not be compared as if they represented the
corrected setup.

### RTT-aware routing

The RTT model records path-associated packet timing information, updates a
smoothed RTT estimate, and uses the estimates when selecting a path at a
flowlet boundary. Packet tags carry the timing and path metadata inside the
simulator. They are ns-3 metadata, not a new on-wire header or TCP timestamp
option implementation.

The experiment smoothing factor is `alpha = 0.125`. The RTT driver includes
these policies:

| Mode | Selection rule |
| --- | --- |
| `WEIGHTED_ECMP` | Select a path probabilistically using its RTT relative to the other candidate paths |
| `POWER_OF_2_RANDOM` | Sample two paths and select the one with lower estimated RTT |
| `POWER_OF_2_TOP2` | Select from the two paths with the lowest estimated RTT |
| `LOWEST_RTT` | Select the path with the lowest estimated RTT |

The main RTT batch set runs weighted RTT routing with both fixed and
RTT-derived flowlet timeouts. It runs Random-Two with the RTT-derived timeout.
In earlier 100 Mbps experiments, the 500 microsecond fixed-timeout Random-Two
variant caused heavy queue drops, TCP retransmissions, and unfinished flows.
It is excluded from the standard batch scripts. This observation belongs to
the low-rate setup; the fixed-timeout Random-Two combination has not been
validated in the current 10 Gbps batch set.

## Building

Use the normal ns-3 build wrapper from this directory. A C++ compiler, CMake,
and the usual ns-3 build dependencies must be installed.

```bash
./ns3 configure --enable-examples --enable-tests
./ns3 build
```

The routing drivers can then be run using the `ns3 run` commands below. The
batch scripts also invoke the wrapper and compile targets as needed.

## Generating traffic without checked-in CSVs

The CDF generator makes deterministic cross-leaf Poisson workloads from the
included `DM_CDF.txt` and `ENT_CDF.txt` distributions. The normal 10 Gbit/s
generator uses 30-second flow-arrival windows for loads 0.1-0.4 and 15-second
windows for loads 0.5-0.9. To generate the shorter 5-second workloads used by
the current batch scripts, run:

```bash
./generate_cdf_traffic_10gbps_5s.sh
```

By default, traces are written under `cdf_traffic_10gbps_5s/`. Each generated
trace is a CSV with the columns `index,flow_id,sn,dn,flow_size,event_time`.
The generator also writes a manifest with workload-generation parameters.
These are generated artifacts; they do not need to be committed.

The generator scripts use four servers per leaf by default. The experiment
drivers' built-in default is two servers per leaf, so a directly launched
driver must be given `--serverCount=4` to match these traces. The batch scripts
already pass four. Keep the topology and link capacities used to generate a
trace consistent with those passed to the driver; for the defaults here that
means two leaves, two spines, one parallel link per leaf-spine pair, and
10 Gbit/s spine-leaf and server-leaf links. The trace manifest records the
generation settings.

To generate the longer-window 10 Gbit/s traces instead:

```bash
./generate_cdf_traffic_10gbps.sh
```

The generator's defaults and environment-variable controls are in
`generate_cdf_traffic_10gbps.sh`. Keep the generated trace files unchanged
when comparing algorithms so each algorithm sees the same arrivals and flow
sizes.

## Running the routing experiments

The following scripts run one workload family in a chosen topology. The
scripts process loads sequentially and write results beneath the repository
root. Give them the workload name `DM` or `ENT`.

### CONGA and ECMP

Run both modes for every configured load:

```bash
./conga_sym_cdf_10gbps_5s_all.sh ENT both
./conga_asym_cdf_10gbps_5s_all.sh ENT both
```

Replace `ENT` with `DM` to use the other CDF. To run one routing mode only,
use `Conga` or `ECMP` as the second argument. The symmetric scripts cover
loads 0.1-0.9; the asymmetric scripts cover loads 0.1-0.7.

### RTT routing

The RTT scripts accept the workload and a mode group:

```bash
./rtt_sym_cdf_10gbps_5s_all.sh ENT 1
./rtt_asym_cdf_10gbps_5s_all.sh ENT 1
```

Choose `1` for `WEIGHTED_ECMP` with fixed and RTT-derived timeout variants.
Choose `2` for `POWER_OF_2_RANDOM` with the RTT-derived timeout. Symmetric
scripts cover loads 0.1-0.9 and asymmetric scripts cover loads 0.1-0.7. Run
`DM` instead of `ENT` to use the DM workloads.

The symmetric and asymmetric variants are separate because the latter reduces
one spine-leaf link to half capacity. The scripts share their relevant TCP
settings, including SACK enabled, a 3000 ms connection timeout, and a 30-second
drain interval. The current machine used for the longer experiments was a Dell
Vostro laptop with an Intel i5-1235U and 16 GB RAM. Runs can take many hours;
some high-load experiments have exceeded 24 hours. The 10 Gbit/s setting is a
simulated link rate and does not make simulation time run at real network
speed.

### Direct driver commands

For a one-off run, first generate the input trace, then pass it to a driver.
For example:

```bash
./ns3 run "scratch/Conga_ECMP \
  --runMode=Conga \
  --serverCount=4 \
  --spineCount=2 \
  --leafCount=2 \
  --linkCount=1 \
  --spineLeafCapacity=10 \
  --leafServerCapacity=10 \
  --inputFile=cdf_traffic_10gbps_5s/ENT_load_1.csv \
  --outputFile=conga_example.csv"
```

To run per-flow ECMP, replace `--runMode=Conga` with `--runMode=ECMP`.
To run weighted RTT routing:

```bash
./ns3 run "scratch/rtt_1 \
  --runMode=WEIGHTED_ECMP \
  --serverCount=4 \
  --spineCount=2 \
  --leafCount=2 \
  --linkCount=1 \
  --spineLeafCapacity=10 \
  --leafServerCapacity=10 \
  --inputFile=cdf_traffic_10gbps_5s/ENT_load_1.csv \
  --outputFile=rtt_example.csv"
```

The drivers accept topology, capacity, TCP, timeout, and output options. See
their command-line descriptions (`--help`) and
`scratch/ROUTING_EXPERIMENTS.md` for the currently documented options. For
batch comparisons, prefer the scripts above because they set matching
experiment parameters explicitly.

## Outputs and checking flow sizes

The primary result CSVs contain network-level measurements. When per-flow
delivery tracing is enabled, `Conga_ECMP` also writes `<output>.flows.csv` and
an audit sidecar. The sidecar compares requested trace payload with bytes
accepted by TCP and received by `PacketSink`; the audit helps distinguish
application delivery from IP-level counters. The batch scripts enable this
measurement. `FlowMonitor` `txBytes` and `rxBytes` are IP-level counters that
include protocol headers and retransmissions, so they are not a valid direct
check of application payload size.

Use the delivery checker to verify a run:

```bash
python3 investigation/check-delivery.py --require-complete \
  cdf_traffic_10gbps_5s/ENT_load_1.csv \
  conga_sym_cdf_10gbps_5s/ENT_load_1_Conga.csv.flows.csv
```

It checks that each input row has one corresponding result, the requested
payload matches the delivered application bytes, and completion status is
consistent. An incomplete flow is not the same as a malformed input trace;
inspect the simulator deadline, queue drops, TCP retries, and flow's final
payload before deciding why it stopped.

`Conga_ECMP` can disable the per-flow delivery sidecar with
`--traceDelivery=false` to measure the cost of that instrumentation. Keep it
enabled when checking whether flows transferred the requested payload. The
RTT driver has optional application event tracing for focused diagnosis; it
is disabled unless an event-trace path is supplied.

## What the investigations established

While debugging the port and experiments, I found issues in the TCP code,
measurement, and experiment setup. Moving the main experiments from 100 Mbps
to 10 Gbps addressed the scale mismatch for CONGA. I also made the code and
configuration corrections described below.

### Resolved: delayed SYNs and oversized application payloads

The earlier 100 Mbps experiment used a 5 ms TCP connection timeout, much
shorter than queue delays on its scaled 50 Mbps asymmetric link. In one
reproduction, the original SYN waited about 2.6 ms in the root queue disc and
15.9 ms in the point-to-point device queue. Its SYN+ACK returned about
19.2 ms after the original SYN was sent. TCP had already retried the SYN over
another path. The delayed original SYN could then establish another passive
connection, resulting in application payload being delivered twice. This was
an interaction between the low-rate setup and its too-short timeout.

The run configuration was corrected to use a 3000 ms TCP connection timeout,
and the main comparison was moved to gigabit-rate links. For the reproduced
6000-flow workload, the corrected timeout removed the oversized payloads.
With SACK enabled and a 30-second drain, all 6000 flows delivered their
requested payload. The batch scripts retain those TCP settings. The code-level
TCP fixes below address separate porting defects.

### Resolved: premature experiment shutdown

The investigated legacy setup stopped sender applications before the
simulation deadline, leaving four large flows short. The drivers now expose
`drainTime` and calculate an end time that allows at least the configured
drain while accounting for the workload's last flow start. With the validated
30-second drain, those four flows completed. Delivery sidecars remain useful
for checking completion in other workloads and configurations.

### Resolved: reproduced TCP transmit-buffer assertions

Two TCP transmit-buffer failure paths were reproduced while porting to
ns-3.48. With SACK enabled, a delayed SACK could arrive after cumulative
acknowledgment had emptied the sent list. `TcpTxBuffer::Update()` was corrected
to handle that empty-list case safely. With SACK disabled, a FIN carrying an
advancing ACK could close the peer without applying that ACK to the sender's
transmit buffer. FIN processing was corrected so a valid advancing ACK is
applied before close-state handling. Focused regressions cover both fixes, and
the reported validation ran 43 TCP test suites successfully. These fixes
address the reproduced assertions; other TCP corner cases have not been
exhaustively tested.

### Resolved: flow-size measurement gap

FlowMonitor reports IP-level bytes, not the application's requested payload.
TCP/IP headers, acknowledgments, retransmissions, and reverse-direction flows
make those counters unsuitable for checking a trace's application flow size.
The per-flow PacketSink delivery record and checker were added so requested
payload and received application bytes can be compared directly. The checker
was used to find the timeout and deadline problems described above. The
measurement gap is addressed in the current experiment drivers; FlowMonitor
remains useful for IP-level network statistics.

### Resolved: RTT timestamp overflow

The first RTT-tag port stored nanosecond timestamps in signed 32-bit integers.
That representation overflowed after roughly 2.147 seconds, corrupting RTT
samples in longer simulations. The tag now uses 64-bit timestamp storage, and
a focused round-trip test at 3 seconds covered the fix.

### Resolved: capacity-unaware asymmetric CONGA configuration

In the social-media load-0.7 reproduction, CONGA's capacity-unaware estimate
treated a physical 50 Mbps link as 100 Mbps. That underreported congestion,
kept selecting the overloaded path, and led to queue drops, TCP retries, and
unfinished flows. The default and asymmetric scripts now enable
`congaAwareAsym`. This fixed the reproduced case: all 6000 flows completed in
the corrected CONGA run, as they did in the ECMP comparison. Results from the
old capacity-unaware configuration are historical and should not be treated
as results from the corrected setup.

### Addressed in the experiment set: fixed-timeout Random-Two RTT

The tested `POWER_OF_2_RANDOM` configuration with a fixed 500 microsecond
flowlet timeout produced many queue drops and unfinished TCP flows. The
RTT-derived timeout version did not show those short-flow failures in the
scanned results. The standard scripts now omit that combination and use the
RTT-derived timeout for Random-Two. The fixed option remains available for
explicit experiments; the unsuitable batch combination is not part of the
normal run set.

## Results and limits

The results include TrafPy-derived traces and synthetic DM/ENT CDF traffic.
The current CDF batch scripts use 10 Gbps links. CONGA was unreliable in the
earlier 100 Mbps runs with its data-center flowlet and queueing parameters, so
I use those runs to document the low-rate behavior rather than as the main
comparison. I digitized the CDF points from plots in the CONGA paper, but these
experiments use a different topology, scale, and simulation duration; they do
not reproduce the paper's full evaluation or establish its results.

Earlier comparisons showed that standalone per-flow ECMP can perform
differently from the ECMP-like mode used in my thesis experiments. I now
compare symmetric and asymmetric fabrics separately and enable capacity-aware
CONGA for asymmetric runs. I examine flow completion, delivered application
bytes, packet loss, queue drops, utilization, and FCT separately because they
describe different parts of a run.

I ran these simulations on my laptop; some high-load runs took more than 24
hours. The current results are single-run experiments on a small topology and
are not confidence-interval measurements. The next validation step is to run
at a larger scale closer to the CONGA evaluation and compare against its
published behavior. Repeated runs with multiple seeds are also needed before
treating small performance differences as robust.

The plots can be committed as image files without the raw CSVs, but the
underlying per-flow data then cannot be checked from the repository. To
recreate them, generate the CDF traces and rerun the simulations before using
the notebooks.

## Why the thesis work was not submitted as a paper

The thesis did not find that the tested Power of Two Choices variants
consistently improved CONGA. Later comparisons exposed experiment issues,
including the mismatch between CONGA's data-center timing assumptions and the
100 Mbps setup, and showed that a standalone per-flow ECMP baseline could be
stronger than the baseline used in the thesis. The current 10 Gbps runs better
match CONGA's intended operating scale, but the topology is small and the
experiments are computationally expensive. I chose not to present the results
as a publication-ready conclusion before broader validation was complete.

I would like to explore periodic or load-triggered per-link RTT feedback for
RoCEv2/UDP. The design would need to associate feedback with paths and define
how and when RTT is measured; accurate measurements may depend on synchronized
clocks such as PTP. It could be studied alongside DCQCN and in-band telemetry
such as IOAM. This is a future research direction, not a feature implemented
or validated in this repository.

## AI assistance

I wrote and maintained the code, experiments, and analysis before using AI
assistance near the end of the project. I used AI to help troubleshoot some of
the issues documented above and to work on the documentation.

## Further reading

- [`scratch/ROUTING_EXPERIMENTS.md`](scratch/ROUTING_EXPERIMENTS.md) — driver
  options and experiment details.
- [`investigation/FINAL_REPORT.md`](investigation/FINAL_REPORT.md) — focused
  TCP, payload-size, delayed-SYN, and validation report.
- [`investigation/CONGA_ASYMMETRIC_CAPACITY_ROOT_CAUSE.md`](investigation/CONGA_ASYMMETRIC_CAPACITY_ROOT_CAUSE.md)
  — asymmetric CONGA capacity investigation.
- [`investigation/RTT_FIXED_TIMEOUT_EXCLUSION.md`](investigation/RTT_FIXED_TIMEOUT_EXCLUSION.md)
  — evidence behind excluding fixed-timeout Random-Two from normal batches.
- [`8_hosts_v9(prob1)/compare_rtt_available_cdf_10gbps_5s.ipynb`](8_hosts_v9%28prob1%29/compare_rtt_available_cdf_10gbps_5s.ipynb)
  — notebook for comparing available RTT results with CONGA and ECMP; it
  requires the corresponding locally generated CSV results.

## License

This source tree includes ns-3 and project-specific changes. See `LICENSE`
and the notices in individual files for the applicable licensing terms.
