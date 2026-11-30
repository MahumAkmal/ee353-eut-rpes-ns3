/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * EE-353 Computer Networks Project — NUST SEECS
 * Module: Transport Endpoint State Machine Implementation (rpes_endpoint.cc)
 */

#include "rpes_endpoint.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"
#include "ns3/simulator.h"
#include "ns3/log.h"
#include <algorithm>
#include <cstdlib>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE ("RpesTransportEndpoint");

RpesTransportEndpoint::RpesTransportEndpoint ()
  : m_socket (0),
    m_peer (),
    m_localPort (0),
    m_packetSize (4096),
    m_totalPackets (2500),
    m_mode ("rpes"),
    m_flowId (0),
    m_numSpines (4),
    m_nextSeq (0),
    m_nextExpectedSeq (0),
    m_maxOooWindow (256),
    m_cwnd (128),
    m_minCwnd (16),
    m_maxCwnd (256),
    m_inFlight (0),
    m_ackedCount (0),
    m_peakOoo (0),
    m_oooStalls (0),
    m_isSender (false),
    m_finished (false),
    m_ecmpPinnedSpine (0)
{
}

RpesTransportEndpoint::~RpesTransportEndpoint ()
{
}

void
RpesTransportEndpoint::Setup (Address peer, uint16_t localPort, uint32_t totalPackets,
                              std::string mode, uint32_t flowId, uint32_t numSpines, bool isSender)
{
  m_peer = peer;
  m_localPort = localPort;
  m_totalPackets = totalPackets;
  m_mode = mode;
  m_flowId = flowId;
  m_numSpines = numSpines;
  m_isSender = isSender;

  m_pathWeights.assign (m_numSpines, 1.0);
  m_pathRttUs.assign (m_numSpines, 12.0);
  m_ecmpPinnedSpine = m_flowId % m_numSpines;
}

FlowMetrics
RpesTransportEndpoint::GetMetrics () const
{
  FlowMetrics m;
  m.flowId = m_flowId;
  m.startTime = m_startTime;
  m.completionTime = m_endTime;
  m.totalPackets = m_totalPackets;
  m.ackedPackets = m_ackedCount;
  m.peakOooOccupancy = m_peakOoo;
  m.oooStallEvents = m_oooStalls;
  m.packetRttsUs = m_rttsUs;
  return m;
}

void
RpesTransportEndpoint::StartApplication (void)
{
  m_socket = Socket::CreateSocket (GetNode (), UdpSocketFactory::GetTypeId ());
  m_socket->Bind (InetSocketAddress (Ipv4Address::GetAny (), m_localPort));
  m_socket->SetRecvCallback (MakeCallback (&RpesTransportEndpoint::HandleRead, this));

  if (m_isSender)
    {
      m_startTime = Simulator::Now ();
      m_ackedCount = 0;
      SendBurst ();
    }
}

void
RpesTransportEndpoint::StopApplication (void)
{
  if (m_socket)
    {
      m_socket->Close ();
    }
}

uint16_t
RpesTransportEndpoint::SelectEntropyPath ()
{
  if (m_mode == "rocev2")
    {
      // Static ECMP: pinned to a single spine for entire flow lifetime
      return m_ecmpPinnedSpine;
    }
  else if (m_mode == "uet")
    {
      // Standard UET: uniform round-robin spraying across all spines
      return m_nextSeq % m_numSpines;
    }
  else if (m_mode == "reps" || m_mode == "rpes")
    {
      // Weighted probabilistic spraying favoring healthy, low-ECN, low-RTT spines
      double sumWeights = 0.0;
      for (double w : m_pathWeights) sumWeights += w;

      double r = ((double) std::rand () / RAND_MAX) * sumWeights;
      double cumulative = 0.0;
      for (uint16_t i = 0; i < m_numSpines; ++i)
        {
          cumulative += m_pathWeights[i];
          if (r <= cumulative) return i;
        }
      return 0;
    }
  return 0;
}

void
RpesTransportEndpoint::SendBurst ()
{
  if (m_finished) return;

  while (m_inFlight < m_cwnd && m_nextSeq < m_totalPackets)
    {
      uint16_t spineId = SelectEntropyPath ();
      Ptr<Packet> pkt = Create<Packet> (m_packetSize);

      // Encode chosen spine path into IP TOS/DSCP bits
      SocketIpTosTag tosTag;
      tosTag.SetTos ((spineId + 1) << 2);
      pkt->AddPacketTag (tosTag);

      UetRpesHeader hdr;
      hdr.SetSeq (m_nextSeq);
      hdr.SetEntropyId (spineId);
      hdr.SetIsAck (false);
      pkt->AddHeader (hdr);

      m_sendTimestamps[m_nextSeq] = Simulator::Now ();
      m_socket->SendTo (pkt, 0, m_peer);

      m_nextSeq++;
      m_inFlight++;
    }

  if (!m_finished)
    {
      Simulator::Schedule (MicroSeconds (50), &RpesTransportEndpoint::CheckTimeout, this);
    }
}

void
RpesTransportEndpoint::CheckTimeout ()
{
  if (m_finished) return;
  if (m_inFlight > 0 && m_ackedCount < m_totalPackets)
    {
      // Gradual path weight recovery probe
      for (uint32_t i = 0; i < m_numSpines; ++i)
        {
          m_pathWeights[i] = std::min (1.0, m_pathWeights[i] + 0.05);
        }
      if (m_inFlight >= m_cwnd)
        {
          m_inFlight = std::max (0, (int) m_inFlight - 4);
        }
      SendBurst ();
    }
}

void
RpesTransportEndpoint::HandleRead (Ptr<Socket> socket)
{
  Address from;
  Ptr<Packet> pkt;
  while ((pkt = socket->RecvFrom (from)))
    {
      UetRpesHeader hdr;
      pkt->RemoveHeader (hdr);

      if (!hdr.GetIsAck ())
        {
          // ================= RECEIVER RUD LOGIC =================
          uint32_t seq = hdr.GetSeq ();
          if (seq == m_nextExpectedSeq)
            {
              m_nextExpectedSeq++;
              while (m_oooBuffer.count (m_nextExpectedSeq))
                {
                  m_oooBuffer.erase (m_nextExpectedSeq);
                  m_nextExpectedSeq++;
                }
            }
          else if (seq > m_nextExpectedSeq)
            {
              if (m_oooBuffer.size () < m_maxOooWindow)
                {
                  m_oooBuffer.insert (seq);
                }
              else
                {
                  // RUD Out-of-Order tracking window exhausted
                  m_oooStalls++;
                }
            }

          uint32_t currentOoo = m_oooBuffer.size ();
          if (currentOoo > m_peakOoo) m_peakOoo = currentOoo;

          // Inspect RFC 3168 ECN congestion codepoint
          SocketIpTosTag tosTag;
          bool ecnMarked = false;
          if (pkt->PeekPacketTag (tosTag))
            {
              if ((tosTag.GetTos () & 0x03) == 0x03) ecnMarked = true;
            }

          // Transmit ACK + Credit Telemetry back to Sender
          Ptr<Packet> ackPkt = Create<Packet> (64);
          UetRpesHeader ackHdr;
          ackHdr.SetSeq (seq);
          ackHdr.SetEntropyId (hdr.GetEntropyId ());
          ackHdr.SetIsAck (true);
          ackHdr.SetEcnEcho (ecnMarked);
          ackHdr.SetOooOccupancy (currentOoo);
          ackPkt->AddHeader (ackHdr);
          m_socket->SendTo (ackPkt, 0, from);
        }
      else
        {
          // ================= SENDER CREDIT & ENTROPY LOGIC =================
          uint32_t seq = hdr.GetSeq ();
          uint16_t spineId = hdr.GetEntropyId ();
          if (m_inFlight > 0) m_inFlight--;

          if (m_sendTimestamps.count (seq))
            {
              double rttUs = (Simulator::Now () - m_sendTimestamps[seq]).GetMicroSeconds ();
              m_rttsUs.push_back (rttUs);
              m_sendTimestamps.erase (seq);

              if (spineId < m_numSpines)
                {
                  m_pathRttUs[spineId] = 0.8 * m_pathRttUs[spineId] + 0.2 * rttUs;
                }
            }

          if (hdr.GetOooOccupancy () > m_peakOoo)
            {
              m_peakOoo = hdr.GetOooOccupancy ();
            }

          if (m_mode == "reps")
            {
              // REPS: Penalize entropy path on ECN mark, static credit window
              if (hdr.GetEcnEcho () && spineId < m_numSpines)
                {
                  m_pathWeights[spineId] = std::max (0.10, m_pathWeights[spineId] * 0.5);
                }
            }
          else if (m_mode == "rpes")
            {
              // RPES (PROPOSED CONTRIBUTION):
              // 1. Path-Asymmetry Awareness (ECN + RTT gradient penalty)
              double minRtt = *std::min_element (m_pathRttUs.begin (), m_pathRttUs.end ());
              if (spineId < m_numSpines)
                {
                  double asymmetryRatio = m_pathRttUs[spineId] / std::max (1.0, minRtt);
                  if (hdr.GetEcnEcho () || asymmetryRatio > 1.35)
                    {
                      m_pathWeights[spineId] = std::max (0.05, m_pathWeights[spineId] * 0.40);
                    }
                  else
                    {
                      m_pathWeights[spineId] = std::min (1.0, m_pathWeights[spineId] + 0.08);
                    }
                }

              // 2. Predictive RUD OOO Credit Window Throttling
              double oooRatio = (double) hdr.GetOooOccupancy () / (double) m_maxOooWindow;
              if (oooRatio > 0.65)
                {
                  m_cwnd = std::max (m_minCwnd, (uint32_t) (m_cwnd * 0.65));
                }
              else if (oooRatio < 0.30 && !hdr.GetEcnEcho ())
                {
                  m_cwnd = std::min (m_maxCwnd, m_cwnd + 2);
                }
            }

          if (!m_ackedSet.count (seq))
            {
              m_ackedSet.insert (seq);
              m_ackedCount++;
            }

          if (m_ackedCount >= m_totalPackets && !m_finished)
            {
              m_finished = true;
              m_endTime = Simulator::Now ();
            }
          else
            {
              SendBurst ();
            }
        }
    }
}

} // namespace ns3
