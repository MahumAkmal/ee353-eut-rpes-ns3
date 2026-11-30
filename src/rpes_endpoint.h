#ifndef RPES_ENDPOINT_H
#define RPES_ENDPOINT_H

#include "ns3/application.h"
#include "ns3/socket.h"
#include "ns3/address.h"
#include "ns3/nstime.h"
#include "rpes_header.h"

#include <vector>
#include <map>
#include <set>
#include <string>

namespace ns3 {

struct FlowMetrics
{
  uint32_t flowId;
  Time startTime;
  Time completionTime;
  uint32_t totalPackets;
  uint32_t ackedPackets;
  uint32_t peakOooOccupancy;
  uint32_t oooStallEvents;
  std::vector<double> packetRttsUs;
};

class RpesTransportEndpoint : public Application
{
public:
  RpesTransportEndpoint ();
  virtual ~RpesTransportEndpoint ();

  void Setup (Address peer, uint16_t localPort, uint32_t totalPackets,
              std::string mode, uint32_t flowId, uint32_t numSpines, bool isSender);

  FlowMetrics GetMetrics () const;

private:
  virtual void StartApplication (void) override;
  virtual void StopApplication (void) override;

  uint16_t SelectEntropyPath ();
  void SendBurst ();
  void CheckTimeout ();
  void HandleRead (Ptr<Socket> socket);

  Ptr<Socket> m_socket;
  Address m_peer;
  uint16_t m_localPort;
  uint32_t m_packetSize;
  uint32_t m_totalPackets;
  std::string m_mode;
  uint32_t m_flowId;
  uint32_t m_numSpines;

  uint32_t m_nextSeq;
  uint32_t m_nextExpectedSeq;
  uint32_t m_maxOooWindow;
  uint32_t m_cwnd;
  uint32_t m_minCwnd;
  uint32_t m_maxCwnd;
  uint32_t m_inFlight;
  uint32_t m_ackedCount;
  uint32_t m_peakOoo;
  uint32_t m_oooStalls;
  bool m_isSender;
  bool m_finished;

  Time m_startTime;
  Time m_endTime;

  uint16_t m_ecmpPinnedSpine;
  std::vector<double> m_pathWeights;
  std::vector<double> m_pathRttUs;
  std::vector<double> m_rttsUs;
  std::map<uint32_t, Time> m_sendTimestamps;
  std::set<uint32_t> m_oooBuffer;
  std::set<uint32_t> m_ackedSet;
};

} // namespace ns3

#endif
