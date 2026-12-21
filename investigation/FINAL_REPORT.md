# Final report: CONGA and RTT port investigation on ns-3.48

## Scope

This investigation examined the supplied custom CONGA and RTT routing port in
this ns-3.48 tree. The main goals were to explain TCP transmit-buffer crashes
and to compare requested trace payload sizes with delivered application payload.

The supplied custom ns-3.26 and ns-3.45 source trees were not available here.
Therefore, this report establishes behavior in the current ns-3.48 workspace;
it does not claim that every result was reproduced on those older versions.

The principal workload used for full-scale validation is:

```text
8_hosts_v9(prob1)/private_enterprise_load_7.csv
```

It has 6000 flows, four hosts per leaf, two leaves, two spines, 100 Mbps nominal
links, and an asymmetric 50 Mbps Leaf 0--Spine 0 link.

## Main conclusion

The remaining doubled-flow payloads and the observed later SACK assertion were
triggered by the experiment's custom 5 ms TCP connection timeout. This is not
the ns-3 default; `TcpSocket::ConnTimeout` defaults to 3 seconds.

The scaled topology can queue packets much longer than 5 ms. In the focused
case, an original SYN took 19.232 ms for its SYN+ACK to return. TCP retransmitted
the SYN after 5 ms through another path, then the original delayed SYN arrived
after the first short connection had already closed. That created a second
passive connection with the same four-tuple, and the original data was delivered
to the same PacketSink a second time.

Restoring the ordinary 3-second connection timeout eliminates payload overruns
and the observed SACK assertion for this workload. A sufficient drain period is
also necessary so large flows can finish before the sender applications stop.

## Why the first SYN was slow

The focused reproduction is trace row 739 (`flow_2832`), a 1325-byte flow from
host 3 to host 4. Its original SYN follows the congested Leaf 0--Spine 0 path.

| Time (s) | Event |
| ---: | --- |
| 0.603135340 | Source sends original SYN, IPv4 ID 84. |
| 0.603149980 | Leaf 0 root FqCoDel queue disc enqueues the SYN. |
| 0.605785447 | FqCoDel dequeues it to the Leaf 0 device 5 TxQueue. |
| 0.608135340 | The configured 5 ms connection timer sends SYN retry ID 106. |
| 0.608895 | Retry reaches the destination through Spine 1. |
| 0.609400247 | Retry's SYN+ACK reaches the source; application sends data ID 109. |
| 0.614400248 | The configured 5 ms data RTO retransmits that data as ID 110. |
| 0.614881528 | Data retry reaches the receiver and is delivered once. |
| 0.621714 | Original SYN finally leaves the Leaf 0 device TxQueue. |
| 0.621869 | Original SYN reaches the receiver. |
| 0.622367 | Original SYN's SYN+ACK reaches the source. |
| 0.627021047 | Original data ID 109 reaches the receiver and is delivered again. |

The original SYN spends 2.635467 ms in the automatically installed FqCoDel root
queue disc and 15.928790 ms in the 50 Mbps point-to-point device queue. It is
not lost and no network packet is duplicated.

The device queue is configured for 250 packets. At 50 Mbps, serializing 250
packets of roughly 1450 bytes can take about 58 ms. Thus 5 ms cannot be a safe
connection timeout for this scaled queue and link rate, even if it was suitable
for the original data-center-scale experiment.

## Payload-size results

All payload counts below come from PacketSink application accounting, checked
against `PacketSink::GetTotalRx()`. They are not FlowMonitor IP-byte counters.

| Configuration | Complete/exact | Short | Oversized | TCP assertion |
| --- | ---: | ---: | ---: | --- |
| SACK disabled, legacy 5 ms timeout, legacy deadline | 5797 | 106 | 97 | No |
| SACK disabled, 25 ms timeout, legacy deadline | 5977 | 13 | 10 | No |
| SACK disabled, 3000 ms timeout, legacy deadline | 5988 | 12 | 0 | No |
| SACK enabled, 3000 ms timeout, legacy deadline | 5996 | 4 | 0 | No |
| SACK enabled, 3000 ms timeout, `--drainTime=30` | 6000 | 0 | 0 | No |

The SACK-enabled 3000 ms run passes the simulated time at which the legacy 5 ms
run previously asserted in `TcpTxBuffer::Update`.

The four short flows in the SACK-enabled 3000 ms legacy-deadline run are large
transfers, not malformed trace rows or duplicate data:

| Trace row / flow | Requested bytes | Bytes at legacy stop | Completion with drain |
| --- | ---: | ---: | ---: |
| 603 / `flow_1` | 8,185,275 | 7,957,600 | 8.839 s |
| 1236 / `flow_0` | 8,193,925 | 7,239,400 | 8.976 s |
| 2548 / `flow_2` | 8,185,275 | 6,647,200 | 9.059 s |
| 5454 / `flow_3` | 6,264,375 | 5,801,600 | 8.902 s |

In the legacy setup, source applications stop at 8.780 s, 0.5 seconds before
the simulator stops at 9.280 s. The longer-drain run permits the sources to
continue and completes all four flows. It validates that these were truncated
by the experiment's application stop policy, not by a TCP delivery error.

## Code changes and instrumentation

No additional ns-3 TCP-model code was changed to address the delayed-SYN issue.
The experiment code has these optional controls in `scratch/Conga_ECMP.cc`:

- `--tcpConnTimeoutMs=N` overrides the connection timeout for an experiment.
  A negative value preserves the legacy 5 ms script behavior.
- `--applicationTrace=PATH` records application send and PacketSink receive
  events for the selected trace row.
- `--packetTrace=PATH` enables point-to-point ASCII packet tracing.
- `--queueTrace=PATH --traceIndex=N` records the selected TCP port entering and
  leaving root queue discs.
- `--fixedEndTime=N` keeps a fixed deadline while reducing a workload.

The application sidecar `<output>.flows.csv` records requested and delivered
payload by input trace row. Its audit file records sender-accepted payload,
PacketSink callback payload, and PacketSink total payload independently.

The current tree also contains earlier, separately validated port corrections:

1. `TcpTxBuffer::Update()` now safely handles a delayed SACK after all sent
   items were cumulatively acknowledged. A focused regression covers it.
2. TCP FIN processing acknowledges a valid advancing FIN ACK before close-state
   handling. This fixes the SACK-disabled transmit-buffer inconsistency observed
   when a receiver closed with outstanding sender data. Focused regressions and
   all 43 TCP suites passed.
3. `Ipv4RttTag` now stores nanosecond timestamps in 64 bits. The old signed
   32-bit representation overflowed after 2.147 seconds, corrupting RTT-based
   routing inputs.
4. CONGA hashing, candidate selection, and remote-congestion table handling
   were corrected, and the custom global-routing port was made build-compatible
   with ns-3.48.

Those prior changes are retained because they address independently reproduced
problems. The timeout finding does not replace them.

## Recommended experiment configuration

For this scaled topology, run the main experiment with a connection timeout
that exceeds modeled queue delay and an explicit drain period. The configuration
validated here is:

```text
--tcpConnTimeoutMs=3000 --drainTime=30
```

If a sub-millisecond or few-millisecond connection timeout is a required model
property, scale link rates and queue capacities so that the maximum queueing and
handshake delay remain below that timer. Otherwise, retransmitted SYNs can take
different CONGA flowlet paths while the originals remain queued.

Do not compare the input trace's requested payload sizes to FlowMonitor
`txBytes` or `rxBytes`: those include IP/TCP headers and retransmissions. Use
the `.flows.csv` payload sidecar and:

```bash
python3 investigation/check-delivery.py --require-complete \
  '8_hosts_v9(prob1)/private_enterprise_load_7.csv' \
  investigation/results/conga-sack-conn3000-drain30.csv.flows.csv
```

## Validation artifacts

- Reduced reproduction input: `minimize/reproducer-185.csv`
- Original focused packet trace: `minimize/reproducer-185-packets.log`
- Focused root-queue trace: `minimize/reproducer-185-queue.csv`
- Full SACK-enabled exact-payload result: `results/conga-sack-conn3000-drain30.csv.flows.csv`
- Full SACK-enabled run log: `logs/conga-sack-conn3000-drain30.log`

## Limits

The conclusion that the 5 ms connection timeout triggers the observed payload
overruns and SACK assertion is established for the supplied asymmetric CONGA
workload in this ns-3.48 tree. It does not prove that no other SACK corner case
exists under other traffic patterns or routing modes. The complete benchmark
grid, every CONGA/RTT mode, and ns-3.26/ns-3.45 behavior still require separate
runs before making broader claims.
