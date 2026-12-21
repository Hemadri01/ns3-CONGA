/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
#ifndef NS3_IPV4_RTT_TAG_H
#define NS3_IPV4_RTT_TAG_H

#include "ns3/tag.h"
#include "ns3/nstime.h"
#include "ns3/type-id.h"

namespace ns3 {

class Ipv4RttTag : public Tag
{
public:

  Ipv4RttTag ();

  virtual ~Ipv4RttTag ();

  static TypeId GetTypeId (void);

  virtual TypeId GetInstanceTypeId (void) const;

  void SetPathId (uint8_t pathId);
  uint32_t GetPathId (void) const;

  void SetSourceId (uint8_t leafId);
  uint32_t GetSourceId (void) const;

  void SetDestId (uint8_t leafId);
  uint32_t GetDestId (void) const;

  void SetTcpSeq (uint32_t seq);
  uint32_t GetTcpSeq (void) const;

  void SetTxTime (Time txTime);
  Time GetTxTime (void) const;

  void SetDestTime (Time rxTime);
  Time GetDestTime (void) const;

  virtual uint32_t GetSerializedSize (void) const;

  virtual void Serialize (TagBuffer i) const;

  virtual void Deserialize (TagBuffer i);

  virtual void Print (std::ostream &os) const;

private:

  uint8_t m_pathId;

  uint8_t m_sourceLeaf;

  uint8_t m_destLeaf;

  uint32_t m_tcpSeq;

  int32_t m_txTimeNs;

  int32_t m_destTimeNs;
};

}

#endif