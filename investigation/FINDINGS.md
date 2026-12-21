# CONGA / RTT port investigation

This investigation separates transport bugs, routing bugs, and measurement errors. The absence of a crash in ns-3.26 does not establish that its reported flow sizes or completion times were correct.

## 1. TCP crash with SACK enabled

The unmodified 3.48 executable crashed on the asymmetric CONGA `private_enterprise_load_7.csv` workload. GDB stopped in `TcpTxBuffer::Update()`, at an assertion that dereferenced `m_sentList.begin()` even though the sent list was empty. A delayed SACK can arrive after a newer cumulative ACK has already removed all outstanding data.

The fix returns zero newly acknowledged bytes when the sent list is empty. It preserves the assertions for nonempty buffers. The new `TestSackAfterDrain` regression reproduced a segmentation fault before the fix and passes afterward.

Evidence: `logs/conga-gdb.log`, `logs/tcp-regression-before.log`, and `logs/tcp-regression-after.log`.

## 2. TCP crash with SACK disabled: the saved trace.log failure

This was reproduced separately using `--ns3::TcpSocketBase::Sack=false` and the same input/topology. At the failure:

| State | Value |
| --- | ---: |
| First outstanding byte in the transmit buffer | 3416001 |
| Highest received ACK marker | 3417401 |
| Sequence requested for retransmission | 3417401 |
| Outstanding sent-list bytes | 5600 |

`EnterRecovery()` marks the buffer's first segment lost. Without SACK, it also uses an internal Reno scoreboard to mark the next segment as received. It then uses the higher ACK marker to select the retransmission, hitting the segment it just marked received. This trips `!outItem->m_sacked`; suppressing that assertion would hide inconsistent TCP state.

The underlying inconsistency is in `TcpSocketBase::ProcessEstablished()`: a FIN+ACK advances the highest-ACK marker in `DoForwardUp()` but the FIN branch calls `PeerClose()` without applying the cumulative ACK to the transmit buffer. This matters when the receiver closes while the sender still has outstanding data. The experiment originally stopped both applications together, making this case likely at its deadline.

The fix processes a FIN's ACK when it advances the buffer head and acknowledges already-transmitted data. Payload remains handled by `PeerClose()`. A focused regression reproduced the head staying at 1 when it should advance to 1401. The final fix passes that regression and all 43 TCP suites, including close, fast retransmit, and pacing tests. An earlier broader fix was rejected during testing; it is not the final implementation.

Evidence: `logs/conga-nosack-gdb.log`, `logs/fin-regression-before.log`, `logs/resume-targeted-tests.log`, and `logs/tcp-final-tests.log`.

The same missing FIN acknowledgment handling is present in the [upstream ns-3.45 TCP source](https://raw.githubusercontent.com/nsnam/ns-3-dev-git/ns-3.45/src/internet/model/tcp-socket-base.cc), in `ProcessEstablished()`. This is a source-level comparison; this workspace has not run the modified ns-3.45 build.

## 3. RTT routing timestamps overflow after about 2.147 seconds

`Ipv4RttTag` stored `Time::GetNanoSeconds()` in signed 32-bit integers. A 3-second timestamp became approximately -1.294967296 seconds after a packet-tag round trip. Subtracting this from the current time produces incorrect RTT samples, which feed path selection and adaptive flowlet timeouts.

Both timestamp members and their serialization now use 64 bits. The round-trip regression at 3 seconds failed before this change and passes afterward. Packet-tag size changes from 15 to 23 bytes; all code using this tag must be rebuilt together. This packet tag is simulator metadata, not an added IP payload header.

Evidence: `logs/rtt-regression-before.log`, `logs/resume-targeted-tests.log`, and `results/rtt-small.csv.flows.csv`.

## 4. FlowMonitor bytes are not application flow sizes

The original output writes FlowMonitor `txBytes` and `rxBytes`, which count IP packets, including TCP/IP headers and retransmissions. TCP control traffic contributes bytes, and the reverse direction is a separate FlowMonitor flow. These counters cannot be compared directly with the input trace's application byte count. The original reported FCT also uses the last received IP packet, not the time the requested payload finished arriving.

A small validation run illustrates this without packet loss:

| Requested application bytes | Delivered application bytes | FlowMonitor received IP bytes |
| ---: | ---: | ---: |
| 1 | 1 | 213 |
| 25 | 25 | 237 |
| 1400 | 1400 | 1612 |
| 1401 | 1401 | 1665 |
| 200000 | 200000 | 207596 |

Both scratch experiments now additionally write `<outputFile>.flows.csv`, using the PacketSink `Rx` trace. It records the input ID/index, endpoints, expected bytes, unique delivered payload bytes, completion status, and payload completion time/FCT. Incomplete transfers have blank completion time and FCT, so they cannot silently masquerade as fast completed flows. The original IP-level output is retained for network statistics.

Use the supplied checker:

```bash
python3 investigation/check-delivery.py \
  '8_hosts_v9(prob1)/private_enterprise_load_7.csv' \
  investigation/results/conga-sack.csv.flows.csv
```

Add `--require-complete` to return a nonzero status if any input flow is unfinished. The checker also rejects missing/duplicate rows, identity mismatches, payload overruns, and inconsistent completion flags.

## 5. The experiment deadline can truncate actual flows

Originally both sender and receiver stopped at `2 * last_start - 0.5` seconds. Doubling the trace's arrival horizon is not a guarantee that all queued/retransmitted payload finishes, particularly on asymmetric links. Stopping the receiver also triggers the FIN/ACK case above.

Receivers now remain available until the simulation deadline, including the final half-second after sender application stop. `--drainTime=N` optionally sets the deadline to `max_input_start + N` seconds. Its default of -1 preserves the previous simulation deadline for comparison. Increasing it is an experiment choice, not a guarantee: check the completion flags. Sender connection/retransmission retry limits can also leave transfers incomplete.

A two-flow regression confirms actual truncation independently of FlowMonitor: a
5,000,000-byte transfer delivered only 1,929,200 bytes with the legacy deadline.
With `--drainTime=6` it delivered all 5,000,000 bytes. Both simulations exited normally.
See `results/deadline-short.csv.flows.csv`, `results/deadline-long.csv.flows.csv`,
and their audit logs.

For example, to allow a longer drain:

```bash
./ns3 run 'scratch/Conga_ECMP --runMode=Conga --serverCount=4 --spineCount=2 --leafCount=2 --spineLeafCapacity=0.1 --leafServerCapacity=0.1 --asymCapacity2=true --drainTime=30 --inputFile=8_hosts_v9(prob1)/private_enterprise_load_7.csv --outputFile=investigation/results/conga-long.csv'
```

All 216,000 input rows were checked: the supplied sizes are positive integer byte counts
(encoded as integers or `.0` decimals), and host IDs are within 0 through 7.
The supplied traces do not exhibit a fractional/scientific-notation size parsing problem.

The main batch scripts also accept the `DRAIN_TIME` environment variable, for example
`DRAIN_TIME=30 ./conga_sym_8_hosts_v9.sh`. It defaults to -1 to preserve the old
deadline unless explicitly changed.

## 6. Other porting corrections

- CONGA previously hashed a raw C++ struct, including padding. The key is now serialized as exactly 13 defined bytes before hashing. Otherwise identical TCP tuples can hash differently depending on padding contents. This can undermine stable flowlet selection.
- The first minimum-congestion port was inserted twice in the candidate list, biasing selection. It is now inserted once.
- A missing remote congestion table is checked before dereferencing its iterator.
- The existing flow-ECMP modifications in `global-routing.cc` did not compile against 3.48's shared IPv4/IPv6 template. Explicit IPv4 specializations, template-correct member access, and IPv6 lookup dispatch were repaired. The prebuilt executable therefore was not sufficient evidence that the current source built.
- The four `*_8_hosts_v9.sh` scripts now find the relocated traces relative to the repository and stop on a failed command rather than printing success afterward. Their existing result directories are not overwritten by this investigation's test runs.

The CONGA changes above correct inspected code defects; they have not been established as the direct cause of the saved TCP assertion. They can change path choices, so comparisons between routing algorithms should be rerun consistently with the corrected versions.

## 7. Payload overruns are caused by the experiment's 5 ms SYN timeout

The CONGA script overrides ns-3's normal 3-second `TcpSocket::ConnTimeout` with
5 ms. A 185-flow reduction retained an overrun at input row 739: a 1325-byte
flow delivered 2650 application bytes. PacketSink's `Rx` callback and
`GetTotalRx()` both measured 2650, so this is not FlowMonitor accounting.

The initial SYN for that flow is enqueued in Leaf 0's automatically installed
FqCoDel root queue disc at 0.603149980 seconds, dequeued at 0.605785447, and
then waits in the Leaf 0--Spine 0 50 Mbps point-to-point device queue until
0.621714. Its SYN+ACK reaches the sender at 0.622367: 19.231787 ms after the
original SYN was sent. The 5 ms connection timeout therefore sends a SYN retry
through the other spine while the original SYN is still queued.

The retry establishes a short connection. Its data retransmission arrives first,
and the original delayed SYN later creates another passive child for the same
four-tuple. The original data then arrives and is accepted by that new child,
delivering the application payload a second time. The packet trace establishes
the path and timing; it does not show a network duplicate.

No ns-3 TCP source was changed for this finding. `Conga_ECMP` has optional
`--queueTrace`, `--packetTrace`, and `--applicationTrace` instrumentation, plus
an optional `--tcpConnTimeoutMs` experiment override. The default behavior is
unchanged while the option is absent.

On the full 6000-flow SACK-disabled workload, the legacy 5 ms configuration had
5797 exact, 106 undersized, and 97 oversized payloads. At 25 ms, the counts are
5977 exact, 13 undersized, and 10 oversized. At 3000 ms, which restores the
normal ns-3 connection timeout, the result is 5988 exact, 12 undersized, and
**zero oversized** payloads. The remaining undersized transfers stop at the
legacy sender-application stop time, 0.5 seconds before the experiment deadline,
and should be evaluated with a chosen drain time.

The same full run with SACK enabled and a 3000 ms connection timeout completes
without the previously observed `TcpTxBuffer::Update` assertion. It has 5996
exact, four undersized, and zero oversized payloads. This establishes the short
connection timeout as the trigger for the observed SACK crash in this workload;
it does not establish that every possible stale-SACK state has the same cause.
With `--drainTime=30` in that SACK-enabled 3000 ms configuration, all 6000 flows
complete with exact payload sizes and no assertion.

## Validation status

The small RTT workload delivered all 202827 requested application bytes in five flows, including flows launched after the old timestamp overflow point. All 43 TCP suites passed with the final FIN/ACK logic. The global-routing suites also pass, including IPv4/IPv6 dynamic routing and ECMP
route calculation; the IPv6 LTE routing suite passed as well. The existing CONGA
unit suite is only a placeholder, so it is not evidence of CONGA algorithm correctness.
The complete build with examples and tests enabled passed (275 remaining build actions).
The legacy 5 ms SACK-enabled CONGA workload failed at 4.116038392 seconds. The
debugger captured ACK=1 with a SACK block [1401,2801) while the transmit-buffer
head was 1401. With the connection timeout restored to 3000 ms, the same full
SACK-enabled workload exits normally with zero oversized payloads. The previous
trace remains useful for a future TCP robustness analysis, but it is not an
independent failure under this workload's corrected timeout.

The legacy full asymmetric CONGA run with SACK disabled and its 5 ms connection
timeout exits normally but has 5797 exact-size flows, 106 undersized flows, and
97 oversized flows. The full run with a 3000 ms connection timeout has zero
oversized flows. It still has 12 undersized transfers because its legacy deadline
stops the source applications 0.5 seconds early; this is distinct from the fixed
overrun cause. With SACK enabled, a 3000 ms timeout, and `--drainTime=30`, all
6000 flows complete at their exact requested payload sizes.

The full symmetric RTT run (`WEIGHTED_ECMP`, timeout=true, private_enterprise_load_7)
completed all 6000 flows with exactly 162403154 requested and delivered payload bytes.
The identity, size, byte-bound and completion checks all passed. See
`logs/rtt-full-audit.log` and `results/rtt-full.csv.flows.csv`.

The payload-overrun mechanism and the observed SACK crash are both tied to the
5 ms connection timeout in this workload. The complete benchmark grid still
needs rerunning with a chosen connection timeout and drain time.

## Scope and files

Original versions of edited files are preserved in `originals/`. Logs and generated experiment outputs are in `logs/` and `results/`. No commit was made; the provided repository started with all files untracked.

The actual custom ns-3.26 tree is not available here. The measurement/deadline issues can explain historical discrepancies if that version used the same experiment logic, but that historical diagnosis cannot be claimed as verified without the old code. The full benchmark grid and every RTT selection mode are outside the runs listed in this report; passing the listed checks is not proof that every simulation configuration is correct.
