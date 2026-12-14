/*
 * Copyright (c) 2026 Aarohi Sharma <aarohisharma5005@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Aarohi Sharma <aarohisharma5005@gmail.com>
 */

#include "ns3/dsdv-helper.h"
#include "ns3/dsdv-routing-protocol.h"
#include "ns3/iana-internet-protocol-numbers.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-header.h"
#include "ns3/ipv4-route.h"
#include "ns3/ipv4.h"
#include "ns3/node-container.h"
#include "ns3/nstime.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/test.h"
#include "ns3/udp-header.h"

namespace ns3
{
namespace dsdv
{

/**
 * @ingroup dsdv-test
 *
 * @brief Base class for DSDV tests on a node whose NetDevice order differs from its IPv4
 * interface order.
 *
 * Node A is connected to node B and to node C by two separate links:
 *
 * @verbatim
     B --- 10.0.1.0/24 --- A --- 10.0.2.0/24 --- C
   @endverbatim
 *
 * On node A, the A-B device is created first (lower NetDevice index), but the A-C link is
 * assigned its IPv4 address first (lower IPv4 interface index). The two index orders are
 * therefore reversed, so a test can tell which index DSDV uses as the key of its socket map.
 *
 * See issue #1409.
 */
class DsdvMultiInterfaceTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param name Test case name.
     */
    DsdvMultiInterfaceTestCase(std::string name);

  protected:
    /// Create the three nodes, the two links, the IPv4 stack and DSDV.
    void BuildTopology();

    /**
     * Ask node A's DSDV instance for a route to a destination, without sending anything.
     *
     * @param dst Destination address.
     * @return The route DSDV returns. With no route, this is DSDV's loopback route.
     */
    Ptr<Ipv4Route> QueryRoute(Ipv4Address dst) const;

    /**
     * Check that node A has a route to a neighbor through the expected link.
     *
     * @param dst Neighbor address.
     * @param dev Node A's device on the link to that neighbor.
     * @param src Node A's address on that link.
     * @param when Description of the check, used in failure messages.
     */
    void CheckNeighborRoute(Ipv4Address dst, Ptr<NetDevice> dev, Ipv4Address src, std::string when);

    /**
     * Check that node A has no route to a neighbor through a given device.
     *
     * @param dst Neighbor address.
     * @param dev Device the route must not use.
     * @param when Description of the check, used in failure messages.
     */
    void CheckNoRouteVia(Ipv4Address dst, Ptr<NetDevice> dev, std::string when);

    /**
     * Check the source address DSDV picks when no output device is given.
     *
     * DSDV then uses the first entry of its socket map.
     *
     * @param expected Expected source address.
     * @param when Description of the check, used in failure messages.
     */
    void CheckDefaultSource(Ipv4Address expected, std::string when);

    /**
     * Count the DSDV updates received by node B whose IPv4 TTL is not 1.
     *
     * @param packet Received packet, still carrying its IPv4 header.
     * @param ipv4 IPv4 stack of node B.
     * @param interface Node B's IPv4 interface index the packet was received on.
     */
    void CountWrongTtlAtB(Ptr<const Packet> packet, Ptr<Ipv4> ipv4, uint32_t interface);

    Ptr<Ipv4> m_ipv4A;                       ///< IPv4 stack of node A
    Ptr<Ipv4> m_ipv4B;                       ///< IPv4 stack of node B
    Ptr<RoutingProtocol> m_dsdvA;            ///< DSDV instance of node A
    Ptr<NetDevice> m_devAB;                  ///< Node A's device on the A-B link
    Ptr<NetDevice> m_devAC;                  ///< Node A's device on the A-C link
    uint32_t m_ifAB{0};                      ///< Node A's IPv4 interface index on the A-B link
    uint32_t m_ifAC{0};                      ///< Node A's IPv4 interface index on the A-C link
    Ipv4InterfaceAddress m_ifaceAddrAB;      ///< Node A's interface address on the A-B link
    Ipv4Address m_addrAB;                    ///< Node A's address on the A-B link
    Ipv4Address m_addrAC;                    ///< Node A's address on the A-C link
    Ipv4Address m_addrB;                     ///< Node B's address
    Ipv4Address m_addrC;                     ///< Node C's address
    const Ipv4Address m_unknown{"10.0.9.9"}; ///< An address no node has
    uint32_t m_wrongTtlAtB{0}; ///< DSDV updates received by node B with a TTL other than 1
};

DsdvMultiInterfaceTestCase::DsdvMultiInterfaceTestCase(std::string name)
    : TestCase(name)
{
}

void
DsdvMultiInterfaceTestCase::BuildTopology()
{
    NodeContainer nodes;
    nodes.Create(3);
    Ptr<Node> a = nodes.Get(0);
    Ptr<Node> b = nodes.Get(1);
    Ptr<Node> c = nodes.Get(2);

    // Devices before the IPv4 stack: A-B gets NetDevice index 0 on A, A-C gets 1.
    SimpleNetDeviceHelper simple;
    NetDeviceContainer linkAB = simple.Install(NodeContainer(a, b));
    NetDeviceContainer linkAC = simple.Install(NodeContainer(a, c));
    m_devAB = linkAB.Get(0);
    m_devAC = linkAC.Get(0);

    // Short update interval, so that neighbors are learned within a few seconds.
    DsdvHelper dsdv;
    dsdv.Set("PeriodicUpdateInterval", TimeValue(Seconds(1)));
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.SetRoutingHelper(dsdv);
    internet.Install(nodes);
    int64_t stream = 0;
    for (uint32_t k = 0; k < nodes.GetN(); ++k)
    {
        stream += nodes.Get(k)->GetObject<RoutingProtocol>()->AssignStreams(stream);
    }

    // Addresses in the opposite order: A-C gets IPv4 interface 1 on A, A-B gets 2.
    Ipv4AddressHelper address;
    address.SetBase("10.0.2.0", "255.255.255.0");
    Ipv4InterfaceContainer ifacesAC = address.Assign(linkAC);
    address.SetBase("10.0.1.0", "255.255.255.0");
    Ipv4InterfaceContainer ifacesAB = address.Assign(linkAB);

    m_ipv4A = a->GetObject<Ipv4>();
    m_ipv4B = b->GetObject<Ipv4>();
    m_dsdvA = a->GetObject<RoutingProtocol>();
    m_ifAB = static_cast<uint32_t>(m_ipv4A->GetInterfaceForDevice(m_devAB));
    m_ifAC = static_cast<uint32_t>(m_ipv4A->GetInterfaceForDevice(m_devAC));
    m_ifaceAddrAB = m_ipv4A->GetAddress(m_ifAB, 0);
    m_addrAB = ifacesAB.GetAddress(0);
    m_addrAC = ifacesAC.GetAddress(0);
    m_addrB = ifacesAB.GetAddress(1);
    m_addrC = ifacesAC.GetAddress(1);

    // The test is only meaningful if the two index orders really are reversed.
    NS_TEST_ASSERT_MSG_LT(m_devAB->GetIfIndex(),
                          m_devAC->GetIfIndex(),
                          "A-B must have the lower NetDevice index on node A");
    NS_TEST_ASSERT_MSG_GT(m_ifAB, m_ifAC, "A-B must have the higher IPv4 interface index on A");
}

Ptr<Ipv4Route>
DsdvMultiInterfaceTestCase::QueryRoute(Ipv4Address dst) const
{
    Ipv4Header header;
    header.SetDestination(dst);
    Socket::SocketErrno err;
    return m_dsdvA->RouteOutput(Create<Packet>(), header, nullptr, err);
}

void
DsdvMultiInterfaceTestCase::CheckNeighborRoute(Ipv4Address dst,
                                               Ptr<NetDevice> dev,
                                               Ipv4Address src,
                                               std::string when)
{
    Ptr<Ipv4Route> route = QueryRoute(dst);
    NS_TEST_ASSERT_MSG_NE(route, nullptr, when << ": no route to " << dst);
    NS_TEST_EXPECT_MSG_EQ(route->GetOutputDevice(),
                          dev,
                          when << ": route to " << dst << " uses the wrong device");
    NS_TEST_EXPECT_MSG_EQ(route->GetSource(),
                          src,
                          when << ": route to " << dst << " has the wrong source address");
}

void
DsdvMultiInterfaceTestCase::CheckNoRouteVia(Ipv4Address dst, Ptr<NetDevice> dev, std::string when)
{
    Ptr<Ipv4Route> route = QueryRoute(dst);
    NS_TEST_ASSERT_MSG_NE(route, nullptr, when << ": RouteOutput returned no route");
    NS_TEST_EXPECT_MSG_NE(route->GetOutputDevice(),
                          dev,
                          when << ": route to " << dst << " still uses the link that went down");
}

void
DsdvMultiInterfaceTestCase::CheckDefaultSource(Ipv4Address expected, std::string when)
{
    Ipv4Header header;
    header.SetDestination(m_unknown);
    Socket::SocketErrno err;
    Ptr<Ipv4Route> route = m_dsdvA->RouteOutput(nullptr, header, nullptr, err);
    NS_TEST_ASSERT_MSG_NE(route, nullptr, when << ": RouteOutput returned no route");
    NS_TEST_EXPECT_MSG_EQ(route->GetSource(), expected, when << ": wrong default source address");
}

void
DsdvMultiInterfaceTestCase::CountWrongTtlAtB(Ptr<const Packet> packet,
                                             Ptr<Ipv4> ipv4,
                                             uint32_t interface)
{
    Ptr<Packet> copy = packet->Copy();
    Ipv4Header ipHeader;
    copy->RemoveHeader(ipHeader);
    if (ipHeader.GetProtocol() != iana::internetprotocolnumbers::UDP)
    {
        return;
    }
    UdpHeader udpHeader;
    copy->PeekHeader(udpHeader);
    if (udpHeader.GetDestinationPort() == RoutingProtocol::DSDV_PORT && ipHeader.GetTtl() != 1)
    {
        ++m_wrongTtlAtB;
    }
}

/**
 * @ingroup dsdv-test
 *
 * @brief DSDV keys its socket map by NetDevice index on a node whose NetDevice and IPv4
 * interface orders differ.
 *
 * Checks that:
 * - with no output device, the source address comes from the lowest NetDevice index (the A-B
 *   link), not from the lowest IPv4 interface index (the A-C link);
 * - updates received on each link create a neighbor route through that same link, which
 *   requires RecvDsdv() to find the right map entry from the socket's bound device.
 */
class DsdvIndexMismatchTestCase : public DsdvMultiInterfaceTestCase
{
  public:
    DsdvIndexMismatchTestCase();

  private:
    void DoRun() override;
};

DsdvIndexMismatchTestCase::DsdvIndexMismatchTestCase()
    : DsdvMultiInterfaceTestCase("DSDV socket map follows NetDevice order, not IPv4 order")
{
}

void
DsdvIndexMismatchTestCase::DoRun()
{
    BuildTopology();
    using Self = DsdvIndexMismatchTestCase;

    Simulator::Schedule(Seconds(0.1), &Self::CheckDefaultSource, this, m_addrAB, "at start");
    Simulator::Schedule(Seconds(3),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "after updates");
    Simulator::Schedule(Seconds(3),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after updates");

    Simulator::Stop(Seconds(4));
    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup dsdv-test
 *
 * @brief DSDV socket bookkeeping when an interface goes down and up, and when its address is
 * removed and added back, on a node whose NetDevice and IPv4 interface orders differ.
 *
 * Exercises NotifyInterfaceDown(), NotifyInterfaceUp(), NotifyRemoveAddress() and
 * NotifyAddAddress() on the A-B link. After each removal, the A-C link must be unaffected and
 * the default source address must move to it. After each re-add, updates must again create a
 * neighbor route through the A-B link. A re-add would also abort on the duplicate-entry check
 * if the removal had left an entry behind in the socket map. The socket created by the re-add
 * must send its updates with a TTL of 1, like the socket created when the interface comes up.
 */
class DsdvInterfaceChangeTestCase : public DsdvMultiInterfaceTestCase
{
  public:
    DsdvInterfaceChangeTestCase();

  private:
    void DoRun() override;

    /// Bring node A's A-B interface down.
    void SetDownAB();
    /// Bring node A's A-B interface back up.
    void SetUpAB();
    /// Remove node A's address on the A-B link.
    void RemoveAddressAB();
    /// Add node A's address on the A-B link back.
    void AddAddressAB();
};

DsdvInterfaceChangeTestCase::DsdvInterfaceChangeTestCase()
    : DsdvMultiInterfaceTestCase("DSDV interface down and up, address removed and added back")
{
}

void
DsdvInterfaceChangeTestCase::SetDownAB()
{
    m_ipv4A->SetDown(m_ifAB);
}

void
DsdvInterfaceChangeTestCase::SetUpAB()
{
    m_ipv4A->SetUp(m_ifAB);
}

void
DsdvInterfaceChangeTestCase::RemoveAddressAB()
{
    m_ipv4A->RemoveAddress(m_ifAB, 0);
}

void
DsdvInterfaceChangeTestCase::AddAddressAB()
{
    m_ipv4A->AddAddress(m_ifAB, m_ifaceAddrAB);
}

void
DsdvInterfaceChangeTestCase::DoRun()
{
    BuildTopology();
    using Self = DsdvInterfaceChangeTestCase;
    m_ipv4B->TraceConnectWithoutContext("Rx", MakeCallback(&Self::CountWrongTtlAtB, this));

    // Interface down, then up again.
    Simulator::Schedule(Seconds(3),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "before down");
    Simulator::Schedule(Seconds(3.1), &Self::SetDownAB, this);
    Simulator::Schedule(Seconds(3.5), &Self::CheckNoRouteVia, this, m_addrB, m_devAB, "after down");
    Simulator::Schedule(Seconds(3.5),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after down");
    Simulator::Schedule(Seconds(3.5), &Self::CheckDefaultSource, this, m_addrAC, "after down");
    Simulator::Schedule(Seconds(4), &Self::SetUpAB, this);
    Simulator::Schedule(Seconds(7),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "after up");
    Simulator::Schedule(Seconds(7), &Self::CheckDefaultSource, this, m_addrAB, "after up");

    // Address removed, then added again.
    Simulator::Schedule(Seconds(7.1), &Self::RemoveAddressAB, this);
    Simulator::Schedule(Seconds(7.5),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after address removal");
    Simulator::Schedule(Seconds(7.5),
                        &Self::CheckDefaultSource,
                        this,
                        m_addrAC,
                        "after address removal");
    Simulator::Schedule(Seconds(8), &Self::AddAddressAB, this);
    Simulator::Schedule(Seconds(11),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "after address re-add");
    Simulator::Schedule(Seconds(11),
                        &Self::CheckDefaultSource,
                        this,
                        m_addrAB,
                        "after address re-add");

    Simulator::Stop(Seconds(12));
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_EXPECT_MSG_EQ(m_wrongTtlAtB, 0, "node A sent DSDV updates with a TTL other than 1");
}

/**
 * @ingroup dsdv-test
 *
 * @brief DSDV keeps working when one of two addresses on an interface is removed.
 *
 * Node A's A-B interface gets a second address, then its first address is removed. DSDV must
 * close the socket of the removed address and bind the replacement socket to the same device.
 * Otherwise two sockets listen on the DSDV port of that device, or the replacement socket is
 * not bound to it, and the next update received on the A-B link aborts the simulation.
 *
 * Checks that, after the removal:
 * - updates from node B keep arriving on the A-B link. DSDV purges a route that has not been
 *   refreshed for Holdtimes * PeriodicUpdateInterval (3 s here), so a route to B through the
 *   A-B link 3.9 s after the removal shows that B's updates are still received;
 * - that route uses the remaining address as its source. DSDV keeps the interface of an
 *   existing route when refreshing it, so the routes of the removed address must be deleted;
 * - node A's updates on the A-B link are sent from the DSDV port. If the old socket were left
 *   open, it would keep the DSDV port of that device, the replacement socket could not bind to
 *   it, and it would send from an ephemeral port instead. They are also sent with a TTL of 1,
 *   like the updates of the socket created when the interface comes up.
 */
class DsdvRemoveOneOfTwoAddressesTestCase : public DsdvMultiInterfaceTestCase
{
  public:
    DsdvRemoveOneOfTwoAddressesTestCase();

  private:
    void DoRun() override;

    /// Remove node A's first address on the A-B link.
    void RemoveFirstAddressAB();

    /**
     * Record the UDP source port of DSDV updates that node B receives after the removal.
     *
     * @param packet Received packet, still carrying its IPv4 header.
     * @param ipv4 IPv4 stack of node B.
     * @param interface Node B's IPv4 interface index the packet was received on.
     */
    void RxAtB(Ptr<const Packet> packet, Ptr<Ipv4> ipv4, uint32_t interface);

    const Ipv4Address m_secondAddrAB{"10.0.1.11"}; ///< Node A's second address on the A-B link
    const Time m_removalTime{Seconds(3.1)};        ///< When node A's first address is removed
    uint32_t m_updatesAtB{0};   ///< DSDV updates received by node B after the removal
    uint32_t m_wrongPortAtB{0}; ///< Those of them not sent from the DSDV port
};

DsdvRemoveOneOfTwoAddressesTestCase::DsdvRemoveOneOfTwoAddressesTestCase()
    : DsdvMultiInterfaceTestCase("DSDV address removed while the interface keeps another address")
{
}

void
DsdvRemoveOneOfTwoAddressesTestCase::RemoveFirstAddressAB()
{
    m_ipv4A->RemoveAddress(m_ifAB, 0);
}

void
DsdvRemoveOneOfTwoAddressesTestCase::RxAtB(Ptr<const Packet> packet,
                                           Ptr<Ipv4> ipv4,
                                           uint32_t interface)
{
    if (Simulator::Now() < m_removalTime)
    {
        return;
    }
    Ptr<Packet> copy = packet->Copy();
    Ipv4Header ipHeader;
    copy->RemoveHeader(ipHeader);
    if (ipHeader.GetProtocol() != iana::internetprotocolnumbers::UDP)
    {
        return;
    }
    UdpHeader udpHeader;
    copy->PeekHeader(udpHeader);
    if (udpHeader.GetDestinationPort() != RoutingProtocol::DSDV_PORT)
    {
        return;
    }
    ++m_updatesAtB;
    if (udpHeader.GetSourcePort() != RoutingProtocol::DSDV_PORT)
    {
        ++m_wrongPortAtB;
    }
}

void
DsdvRemoveOneOfTwoAddressesTestCase::DoRun()
{
    BuildTopology();
    using Self = DsdvRemoveOneOfTwoAddressesTestCase;

    m_ipv4A->AddAddress(m_ifAB, Ipv4InterfaceAddress(m_secondAddrAB, Ipv4Mask("255.255.255.0")));
    m_ipv4B->TraceConnectWithoutContext("Rx", MakeCallback(&Self::RxAtB, this));
    m_ipv4B->TraceConnectWithoutContext("Rx", MakeCallback(&Self::CountWrongTtlAtB, this));

    Simulator::Schedule(Seconds(3),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "before removal");
    Simulator::Schedule(m_removalTime, &Self::RemoveFirstAddressAB, this);
    Simulator::Schedule(Seconds(3.5),
                        &Self::CheckDefaultSource,
                        this,
                        m_secondAddrAB,
                        "after removal");
    Simulator::Schedule(Seconds(7),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_secondAddrAB,
                        "after removal");
    Simulator::Schedule(Seconds(7),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after removal");

    Simulator::Stop(Seconds(8));
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_EXPECT_MSG_GT(m_updatesAtB, 0, "node B received no DSDV update after the removal");
    NS_TEST_EXPECT_MSG_EQ(m_wrongPortAtB,
                          0,
                          "node A sent DSDV updates from a port other than the DSDV port");
    NS_TEST_EXPECT_MSG_EQ(m_wrongTtlAtB, 0, "node A sent DSDV updates with a TTL other than 1");
}

/**
 * @ingroup dsdv-test
 *
 * @brief DSDV keeps its socket when NotifyInterfaceUp() is called for an interface that is
 * already up.
 *
 * Ipv4AddressHelper::Assign() calls Ipv4::SetUp() after adding each address, and
 * Ipv4L3Protocol::SetUp() calls NotifyInterfaceUp() even when the interface is already up.
 * Assigning a second address to the A-B device through the helper therefore calls
 * NotifyInterfaceUp() a second time for that interface. DSDV must keep the existing socket map
 * entry, so the A-B link must still work and still provide the default source address.
 */
class DsdvRepeatedInterfaceUpTestCase : public DsdvMultiInterfaceTestCase
{
  public:
    DsdvRepeatedInterfaceUpTestCase();

  private:
    void DoRun() override;

    /// Assign a second address to node A's A-B device through Ipv4AddressHelper.
    void AssignSecondAddressAB();
};

DsdvRepeatedInterfaceUpTestCase::DsdvRepeatedInterfaceUpTestCase()
    : DsdvMultiInterfaceTestCase("DSDV second address assigned to an interface that is up")
{
}

void
DsdvRepeatedInterfaceUpTestCase::AssignSecondAddressAB()
{
    Ipv4AddressHelper address;
    address.SetBase("10.0.3.0", "255.255.255.0");
    address.Assign(NetDeviceContainer(m_devAB));
    NS_TEST_ASSERT_MSG_EQ(m_ipv4A->GetNAddresses(m_ifAB),
                          2U,
                          "A-B interface must have two addresses");
}

void
DsdvRepeatedInterfaceUpTestCase::DoRun()
{
    BuildTopology();
    using Self = DsdvRepeatedInterfaceUpTestCase;

    Simulator::Schedule(Seconds(1), &Self::AssignSecondAddressAB, this);
    Simulator::Schedule(Seconds(4),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "after second address");
    Simulator::Schedule(Seconds(4),
                        &Self::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after second address");
    Simulator::Schedule(Seconds(4),
                        &Self::CheckDefaultSource,
                        this,
                        m_addrAB,
                        "after second address");

    Simulator::Stop(Seconds(5));
    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup dsdv-test
 *
 * @brief DSDV multi-interface test suite
 */
class DsdvMultiInterfaceTestSuite : public TestSuite
{
  public:
    DsdvMultiInterfaceTestSuite()
        : TestSuite("routing-dsdv-multi-interface", Type::SYSTEM)
    {
        AddTestCase(new DsdvIndexMismatchTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new DsdvInterfaceChangeTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new DsdvRemoveOneOfTwoAddressesTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new DsdvRepeatedInterfaceUpTestCase(), TestCase::Duration::QUICK);
    }
};

static DsdvMultiInterfaceTestSuite g_dsdvMultiInterfaceTestSuite; ///< the test suite

} // namespace dsdv
} // namespace ns3
