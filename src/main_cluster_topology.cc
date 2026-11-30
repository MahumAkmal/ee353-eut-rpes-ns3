#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/traffic-control-module.h"
#include "rpes_header.h"
#include "rpes_endpoint.h"

#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <iomanip>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("MainClusterTopology");

int main (int argc, char *argv[])
{
  std::string mode = "rpes";
  std::string workload = "allreduce";
  bool asymmetric = true;
  uint32_t packetsPerFlow = 2000;
  std::string outputCsv = "results_rpes.csv";

  CommandLine cmd (__FILE__);
  cmd.AddValue ("mode", "Transport mode: rocev2, uet, reps, rpes", mode);
  cmd.AddValue ("workload", "Collective pattern: allreduce or alltoall", workload);
  cmd.AddValue ("asymmetric", "Inject Spine-0 bandwidth degradation (true/false)", asymmetric);
  cmd.AddValue ("packets", "Packets per collective flow", packetsPerFlow);
  cmd.AddValue ("csv", "Output CSV filename", outputCsv);
  cmd.Parse (argc, argv);

  const uint32_t numSpines = 4;
  const uint32_t numLeaves = 16;
  const uint32_t hostsPerLeaf = 8;
  const uint32_t totalHosts = numLeaves * hostsPerLeaf;

  NodeContainer spines, leaves, hosts;
  spines.Create (numSpines);
  leaves.Create (numLeaves);
  hosts.Create (totalHosts);

  InternetStackHelper internet;
  internet.Install (spines);
  internet.Install (leaves);
  internet.Install (hosts);

  TrafficControlHelper tchEcn;
  tchEcn.SetRootQueueDisc ("ns3::RedQueueDisc",
                           "UseEcn", BooleanValue (true),
                           "MinTh", DoubleValue (20),
                           "MaxTh", DoubleValue (80),
                           "MaxSize", StringValue ("500p"),
                           "LinkBandwidth", StringValue ("100Gbps"),
                           "LinkDelay", StringValue ("1us"));

  PointToPointHelper p2pHostLeaf;
  p2pHostLeaf.SetDeviceAttribute ("DataRate", StringValue ("100Gbps"));
  p2pHostLeaf.SetChannelAttribute ("Delay", StringValue ("500ns"));

  Ipv4AddressHelper ipv4;
  uint32_t subnetIdx = 1;
  std::vector<Ipv4Address> hostIps (totalHosts);

  for (uint32_t l = 0; l < numLeaves; ++l)
    {
      for (uint32_t h = 0; h < hostsPerLeaf; ++h)
        {
          uint32_t hostId = l * hostsPerLeaf + h;
          NetDeviceContainer link = p2pHostLeaf.Install (hosts.Get (hostId), leaves.Get (l));
          tchEcn.Install (link);

          std::ostringstream subnet;
          subnet << "10." << (subnetIdx / 250) + 1 << "." << (subnetIdx % 250) + 1 << ".0";
          ipv4.SetBase (subnet.str ().c_str (), "255.255.255.0");
          Ipv4InterfaceContainer ifaces = ipv4.Assign (link);
          hostIps[hostId] = ifaces.GetAddress (0);
          subnetIdx++;
        }
    }

  for (uint32_t s = 0; s < numSpines; ++s)
    {
      PointToPointHelper p2pLeafSpine;
      if (asymmetric && s == 0)
        {
          p2pLeafSpine.SetDeviceAttribute ("DataRate", StringValue ("25Gbps"));
          p2pLeafSpine.SetChannelAttribute ("Delay", StringValue ("5us"));
        }
      else
        {
          p2pLeafSpine.SetDeviceAttribute ("DataRate", StringValue ("100Gbps"));
          p2pLeafSpine.SetChannelAttribute ("Delay", StringValue ("1us"));
        }

      for (uint32_t l = 0; l < numLeaves; ++l)
        {
          NetDeviceContainer link = p2pLeafSpine.Install (leaves.Get (l), spines.Get (s));
          tchEcn.Install (link);

          std::ostringstream subnet;
          subnet << "172." << (subnetIdx / 250) + 16 << "." << (subnetIdx % 250) + 1 << ".0";
          ipv4.SetBase (subnet.str ().c_str (), "255.255.255.0");
          ipv4.Assign (link);
          subnetIdx++;
        }
    }

  Config::SetDefault ("ns3::Ipv4GlobalRouting::RandomEcmpRouting", BooleanValue (true));
  Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

  std::vector<Ptr<RpesTransportEndpoint>> senderApps;
  std::vector<Ptr<RpesTransportEndpoint>> receiverApps;
  uint16_t basePort = 9000;

  uint32_t activeFlows = (workload == "allreduce") ? totalHosts : 64;
  for (uint32_t i = 0; i < activeFlows; ++i)
    {
      uint32_t srcHost = i % totalHosts;
      uint32_t dstHost = (workload == "allreduce")
                           ? (srcHost + 1) % totalHosts
                           : (srcHost + 17) % totalHosts;
      uint16_t port = basePort + i;

      Ptr<RpesTransportEndpoint> rxApp = CreateObject<RpesTransportEndpoint> ();
      rxApp->Setup (InetSocketAddress (hostIps[srcHost], port), port, packetsPerFlow, mode, i, numSpines, false);
      hosts.Get (dstHost)->AddApplication (rxApp);
      rxApp->SetStartTime (Seconds (0.01));
      rxApp->SetStopTime (Seconds (5.0));
      receiverApps.push_back (rxApp);

      Ptr<RpesTransportEndpoint> txApp = CreateObject<RpesTransportEndpoint> ();
      txApp->Setup (InetSocketAddress (hostIps[dstHost], port), port, packetsPerFlow, mode, i, numSpines, true);
      hosts.Get (srcHost)->AddApplication (txApp);
      txApp->SetStartTime (Seconds (0.02));
      txApp->SetStopTime (Seconds (5.0));
      senderApps.push_back (txApp);
    }

  Simulator::Stop (Seconds (5.0));
  Simulator::Run ();

  std::ofstream csvFile (outputCsv);
  csvFile << "FlowID,Mode,Workload,Asymmetric,JCT_ms,MeanRTT_us,P99_RTT_us,Peak_OOO_Packets,OOO_Occupancy_Pct\n";

  double sumJctMs = 0.0;
  double sumP99Us = 0.0;
  double sumOooPct = 0.0;
  uint32_t completedFlows = 0;

  for (size_t i = 0; i < senderApps.size (); ++i)
    {
      FlowMetrics sm = senderApps[i]->GetMetrics ();
      FlowMetrics rm = receiverApps[i]->GetMetrics ();

      double jctMs = (sm.completionTime > sm.startTime)
                       ? (sm.completionTime - sm.startTime).GetSeconds () * 1000.0
                       : 5000.0;

      std::sort (sm.packetRttsUs.begin (), sm.packetRttsUs.end ());
      double meanRtt = 0.0;
      for (double r : sm.packetRttsUs) meanRtt += r;
      if (!sm.packetRttsUs.empty ()) meanRtt /= sm.packetRttsUs.size ();

      double p99Rtt = sm.packetRttsUs.empty ()
                        ? 0.0
                        : sm.packetRttsUs[(size_t) (0.99 * (sm.packetRttsUs.size () - 1))];

      uint32_t peakOoo = std::max (sm.peakOooOccupancy, rm.peakOooOccupancy);
      double oooPct = (peakOoo / 256.0) * 100.0;

      csvFile << sm.flowId << "," << mode << "," << workload << "," << (asymmetric ? 1 : 0) << ","
              << std::fixed << std::setprecision (4) << jctMs << ","
              << meanRtt << "," << p99Rtt << "," << peakOoo << "," << oooPct << "\n";

      sumJctMs += jctMs;
      sumP99Us += p99Rtt;
      sumOooPct += oooPct;
      completedFlows++;
    }
  csvFile.close ();

  double avgJct = (completedFlows > 0) ? (sumJctMs / completedFlows) : 0.0;
  double avgP99 = (completedFlows > 0) ? (sumP99Us / completedFlows) : 0.0;
  double avgOoo = (completedFlows > 0) ? (sumOooPct / completedFlows) : 0.0;

  std::cout << "========================================================\n";
  std::cout << " Mode: " << mode << " | Workload: " << workload
            << " | Asymmetric: " << (asymmetric ? "YES" : "NO") << "\n";
  std::cout << " Avg JCT: " << avgJct << " ms"
            << " | Avg P99 Tail Latency: " << avgP99 << " us"
            << " | Avg Peak OOO Buffer: " << avgOoo << " %\n";
  std::cout << " Saved detailed per-flow trace to: " << outputCsv << "\n";
  std::cout << "========================================================\n";

  Simulator::Destroy ();
  return 0;
}
