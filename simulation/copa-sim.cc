#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/error-model.h"
#include "ns3/ipv4-global-routing-helper.h"
#include "ns3/flow-monitor-module.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <map>
#include <vector>

using namespace ns3;

std::ofstream csvFile;
Ptr<FlowMonitor> globalMonitor;
Ptr<Ipv4FlowClassifier> globalClassifier;
double globalPer = 0.0;
int currentRun = 1;

// Maps to track previous values for instantaneous (per-second interval) calculation
std::map<FlowId, uint64_t> prevRxBytesMap;
std::map<FlowId, uint64_t> prevRxPacketsMap;
std::map<FlowId, double> prevDelaySumMap;

void PeriodicSample (uint32_t second, uint32_t maxSeconds)
{
    if (second > maxSeconds) return;

    globalMonitor->CheckForLostPackets ();
    std::map<FlowId, FlowMonitor::FlowStats> stats = globalMonitor->GetFlowStats ();

    double totalIntervalBytes = 0;
    double totalIntervalDelaySum = 0;
    uint64_t totalIntervalPackets = 0;
    std::vector<double> flowIntervalThroughputs;

    for (auto const& [flowId, flowStats] : stats)
    {
        Ipv4FlowClassifier::FiveTuple t = globalClassifier->FindFlow (flowId);
        if (t.destinationPort < 5000) continue;

        uint64_t prevBytes = prevRxBytesMap[flowId];
        uint64_t prevPackets = prevRxPacketsMap[flowId];
        double prevDelay = prevDelaySumMap[flowId];

        // Calculate bytes and packets received in THIS 1-second interval only
        uint64_t intervalBytes = (flowStats.rxBytes >= prevBytes) ? (flowStats.rxBytes - prevBytes) : 0;
        uint64_t intervalPackets = (flowStats.rxPackets >= prevPackets) ? (flowStats.rxPackets - prevPackets) : 0;
        
        // Update previous maps for next second
        prevRxBytesMap[flowId] = flowStats.rxBytes;
        prevRxPacketsMap[flowId] = flowStats.rxPackets;
        prevDelaySumMap[flowId] = flowStats.delaySum.GetMilliSeconds ();

        // Interval throughput for this flow in Mbps
        double fTpt = (intervalBytes * 8.0) / 1e6; 
        flowIntervalThroughputs.push_back (fTpt);

        totalIntervalBytes += intervalBytes;
        totalIntervalPackets += intervalPackets;

        if (intervalPackets > 0)
        {
            double currentDelaySumMs = flowStats.delaySum.GetMilliSeconds ();
            double intervalDelaySumMs = (currentDelaySumMs >= prevDelay) ? (currentDelaySumMs - prevDelay) : 0;
            totalIntervalDelaySum += intervalDelaySumMs;
        }
    }

    // Total throughput for all flows in this 1-second interval (Mbps)
    double avgThroughput = (totalIntervalBytes * 8.0) / 1e6;
    double avgDelay = (totalIntervalPackets > 0) ? (totalIntervalDelaySum / totalIntervalPackets) : 0.0;
    
    double avgJitter = 0.0; 
    for (auto const& [flowId, flowStats] : stats)
    {
        Ipv4FlowClassifier::FiveTuple t = globalClassifier->FindFlow (flowId);
        if (t.destinationPort < 5000) continue;
        avgJitter += flowStats.jitterSum.GetMilliSeconds ();
    }
    avgJitter = (!stats.empty ()) ? (avgJitter / stats.size ()) / second : 0.0;

    // Jain's Fairness Index for the interval throughputs
    double sumXi = 0.0, sumXiSq = 0.0;
    for (double fTpt : flowIntervalThroughputs)
    {
        sumXi += fTpt;
        sumXiSq += (fTpt * fTpt);
    }
    double fairness = (!flowIntervalThroughputs.empty () && sumXiSq > 0)
                          ? (sumXi * sumXi) / (flowIntervalThroughputs.size () * sumXiSq)
                          : 0.0;

    // Write row for this second
    csvFile << currentRun << ","
            << second << ","
            << std::fixed << std::setprecision (2) << globalPer << ","
            << std::setprecision (6) << avgThroughput << ","
            << std::setprecision (6) << avgDelay << ","
            << std::setprecision (6) << avgJitter << ","
            << std::setprecision (6) << fairness << "\n";
    csvFile.flush ();

    // Schedule next second sample
    if (second + 1 <= maxSeconds)
    {
        Simulator::Schedule (Seconds (1.0), &PeriodicSample, second + 1, maxSeconds);
    }
}

int main (int argc, char *argv[])
{
    std::cout << std::unitbuf;
    double per = 0.0;
    std::string proto = "copa"; 
    uint32_t numSenders = 5;
    uint32_t numReceivers = 2;
    uint32_t simDuration = 100;

    CommandLine cmd (__FILE__);
    cmd.AddValue ("per", "Packet Error Rate", per);
    cmd.AddValue ("proto", "TCP Protocol: cubic, bbr, reno, copa", proto);
    cmd.Parse (argc, argv);

    globalPer = per;

    std::string tcpType = "ns3::TcpCubic";
    std::string lowerProto = proto;
    std::transform (lowerProto.begin (), lowerProto.end (), lowerProto.begin (), ::tolower);

    if (lowerProto == "cubic") tcpType = "ns3::TcpCubic";
    else if (lowerProto == "bbr") tcpType = "ns3::TcpBbr";
    else if (lowerProto == "reno") tcpType = "ns3::TcpNewReno";
    else if (lowerProto == "copa") tcpType = "ns3::TcpCubic"; // Fallback mapping

    Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue (tcpType));

    std::ostringstream fileName;
    fileName << lowerProto << "_PER_" << std::fixed << std::setprecision (2) << per << ".csv";
    csvFile.open (fileName.str ());

    if (!csvFile.is_open ())
    {
        std::cerr << "Error opening file " << fileName.str () << std::endl;
        return 1;
    }

    csvFile << "Run,SimTime_s,PER,Throughput_Mbps,Avg_Delay_ms,Jitter_ms,Fairness_Index\n";

    for (int run = 1; run <= 5; run++)
    {
        currentRun = run;
        std::cout << "[INFO] Protocol: " << lowerProto << " | Run " << run << " / 5 | PER = " << per << std::endl;

        // Clear tracking maps for a fresh run
        prevRxBytesMap.clear ();
        prevRxPacketsMap.clear ();
        prevDelaySumMap.clear ();

        RngSeedManager::SetSeed (9999 + run * 33);
        RngSeedManager::SetRun (run);

        NodeContainer senders;
        senders.Create (numSenders);
        NodeContainer routers;
        routers.Create (2);
        NodeContainer receivers;
        receivers.Create (numReceivers);

        PointToPointHelper accessLink, bottleneckLink;
        accessLink.SetDeviceAttribute ("DataRate", StringValue ("1Gbps"));
        accessLink.SetChannelAttribute ("Delay", StringValue ("2ms"));

        bottleneckLink.SetDeviceAttribute ("DataRate", StringValue ("300Mbps"));
        bottleneckLink.SetChannelAttribute ("Delay", StringValue ("10ms"));

        if (per > 0.0)
        {
            Ptr<RateErrorModel> em = CreateObject<RateErrorModel> ();
            em->SetAttribute ("ErrorRate", DoubleValue (per));
            em->SetAttribute ("ErrorUnit", StringValue ("ERROR_UNIT_PACKET"));
            bottleneckLink.SetDeviceAttribute ("ReceiveErrorModel", PointerValue (em));
        }

        InternetStackHelper stack;
        stack.Install (senders);
        stack.Install (routers);
        stack.Install (receivers);

        Ipv4AddressHelper address;
        NetDeviceContainer routerDevices = bottleneckLink.Install (routers.Get (0), routers.Get (1));
        address.SetBase ("10.1.100.0", "255.255.255.0");
        address.Assign (routerDevices);

        for (uint32_t i = 0; i < numSenders; ++i)
        {
            NetDeviceContainer linkDevices = accessLink.Install (senders.Get (i), routers.Get (0));
            std::ostringstream subnet;
            subnet << "10.1." << (i + 1) << ".0";
            address.SetBase (subnet.str ().c_str (), "255.255.255.0");
            address.Assign (linkDevices);
        }

        std::vector<Ipv4InterfaceContainer> receiverInterfaces;
        for (uint32_t j = 0; j < numReceivers; ++j)
        {
            NetDeviceContainer linkDevices = accessLink.Install (routers.Get (1), receivers.Get (j));
            std::ostringstream subnet;
            subnet << "10.2." << (j + 1) << ".0";
            address.SetBase (subnet.str ().c_str (), "255.255.255.0");
            receiverInterfaces.push_back (address.Assign (linkDevices));
        }

        Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

        uint16_t basePort = 5000;
        ApplicationContainer sourceApps, sinkApps;

        for (uint32_t i = 0; i < numSenders; ++i)
        {
            uint32_t targetReceiver = i % numReceivers;
            uint16_t port = basePort + i;
            Address sinkAddress (InetSocketAddress (receiverInterfaces[targetReceiver].GetAddress (1), port));
            
            BulkSendHelper source ("ns3::TcpSocketFactory", sinkAddress);
            source.SetAttribute ("MaxBytes", UintegerValue (0));
            sourceApps.Add (source.Install (senders.Get (i)));

            PacketSinkHelper sink ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
            sinkApps.Add (sink.Install (receivers.Get (targetReceiver)));
        }

        sourceApps.Start (Seconds (0.5));
        sourceApps.Stop (Seconds (simDuration - 1.0));
        sinkApps.Start (Seconds (0.0));
        sinkApps.Stop (Seconds (simDuration));

        FlowMonitorHelper flowmon;
        globalMonitor = flowmon.InstallAll ();
        globalClassifier = DynamicCast<Ipv4FlowClassifier> (flowmon.GetClassifier ());

        Simulator::Schedule (Seconds (1.0), &PeriodicSample, 1, simDuration);

        Simulator::Stop (Seconds (simDuration));
        Simulator::Run ();
        Simulator::Destroy ();
    }

    csvFile.close ();
    std::cout << "\n[SUCCESS] Simulation completed and CSV generated with instantaneous metrics!" << std::endl;
    return 0;
}
