# CONGA asymmetric-capacity short-flow root cause

## Scope

This investigation uses the existing asymmetric eight-host social-media
workload at load 0.7:

```text
input:  8_hosts_v9(prob1)/social_media_cloud_load_7.csv
mode:   Conga
servers/spines/leaves: 4/2/2
link rates: 100 Mbps leaf-server and 100 Mbps nominal spine-leaf
asymmetry: --asymCapacity2=true
TCP: SACK enabled, ConnTimeout=3000 ms, 30 s drain time
```

`--asymCapacity2=true` reduces the Leaf 0--Spine 0 physical link from
100 Mbps to 50 Mbps.

## Reproduced failure

The original capacity-unaware CONGA configuration completed 5,978 of 6,000
flows. Its application-delivery sidecar reports 2,105,325 missing payload
bytes across 22 incomplete flows. The ECMP run with the same workload and
physical topology completed all 6,000 flows.

Focused tracing of trace row 5004 (`flow_1317`, Server 0 to Server 7,
48,975 requested bytes) produced the following observations:

| Observation | Value |
|---|---:|
| Payload accepted by TCP | 48,975 bytes |
| Payload delivered to PacketSink | 22,400 bytes |
| Forward TCP packets transmitted | 70 |
| Forward TCP packets lost | 34 |
| Forward loss rate | 48.57% |
| Queue-disc drops for this flow | 34 |
| Queue-disc location | Node 2, device 5 (Leaf 0 -> Spine 0) |
| Queue occupancy at drops | about 3,100--3,400 packets, 3.6--4.0 MB |

The final missing sequence (`21001`) was transmitted once and retransmitted
six times. With the ns-3 default `TcpSocket::DataRetries=6`, TCP then closed
the connection. The short flow is therefore a real delivery failure, not a
FlowMonitor-header accounting error or a simulation deadline truncation.

## Cause

`scratch/Conga_ECMP.cc` configures the physical asymmetric link correctly,
but previously defaulted `congaAwareAsym` to `false`. In that mode the
reduced 50 Mbps interface is entered in CONGA's capacity table as 100 Mbps.

`Ipv4CongaRouting::QuantizingX()` divides its local DRE (`X`) by the
configured interface capacity. Supplying 100 Mbps for a 50 Mbps interface
reports roughly half of the actual congestion degree. CONGA consequently
continues to treat the saturated Leaf 0 -> Spine 0 route as competitive and
assigns flowlets to it. Its root FqCoDel queue disc then drops packets under
sustained overload.

ECMP has no congestion metric and therefore cannot make this particular
capacity-model mistake. Its stable hash happened to distribute this workload
well enough that every flow completed. This result does not mean a correctly
configured CONGA is intrinsically worse than ECMP.

## Controlled validation

The workload, topology, TCP settings, flowlet timeout, and random behavior
were kept unchanged. The only changed option was:

```text
--congaAwareAsym=true
```

| Configuration | Complete flows | Missing payload bytes |
|---|---:|---:|
| Original CONGA, capacity unaware | 5,978 / 6,000 | 2,105,325 |
| CONGA, capacity aware | 6,000 / 6,000 | 0 |
| ECMP | 6,000 / 6,000 | 0 |

The capacity-aware CONGA run still has ordinary congestion losses in its
FlowMonitor statistics, but TCP recovers and every application flow reaches
its requested size.

## Permanent configuration change

`Conga_ECMP.cc` now defaults `congaAwareAsym` to `true`, and both asymmetric
CONGA scripts pass `--congaAwareAsym=true` explicitly. To reproduce the old
capacity-unaware behavior intentionally, use:

```bash
CONGA_AWARE_ASYM=false ./conga_asym_8_hosts_v9.sh
```

Rerun the asymmetric CONGA batch after this change before comparing CONGA
against ECMP or RTT results. Existing asymmetric CONGA CSVs generated without
capacity awareness should be treated as invalid for that comparison.
