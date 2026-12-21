#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/ipv4-conga-routing-helper.h"
#include "ns3/ipv4-global-routing-helper.h"
#include "ns3/ipv4-static-routing-helper.h"
#include "ns3/ipv4-drb-routing-helper.h"
#include "ns3/ipv4-xpath-routing-helper.h"
#include "ns3/ipv4-tlb.h"
#include "ns3/ipv4-clove.h"
#include "ns3/ipv4-tlb-probing.h"
#include "ns3/link-monitor-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/tcp-resequence-buffer.h"
#include "ns3/ipv4-drill-routing-helper.h"
#include "ns3/ipv4-letflow-routing-helper.h"
#include "ns3/mobility-module.h"
#include "ns3/flow-monitor-module.h"

#include <vector>
#include <map>
#include <utility>
#include <set>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <stdexcept>



using namespace ns3;


// New code from ECMP

// === PACKET DROP TRACING ===

std::map<uint32_t, uint64_t> nodeTxPackets;
std::map<uint32_t, uint64_t> nodeRxPackets;
std::map<uint32_t, uint64_t> nodeLostPackets;

// Drop types
std::map<uint32_t, uint64_t> macTxDrops;
std::map<uint32_t, uint64_t> phyTxDrops;
std::map<uint32_t, uint64_t> phyRxDrops;


std::string
DefaultFormat (struct LinkProbe::LinkStats stat)
{
  std::ostringstream oss;
    oss << stat.checkTime.GetSeconds() << "/"       // 1: check time in seconds
        << stat.accumulatedTxBytes << "/"          // 2
        << stat.txLinkUtility << "/"               // 3
        << stat.accumulatedDequeueBytes << "/"     // 4
        << stat.dequeueLinkUtility << "/"          // 5
        << stat.packetsInQueue << "/"              // 6
        << stat.bytesInQueue << "/"                // 7
        << stat.packetsInQueueDisc << "/"          // 8
        << stat.bytesInQueueDisc;                  // 9
    return oss.str();
}


uint32_t
ExtractNodeId (const std::string &context)
{
    // std::cout << context << "ExtractNodeId" << std::endl;
    size_t n1 = context.find("/NodeList/");
    if (n1 == std::string::npos)
        return UINT32_MAX;

    n1 += 10; // length of "/NodeList/"
    size_t n2 = context.find("/", n1);
    if (n2 == std::string::npos)
        return UINT32_MAX;

    std::string idStr = context.substr(n1, n2 - n1);

    // ensure numeric
    if (idStr.empty() || idStr.find_first_not_of("0123456789") != std::string::npos)
        return UINT32_MAX;

    return static_cast<uint32_t>(std::stoul(idStr));
}










// --- Handlers ---

void
MacTxDropSink (std::string context, Ptr<const Packet> p)
{
    //std::cout << "MacTxDrop context: " << context << std::endl;

    uint32_t node = ExtractNodeId(context);
    macTxDrops[node]++;
    //nodeLostPackets[node]++;

    NS_LOG_UNCOND("[DROP] MacTxDrop @ node " << node << ", UID=" << p->GetUid());
}

void
PhyTxDropSink (std::string context, Ptr<const Packet> p)
{
    //std::cout << "PhyTxDrop context: " << context << std::endl;

    uint32_t node = ExtractNodeId(context);
    phyTxDrops[node]++;
    //nodeLostPackets[node]++;

    NS_LOG_UNCOND("[DROP] PhyTxDrop @ node " << node << ", UID=" << p->GetUid());
}


void
PhyRxDropSink (std::string context, Ptr<const Packet> p)
{
    //std::cout << "PhyRxDrop context: " << context << std::endl;

    uint32_t node = ExtractNodeId(context);
    phyRxDrops[node]++;
    //nodeLostPackets[node]++;

    NS_LOG_UNCOND("[DROP] PhyRxDrop @ node " << node << ", UID=" << p->GetUid());
}

std::map<uint32_t, uint64_t> nodeQueueDrops;

std::map<std::tuple<uint32_t,uint32_t, Ipv4Address>, uint64_t> queuedroplink;


void
TxQueueDropCallback (std::string context, Ptr<const Packet> p)
{
    //uint32_t nodeId = ExtractNodeId(context);
    //nodeQueueDrops[nodeId]++;   // You need to define this map globally or above main()


    // std::cout << context << "queuedrop" << std::endl;
    double now = Simulator::Now().GetSeconds();

    size_t n1 = context.find("/NodeList/");
    
    size_t d1 = context.find("/DeviceList/");

    //std::cout << n1 << ", " << d1 << std::endl;

    if (n1 == std::string::npos || d1 == std::string::npos)
        return;

    //std::cout << context.substr(n1 + 10,context.find("/", n1 + 10) - (n1 + 10)) << std::endl;

    //std::cout << context.substr(d1 + 12,context.find("/", d1 + 12) - (d1 + 12)) << std::endl;


    uint32_t nodeId = std::stoul(context.substr(n1 + 10,context.find("/", n1 + 10) - (n1 + 10)));

    
    uint32_t devId = std::stoul(context.substr(d1 + 12,context.find("/", d1 + 12) - (d1 + 12)));

    Ptr<Node> node = NodeList::GetNode(nodeId);
    Ptr<NetDevice> device = node->GetDevice(devId);

    Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();
    int32_t interfaceIndex = ipv4->GetInterfaceForDevice(device);

    Ipv4Address addr;

    if (interfaceIndex != -1)
    {
        addr = ipv4->GetAddress(interfaceIndex, 0).GetLocal();

        //if (addr != Ipv4Address("127.0.0.1"))
        //{
        //    std::cout << "Node " << nodeId
        //              << " Device " << deviceId
        //              << " IP: " << addr
        //              << std::endl;
//
        //    
        //}
    }

    

    queuedroplink[std::make_tuple(nodeId, devId, addr)] ++;

    NS_LOG_UNCOND("[DROP] QueueDrop @ node " << nodeId << ", UID=" << p->GetUid());

    //std::cout << "TxQueueDrop: node=" << nodeId
    //          << " size=" << p->GetSize() << "\n";
}



void PrintSimTime(NodeContainer nodes)
{
    std::cout << "Time: " << Simulator::Now().GetSeconds() << "s" << std::endl;

    for (uint32_t i = 0; i < nodes.GetN(); i++)
    {
        Ptr<Node> node = nodes.Get(i);

        for (uint32_t d = 0; d < node->GetNDevices(); d++)
        {
            Ptr<PointToPointNetDevice> dev =
                DynamicCast<PointToPointNetDevice>(node->GetDevice(d));

            if (dev)
            {
                Ptr<Queue> queue = dev->GetQueue();

                std::cout << "Node " << i
                          << " Device " << d
                          << " QueuePackets: "
                          << queue->GetNPackets()
                          << std::endl;
            }
        }
    }

    Simulator::Schedule(Seconds(0.05), &PrintSimTime, nodes);
}

// === LINK UTILISATION ===

// === IP → Link name mapping ===
std::map<Ipv4Address, std::string> ipToLink;

// === Bytes per logical spine–leaf link ===
// std::map<std::string, uint64_t> bytesPerLogicalLink;


// For no IP
std::map<std::tuple<uint32_t,uint32_t, Ipv4Address>, uint64_t> bytesPerLink;


double utilStart = 0.0;
double utilEnd   = 10.0;



// For no IP

void
LinkTxTrace(std::string context, Ptr<const Packet> p)
{
    // std::cout << context << "LinkTxTrace" << std::endl;
    double now = Simulator::Now().GetSeconds();
    if (now < utilStart || now > utilEnd)
        return;

    size_t n1 = context.find("/NodeList/");
    
    size_t d1 = context.find("/DeviceList/");

    //std::cout << n1 << ", " << d1 << std::endl;

    if (n1 == std::string::npos || d1 == std::string::npos)
        return;

    //std::cout << context.substr(n1 + 10,context.find("/", n1 + 10) - (n1 + 10)) << std::endl;

    //std::cout << context.substr(d1 + 12,context.find("/", d1 + 12) - (d1 + 12)) << std::endl;


    uint32_t nodeId = std::stoul(context.substr(n1 + 10,context.find("/", n1 + 10) - (n1 + 10)));

    
    uint32_t devId = std::stoul(context.substr(d1 + 12,context.find("/", d1 + 12) - (d1 + 12)));

    Ptr<Node> node = NodeList::GetNode(nodeId);
    Ptr<NetDevice> device = node->GetDevice(devId);

    Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();
    int32_t interfaceIndex = ipv4->GetInterfaceForDevice(device);

    Ipv4Address addr;

    if (interfaceIndex != -1)
    {
        addr = ipv4->GetAddress(interfaceIndex, 0).GetLocal();

        //if (addr != Ipv4Address("127.0.0.1"))
        //{
        //    std::cout << "Node " << nodeId
        //              << " Device " << deviceId
        //              << " IP: " << addr
        //              << std::endl;
//
        //    
        //}
    }

    

    bytesPerLink[std::make_tuple(nodeId, devId, addr)] += p->GetSize();
}



// Conga code fom conga-simulation.cc

#define LINK_CAPACITY_BASE    1000000000          // 1Gbps
#define BUFFER_SIZE 600                           // 250 packets*******************************

#define RED_QUEUE_MARKING 65 		        	  // 65 Packets (available only in DcTcp)


// The flow port range, each flow will be assigned a random port number within this range
#define PORT_START 10000
#define PORT_END 50000

// Adopted from the simulation from WANG PENG
// Acknowledged to https://williamcityu@bitbucket.org/williamcityu/2016-socc-simulation.git
#define PACKET_SIZE 1400

#define PRESTO_RATIO 10


NS_LOG_COMPONENT_DEFINE ("CongaSimulationLarge");

enum RunMode {
    TLB,
    CONGA,
    CONGA_FLOW,
    CONGA_ECMP,
    PRESTO,
    WEIGHTED_PRESTO, // Distribute the packet according to the topology
    DRB,
    FlowBender,
    ECMP,
    Clove,
    DRILL,
    LetFlow
};

std::stringstream tlbBibleFilename;
std::stringstream tlbBibleFilename2;
std::stringstream rbTraceFilename;

void TLBPathSelectTrace (uint32_t flowId, uint32_t fromTor, uint32_t destTor, uint32_t path, bool isRandom, PathInfo pathInfo, std::vector<PathInfo> parallelPaths)
{
    NS_LOG_UNCOND ("Flow: " << flowId << " (" << fromTor << " -> " << destTor << ") selects path: " << path << " at: " << Simulator::Now ());
    NS_LOG_UNCOND ("\t Is random select: " << isRandom);
    NS_LOG_UNCOND ("\t Path info: type -> " << Ipv4TLB::GetPathType (pathInfo.pathType) << ", min RTT -> " << pathInfo.rttMin
            << ", ECN Portion -> " << pathInfo.ecnPortion << ", Flow counter -> " << pathInfo.counter
            << ", Quantified DRE -> " << pathInfo.quantifiedDre);

    NS_LOG_UNCOND ("\t Parallel path info: ");
    std::vector<PathInfo>::iterator itr = parallelPaths.begin ();
    for (; itr != parallelPaths.end (); ++itr)
    {
        struct PathInfo path = *itr;
        NS_LOG_UNCOND ("\t\t Path info: " << path.pathId << ", type -> " << Ipv4TLB::GetPathType (path.pathType) << ", min RTT -> " << path.rttMin
            << ", Path size -> " << path.size << ", ECN Portion -> " << path.ecnPortion << ", Flow counter -> " << path.counter
            << ", Quantified DRE -> " << path.quantifiedDre);
    }
    NS_LOG_UNCOND ("\n");

    std::ofstream out (tlbBibleFilename.str ().c_str (), std::ios::out|std::ios::app);
    out << "Flow: " << flowId << " (" << fromTor << " -> " << destTor << ") selects path: " << path << " at: " << Simulator::Now () << std::endl;
    out << "\t Is random select: " << isRandom << std::endl;
    out << "\t Path info: type -> " << Ipv4TLB::GetPathType (pathInfo.pathType) << ", min RTT -> " << pathInfo.rttMin
            << ", ECN Portion -> " << pathInfo.ecnPortion << ", Flow counter -> " << pathInfo.counter
            << ", Quantified DRE -> " << pathInfo.quantifiedDre << std::endl;

    out << "\t Parallel path info: " << std::endl;
    itr = parallelPaths.begin ();
    for (; itr != parallelPaths.end (); ++itr)
    {
        struct PathInfo path = *itr;
        out << "\t\t Path info: " << path.pathId << ", type -> " << Ipv4TLB::GetPathType (path.pathType) << ", min RTT -> " << path.rttMin
            << ", Path size -> " << path.size << ", ECN Portion -> " << path.ecnPortion << ", Flow counter -> " << path.counter
            << ", Quantified DRE -> " << path.quantifiedDre << std::endl;
    }
    out << std::endl;
}

void TLBPathChangeTrace (uint32_t flowId, uint32_t fromTor, uint32_t destTor, uint32_t newPath, uint32_t oldPath, bool isRandom, std::vector<PathInfo> parallelPaths)
{
    NS_LOG_UNCOND ("Flow: " << flowId << " (" << fromTor << " -> " << destTor << ") changes path from: " << oldPath << " to " << newPath << " at: " << Simulator::Now ());
    NS_LOG_UNCOND ("\t Is random select: " << isRandom);
    NS_LOG_UNCOND ("\t Parallel path info: ");
    std::vector<PathInfo>::iterator itr = parallelPaths.begin ();
    for (; itr != parallelPaths.end (); ++itr)
    {
        struct PathInfo path = *itr;
        NS_LOG_UNCOND ("\t\t Path info: " << path.pathId << ", type -> " << Ipv4TLB::GetPathType (path.pathType) << ", min RTT -> " << path.rttMin
            << ", Path size -> " << path.size << ", ECN Portion -> " << path.ecnPortion << ", Flow counter -> " << path.counter
            << ", Quantified DRE -> " << path.quantifiedDre);
    }
    NS_LOG_UNCOND ("\n");

    std::ofstream out (tlbBibleFilename2.str ().c_str (), std::ios::out|std::ios::app);
    out << "Flow: " << flowId << " (" << fromTor << " -> " << destTor << ") changes path from: " << oldPath << " to " << newPath << " at: " << Simulator::Now ();
    out << "\t Is random select: " << isRandom << std::endl;
    out << "\t Parallel path info: " << std::endl;
    itr = parallelPaths.begin ();
    for (; itr != parallelPaths.end (); ++itr)
    {
        struct PathInfo path = *itr;
        out << "\t\t Path info: " << path.pathId << ", type -> " << Ipv4TLB::GetPathType (path.pathType) << ", min RTT -> " << path.rttMin
            << ", Path size -> " << path.size << ", ECN Portion -> " << path.ecnPortion << ", Flow counter -> " << path.counter
            << ", Quantified DRE -> " << path.quantifiedDre << std::endl;
    }
    out << std::endl;
}

void RBTraceBuffer (uint32_t flowId, Time time, SequenceNumber32 revSeq, SequenceNumber32 expectSeq)
{
    NS_LOG_UNCOND ("Flow: " << flowId << " (at time: " << time << "), receives: " << revSeq << ", while expecting: " << expectSeq);
    std::ofstream out (rbTraceFilename.str ().c_str (), std::ios::out|std::ios::app);
    out << "Flow: " << flowId << " (at time: " << time << "), receives: " << revSeq << ", while expecting: " << expectSeq << std::endl;
}

void RBTraceFlush (uint32_t flowId, Time time, SequenceNumber32 popSeq, uint32_t inOrderQueueLength, uint32_t outOrderQueueLength, TcpRBPopReason reason)
{
    NS_LOG_UNCOND ("Flow: " << flowId << " (at time: " << time << "), pops: " << popSeq << ", with in order queue: " << inOrderQueueLength
            << ", out order queue: " << outOrderQueueLength << ", reason: " << reason);
    std::ofstream out (rbTraceFilename.str ().c_str (), std::ios::out|std::ios::app);
    out << "Flow: " << flowId << " (at time: " << time << "), pops: " << popSeq << ", with in order queue: " << inOrderQueueLength
            << ", out order queue: " << outOrderQueueLength << ", reason: " << reason << std::endl;
}

void RBTrace (void)
{
    Config::ConnectWithoutContext ("/NodeList/*/$ns3::TcpL4Protocol/SocketList/*/ResequenceBufferPointer/Buffer", MakeCallback (&RBTraceBuffer));
    Config::ConnectWithoutContext ("/NodeList/*/$ns3::TcpL4Protocol/SocketList/*/ResequenceBufferPointer/Flush", MakeCallback (&RBTraceFlush));
}


// Define the Flow structure
    struct Flow {
        int index;
        std::string flowid;
        int src;
        int dst;
        uint64_t size;
        double start;
    };

template<typename T>
T rand_range (T min, T max)
{
    return min + ((double)max - min) * rand () / RAND_MAX;
}
    




void install_applications ( int fromLeafId, 
                            NodeContainer servers, 
                            //double requestRate, 
                            //struct cdf_table *cdfTable,
                            const std::vector<Flow> &flows,
                            long &flowCount, 
                            long &totalFlowSize, 
                            int SERVER_COUNT, 
                            int LEAF_COUNT, 
                            double START_TIME, 
                            double END_TIME) 
                            //double FLOW_LAUNCH_END_TIME, 
                            //uint32_t applicationPauseThresh, 
                            //uint32_t applicationPauseTime)
{
    NS_LOG_INFO ("Install applications:");
    std::cout<<"Installing applications\n";


    for (int i = 0; i < SERVER_COUNT; i++)
    {
        int fromServerIndex = fromLeafId * SERVER_COUNT + i;

        for (const auto& flow : flows)
        {
            if (flow.src != fromServerIndex)
                continue;

            uint16_t port; // = rand_range(PORT_START, PORT_END);

            port = PORT_START + flow.index;

            if(port > PORT_END)
            {
                port = port - (PORT_END - PORT_START);
            }

            Ptr<Node> destServer = servers.Get(flow.dst);
            Ptr<Ipv4> ipv4 = destServer->GetObject<Ipv4>();
            Ipv4Address destAddress = ipv4->GetAddress(1,0).GetLocal();

            BulkSendHelper source("ns3::TcpSocketFactory",
                                  InetSocketAddress(destAddress, port));

            source.SetAttribute("SendSize", UintegerValue(PACKET_SIZE));
            source.SetAttribute("MaxBytes", UintegerValue(flow.size)); // check /8
            //source.SetAttribute("DelayThresh", UintegerValue(applicationPauseThresh));
            //source.SetAttribute("DelayTime", TimeValue(MicroSeconds(applicationPauseTime)));

            ApplicationContainer sourceApp = source.Install(servers.Get(fromServerIndex));
            sourceApp.Start(Seconds(flow.start));
            sourceApp.Stop(Seconds(END_TIME - 0.5));

            PacketSinkHelper sink("ns3::TcpSocketFactory",
                                  InetSocketAddress(Ipv4Address::GetAny(), port));

            ApplicationContainer sinkApp = sink.Install(destServer);
            sinkApp.Start(Seconds(START_TIME));
            sinkApp.Stop(Seconds(END_TIME - 0.5));

            flowCount++;
            totalFlowSize += flow.size;
        }
    }


    std::cout<<"Install Complete\n";
}


// Function to read the CSV file and store the flow data
std::vector<Flow> readFlowsFromCSV(const std::string &filePath) {

    std::ifstream file(filePath);
    std::vector<Flow> flows;
    if (!file.is_open()) {
        throw std::runtime_error("Could not open CSV file.");
    }
    std::cout<<"Opened File\n";
    std::string line;
    std::getline(file, line);  // Skip header
    // Read each line of the CSV file
    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string token;
        Flow flow;
        // Column 1: index
        std::getline(ss, token, ',');
        flow.index = std::stoi(token);
        // Column 2: flowid
        std::getline(ss, token, ',');
        flow.flowid = token;
        // Column 3: src
        std::getline(ss, token, ',');
        flow.src = std::stoi(token);
        // Column 4: dst
        std::getline(ss, token, ',');
        flow.dst = std::stoi(token);
        // Column 5: size
        std::getline(ss, token, ',');
        flow.size = std::stoull(token);
        // Column 6: start time
        std::getline(ss, token, ',');
        flow.start = std::stod(token);
        // Skip the remaining columns
        std::getline(ss, token, ',');  // Establishment (skipped)
        std::getline(ss, token, ',');  // Second index (skipped)
        flows.push_back(flow);  // Add flow to the vector
    }
    file.close();
    std::cout<<"Closed File\n";
    return flows;
}



void PrintNodeContainerIPs(std::string name, NodeContainer container)
{
    std::cout << "\n===== " << name << " =====\n";

    for (uint32_t i = 0; i < container.GetN(); i++)
    {
        Ptr<Node> node = container.Get(i);
        Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();

        std::cout << name << " Node Index: " << i << std::endl;

        for (uint32_t iface = 0; iface < ipv4->GetNInterfaces(); iface++)
        {
            for (uint32_t addrIndex = 0; addrIndex < ipv4->GetNAddresses(iface); addrIndex++)
            {
                Ipv4Address addr =
                    ipv4->GetAddress(iface, addrIndex).GetLocal();

                // Skip loopback
                if (addr != Ipv4Address("127.0.0.1"))
                {
                    std::cout << "   Interface " << iface
                              << " IP: " << addr
                              << std::endl;
                }
            }
        }
    }
}




int main (int argc, char *argv[])
{
#if 1
    LogComponentEnable ("CongaSimulationLarge", LOG_LEVEL_INFO);
#endif

    std::string inputfile;
    std::string outputfile;
    bool powerof2;

    // Command line parameters parsing
    std::string id = "0";
    std::string runModeStr = "Conga";
    unsigned randomSeed = 0;
    //std::string cdfFileName = "";
    //double load = 0.0;
    std::string transportProt = "Tcp";

    // The simulation starting and ending time
    double START_TIME = 0.0;
    double END_TIME = 50;

    //double FLOW_LAUNCH_END_TIME = 0.1;

    uint32_t linkLatency = 10;

    bool asymCapacity = false;

    uint32_t asymCapacityPoss = 40;  // 40 %

    bool resequenceBuffer = false;
    uint32_t resequenceInOrderTimer = 5; // MicroSeconds
    uint32_t resequenceInOrderSize = 100; // 100 Packets
    uint32_t resequenceOutOrderTimer = 100; // MicroSeconds
    bool resequenceBufferLog = false;

    double flowBenderT = 0.05;
    uint32_t flowBenderN = 1;

    int SERVER_COUNT = 2;
    int SPINE_COUNT = 2;
    int LEAF_COUNT = 2;
    int LINK_COUNT = 1;

    double spineLeafCapacity = 0.1;
    double leafServerCapacity = 0.1;

    uint32_t TLBMinRTT = 40;
    uint32_t TLBHighRTT = 180;
    uint32_t TLBPoss = 50;
    uint32_t TLBBetterPathRTT = 1;
    uint32_t TLBT1 = 100;
    double TLBECNPortionLow = 0.1;
    uint32_t TLBRunMode = 0;
    bool TLBProbingEnable = true;
    uint32_t TLBProbingInterval = 50;
    bool TLBSmooth = true;
    bool TLBRerouting = true;
    uint32_t TLBDREMultiply = 5;
    uint32_t TLBS = 64000;
    bool TLBReverseACK = false;
    uint32_t TLBFlowletTimeout = 500;

    //bool tcpPause = false;

    //uint32_t applicationPauseThresh = 0;
    //uint32_t applicationPauseTime = 1000;

    uint32_t cloveFlowletTimeout = 500;
    uint32_t cloveRunMode = 0;
    uint32_t cloveHalfRTT = 40;
    bool cloveDisToUncongestedPath = false;

    uint32_t quantifyRTTBase = 10;

    bool enableLargeDupAck = false;

    uint32_t congaFlowletTimeout = 500;
    uint32_t letFlowFlowletTimeout = 500;

    bool enableRandomDrop = false;
    double randomDropRate = 0.005; // 0.5%

    uint32_t blackHoleMode = 0; // When the black hole is enabled, the
    std::string blackHoleSrcAddrStr = "10.1.1.1";
    std::string blackHoleSrcMaskStr = "255.255.255.0";
    std::string blackHoleDestAddrStr = "10.1.2.0";
    std::string blackHoleDestMaskStr = "255.255.255.0";

    bool congaAwareAsym = false;    // was true
    bool asymCapacity2 = false;
    int asym = 0;

    bool enableLargeSynRetries = false;

    bool enableLargeDataRetries = false;

    bool enableFastReConnection = false;

    CommandLine cmd;
    cmd.AddValue ("inputFile", "Input file path", inputfile);
    cmd.AddValue ("outputFile", "Output file path", outputfile);
    cmd.AddValue ("powerof2", "Enable Power of 2 for Conga", powerof2);

    cmd.AddValue ("ID", "Running ID", id);
    cmd.AddValue ("StartTime", "Start time of the simulation", START_TIME);
    //cmd.AddValue ("EndTime", "End time of the simulation", END_TIME);
    //cmd.AddValue ("FlowLaunchEndTime", "End time of the flow launch period", FLOW_LAUNCH_END_TIME);
    cmd.AddValue ("runMode", "Running mode of this simulation: Conga, Conga-flow, Presto, Weighted-Presto, DRB, FlowBender, ECMP, Clove, DRILL, LetFlow", runModeStr);
    cmd.AddValue ("randomSeed", "Random seed, 0 for random generated", randomSeed);
    //cmd.AddValue ("cdfFileName", "File name for flow distribution", cdfFileName);
    //cmd.AddValue ("load", "Load of the network, 0.0 - 1.0", load);
    cmd.AddValue ("transportProt", "Transport protocol to use: Tcp, DcTcp", transportProt);
    cmd.AddValue ("linkLatency", "Link latency, should be in MicroSeconds", linkLatency);

    cmd.AddValue ("resequenceBuffer", "Whether enabling the resequence buffer", resequenceBuffer);
    cmd.AddValue ("resequenceInOrderTimer", "In order queue timeout in resequence buffer", resequenceInOrderTimer);
    cmd.AddValue ("resequenceOutOrderTimer", "Out order queue timeout in resequence buffer", resequenceOutOrderTimer);
    cmd.AddValue ("resequenceInOrderSize", "In order queue size in resequence buffer", resequenceInOrderSize);
    cmd.AddValue ("resequenceBufferLog", "Whether enabling the resequence buffer logging system", resequenceBufferLog);

    cmd.AddValue ("asymCapacity", "Whether the capacity is asym, which means some link will have only 1/10 the capacity of others", asymCapacity);
    cmd.AddValue ("asymCapacityPoss", "The possibility that a path will have only 1/10 capacity", asymCapacityPoss);

    cmd.AddValue ("flowBenderT", "The T in flowBender", flowBenderT);
    cmd.AddValue ("flowBenderN", "The N in flowBender", flowBenderN);

    cmd.AddValue ("serverCount", "The Server count", SERVER_COUNT);
    cmd.AddValue ("spineCount", "The Spine count", SPINE_COUNT);
    cmd.AddValue ("leafCount", "The Leaf count", LEAF_COUNT);
    cmd.AddValue ("linkCount", "The Link count", LINK_COUNT);

    cmd.AddValue ("spineLeafCapacity", "Spine <-> Leaf capacity in Gbps", spineLeafCapacity);
    cmd.AddValue ("leafServerCapacity", "Leaf <-> Server capacity in Gbps", leafServerCapacity);

    cmd.AddValue ("TLBMinRTT", "Min RTT used to judge a good path in TLB", TLBMinRTT);
    cmd.AddValue ("TLBHighRTT", "High RTT used to judge a bad path in TLB", TLBHighRTT);
    cmd.AddValue ("TLBPoss", "Possibility to change the path in TLB", TLBPoss);
    cmd.AddValue ("TLBBetterPathRTT", "RTT Threshold used to judge one path is better than another in TLB", TLBBetterPathRTT);
    cmd.AddValue ("TLBT1", "The path aging time interval in TLB", TLBT1);
    cmd.AddValue ("TLBECNPortionLow", "The ECN portion used in judging a good path in TLB", TLBECNPortionLow);
    cmd.AddValue ("TLBRunMode", "The running mode of TLB, 0 for minimize counter, 1 for minimize RTT, 2 for random, 11 for RTT counter, 12 for RTT DRE", TLBRunMode);
    cmd.AddValue ("TLBProbingEnable", "Whether the TLB probing is enable", TLBProbingEnable);
    cmd.AddValue ("TLBProbingInterval", "Probing interval for TLB probing", TLBProbingInterval);
    cmd.AddValue ("TLBSmooth", "Whether the RTT calculation is smooth", TLBSmooth);
    cmd.AddValue ("TLBRerouting", "Whether the rerouting is enabled in TLB", TLBRerouting);
    cmd.AddValue ("TLBDREMultiply", "DRE multiply factor in TLB", TLBDREMultiply);
    cmd.AddValue ("TLBS", "The S used to judge a whether a flow should change path in TLB", TLBS);
    cmd.AddValue ("TLBReverseACK", "Whether to enable the TLB reverse ACK path selection", TLBReverseACK);
    cmd.AddValue ("quantifyRTTBase", "The quantify RTT base in TLB", quantifyRTTBase);
    cmd.AddValue ("TLBFlowletTimeout", "The TLB flowlet timeout", TLBFlowletTimeout);

    //cmd.AddValue ("TcpPause", "Whether TCP will pause in TLB & FlowBender", tcpPause);

    //cmd.AddValue ("applicationPauseThresh", "How many packets can pass before we have delay, 0 for disable", applicationPauseThresh);
    //cmd.AddValue ("applicationPauseTime", "The time for a delay, in MicroSeconds", applicationPauseTime);

    cmd.AddValue ("cloveFlowletTimeout", "Flowlet timeout for Clove", cloveFlowletTimeout);
    cmd.AddValue ("cloveRunMode", "Clove run mode, 1 for edge flowlet, 2 for ECN, 3 for INT (not yet implemented)", cloveRunMode);
    cmd.AddValue ("cloveHalfRTT", "Half RTT used in Clove ECN", cloveHalfRTT);
    cmd.AddValue ("cloveDisToUncongestedPath", "Whether Clove will distribute the weight to uncongested path (no ECN) or all paths", cloveDisToUncongestedPath);

    cmd.AddValue ("enableLargeDupAck", "Whether to set the ReTxThreshold to a very large value to mask reordering", enableLargeDupAck);

    cmd.AddValue ("congaFlowletTimeout", "Flowlet timeout in Conga", congaFlowletTimeout);
    cmd.AddValue ("letFlowFlowletTimeout", "Flowlet timeout in LetFlow", letFlowFlowletTimeout);

    cmd.AddValue ("enableRandomDrop", "Whether the Spine-0 to other leaves has the random drop problem", enableRandomDrop);
    cmd.AddValue ("randomDropRate", "The random drop rate when the random drop is enabled", randomDropRate);

    cmd.AddValue ("blackHoleMode", "The packet black hole mode, 0 to disable, 1 src, 2 dest, 3 src/dest pair", blackHoleMode);
    cmd.AddValue ("blackHoleSrcAddr", "The packet black hole source address", blackHoleSrcAddrStr);
    cmd.AddValue ("blackHoleSrcMask", "The packet black hole source mask", blackHoleSrcMaskStr);
    cmd.AddValue ("blackHoleDestAddr", "The packet black hole destination address", blackHoleDestAddrStr);
    cmd.AddValue ("blackHoleDestMask", "The packet black hole destination mask", blackHoleDestMaskStr);

    cmd.AddValue ("congaAwareAsym", "Whether Conga is aware of the capacity of asymmetric path capacity", congaAwareAsym);

    cmd.AddValue ("asymCapacity2", "Whether the Spine0-Leaf0's capacity is asymmetric", asymCapacity2);
    cmd.AddValue ("asym", "Add the number of the leaf-spine link to fail (Range: 1 - LEAF_COUNT*SPINE_COUNT   (Leaf Major))", asym);

    cmd.AddValue ("enableLargeSynRetries", "Whether the SYN packet would retry thousands of times", enableLargeSynRetries);
    cmd.AddValue ("enableFastReConnection", "Whether the SYN gap will be very small when reconnecting", enableFastReConnection);
    cmd.AddValue ("enableLargeDataRetries", "Whether the data retransmission will be more than 6 times", enableLargeDataRetries);

    cmd.Parse (argc, argv);

    //utilStart=START_TIME;
    //utilEnd=END_TIME;

    uint64_t SPINE_LEAF_CAPACITY = spineLeafCapacity * LINK_CAPACITY_BASE;
    uint64_t LEAF_SERVER_CAPACITY = leafServerCapacity * LINK_CAPACITY_BASE;
    Time LINK_LATENCY = MicroSeconds (linkLatency);

    Ipv4Address blackHoleSrcAddr = Ipv4Address (blackHoleSrcAddrStr.c_str ());
    Ipv4Mask blackHoleSrcMask = Ipv4Mask (blackHoleSrcMaskStr.c_str ());
    Ipv4Address blackHoleDestAddr = Ipv4Address (blackHoleDestAddrStr.c_str ());
    Ipv4Mask blackHoleDestMask = Ipv4Mask (blackHoleDestMaskStr.c_str ());

    RunMode runMode;
    if (runModeStr.compare ("Conga") == 0)
    {
        runMode = CONGA;
    }
    else if (runModeStr.compare ("Conga-flow") == 0)
    {
        runMode = CONGA_FLOW;
    }
    else if (runModeStr.compare ("Conga-ECMP") == 0)
    {
        runMode = CONGA_ECMP;
    }
    else if (runModeStr.compare ("Presto") == 0)
    {
        if (LINK_COUNT != 1)
        {
            NS_LOG_ERROR ("Presto currently does not support link count more than 1");
            return 0;
        }
        runMode = PRESTO;
    }
    else if (runModeStr.compare ("Weighted-Presto") == 0)
    {
        if (asymCapacity == false && asymCapacity2 == false)
        {
            NS_LOG_ERROR ("The Weighted-Presto has to work with asymmetric topology. For a symmetric topology, please use Presto instead");
            return 0;
        }
        runMode = WEIGHTED_PRESTO;
    }
    else if (runModeStr.compare ("DRB") == 0)
    {
        if (LINK_COUNT != 1)
        {
            NS_LOG_ERROR ("DRB currently does not support link count more than 1");
            return 0;
        }
        runMode = DRB;
    }
    else if (runModeStr.compare ("FlowBender") == 0)
    {
        runMode = FlowBender;
    }
    else if (runModeStr.compare ("ECMP") == 0)
    {
        runMode = ECMP;
    }
    else if (runModeStr.compare ("TLB") == 0)
    {
        std::cout << Ipv4TLB::GetLogo () << std::endl;
        if (LINK_COUNT != 1)
        {
            NS_LOG_ERROR ("TLB currently does not support link count more than 1");
            return 0;
        }
        runMode = TLB;
    }
    else if (runModeStr.compare ("Clove") == 0)
    {
        runMode = Clove;
    }
    else if (runModeStr.compare ("DRILL") == 0)
    {
        runMode = DRILL;
    }
    else if (runModeStr.compare ("LetFlow") == 0)
    {
        runMode = LetFlow;
    }
    else
    {
        NS_LOG_ERROR ("The running mode should be TLB, Conga, Conga-flow, Conga-ECMP, Presto, FlowBender, DRB and ECMP");
        return 0;
    }

    //if (load < 0.0 || load >= 1.0)
    //{
    //    NS_LOG_ERROR ("The network load should within 0.0 and 1.0");
    //    return 0;
    //}

    if (transportProt.compare ("DcTcp") == 0)
    {
	    NS_LOG_INFO ("Enabling DcTcp");
        Config::SetDefault ("ns3::TcpL4Protocol::SocketType", TypeIdValue (TcpDCTCP::GetTypeId ()));
        Config::SetDefault ("ns3::RedQueueDisc::Mode", StringValue ("QUEUE_MODE_BYTES"));
    	Config::SetDefault ("ns3::RedQueueDisc::MeanPktSize", UintegerValue (PACKET_SIZE));
        Config::SetDefault ("ns3::RedQueueDisc::QueueLimit", UintegerValue (BUFFER_SIZE * PACKET_SIZE));
        Config::SetDefault ("ns3::QueueDisc::Quota", UintegerValue (BUFFER_SIZE));
        Config::SetDefault ("ns3::RedQueueDisc::Gentle", BooleanValue (false));
    }

    if (resequenceBuffer)
    {
	    NS_LOG_INFO ("Enabling Resequence Buffer");
	    Config::SetDefault ("ns3::TcpSocketBase::ResequenceBuffer", BooleanValue (true));
        Config::SetDefault ("ns3::TcpResequenceBuffer::InOrderQueueTimerLimit", TimeValue (MicroSeconds (resequenceInOrderTimer)));
        Config::SetDefault ("ns3::TcpResequenceBuffer::SizeLimit", UintegerValue (resequenceInOrderSize));
        Config::SetDefault ("ns3::TcpResequenceBuffer::OutOrderQueueTimerLimit", TimeValue (MicroSeconds (resequenceOutOrderTimer)));
    }

    if (runMode == TLB)
    {
        NS_LOG_INFO ("Enabling TLB");
        Config::SetDefault ("ns3::TcpSocketBase::TLB", BooleanValue (true));
        Config::SetDefault ("ns3::TcpSocketBase::TLBReverseACK", BooleanValue (TLBReverseACK));
        Config::SetDefault ("ns3::Ipv4TLB::MinRTT", TimeValue (MicroSeconds (TLBMinRTT)));
        Config::SetDefault ("ns3::Ipv4TLB::HighRTT", TimeValue (MicroSeconds (TLBHighRTT)));
        Config::SetDefault ("ns3::Ipv4TLB::BetterPathRTTThresh", TimeValue (MicroSeconds (TLBBetterPathRTT)));
        Config::SetDefault ("ns3::Ipv4TLB::ChangePathPoss", UintegerValue (TLBPoss));
        Config::SetDefault ("ns3::Ipv4TLB::T1", TimeValue (MicroSeconds (TLBT1)));
        Config::SetDefault ("ns3::Ipv4TLB::ECNPortionLow", DoubleValue (TLBECNPortionLow));
        Config::SetDefault ("ns3::Ipv4TLB::RunMode", UintegerValue (TLBRunMode));
        Config::SetDefault ("ns3::Ipv4TLBProbing::ProbeInterval", TimeValue (MicroSeconds (TLBProbingInterval)));
        Config::SetDefault ("ns3::Ipv4TLB::IsSmooth", BooleanValue (TLBSmooth));
        Config::SetDefault ("ns3::Ipv4TLB::Rerouting", BooleanValue (TLBRerouting));
        Config::SetDefault ("ns3::Ipv4TLB::DREMultiply", UintegerValue (TLBDREMultiply));
        Config::SetDefault ("ns3::Ipv4TLB::S", UintegerValue(TLBS));
        Config::SetDefault ("ns3::Ipv4TLB::QuantifyRttBase", TimeValue (MicroSeconds (quantifyRTTBase)));
        Config::SetDefault ("ns3::Ipv4TLB::FlowletTimeout", TimeValue (MicroSeconds (TLBFlowletTimeout)));
    }

    if (runMode == Clove)
    {
        NS_LOG_INFO ("Enabling Clove");
        Config::SetDefault ("ns3::TcpSocketBase::Clove", BooleanValue (true));
        Config::SetDefault ("ns3::Ipv4Clove::FlowletTimeout", TimeValue (MicroSeconds (cloveFlowletTimeout)));
        Config::SetDefault ("ns3::Ipv4Clove::RunMode", UintegerValue (cloveRunMode));
        Config::SetDefault ("ns3::Ipv4Clove::HalfRTT", TimeValue (MicroSeconds (cloveHalfRTT)));
        Config::SetDefault ("ns3::Ipv4Clove::DisToUncongestedPath", BooleanValue (cloveDisToUncongestedPath));
    }

    //if (tcpPause)
    //{
    //    NS_LOG_INFO ("Enabling TCP pause");
    //    Config::SetDefault ("ns3::TcpSocketBase::Pause", BooleanValue (true));
    //}

    NS_LOG_INFO ("Config parameters");
    Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue(PACKET_SIZE));
    Config::SetDefault ("ns3::TcpSocket::DelAckCount", UintegerValue (0));
    if (enableFastReConnection)
    {
        Config::SetDefault ("ns3::TcpSocket::ConnTimeout", TimeValue (MicroSeconds (40)));
    }
    else
    {
        Config::SetDefault ("ns3::TcpSocket::ConnTimeout", TimeValue (MilliSeconds (5)));
    }
    Config::SetDefault ("ns3::TcpSocket::InitialCwnd", UintegerValue (10));
    Config::SetDefault ("ns3::TcpSocketBase::MinRto", TimeValue (MilliSeconds (5)));
    Config::SetDefault ("ns3::TcpSocketBase::ClockGranularity", TimeValue (MicroSeconds (100)));
    Config::SetDefault ("ns3::RttEstimator::InitialEstimation", TimeValue (MicroSeconds (80)));
    //Config::SetDefault ("ns3::TcpSocket::SndBufSize", UintegerValue (160000000));
    //Config::SetDefault ("ns3::TcpSocket::RcvBufSize", UintegerValue (160000000));

    if (enableLargeDupAck)
    {
        Config::SetDefault ("ns3::TcpSocketBase::ReTxThreshold", UintegerValue (1000));
    }

    if (enableLargeSynRetries)
    {
        Config::SetDefault ("ns3::TcpSocket::ConnCount", UintegerValue (10000));
    }

    if (enableLargeDataRetries)
    {
        Config::SetDefault ("ns3::TcpSocket::DataRetries", UintegerValue (10000));
    }

    NodeContainer spines;
    spines.Create (SPINE_COUNT);
    NodeContainer leaves;
    leaves.Create (LEAF_COUNT);
    NodeContainer servers;
    servers.Create (SERVER_COUNT * LEAF_COUNT);

    std::cout<<"Created Nodes\n";

    NS_LOG_INFO ("Install Internet stacks");
    InternetStackHelper internet;
    Ipv4StaticRoutingHelper staticRoutingHelper;
    Ipv4CongaRoutingHelper congaRoutingHelper;
    Ipv4GlobalRoutingHelper globalRoutingHelper;
    Ipv4ListRoutingHelper listRoutingHelper;
    Ipv4XPathRoutingHelper xpathRoutingHelper;
    Ipv4DrbRoutingHelper drbRoutingHelper;
    Ipv4DrillRoutingHelper drillRoutingHelper;
    Ipv4LetFlowRoutingHelper letFlowRoutingHelper;

    if (runMode == CONGA || runMode == CONGA_FLOW || runMode == CONGA_ECMP)
    {
	    internet.SetRoutingHelper (staticRoutingHelper);
        internet.Install (servers);

        internet.SetRoutingHelper (congaRoutingHelper);
        internet.Install (spines);
    	internet.Install (leaves);

        std::cout<<"RUNMODE CONGA selected\n";
    }
    else if (runMode == PRESTO || runMode == DRB || runMode == WEIGHTED_PRESTO)
    {
        if (runMode == DRB)
        {
            Config::SetDefault ("ns3::Ipv4DrbRouting::Mode", UintegerValue (0)); // Per dest
        }
        else
        {
            Config::SetDefault ("ns3::Ipv4DrbRouting::Mode", UintegerValue (1)); // Per flow
        }

        listRoutingHelper.Add (drbRoutingHelper, 1);
        listRoutingHelper.Add (globalRoutingHelper, 0);
        internet.SetRoutingHelper (listRoutingHelper);
        internet.Install (servers);

        listRoutingHelper.Clear ();
        listRoutingHelper.Add (xpathRoutingHelper, 1);
        listRoutingHelper.Add (globalRoutingHelper, 0);
        internet.SetRoutingHelper (listRoutingHelper);
        internet.Install (spines);
        internet.Install (leaves);
    }
    else if (runMode == TLB)
    {
        internet.SetTLB (true);
        internet.Install (servers);

        internet.SetTLB (false);
        listRoutingHelper.Add (xpathRoutingHelper, 1);
        listRoutingHelper.Add (globalRoutingHelper, 0);
        internet.SetRoutingHelper (listRoutingHelper);
        Config::SetDefault ("ns3::Ipv4GlobalRouting::PerflowEcmpRouting", BooleanValue(true));

        internet.Install (spines);
        internet.Install (leaves);
    }
    else if (runMode == Clove)
    {
        internet.SetClove (true);
        internet.Install (servers);

        internet.SetClove (false);
        listRoutingHelper.Add (xpathRoutingHelper, 1);
        listRoutingHelper.Add (globalRoutingHelper, 0);
        internet.SetRoutingHelper (listRoutingHelper);
        Config::SetDefault ("ns3::Ipv4GlobalRouting::PerflowEcmpRouting", BooleanValue(true));

        internet.Install (spines);
        internet.Install (leaves);
    }
    else if (runMode == DRILL)
    {
	    internet.SetRoutingHelper (staticRoutingHelper);
        internet.Install (servers);

        internet.SetRoutingHelper (drillRoutingHelper);
        internet.Install (spines);
    	internet.Install (leaves);
    }
    else if (runMode == LetFlow)
    {
        internet.SetRoutingHelper (staticRoutingHelper);
        internet.Install (servers);

        internet.SetRoutingHelper (letFlowRoutingHelper);
        internet.Install (spines);
        internet.Install (leaves);
    }
    else if (runMode == ECMP || runMode == FlowBender)
    {
        if (runMode == FlowBender)
        {
            NS_LOG_INFO ("Enabling Flow Bender");
            if (transportProt.compare ("Tcp") == 0)
            {
                NS_LOG_ERROR ("FlowBender has to be working with DCTCP");
                return 0;
            }
            Config::SetDefault ("ns3::TcpSocketBase::FlowBender", BooleanValue (true));
            Config::SetDefault ("ns3::TcpFlowBender::T", DoubleValue (flowBenderT));
            Config::SetDefault ("ns3::TcpFlowBender::N", UintegerValue (flowBenderN));
        }

	    internet.SetRoutingHelper (globalRoutingHelper);
        Config::SetDefault ("ns3::Ipv4GlobalRouting::FlowEcmpRouting", BooleanValue(true));

	    internet.Install (servers);
	    internet.Install (spines);
    	internet.Install (leaves);
    }


    NS_LOG_INFO ("Install channels and assign addresses");

    PointToPointHelper p2p;
    Ipv4AddressHelper ipv4;

    TrafficControlHelper tc;
    if (transportProt.compare ("DcTcp") == 0)
    {
        tc.SetRootQueueDisc ("ns3::RedQueueDisc", "MinTh", DoubleValue (RED_QUEUE_MARKING * PACKET_SIZE),
                                                  "MaxTh", DoubleValue (RED_QUEUE_MARKING * PACKET_SIZE));
    }

    NS_LOG_INFO ("Configuring servers");

    std::cout<<"Configuring servers"<<std::endl;
    // Setting servers
    p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (LEAF_SERVER_CAPACITY)));
    p2p.SetChannelAttribute ("Delay", TimeValue(LINK_LATENCY));
    if (transportProt.compare ("Tcp") == 0)
    {
     	p2p.SetQueue ("ns3::DropTailQueue", "MaxPackets", UintegerValue (BUFFER_SIZE));
    }
    else
    {
	    p2p.SetQueue ("ns3::DropTailQueue", "MaxPackets", UintegerValue (10));
    }

    ipv4.SetBase ("10.1.0.0", "255.255.255.0");

    std::vector<Ipv4Address> leafNetworks (LEAF_COUNT);

    std::vector<Ipv4Address> serverAddresses (SERVER_COUNT * LEAF_COUNT);

    std::map<std::pair<int, int>, uint32_t> leafToSpinePath;
    std::map<std::pair<int, int>, uint32_t> spineToLeafPath;

    std::vector<Ptr<Ipv4TLBProbing> > probings (SERVER_COUNT * LEAF_COUNT);

    for (int i = 0; i < LEAF_COUNT; i++)
    {
	    Ipv4Address network = ipv4.NewNetwork ();
        leafNetworks[i] = network;

        for (int j = 0; j < SERVER_COUNT; j++)
        {
            int serverIndex = i * SERVER_COUNT + j;
            NodeContainer nodeContainer = NodeContainer (leaves.Get (i), servers.Get (serverIndex));
            NetDeviceContainer netDeviceContainer = p2p.Install (nodeContainer);

            if (transportProt.compare ("DcTcp") == 0)
		    {
		        NS_LOG_INFO ("Install RED Queue for leaf: " << i << " and server: " << j);
	            tc.Install (netDeviceContainer);
            }
            Ipv4InterfaceContainer interfaceContainer = ipv4.Assign (netDeviceContainer);

            NS_LOG_INFO ("Leaf - " << i << " is connected to Server - " << j << " with address "
                    << interfaceContainer.GetAddress(0) << " <-> " << interfaceContainer.GetAddress (1)
                    << " with port " << netDeviceContainer.Get (0)->GetIfIndex () << " <-> " << netDeviceContainer.Get (1)->GetIfIndex ());

            serverAddresses [serverIndex] = interfaceContainer.GetAddress (1);
		    if (transportProt.compare ("Tcp") == 0)
            {
                tc.Uninstall (netDeviceContainer);
            }

            if (runMode == CONGA || runMode == CONGA_FLOW || runMode == CONGA_ECMP)
            {
                // All servers just forward the packet to leaf switch
		        staticRoutingHelper.GetStaticRouting (servers.Get (serverIndex)->GetObject<Ipv4> ())->
			                AddNetworkRouteTo (Ipv4Address ("0.0.0.0"),
					                           Ipv4Mask ("0.0.0.0"),
                                               netDeviceContainer.Get (1)->GetIfIndex ());
		        // Conga leaf switches forward the packet to the correct servers
                congaRoutingHelper.GetCongaRouting (leaves.Get (i)->GetObject<Ipv4> ())->
			                AddRoute (interfaceContainer.GetAddress (1),
				                           Ipv4Mask("255.255.255.255"),
                                           netDeviceContainer.Get (0)->GetIfIndex ());
                for (int k = 0; k < LEAF_COUNT; k++)
	            {
                    congaRoutingHelper.GetCongaRouting (leaves.Get (k)->GetObject<Ipv4> ())->
			                 AddAddressToLeafIdMap (interfaceContainer.GetAddress (1), i);
	            }
               std::cout<<"CONGA Routing Table created\n";
            }

            if (runMode == DRILL)
            {
                // All servers just forward the packet to leaf switch
		        staticRoutingHelper.GetStaticRouting (servers.Get (serverIndex)->GetObject<Ipv4> ())->
			                AddNetworkRouteTo (Ipv4Address ("0.0.0.0"),
					                           Ipv4Mask ("0.0.0.0"),
                                               netDeviceContainer.Get (1)->GetIfIndex ());

                // DRILL leaf switches forward the packet to the correct servers
                drillRoutingHelper.GetDrillRouting (leaves.Get (i)->GetObject<Ipv4> ())->
			                AddRoute (interfaceContainer.GetAddress (1),
				                      Ipv4Mask("255.255.255.255"),
                                      netDeviceContainer.Get (0)->GetIfIndex ());
            }

            if (runMode == LetFlow)
            {
                // All servers just forward the packet to leaf switch
		        staticRoutingHelper.GetStaticRouting (servers.Get (serverIndex)->GetObject<Ipv4> ())->
			                AddNetworkRouteTo (Ipv4Address ("0.0.0.0"),
					                           Ipv4Mask ("0.0.0.0"),
                                               netDeviceContainer.Get (1)->GetIfIndex ());

                Ptr<Ipv4LetFlowRouting> letFlowLeaf = letFlowRoutingHelper.GetLetFlowRouting (leaves.Get (i)->GetObject<Ipv4> ());

                // LetFlow leaf switches forward the packet to the correct servers
                letFlowLeaf->AddRoute (interfaceContainer.GetAddress (1),
				                       Ipv4Mask("255.255.255.255"),
                                       netDeviceContainer.Get (0)->GetIfIndex ());
                letFlowLeaf->SetFlowletTimeout (MicroSeconds (letFlowFlowletTimeout));
            }

            if (runMode == TLB)
            {
                for (int k = 0; k < SERVER_COUNT * LEAF_COUNT; k++)
                {
                    Ptr<Ipv4TLB> tlb = servers.Get (k)->GetObject<Ipv4TLB> ();
                    tlb->AddAddressWithTor (interfaceContainer.GetAddress (1), i);
                    // NS_LOG_INFO ("Configuring TLB with " << k << "'s server, inserting server: " << j << " under leaf: " << i);
                }
            }

            if (runMode == Clove)
            {
                for (int k = 0; k < SERVER_COUNT * LEAF_COUNT; k++)
                {
                    Ptr<Ipv4Clove> clove = servers.Get (k)->GetObject<Ipv4Clove> ();
                    clove->AddAddressWithTor (interfaceContainer.GetAddress (1), i);
                }

            }
        }
    }

    NS_LOG_INFO ("Configuring switches");
    std::cout<<"Configuring switches\n";
    // ;Setting up switches
    p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (SPINE_LEAF_CAPACITY)));
    std::set<std::pair<uint32_t, uint32_t> > asymLink; // set< (A, B) > Leaf A -> Spine B is asymmetric

    for (int i = 0; i < LEAF_COUNT; i++)
    {
        if (runMode == CONGA || runMode == CONGA_FLOW || runMode == CONGA_ECMP)
	    {
	        Ptr<Ipv4CongaRouting> congaLeaf = congaRoutingHelper.GetCongaRouting (leaves.Get (i)->GetObject<Ipv4> ());
            congaLeaf->SetLeafId (i);
	        congaLeaf->SetTDre (MicroSeconds (30));
	        congaLeaf->SetAlpha (0.2);
	        congaLeaf->SetLinkCapacity(DataRate(SPINE_LEAF_CAPACITY));
	        if (runMode == CONGA)
	        {
	            congaLeaf->SetFlowletTimeout (MicroSeconds (congaFlowletTimeout));
                if(powerof2)
                {
                    congaLeaf->EnablePowerOf2 ();
                }
	        }
	        if (runMode == CONGA_FLOW)
	        {
	            congaLeaf->SetFlowletTimeout (MilliSeconds (13));
                if(powerof2)
                {
                    congaLeaf->EnablePowerOf2 ();
                }
	        }
	        if (runMode == CONGA_ECMP)
	        {
	            congaLeaf->EnableEcmpMode ();
	        }
           std::cout<<"CONGA Switches configured\n";
        }

        for (int j = 0; j < SPINE_COUNT; j++)
        {

        for (int l = 0; l < LINK_COUNT; l++)
        {
            bool isAsymCapacity = false;

            if (asymCapacity && static_cast<uint32_t> (rand () % 100) < asymCapacityPoss)
            {
                isAsymCapacity = true;
            }

            if (asymCapacity2 && i == 0 && j ==0)
            {
                isAsymCapacity = true;
            }

            if (asym == ( i*SPINE_COUNT +j+1 ))
            {
                isAsymCapacity = true;
            }

            // TODO
            uint64_t spineLeafCapacity = SPINE_LEAF_CAPACITY;

            if (isAsymCapacity)
            {
                spineLeafCapacity = SPINE_LEAF_CAPACITY / 2;
                asymLink.insert (std::make_pair (i, j));
                asymLink.insert (std::make_pair (j, i));
            }

            p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (spineLeafCapacity)));
            ipv4.NewNetwork ();

            NodeContainer nodeContainer = NodeContainer (leaves.Get (i), spines.Get (j));
            NetDeviceContainer netDeviceContainer = p2p.Install (nodeContainer);
		    if (transportProt.compare ("DcTcp") == 0)
		    {
		        NS_LOG_INFO ("Install RED Queue for leaf: " << i << " and spine: " << j);
                if (enableRandomDrop)
                {
                    if (j == 0)
                    {
                        Config::SetDefault ("ns3::RedQueueDisc::DropRate", DoubleValue (0.0));
                        tc.Install (netDeviceContainer.Get (0)); // Leaf to Spine Queue
                        Config::SetDefault ("ns3::RedQueueDisc::DropRate", DoubleValue (randomDropRate));
                        tc.Install (netDeviceContainer.Get (1)); // Spine to Leaf Queue
                    }
                    else
                    {
                        Config::SetDefault ("ns3::RedQueueDisc::DropRate", DoubleValue (0.0));
	                    tc.Install (netDeviceContainer);
                    }
                }
                else if (blackHoleMode != 0)
                {
                    if (j == 0)
                    {
                        Config::SetDefault ("ns3::RedQueueDisc::BlackHole", UintegerValue (0));
                        tc.Install (netDeviceContainer.Get (0)); // Leaf to Spine Queue
                        Config::SetDefault ("ns3::RedQueueDisc::BlackHole", UintegerValue (blackHoleMode));
                        tc.Install (netDeviceContainer.Get (1)); // Spine to Leaf Queue
                        Ptr<TrafficControlLayer> tc = netDeviceContainer.Get (1)->GetNode ()->GetObject<TrafficControlLayer> ();
                        Ptr<QueueDisc> queueDisc = tc->GetRootQueueDiscOnDevice (netDeviceContainer.Get (1));
                        Ptr<RedQueueDisc> redQueueDisc = DynamicCast<RedQueueDisc> (queueDisc);
                        redQueueDisc->SetBlackHoleSrc (blackHoleSrcAddr, blackHoleSrcMask);
                        redQueueDisc->SetBlackHoleDest (blackHoleDestAddr, blackHoleDestMask);
                    }
                    else
                    {
                        Config::SetDefault ("ns3::RedQueueDisc::BlackHole", UintegerValue (0));
                        tc.Install (netDeviceContainer);
                    }
                }
                else
                {
	                tc.Install (netDeviceContainer);
                }
            }
            Ipv4InterfaceContainer ipv4InterfaceContainer = ipv4.Assign (netDeviceContainer);
            NS_LOG_INFO ("Leaf - " << i << " is connected to Spine - " << j << " with address "
                    << ipv4InterfaceContainer.GetAddress(0) << " <-> " << ipv4InterfaceContainer.GetAddress (1)
                    << " with port " << netDeviceContainer.Get (0)->GetIfIndex () << " <-> " << netDeviceContainer.Get (1)->GetIfIndex ()
                    << " with data rate " << spineLeafCapacity);

            if (runMode == TLB || runMode == DRB || runMode == PRESTO || runMode == WEIGHTED_PRESTO || runMode == Clove)
            {
                std::pair<int, int> leafToSpine = std::make_pair(i, j);
                leafToSpinePath[leafToSpine] = netDeviceContainer.Get (0)->GetIfIndex ();

                std::pair<int, int> spineToLeaf = std::make_pair(j, i);
                spineToLeafPath[spineToLeaf] = netDeviceContainer.Get (1)->GetIfIndex ();
            }

		    if (transportProt.compare ("Tcp") == 0)
            {
                tc.Uninstall (netDeviceContainer);
            }

            if (runMode == CONGA || runMode == CONGA_FLOW || runMode == CONGA_ECMP)
            {
		        //For each conga leaf switch, routing entry to route the packet to OTHER leaves should be added
                for (int k = 0; k < LEAF_COUNT; k++)
		        {
		            if (k != i)
		            {
			            congaRoutingHelper.GetCongaRouting (leaves.Get (i)->GetObject<Ipv4> ())->
				                                            AddRoute (leafNetworks[k],
				  	                                        Ipv4Mask("255.255.255.0"),
                                                            netDeviceContainer.Get (0)->GetIfIndex ());
                    }
                }
	            // For each conga spine switch, routing entry to THIS leaf switch should be added
		        Ptr<Ipv4CongaRouting> congaSpine = congaRoutingHelper.GetCongaRouting (spines.Get (j)->GetObject<Ipv4> ());
		        congaSpine->SetTDre (MicroSeconds (30));
		        congaSpine->SetAlpha (0.2);
		        congaSpine->SetLinkCapacity(DataRate(SPINE_LEAF_CAPACITY));
                if(powerof2)
                {
                    congaSpine->EnablePowerOf2 ();
                }
               if (runMode == CONGA_ECMP)
		        {
	    		    congaSpine->EnableEcmpMode ();
		        }
	            congaSpine->AddRoute (leafNetworks[i],
				                      Ipv4Mask("255.255.255.0"),
                                      netDeviceContainer.Get (1)->GetIfIndex ());
               if (isAsymCapacity)
                {
                    uint64_t congaAwareCapacity = congaAwareAsym ? spineLeafCapacity : SPINE_LEAF_CAPACITY;
                    Ptr<Ipv4CongaRouting> congaLeaf = congaRoutingHelper.GetCongaRouting (leaves.Get (i)->GetObject<Ipv4> ());
                    congaLeaf->SetLinkCapacity (netDeviceContainer.Get (0)->GetIfIndex (), DataRate (congaAwareCapacity));
                    NS_LOG_INFO ("Reducing Link Capacity of Conga Leaf: " << i << " with port: " << netDeviceContainer.Get (0)->GetIfIndex ());
                    congaSpine->SetLinkCapacity(netDeviceContainer.Get (1)->GetIfIndex (), DataRate (congaAwareCapacity));
                    NS_LOG_INFO ("Reducing Link Capacity of Conga Spine: " << j << " with port: " << netDeviceContainer.Get (1)->GetIfIndex ());
                   std::cout<<"CONGA Asym\n";
                }

                //NS_LOG_INFO ("Populate global routing tables");
                //Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

                
	        }

            if (runMode == DRILL)
            {
                // For each drill leaf switch, routing entry to route the packet to OTHER leaves should be added
                for (int k = 0; k < LEAF_COUNT; k++)
		        {
		            if (k != i)
		            {
                        drillRoutingHelper.GetDrillRouting (leaves.Get (i)->GetObject<Ipv4> ())->
				                                            AddRoute (leafNetworks[k],
				  	                                        Ipv4Mask("255.255.255.0"),
                                  	                         netDeviceContainer.Get (0)->GetIfIndex ());
                    }
                }

                // For each drill spine switch, routing entry to THIS leaf switch should be added
                Ptr<Ipv4DrillRouting> drillSpine = drillRoutingHelper.GetDrillRouting (spines.Get (j)->GetObject<Ipv4> ());
                drillSpine->AddRoute (leafNetworks[i],
				                      Ipv4Mask("255.255.255.0"),
                                      netDeviceContainer.Get (1)->GetIfIndex ());
	        }

            if (runMode == LetFlow)
            {
                // For each LetFlow leaf switch, routing entry to route the packet to OTHER leaves should be added
                for (int k = 0; k < LEAF_COUNT; k++)
		        {
		            if (k != i)
		            {
                        letFlowRoutingHelper.GetLetFlowRouting (leaves.Get (i)->GetObject<Ipv4> ())->
				                                                AddRoute (leafNetworks[k],
				  	                                            Ipv4Mask("255.255.255.0"),
                                  	                            netDeviceContainer.Get (0)->GetIfIndex ());
                    }
                }

                // For each LetFlow spine switch, routing entry to THIS leaf switch should be added
                Ptr<Ipv4LetFlowRouting> letFlowSpine = letFlowRoutingHelper.GetLetFlowRouting (spines.Get (j)->GetObject<Ipv4> ());
                letFlowSpine->AddRoute (leafNetworks[i],
				                        Ipv4Mask("255.255.255.0"),
                                        netDeviceContainer.Get (1)->GetIfIndex ());
                letFlowSpine->SetFlowletTimeout (MicroSeconds (letFlowFlowletTimeout));
	        }
        }
        }
    }

    if (runMode == ECMP || runMode == PRESTO || runMode == WEIGHTED_PRESTO || runMode == DRB || runMode == FlowBender || runMode == TLB || runMode == Clove)
    {
        NS_LOG_INFO ("Populate global routing tables");
        Ipv4GlobalRoutingHelper::PopulateRoutingTables ();
    }

    if (runMode == DRB || runMode == PRESTO || runMode == WEIGHTED_PRESTO)
    {
        NS_LOG_INFO ("Configuring DRB / PRESTO paths");
        for (int i = 0; i < LEAF_COUNT; i++)
        {
            for (int j = 0; j < SERVER_COUNT; j++)
            {
                for (int k = 0; k < SPINE_COUNT; k++)
                {
                    int serverIndex = i * SERVER_COUNT + j;
                    Ptr<Ipv4DrbRouting> drbRouting = drbRoutingHelper.GetDrbRouting (servers.Get (serverIndex)->GetObject<Ipv4> ());
                    if (runMode == DRB)
                    {
                        drbRouting->AddPath (leafToSpinePath[std::make_pair (i, k)]);
                    }
                    else if (runMode == WEIGHTED_PRESTO)
                    {
                        // If the capacity of a uplink is reduced, the weight should be reduced either
                        if (asymLink.find (std::make_pair(i, k)) != asymLink.end ())
                        {
                            drbRouting->AddWeightedPath (PRESTO_RATIO * 0.2, leafToSpinePath[std::make_pair (i, k)]);
                        }
                        else
                        {
                            // Check whether the spine down to the leaf is reduced and add the exception
                            std::set<Ipv4Address> exclusiveIPs;
                            for (int l = 0; l < LEAF_COUNT; l++)
                            {
                                if (asymLink.find (std::make_pair(k, l)) != asymLink.end ())
                                {
                                    for (int m = l * SERVER_COUNT; m < l * SERVER_COUNT + SERVER_COUNT; m++)
                                    {
                                        Ptr<Node> destServer = servers.Get (m);
                                        Ptr<Ipv4> ipv4 = destServer->GetObject<Ipv4> ();
                                        Ipv4InterfaceAddress destInterface = ipv4->GetAddress (1,0);
                                        Ipv4Address destAddress = destInterface.GetLocal ();
                                        drbRouting->AddWeightedPath (destAddress, PRESTO_RATIO * 0.2, leafToSpinePath[std::make_pair (i, k)]);
                                        exclusiveIPs.insert (destAddress);
                                    }
                                }
                            }
                            drbRouting->AddWeightedPath (PRESTO_RATIO, leafToSpinePath[std::make_pair (i, k)], exclusiveIPs);
                        }
                    }
                    else
                    {
                        drbRouting->AddPath (PRESTO_RATIO, leafToSpinePath[std::make_pair (i, k)]);
                    }
                }
            }
        }
    }

    if (runMode == Clove)
    {
        NS_LOG_INFO ("Configuring Clove available paths");
        for (int i = 0; i < LEAF_COUNT; i++)
        {
            for (int j = 0; j < SERVER_COUNT; j++)
            {
                int serverIndex = i * SERVER_COUNT + j;
                for (int k = 0; k < SPINE_COUNT; k++)
                {
                    int path = 0;
                    int pathBase = 1;
                    path += leafToSpinePath[std::make_pair (i, k)] * pathBase;
                    pathBase *= 100;
                    for (int l = 0; l < LEAF_COUNT; l++)
                    {
                        if (i == l)
                        {
                            continue;
                        }
                        int newPath = spineToLeafPath[std::make_pair (k, l)] * pathBase + path;
                        Ptr<Ipv4Clove> clove = servers.Get (serverIndex)->GetObject<Ipv4Clove> ();
                        clove->AddAvailPath (l, newPath);
                    }
                }
            }
        }
    }

    if (runMode == TLB)
    {
        NS_LOG_INFO ("Configuring TLB available paths");
        for (int i = 0; i < LEAF_COUNT; i++)
        {
            for (int j = 0; j < SERVER_COUNT; j++)
            {
                int serverIndex = i * SERVER_COUNT + j;
                for (int k = 0; k < SPINE_COUNT; k++)
                {
                    int path = 0;
                    int pathBase = 1;
                    path += leafToSpinePath[std::make_pair (i, k)] * pathBase;
                    pathBase *= 100;
                    for (int l = 0; l < LEAF_COUNT; l++)
                    {
                        if (i == l)
                        {
                            continue;
                        }
                        int newPath = spineToLeafPath[std::make_pair (k, l)] * pathBase + path;
                        Ptr<Ipv4TLB> tlb = servers.Get (serverIndex)->GetObject<Ipv4TLB> ();
                        tlb->AddAvailPath (l, newPath);
                        //NS_LOG_INFO ("Configuring server: " << serverIndex << " to leaf: " << l << " with path: " << newPath);
                    }
                }
            }
        }


        if (runMode == TLB && TLBProbingEnable)
        {
        NS_LOG_INFO ("Configuring TLB Probing");
        for (int i = 0; i < SERVER_COUNT * LEAF_COUNT; i++)
        {
            // The i th server under one leaf is used to probe the leaf i by contacting the i th server under that leaf
            Ptr<Ipv4TLBProbing> probing = CreateObject<Ipv4TLBProbing> ();
            probings[i] = probing;
            probing->SetNode (servers.Get (i));
            probing->SetSourceAddress (serverAddresses[i]);
            probing->Init ();

            int serverIndexUnderLeaf = i % SERVER_COUNT;

            if (serverIndexUnderLeaf < LEAF_COUNT)
            {
                int serverBeingProbed = SERVER_COUNT * serverIndexUnderLeaf;
                if (serverBeingProbed == i)
                {
                    continue;
                }
                probing->SetProbeAddress (serverAddresses[serverBeingProbed]);
                //NS_LOG_INFO ("Server: " << i << " is going to probe server: " << serverBeingProbed);
                int leafIndex = i / SERVER_COUNT;
                for (int j = leafIndex * SERVER_COUNT; j < leafIndex * SERVER_COUNT + SERVER_COUNT; j++)
                {
                    if (i == j)
                    {
                        continue;
                    }
                    probing->AddBroadCastAddress (serverAddresses[j]);
                    //NS_LOG_INFO ("Server:" << i << " is going to broadcast to server: " << j);
                }
                probing->StartProbe ();
                probing->StopProbe (Seconds (END_TIME));
            }
        }
        }
    }

    double oversubRatio = static_cast<double>(SERVER_COUNT * LEAF_SERVER_CAPACITY) / (SPINE_LEAF_CAPACITY * SPINE_COUNT * LINK_COUNT);
    NS_LOG_INFO ("Over-subscription ratio: " << oversubRatio);

    std::vector<Flow> flows;

    try {
        // Read flow data from CSV file
        flows = readFlowsFromCSV(inputfile);

        // Install the flows (servers)
        //installServers(flows, hostNodes, ifaceLeaf1Host1, ifaceLeaf1Host2, ifaceLeaf2Host3, ifaceLeaf2Host4, port);
        
    } catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    double time = 0.0;

    for (const auto& flow : flows)
    {
        time = flow.start;
    }

    // END_TIME = time + 200;

    END_TIME = 2 * time ;

    std::cout << END_TIME << "\n";


    

    NS_LOG_INFO ("Create applications");

    long flowCount = 0;
    long totalFlowSize = 0;

    for (int fromLeafId = 0; fromLeafId < LEAF_COUNT; fromLeafId ++)
    {
        install_applications(fromLeafId, servers, flows, flowCount, totalFlowSize, SERVER_COUNT, LEAF_COUNT, START_TIME, END_TIME);// applicationPauseThresh, applicationPauseTime);
    }

    NS_LOG_INFO ("Total flow: " << flowCount);
    std::cout<<"Total flow: "<<flowCount<<std::endl;

    NS_LOG_INFO ("Actual average flow size: " << static_cast<double> (totalFlowSize) / flowCount);

    NS_LOG_INFO ("Enabling flow monitor");

    Config::Connect("/NodeList/*/DeviceList/*/$ns3::PointToPointNetDevice/MacTxDrop",
                    MakeCallback(&MacTxDropSink));

    Config::Connect("/NodeList/*/DeviceList/*/$ns3::PointToPointNetDevice/PhyTxDrop",
                    MakeCallback(&PhyTxDropSink));

    Config::Connect("/NodeList/*/DeviceList/*/$ns3::PointToPointNetDevice/PhyRxDrop",
                    MakeCallback(&PhyRxDropSink));



    Config::Connect("/NodeList/*/DeviceList/*/$ns3::PointToPointNetDevice/TxQueue/Drop",
                MakeCallback(&TxQueueDropCallback));


    Config::Connect("/NodeList/*/DeviceList/*/$ns3::PointToPointNetDevice/PhyTxEnd", 
                            MakeCallback(&LinkTxTrace));




    PrintNodeContainerIPs("SPINE", spines);
    PrintNodeContainerIPs("LEAF", leaves);
    PrintNodeContainerIPs("SERVER", servers);

    Ptr<FlowMonitor> flowMonitor;
    FlowMonitorHelper flowHelper;
    flowMonitor = flowHelper.InstallAll();

    

    NS_LOG_INFO ("Enabling link monitor");

    Ptr<LinkMonitor> linkMonitor = Create<LinkMonitor> ();
    for (int i = 0; i < SPINE_COUNT; i++)
    {
      std::stringstream name;
      name << "Spine " << i;
      Ptr<Ipv4LinkProbe> spineLinkProbe = Create<Ipv4LinkProbe> (spines.Get (i), linkMonitor);
      spineLinkProbe->SetProbeName (name.str ());
      spineLinkProbe->SetCheckTime (Seconds (0.01));
      spineLinkProbe->SetDataRateAll (DataRate (SPINE_LEAF_CAPACITY));
    }
    for (int i = 0; i < LEAF_COUNT; i++)
    {
      std::stringstream name;
      name << "Leaf " << i;
      Ptr<Ipv4LinkProbe> leafLinkProbe = Create<Ipv4LinkProbe> (leaves.Get (i), linkMonitor);
      leafLinkProbe->SetProbeName (name.str ());
      leafLinkProbe->SetCheckTime (Seconds (0.01));
      leafLinkProbe->SetDataRateAll (DataRate (SPINE_LEAF_CAPACITY));
    }
    
    //linkMonitor->Start (Seconds (START_TIME));
    //linkMonitor->Stop (Seconds (END_TIME));

    flowMonitor->CheckForLostPackets ();

    // std::stringstream flowMonitorFilename;
    // std::stringstream linkMonitorFilename;
// 
    // flowMonitorFilename << id << "-1-large-load-" << LEAF_COUNT << "X" << SPINE_COUNT << "-" << load << "-"  << transportProt <<"-";
    // linkMonitorFilename << id << "-1-large-load-" << LEAF_COUNT << "X" << SPINE_COUNT << "-" << load << "-"  << transportProt <<"-";
    // tlbBibleFilename << id << "-1-large-load-" << LEAF_COUNT << "X" << SPINE_COUNT << "-" << load << "-"  << transportProt <<"-";
    // tlbBibleFilename2 << id << "-1-large-load-" << LEAF_COUNT << "X" << SPINE_COUNT << "-" << load << "-"  << transportProt <<"-";
    // rbTraceFilename << id << "-1-large-load-" << LEAF_COUNT << "X" << SPINE_COUNT << "-" << load << "-"  << transportProt <<"-";
// 
    // if (runMode == CONGA)
    // {
    //     flowMonitorFilename << "conga-simulation-" << congaFlowletTimeout << "-";
    //     linkMonitorFilename << "conga-simulation-" << congaFlowletTimeout << "-";
    // }
    // else if (runMode == CONGA_FLOW)
    // {
    //     flowMonitorFilename << "conga-flow-simulation-";
    //     linkMonitorFilename << "conga-flow-simulation-";
    // }
    // else if (runMode == CONGA_ECMP)
    // {
    //     flowMonitorFilename << "conga-ecmp-simulation-" << congaFlowletTimeout << "-";
    //     linkMonitorFilename << "conga-ecmp-simulation-" << congaFlowletTimeout << "-";
    // }
    // else if (runMode == PRESTO)
    // {
	//     flowMonitorFilename << "presto-simulation-";
    //     linkMonitorFilename << "presto-simulation-";
    //     rbTraceFilename << "presto-simulation-";
    // }
    // else if (runMode == WEIGHTED_PRESTO)
    // {
	//     flowMonitorFilename << "weighted-presto-simulation-";
    //     linkMonitorFilename << "weighted-presto-simulation-";
    //     rbTraceFilename << "weighted-presto-simulation-";
    // }
    // else if (runMode == DRB)
    // {
    //     flowMonitorFilename << "drb-simulation-";
    //     linkMonitorFilename << "drb-simulation-";
    //     rbTraceFilename << "drb-simulation-";
    // }
    // else if (runMode == ECMP)
    // {
    //     flowMonitorFilename << "ecmp-simulation-";
    //     linkMonitorFilename << "ecmp-simulation-";
    // }
    // else if (runMode == FlowBender)
    // {
    //     flowMonitorFilename << "flow-bender-" << flowBenderT << "-" << flowBenderN << "-simulation-";
    //     linkMonitorFilename << "flow-bender-" << flowBenderT << "-" << flowBenderN << "-simulation-";
    // }
    // else if (runMode == TLB)
    // {
    //     flowMonitorFilename << "tlb-" << TLBHighRTT << "-" << TLBMinRTT << "-" << TLBBetterPathRTT << "-" << TLBPoss << "-" << TLBS << "-" << TLBT1 << "-" << TLBProbingInterval << "-" << TLBSmooth << "-" << TLBRerouting << "-" << quantifyRTTBase << "-";
    //     linkMonitorFilename << "tlb-" << TLBHighRTT << "-" << TLBMinRTT << "-" << TLBBetterPathRTT << "-" << TLBPoss << "-" << TLBS << "-" << TLBT1 << "-" << TLBProbingInterval << "-" << TLBSmooth << "-" << TLBRerouting << "-" << quantifyRTTBase << "-";
    //     tlbBibleFilename << "tlb-" << TLBHighRTT << "-" << TLBMinRTT << "-" << TLBBetterPathRTT << "-" << TLBPoss << "-" << TLBS << "-" << TLBT1 << "-" << TLBProbingInterval << "-" << TLBSmooth << "-" << TLBRerouting << "-" << quantifyRTTBase << "-";
    //     tlbBibleFilename2 << "tlb-" << TLBHighRTT << "-" << TLBMinRTT << "-" << TLBBetterPathRTT << "-" << TLBPoss << "-" << TLBS << "-" << TLBT1 << "-" << TLBProbingInterval << "-" << TLBSmooth << "-" << TLBRerouting << "-" << quantifyRTTBase << "-";
    // }
    // else if (runMode == Clove)
    // {
    //     flowMonitorFilename << "clove-" << cloveRunMode << "-" << cloveFlowletTimeout << "-" << cloveHalfRTT << "-" << cloveDisToUncongestedPath << "-";
    //     linkMonitorFilename << "clove-" << cloveRunMode << "-" << cloveFlowletTimeout << "-" << cloveHalfRTT << "-" << cloveDisToUncongestedPath << "-";
    // }
    // else if (runMode == DRILL)
    // {
    //     flowMonitorFilename << "drill-simulation-";
    //     linkMonitorFilename << "drill-simulation-";
    // }
    // else if (runMode == LetFlow)
    // {
    //     flowMonitorFilename << "letflow-simulation-" << letFlowFlowletTimeout << "-";
    //     linkMonitorFilename << "letflow-simulation-" << letFlowFlowletTimeout << "-";
    // }
// 
    // flowMonitorFilename << randomSeed << "-";
    // linkMonitorFilename << randomSeed << "-";
    // tlbBibleFilename << randomSeed << "-";
    // tlbBibleFilename2 << randomSeed << "-";
    // rbTraceFilename << randomSeed << "-";
// 
    // if (asymCapacity)
    // {
    //     flowMonitorFilename << "capacity-asym-";
	//     linkMonitorFilename << "capacity-asym-";
    //     tlbBibleFilename << "capacity-asym-";
    //     tlbBibleFilename2 << "capacity-asym-";
    // }
// 
    // if (asymCapacity2)
    // {
    //     flowMonitorFilename << "capacity-asym2-";
	//     linkMonitorFilename << "capacity-asym2-";
    //     tlbBibleFilename << "capacity-asym2-";
    //     tlbBibleFilename2 << "capacity-asym2-";
    // }
// 
    // if (resequenceBuffer)
    // {
    //     flowMonitorFilename << "rb-" << resequenceInOrderSize << "-" <<resequenceInOrderTimer << "-" << resequenceOutOrderTimer;
    //     linkMonitorFilename << "rb-" << resequenceInOrderSize << "-" <<resequenceInOrderTimer << "-" << resequenceOutOrderTimer;
    //     rbTraceFilename << "rb-";
    // }
// 
    // if (applicationPauseThresh > 0)
    // {
    //     flowMonitorFilename << "p" << applicationPauseThresh << "-" << applicationPauseTime << "-";
    //     linkMonitorFilename << "p" << applicationPauseThresh << "-" << applicationPauseTime << "-";
    //     tlbBibleFilename << "p" << applicationPauseThresh << "-" << applicationPauseTime << "-";
    //     tlbBibleFilename2 << "p" << applicationPauseThresh << "-" << applicationPauseTime << "-";
    // }
// 
    // if (enableRandomDrop)
    // {
    //     flowMonitorFilename << "random-drop-" << randomDropRate << "-";
    //     linkMonitorFilename << "random-drop-" << randomDropRate << "-";
    //     tlbBibleFilename << "random-drop-" << randomDropRate << "-";
    //     tlbBibleFilename2 << "random-drop-" << randomDropRate << "-";
    //     rbTraceFilename << "random-drop-" << randomDropRate << "-";
    // }
// 
    // if (blackHoleMode != 0)
    // {
    //     flowMonitorFilename << "black-hole-" << blackHoleMode << "-";
    //     linkMonitorFilename << "black-hole-" << blackHoleMode << "-";
    //     tlbBibleFilename << "black-hole-" << blackHoleMode << "-";
    //     tlbBibleFilename2 << "black-hole-" << blackHoleMode << "-";
    //     rbTraceFilename << "black-hole-" << blackHoleMode << "-";
    // }
// 
// 
    // flowMonitorFilename << "b" << BUFFER_SIZE << ".xml";
    // linkMonitorFilename << "b" << BUFFER_SIZE << "-link-utility.out";
    // tlbBibleFilename << "b" << BUFFER_SIZE << "-bible.txt";
    // tlbBibleFilename2 << "b" << BUFFER_SIZE << "-piple.txt";
    // rbTraceFilename << "b" << BUFFER_SIZE << "-RBTrace.txt";

    //if (runMode == TLB)
    //{
    //    NS_LOG_INFO ("Enabling TLB tracing");
    //    remove (tlbBibleFilename.str ().c_str ());
    //    remove (tlbBibleFilename2.str ().c_str ());
//
    //    Config::ConnectWithoutContext ("/NodeList/*/$ns3::Ipv4TLB/SelectPath",
    //            MakeCallback (&TLBPathSelectTrace));
//
    //    Config::ConnectWithoutContext ("/NodeList/*/$ns3::Ipv4TLB/ChangePath",
    //            MakeCallback (&TLBPathChangeTrace));
    //    std::ofstream out (tlbBibleFilename.str ().c_str (), std::ios::out|std::ios::app);
    //    out << Ipv4TLB::GetLogo ();
    //    std::ofstream out2 (tlbBibleFilename2.str ().c_str (), std::ios::out|std::ios::app);
    //    out2 << Ipv4TLB::GetLogo ();
    //}

    //if (resequenceBuffer && resequenceBufferLog)
    //{
    //    remove (rbTraceFilename.str ().c_str ());
    //    Simulator::Schedule (Seconds (START_TIME) + MicroSeconds (1), &RBTrace);
    //}

    //Ptr<PointToPointNetDevice> dev = DynamicCast<PointToPointNetDevice>(devices.Get(0));
    //Ptr<Queue<Packet>> queue = dev->GetQueue();


    std::cout<<"Simulator Time\n";
    //Simulator::Schedule(Seconds(0.05), &PrintSimTime);

    Simulator::Schedule(Seconds(0.05), &PrintSimTime, servers);

    NS_LOG_INFO ("Start simulation");
    Simulator::Stop (Seconds (END_TIME));
    Simulator::Run ();

    // New
    std::map<uint32_t, uint32_t> flowCountPerHost;
    std::map<uint32_t, uint64_t> dataSentPerHost;


    // === Collect Flow Statistics ===
   flowMonitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowHelper.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats =flowMonitor->GetFlowStats();

    std::cout << "Writing csv" << std::endl;





    // === Write to CSV ===
    std::ofstream out(outputfile);

    //out << "FlowID,Src,Dest,TimeFirstRxPacket,TimeFirstTxPacket,TimeLastRxPacket,TimeLastTxPacket,FCT(s),TxPackets,RxPackets,LostPackets,LossRate,"
    //       "PDR,LossPercent,TxBytes,RxBytes,Throughput(Kbps),MeanDelay(ms),"
    //       "Jitter(ms),HopCount\n";


    out << "FlowID,Src,SrcPort,Dest,DestPort,"
       "TimeFirstRxPacket,TimeFirstTxPacket,"
       "TimeLastRxPacket,TimeLastTxPacket,"
       "FCT(s),TxPackets,RxPackets,LostPackets,LossRate,"
       "PDR,LossPercent,TxBytes,RxBytes,Throughput(Kbps),"
       "MeanDelay(ms),Jitter(ms),HopCount\n";


    // === TOTALS ===
    uint64_t totalLostAllFlows = 0;
    std::map<uint32_t, uint32_t> totalLossPerHost;

    


    for (auto &flow : stats) {

        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(flow.first);
        const FlowMonitor::FlowStats &st = flow.second;

        uint32_t srcNode = t.sourceAddress.Get();
        uint32_t dstNode = t.destinationAddress.Get();

        // Basic metrics
        double fct = st.timeLastRxPacket.GetSeconds() - st.timeFirstTxPacket.GetSeconds();
        double throughput = (st.rxBytes * 8.0) / (fct * 1000.0);

        // Packet loss
        uint32_t lost = st.lostPackets;
        double lossRate = st.txPackets > 0 ? (double)lost / st.txPackets : 0;
        double pdr = st.txPackets > 0 ? (double)st.rxPackets / st.txPackets : 0;
        double lossPercent = lossRate * 100.0;

        // Delay + jitter
        double meanDelayMs = (st.rxPackets > 0)
            ? st.delaySum.GetSeconds() / st.rxPackets * 1000.0
            : 0;

        double jitterMs = (st.rxPackets > 0)
            ? st.jitterSum.GetSeconds() / st.rxPackets * 1000.0
            : 0;

        // Hop count
        uint32_t totalForwards = st.timesForwarded;
        double avgHopCount = (st.rxPackets > 0)
            ? (double)totalForwards / st.rxPackets + 1.0
            : 0;

        // === Write CSV Row ===
        //out << flow.first << ","
        //    << t.sourceAddress << ","
        //    << t.destinationAddress << ","
        out << flow.first << ","
            << t.sourceAddress << ","
            << t.sourcePort << ","
            << t.destinationAddress << ","
            << t.destinationPort << ","
            << st.timeFirstRxPacket << ","
            << st.timeFirstTxPacket << ","
            << st.timeLastRxPacket << ","
            << st.timeLastTxPacket << ","
            << std::fixed << std::setprecision(6) << fct << ","
            << st.txPackets << ","
            << st.rxPackets << ","
            << lost << ","
            << lossRate << ","
            << pdr << ","
            << lossPercent << ","
            << st.txBytes << ","
            << st.rxBytes << ","
            << throughput << ","
            << meanDelayMs << ","
            << jitterMs << ","
            << std::fixed << std::setprecision(3) << avgHopCount
            << "\n";

        // === Per-host tracking ===
        flowCountPerHost[srcNode]++;
        dataSentPerHost[srcNode] += st.txBytes;

        totalLossPerHost[srcNode] += lost;
        totalLostAllFlows += lost;

        // Node-level aggregation
        nodeTxPackets[srcNode] += st.txPackets;
        nodeRxPackets[dstNode] += st.rxPackets;
        nodeLostPackets[srcNode] += lost;
    }

    // === Per-node summary ===
    // out << "\n=== Per-Node Summary ===\n";
    // out << "NodeID,FlowsSent,DataSent(bytes)\n";
    // for (const auto &entry : flowCountPerHost) {
    //     out << entry.first << ","
    //         << entry.second << ","
    //         << dataSentPerHost[entry.first] << "\n";
    // }

    out << "\n=== Per-Node Packet Loss Summary ===\n";
    out << "NodeID,TotalTxPackets,TotalRxPackets,TotalLostPackets,LossPercent,MacTxDrop,PhyTxDrop,PhyRxDrop,QueueDrop\n";

    for (const auto &entry : nodeTxPackets) 
    {
        uint32_t node = entry.first;
        uint64_t tx = nodeTxPackets[node];
        uint64_t rx = nodeRxPackets[node];
        uint64_t lost = nodeLostPackets[node];
        uint64_t queueDrops = nodeQueueDrops[node];


        double lossPct = (tx > 0) ? (double)lost * 100.0 / tx : 0.0;

        out << node << ","
            << tx << ","
            << rx << ","
            << lost << ","
            << std::fixed << std::setprecision(3) << lossPct << ","
            << macTxDrops[node] << ","
            << phyTxDrops[node] << ","
            << phyRxDrops[node] << ","
            << queueDrops
            << "\n";
    }

    out << "\n=== Total Packet Loss Per Node ===\n";
    out << "NodeID,TotalLostPackets\n";
    for (const auto &entry : totalLossPerHost) {
        out << entry.first << "," << entry.second << "\n";
    }

    out << "\n=== Per Link Queue Drop ===\n";

    out << "\nNodeId,DeviceId,IP Address,DroppedPackets\n";
    for (const auto &e : queuedroplink)
    {
        uint32_t nodeId_link = std::get<0>(e.first);
        uint32_t devId_link  = std::get<1>(e.first);
        Ipv4Address addr = std::get<2>(e.first);
        uint64_t packets = e.second;

        uint32_t raw = addr.Get();

        uint8_t a = (raw >> 24) & 0xff;
        uint8_t b = (raw >> 16) & 0xff;
        uint8_t c = (raw >> 8)  & 0xff;
        uint8_t d = raw & 0xff;

        out << nodeId_link << ","
            << devId_link << ","
            << addr << ","
            << packets << "\n";
    }







    out << "\n=== Per Link Utilization ===\n";

    out << "\nNodeId,DeviceId,IP Address,Bytes,UtilisationPercent\n";
    double linkRate = 100e6; // 100 Mbps
    double interval = utilEnd-utilStart;
    for (const auto &e : bytesPerLink)
    {
        uint32_t nodeId_link = std::get<0>(e.first);
        uint32_t devId_link  = std::get<1>(e.first);
        Ipv4Address addr = std::get<2>(e.first);
        uint64_t bytes = e.second;

        linkRate = leafServerCapacity * 1e9;

        //if(nodeId_link < SPINE_COUNT + LEAF_COUNT)
        //{
        //    if(nodeId_link < SPINE_COUNT || devId_link > SERVER_COUNT)
        //    {
        //        linkRate = 4e9;
        //    }
        //}


        uint32_t raw = addr.Get();

        uint8_t a = (raw >> 24) & 0xff;
        uint8_t b = (raw >> 16) & 0xff;
        uint8_t c = (raw >> 8)  & 0xff;
        uint8_t d = raw & 0xff;

        if (a == 10 && b == 1 && c > LEAF_COUNT)
        {
            std::cout<<addr<<"\n";
            linkRate = spineLeafCapacity * 1e9;
        }
        //else{
        //    linkRate = 4e9;
        //}


        double util = ((bytes * 8.0) / (linkRate * interval)) * 100.0;

        out << nodeId_link << ","
            << devId_link << ","
            << addr << ","
            << bytes << ","
            << std::fixed << std::setprecision(2)
            << util << "\n";
    }



    


    //out << "\n=== Per Link Utilization ===\n";
//
    //out << "\nNodeId,DeviceId,Bytes,UtilisationPercent\n";
    //double linkRate = 1e9; // 1 Gbps
    //double interval = utilEnd-utilStart;
    //for (const auto &e : bytesPerLink)
    //{
    //    uint32_t nodeId_link = e.first.first;
    //    uint32_t devId_link  = e.first.second;
    //    uint64_t bytes = e.second;
//
    //    double util = ((bytes * 8.0) / (linkRate * interval)) * 100.0;
//
    //    out << nodeId_link << ","
    //        << devId_link << ","
    //        << bytes << ","
    //        << std::fixed << std::setprecision(2)
    //        << util << "\n";
    //}



    // For no IP

    //out << std::fixed << std::setprecision(4);
//
    //for (const auto &e : bytesPerLink)
    //{
    //    uint32_t nodeId = e.first.first;
    //    uint32_t devId  = e.first.second;
    //    uint64_t bytes  = e.second;
//
    //    Ptr<Node> node = NodeList::GetNode(nodeId);
    //    Ptr<PointToPointNetDevice> dev =
    //        DynamicCast<PointToPointNetDevice>(node->GetDevice(devId));
//
    //    double util = (bytes * 8.0) / (linkRate * interval) * 100.0;
//
    //    out << nodeId << ","
    //        << devId << ","
    //        << bytes << ","
    //        << util << "\n";
    //}

    //flowMonitor->SerializeToXmlFile("/workspace/ns3-load-balance/scratch/flowmon_priv_40.xml", true, true);
    //linkMonitor->OutputToFileCSV ("/workspace/ns3-load-balance/scratch/linkmon_priv_40.csv", &DefaultFormat);

    Simulator::Destroy ();
    NS_LOG_INFO ("Stop simulation");
}
