#include "trace-delivery.h"
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"

#include "ns3/ipv4-rtt-routing-helper.h"

#include "ns3/ipv4-global-routing-helper.h"
#include "ns3/ipv4-static-routing-helper.h"
//#include "ns3/traffic-control-module.h"
//#include "ns3/tcp-resequence-buffer.h"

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

#include <cerrno>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("RttRoutingSimulation");

// === PACKET DROP TRACING ===

std::map<uint32_t, uint64_t> nodeTxPackets;
std::map<uint32_t, uint64_t> nodeRxPackets;
std::map<uint32_t, uint64_t> nodeLostPackets;

// Drop types
std::map<uint32_t, uint64_t> macTxDrops;
std::map<uint32_t, uint64_t> phyTxDrops;
std::map<uint32_t, uint64_t> phyRxDrops;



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
    //double now = Simulator::Now().GetSeconds();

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
                auto queue = dev->GetQueue();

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


#define LINK_CAPACITY_BASE    1000000000          // 1Gbps
#define BUFFER_SIZE 250                           // 250 packets*******************************

// The flow port range, each flow will be assigned a random port number within this range
#define PORT_START 10000
#define PORT_END 50000

// Adopted from the simulation from WANG PENG
// Acknowledged to https://williamcityu@bitbucket.org/williamcityu/2016-socc-simulation.git
#define PACKET_SIZE 1400

// Define the Flow structure
struct Flow {
    int index;
    std::string flowid;
    int src;
    int dst;
    uint64_t size;
    double start;
};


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
            // Keep the receiver alive while the sender drains its TCP buffer.
            sinkApp.Stop(Seconds(END_TIME));
            trace_delivery::Track(flow, port, sinkApp.Get(0));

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

int
main (int argc, char *argv[])
{

    std::string inputfile;
    std::string outputfile;
    double setAlpha = 0.125;
    bool setTimeouttrue = false;

    // The simulation starting and ending time
    double START_TIME = 0.0;
    double END_TIME = 50;
    double drainTime = -1;
    //double EXTRA_TIME = 200;

    uint32_t linkLatency = 10;

    int SERVER_COUNT = 2;
    int SPINE_COUNT = 2;
    int LEAF_COUNT = 2;
    int LINK_COUNT = 1;

    double spineLeafCapacity = 0.1;
    double leafServerCapacity = 0.1;

    bool asym1 = false;
    int asym = 0;

    std::string runModeStr = "WEIGHTED_ECMP";


    CommandLine cmd;
    cmd.AddValue("drainTime", "Seconds after the last flow start; -1 keeps the legacy deadline", drainTime);
    cmd.AddValue ("inputFile", "Input file path", inputfile);
    cmd.AddValue ("outputFile", "Output file path", outputfile);
    cmd.AddValue ("setAlpha", "Set the value of alpha for EWMA", setAlpha);
    cmd.AddValue ("setTimeouttrue", "Use flowlet timeout of 500us", setTimeouttrue);
    cmd.AddValue ("runMode", "Running mode of this simulation: WEIGHTED_ECMP, POWER_OF_2_RANDOM, POWER_OF_2_TOP2", runModeStr);

    cmd.AddValue ("linkLatency", "Link latency, should be in MicroSeconds", linkLatency);

    cmd.AddValue ("serverCount", "The Server count", SERVER_COUNT);
    cmd.AddValue ("spineCount", "The Spine count", SPINE_COUNT);
    cmd.AddValue ("leafCount", "The Leaf count", LEAF_COUNT);
    cmd.AddValue ("linkCount", "The Link count", LINK_COUNT);

    cmd.AddValue ("spineLeafCapacity", "Spine <-> Leaf capacity in Gbps", spineLeafCapacity);
    cmd.AddValue ("leafServerCapacity", "Leaf <-> Server capacity in Gbps", leafServerCapacity);

    cmd.AddValue ("asym1", "Whether the Spine0-Leaf0's capacity is asymmetric i.e. 1/2", asym1);
    cmd.AddValue ("asym", "Add the number of the leaf-spine link to fail (Range: 1 - LEAF_COUNT*SPINE_COUNT   (Leaf Major))", asym);

    cmd.Parse (argc, argv);


    uint64_t SPINE_LEAF_CAPACITY = spineLeafCapacity * LINK_CAPACITY_BASE;
    uint64_t LEAF_SERVER_CAPACITY = leafServerCapacity * LINK_CAPACITY_BASE;
    Time LINK_LATENCY = MicroSeconds (linkLatency);


    NS_LOG_INFO ("Config parameters");
    Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue(PACKET_SIZE));
    Config::SetDefault ("ns3::TcpSocket::DelAckCount", UintegerValue (0));
    Config::SetDefault ("ns3::TcpSocket::ConnTimeout", TimeValue (MilliSeconds (5)));
    Config::SetDefault ("ns3::TcpSocket::InitialCwnd", UintegerValue (10));
    Config::SetDefault ("ns3::TcpSocketBase::MinRto", TimeValue (MilliSeconds (5)));
    Config::SetDefault ("ns3::TcpSocketBase::ClockGranularity", TimeValue (MicroSeconds (100)));
    Config::SetDefault ("ns3::RttEstimator::InitialEstimation", TimeValue (MicroSeconds (80)));
    //Config::SetDefault ("ns3::TcpSocket::SndBufSize", UintegerValue (160000000));
    //Config::SetDefault ("ns3::TcpSocket::RcvBufSize", UintegerValue (160000000));
    //Config::SetDefault ("ns3::TcpSocketBase::Sack", BooleanValue (false)); //The TCP SACK implementation is not stable




    //
    // Nodes
    //
    NodeContainer spines;
    spines.Create (SPINE_COUNT);
    NodeContainer leaves;
    leaves.Create (LEAF_COUNT);
    NodeContainer servers;
    servers.Create (SERVER_COUNT * LEAF_COUNT);

    std::cout<<"Created Nodes\n";

    //
    // Routing
    //
    InternetStackHelper internet;

    Ipv4StaticRoutingHelper staticHelper;
    Ipv4RttRoutingHelper rttHelper;

    internet.SetRoutingHelper (staticHelper);
    internet.Install (servers);

    internet.SetRoutingHelper (rttHelper);
    internet.Install (spines);
    internet.Install (leaves);

    //
    // Link configuration
    //
    PointToPointHelper p2p;
    Ipv4AddressHelper ipv4;
    //TrafficControlHelper tc;


     NS_LOG_INFO ("Configuring servers");

    std::cout<<"Configuring servers"<<std::endl;
    // Setting servers
    p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (LEAF_SERVER_CAPACITY)));
    p2p.SetChannelAttribute ("Delay", TimeValue(LINK_LATENCY));
    //p2p.SetQueue ("ns3::DropTailQueue", "MaxPackets", UintegerValue (BUFFER_SIZE));

    p2p.SetQueue ("ns3::DropTailQueue<Packet>", "MaxSize", QueueSizeValue (QueueSize (std::to_string (BUFFER_SIZE) + "p")));


    //p2p.SetDeviceAttribute (
    //    "DataRate",
    //    StringValue ("10Gbps"));
//
    //p2p.SetChannelAttribute (
    //    "Delay",
    //    StringValue ("10us"));
//
    //p2p.SetQueue (
    //    "ns3::DropTailQueue",
    //    "MaxPackets",
    //    UintegerValue (100));

     ipv4.SetBase ("10.1.0.0", "255.255.255.0");

    std::vector<Ipv4Address> leafNetworks (LEAF_COUNT);

    std::vector<Ipv4Address> serverAddresses (SERVER_COUNT * LEAF_COUNT);

    std::map<std::pair<int, int>, uint32_t> leafToSpinePath;
    std::map<std::pair<int, int>, uint32_t> spineToLeafPath;



    for (int i = 0; i < LEAF_COUNT; i++)
    {
	    Ipv4Address network = ipv4.NewNetwork ();
        leafNetworks[i] = network;

        for (int j = 0; j < SERVER_COUNT; j++)
        {
            int serverIndex = i * SERVER_COUNT + j;
            NodeContainer nodeContainer = NodeContainer (leaves.Get (i), servers.Get (serverIndex));
            NetDeviceContainer netDeviceContainer = p2p.Install (nodeContainer);

            Ipv4InterfaceContainer interfaceContainer = ipv4.Assign (netDeviceContainer);

            NS_LOG_INFO ("Leaf - " << i << " is connected to Server - " << j << " with address "
                    << interfaceContainer.GetAddress(0) << " <-> " << interfaceContainer.GetAddress (1)
                    << " with port " << netDeviceContainer.Get (0)->GetIfIndex () << " <-> " << netDeviceContainer.Get (1)->GetIfIndex ());

            serverAddresses [serverIndex] = interfaceContainer.GetAddress (1);

            //tc.Uninstall (netDeviceContainer);

            // All servers just forward the packet to leaf switch
		    staticHelper.GetStaticRouting (servers.Get (serverIndex)->GetObject<Ipv4> ())->
			            AddNetworkRouteTo (Ipv4Address ("0.0.0.0"),
				                           Ipv4Mask ("0.0.0.0"),
                                           netDeviceContainer.Get (1)->GetIfIndex ());
		    // RTT leaf switches forward the packet to the correct servers
            rttHelper.GetRttRouting (leaves.Get (i)->GetObject<Ipv4> ())->
			            AddRoute (interfaceContainer.GetAddress (1),
			                           Ipv4Mask("255.255.255.255"),
                                       netDeviceContainer.Get (0)->GetIfIndex ());
                
            std::cout<<"RTT Routing Table created\n";
        }
    }

    NS_LOG_INFO ("Configuring switches");
    std::cout<<"Configuring switches\n";
    // ;Setting up switches
    p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (SPINE_LEAF_CAPACITY)));
    //std::set<std::pair<uint32_t, uint32_t> > asymLink; // set< (A, B) > Leaf A -> Spine B is asymmetric

    for (int i = 0; i < LEAF_COUNT; i++)
    {
        Ptr<Ipv4RttRouting> rttLeaf = rttHelper.GetRttRouting (leaves.Get (i)->GetObject<Ipv4> ());
        rttLeaf->SetLeafId (i);
	    rttLeaf->SetAlpha (setAlpha);
        rttLeaf->SetTimeouttrue (setTimeouttrue);
	    rttLeaf->SetLinkCapacity(DataRate(SPINE_LEAF_CAPACITY));

        //std::cout << ipv4->GetRoutingProtocol()->GetInstanceTypeId()
        //  << std::endl;

        //if(rttLeaf != nullptr)
        //{
        //    "RTT routing not installed on leaf");
        //}
              

        if (runModeStr == "WEIGHTED_ECMP")
        {
            rttHelper.SetSelectionMode(
                leaves.Get(i),
                Ipv4RttRouting::WEIGHTED_ECMP);
        }
        else if (runModeStr == "POWER_OF_2_RANDOM")
        {
            rttHelper.SetSelectionMode(
                leaves.Get(i),
                Ipv4RttRouting::POWER_OF_2_RANDOM);
        }
        else if (runModeStr == "POWER_OF_2_TOP2")
        {
            rttHelper.SetSelectionMode(
                leaves.Get(i),
                Ipv4RttRouting::POWER_OF_2_TOP2);
        }
        else if (runModeStr == "LOWEST_RTT")
        {
            rttHelper.SetSelectionMode(
                leaves.Get(i),
                Ipv4RttRouting::LOWEST_RTT);
        }

        std::cout<<"RTT Switches configured\n";

        for (int j = 0; j < SPINE_COUNT; j++)
        {

            for (int l = 0; l < LINK_COUNT; l++)
            {
                bool isAsymCapacity = false;

                //if (asym1 && i == 0 && j ==0)
                //{
                //    isAsymCapacity = true;
                //}

                // ROW MAJOR MAPPING(Leaf major) for single LINK FAILURE

                if (asym == ( i*SPINE_COUNT +j+1 ))
                {
                    isAsymCapacity = true;
                }

                uint64_t spineLeafCapacity = SPINE_LEAF_CAPACITY;

                if (isAsymCapacity)
                {
                    spineLeafCapacity = SPINE_LEAF_CAPACITY / 2;
                }

                p2p.SetDeviceAttribute ("DataRate", DataRateValue (DataRate (spineLeafCapacity)));
                ipv4.NewNetwork ();

                NodeContainer nodeContainer = NodeContainer (leaves.Get (i), spines.Get (j));
                NetDeviceContainer netDeviceContainer = p2p.Install (nodeContainer);

                
                Ipv4InterfaceContainer ipv4InterfaceContainer = ipv4.Assign (netDeviceContainer);

                std::cout<<"Leaf - " << i << " is connected to Spine - " << j << " with address "
                    << ipv4InterfaceContainer.GetAddress(0) << " <-> " << ipv4InterfaceContainer.GetAddress (1)
                    << " with port " << netDeviceContainer.Get (0)->GetIfIndex () << " <-> " << netDeviceContainer.Get (1)->GetIfIndex ()
                    << " with data rate " << spineLeafCapacity <<"\n";

                //tc.Uninstall (netDeviceContainer);

                //For each rtt leaf switch, routing entry to route the packet to OTHER leaves should be added
                for (int k = 0; k < LEAF_COUNT; k++)
		        {
		            if (k != i)
		            {
			            rttHelper.GetRttRouting (leaves.Get (i)->GetObject<Ipv4> ())->
			                                                AddRoute (leafNetworks[k],
			      	                                        Ipv4Mask("255.255.255.0"),
                                                            netDeviceContainer.Get (0)->GetIfIndex ());
                    }
                }
	            // For each conga spine switch, routing entry to THIS leaf switch should be added
		        Ptr<Ipv4RttRouting> rttSpine = rttHelper.GetRttRouting (spines.Get (j)->GetObject<Ipv4> ());
		        rttSpine->SetAlpha (setAlpha);
                rttLeaf->SetTimeouttrue (setTimeouttrue);
		        rttSpine->SetLinkCapacity(DataRate(SPINE_LEAF_CAPACITY));

                rttSpine->AddRoute (leafNetworks[i],
				                      Ipv4Mask("255.255.255.0"),
                                      netDeviceContainer.Get (1)->GetIfIndex ());
            }
        }
    }

    double oversubRatio = static_cast<double>(SERVER_COUNT * LEAF_SERVER_CAPACITY) / (SPINE_LEAF_CAPACITY * SPINE_COUNT * LINK_COUNT);
    NS_LOG_INFO ("Over-subscription ratio: " << oversubRatio);

    std::vector<Flow> flows;

    std::cout << "Input file = [" << inputfile << "]" << std::endl;

    std::ifstream testFile(inputfile);

    if (testFile.is_open()) {
        std::cout << "TEST: File opened successfully!" << std::endl;
    } else {
        std::cout << "TEST: File FAILED to open!" << std::endl;
        std::cout << "errno = " << errno << std::endl;
        std::cout << "error = " << std::strerror(errno) << std::endl;
    }

    testFile.close();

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
        time = std::max(time, flow.start);
    }

    //END_TIME = time + EXTRA_TIME;

    END_TIME = drainTime >= 0 ? time + drainTime : 2 * time;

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

    flowMonitor->CheckForLostPackets ();


    std::cout<<"Simulator Time\n";
    //Simulator::Schedule(Seconds(0.05), &PrintSimTime);

    Simulator::Schedule(Seconds(0.05), &PrintSimTime, servers);

    NS_LOG_INFO ("Start simulation");
    Simulator::Stop (Seconds (END_TIME));
    Simulator::Run ();
    trace_delivery::Write(outputfile + ".flows.csv");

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

        //uint32_t raw = addr.Get();

        //uint8_t a = (raw >> 24) & 0xff;
        //uint8_t b = (raw >> 16) & 0xff;
        //uint8_t c = (raw >> 8)  & 0xff;
        //uint8_t d = raw & 0xff;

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
        //uint8_t d = raw & 0xff;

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

    Simulator::Destroy ();
    NS_LOG_INFO ("Stop simulation");

    return 0;

}
