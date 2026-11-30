/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * EE-353 Computer Networks Project — NUST SEECS
 * Module: Custom UET / RPES Packet Header Definitions (rpes_header.h)
 *
 * Encapsulates per-packet entropy identifiers, sequence numbers,
 * acknowledgement flags, ECN congestion echo bits, and receiver-side
 * RUD Out-of-Order (OOO) buffer occupancy telemetry.
 */

#ifndef RPES_HEADER_H
#define RPES_HEADER_H

#include "ns3/header.h"
#include <iostream>

namespace ns3 {

class UetRpesHeader : public Header
{
public:
  UetRpesHeader ();
  virtual ~UetRpesHeader ();

  void SetSeq (uint32_t seq);
  uint32_t GetSeq () const;

  void SetEntropyId (uint16_t id);
  uint16_t GetEntropyId () const;

  void SetIsAck (bool ack);
  bool GetIsAck () const;

  void SetEcnEcho (bool ecn);
  bool GetEcnEcho () const;

  void SetOooOccupancy (uint32_t occ);
  uint32_t GetOooOccupancy () const;

  static TypeId GetTypeId (void);
  virtual TypeId GetInstanceTypeId (void) const override;
  virtual uint32_t GetSerializedSize (void) const override;
  virtual void Serialize (Buffer::Iterator start) const override;
  virtual uint32_t Deserialize (Buffer::Iterator start) override;
  virtual void Print (std::ostream &os) const override;

private:
  uint32_t m_seq;          // Packet sequence number within collective message
  uint16_t m_entropyId;    // Spine switch / path entropy routing tag
  bool m_isAck;            // Control flag: true = ACK/Credit packet, false = Data
  bool m_ecnEcho;          // Piggybacked RFC 3168 ECN congestion signal
  uint32_t m_oooOccupancy; // Receiver RUD Out-of-Order window occupancy count
};

} // namespace ns3

#endif // RPES_HEADER_H
