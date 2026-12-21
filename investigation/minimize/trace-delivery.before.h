#ifndef TRACE_DELIVERY_H
#define TRACE_DELIVERY_H

#include "ns3/packet-sink.h"
#include "ns3/simulator.h"

#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

namespace trace_delivery
{
/** Application payload accounting for one input trace row. */
struct Record
{
    int index;                ///< Input row index.
    std::string id;           ///< Original trace flow identifier.
    int source;               ///< Source host index.
    int destination;          ///< Destination host index.
    uint16_t port;            ///< Destination TCP port.
    uint64_t expected;        ///< Requested application bytes.
    double start;             ///< Requested start time in seconds.
    uint64_t received{0};     ///< Unique bytes delivered by TCP to PacketSink.
    double completion{-1};    ///< Time of the final payload byte, or -1 if incomplete.

    /**
     * Count application bytes and record completion.
     * @param packet Delivered application payload.
     * @param from Sender address.
     */
    void Receive(ns3::Ptr<const ns3::Packet> packet, const ns3::Address& from)
    {
        received += packet->GetSize();
        if (received >= expected && completion < 0)
        {
            completion = ns3::Simulator::Now().GetSeconds();
        }
    }
};

inline std::deque<Record> records; ///< Stable storage for receive callback targets.

/**
 * Attach payload accounting to a flow's sink.
 * @tparam Flow Input trace row type.
 * @param flow Input trace row.
 * @param port Destination TCP port.
 * @param application Installed PacketSink.
 */
template <typename Flow>
void Track(const Flow& flow, uint16_t port, ns3::Ptr<ns3::Application> application)
{
    records.push_back({flow.index, flow.flowid, flow.src, flow.dst, port, flow.size, flow.start});
    const bool connected = application->TraceConnectWithoutContext(
        "Rx", ns3::MakeCallback(&Record::Receive, &records.back()));
    NS_ABORT_MSG_IF(!connected, "Cannot connect PacketSink payload accounting");
}

/**
 * Write application-level results separately from FlowMonitor's IP statistics.
 * @param path Output CSV path.
 */
inline void Write(const std::string& path)
{
    std::ofstream out(path);
    NS_ABORT_MSG_IF(!out, "Cannot open application flow results: " << path);
    out << "TraceIndex,FlowID,Src,Dst,DestPort,ExpectedBytes,ReceivedBytes,Complete,"
           "StartTime(s),CompletionTime(s),FCT(s)\n";
    out << std::setprecision(17);
    std::size_t complete = 0;
    for (const auto& record : records)
    {
        const bool done = record.received == record.expected;
        complete += done;
        out << record.index << ',' << record.id << ',' << record.source << ','
            << record.destination << ',' << record.port << ',' << record.expected << ','
            << record.received << ',' << done << ',' << record.start << ',';
        if (done)
        {
            out << record.completion << ',' << record.completion - record.start;
        }
        else
        {
            out << ',';
        }
        out << '\n';
    }
    std::cout << "Application flows complete: " << complete << '/' << records.size()
              << "; payload results: " << path << '\n';
}
} // namespace trace_delivery
#endif
