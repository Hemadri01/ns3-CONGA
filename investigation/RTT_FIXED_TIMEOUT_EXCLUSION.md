# Remove fixed 500 us timeout from Random-Two RTT batches

## Decision

Do not run `POWER_OF_2_RANDOM` with `--setTimeouttrue=true` in normal RTT
experiment batches. This option replaces the policy's RTT-derived flowlet
interval with a fixed 500 us interval. The interval is shorter than the
queueing and feedback time in the evaluated workloads and produces incomplete
TCP transfers.

The four RTT automation scripts now run Random-Two only with:

```text
--setTimeouttrue=false
```

The fixed-timeout option remains available for an explicitly requested
debugging experiment, and existing output files are retained as evidence.

## Evidence

A read-only scan of all 384 existing application-delivery sidecars found the
following short-flow results. A short flow means `ReceivedBytes <
ExpectedBytes` in `<output>.flows.csv`; FlowMonitor IP byte counters were not
used for this test.

| Output family | Files scanned | Short flows | Missing application bytes |
|---|---:|---:|---:|
| Symmetric RTT, Random-Two, fixed 500 us | 36 | 228 | 13,315,400 |
| Asymmetric RTT, Random-Two, fixed 500 us | 28 | 289 | 28,467,700 |
| Asymmetric CONGA, old capacity-unaware configuration | 28 | 50 | 4,862,925 |
| All other existing sidecars | 292 | 0 | 0 |

The 517 fixed-timeout Random-Two failures occur in 12 files. The focused
symmetric social-media load-0.7 case accounts for 225 short flows. Its packet
trace showed root FqCoDel drops on leaf-to-spine queues, repeated TCP
retransmissions, and eventual exhaustion of the default six data retries.

## Other tested policies

Every existing `POWER_OF_2_RANDOM_timeout_false_RTT` output delivered the
exact requested payload. Every existing `WEIGHTED_ECMP` output delivered the
exact requested payload with both timeout settings. The scan contains no
existing output for `POWER_OF_2_TOP2` or `LOWEST_RTT`, so it makes no claim
about those policies.

The 50 old asymmetric CONGA short flows have a separate cause: CONGA was
given 100 Mbps as the metric capacity for a physical 50 Mbps link. The
capacity-aware control completed all 6,000 flows. See
`investigation/CONGA_ASYMMETRIC_CAPACITY_ROOT_CAUSE.md`.
