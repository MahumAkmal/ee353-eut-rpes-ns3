/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * EE-353 Computer Networks Project — NUST SEECS
 * Module: Custom UET / RPES Packet Header Implementation (rpes_header.cc)
 */

#include "rpes_header.h"

namespace ns3 {

NS_OBJECT_ENSURE_REGISTERED (UetRpesHeader);

UetRpesHeader::UetRpesHeader ()
  : m_seq (0),
    m_entropyId (0),
    m_isAck (false),
    m_ecnEcho (false),
    m_oooOccupancy (0)
{
}

UetRpesHeader::~UetRpesHeader ()
{
}

void UetRpesHeader::SetSeq (uint32_t seq) { m_seq = seq; }
uint32_t UetRpesHeader::GetSeq () const { return m_seq; }

void UetRpesHeader::SetEntropyId (uint16_t id) { m_entropyId = id; }
uint16_t UetRpesHeader::GetEntropyId () const { return m_entropyId; }

void UetRpesHeader::SetIsAck (bool ack) { m_isAck = ack; }
bool UetRpesHeader::GetIsAck () const { return m_isAck; }

void UetRpesHeader::SetEcnEcho (bool ecn) { m_ecnEcho = ecn; }
bool UetRpesHeader::GetEcnEcho () const { return m_ecnEcho; }

void UetRpesHeader::SetOooOccupancy (uint32_t occ) { m_oooOccupancy = occ; }
uint32_t UetRpesHeader::GetOooOccupancy () const { return m_oooOccupancy; }

TypeId
UetRpesHeader::GetTypeId (void)
{
  static TypeId tid = TypeId ("ns3::UetRpesHeader")
    .SetParent<Header> ()
    .AddConstructor<UetRpesHeader> ();
  return tid;
}

TypeId
UetRpesHeader::GetInstanceTypeId (void) const
{
  return GetTypeId ();
}

uint32_t
UetRpesHeader::GetSerializedSize (void) const
{
  return 12; // 4B seq + 2B entropy + 1B flags + 1B reserved + 4B oooOccupancy
}

void
UetRpesHeader::Serialize (Buffer::Iterator start) const
{
  start.WriteHtonU32 (m_seq);
  start.WriteHtonU16 (m_entropyId);
  uint8_t flags = (m_isAck ? 1 : 0) | (m_ecnEcho ? 2 : 0);
  start.WriteU8 (flags);
  start.WriteU8 (0); // Reserved byte for 32-bit alignment
  start.WriteHtonU32 (m_oooOccupancy);
}

uint32_t
UetRpesHeader::Deserialize (Buffer::Iterator start)
{
  m_seq = start.ReadNtohU32 ();
  m_entropyId = start.ReadNtohU16 ();
  uint8_t flags = start.ReadU8 ();
  m_isAck = (flags & 1) != 0;
  m_ecnEcho = (flags & 2) != 0;
  start.ReadU8 ();
  m_oooOccupancy = start.ReadNtohU32 ();
  return GetSerializedSize ();
}

void
UetRpesHeader::Print (std::ostream &os) const
{
  os << "Seq=" << m_seq
     << " Entropy=" << m_entropyId
     << " Ack=" << m_isAck
     << " ECN=" << m_ecnEcho
     << " OOO=" << m_oooOccupancy;
}

} // namespace ns3
