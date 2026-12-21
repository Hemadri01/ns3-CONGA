/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */

#include "ns3/ipv4-rtt-routing.h"
#include "ns3/test.h"

using namespace ns3;

class Ipv4RttRoutingTestCase1 : public TestCase
{
public:
  Ipv4RttRoutingTestCase1 ();
  virtual ~Ipv4RttRoutingTestCase1 ();

private:
  virtual void DoRun (void);
};

Ipv4RttRoutingTestCase1::Ipv4RttRoutingTestCase1 ()
  : TestCase ("RTT routing test case")
{
}

Ipv4RttRoutingTestCase1::~Ipv4RttRoutingTestCase1 ()
{
}

void
Ipv4RttRoutingTestCase1::DoRun (void)
{
  Ptr<Ipv4RttRouting> routing =
      CreateObject<Ipv4RttRouting> ();

  NS_TEST_ASSERT_MSG_NE (
      routing,
      nullptr,
      "Routing object creation failed");
}

class RttRoutingTestSuite : public TestSuite
{
public:
  RttRoutingTestSuite ();
};

RttRoutingTestSuite::RttRoutingTestSuite ()
  : TestSuite ("rtt-routing", Type::UNIT)
{
  AddTestCase (
      new Ipv4RttRoutingTestCase1,
      TestCase::Duration::QUICK);
}

static RttRoutingTestSuite rttRoutingTestSuite;