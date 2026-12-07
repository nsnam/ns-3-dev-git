/*
 * Copyright (c) 2026 Aarohi Sharma <aarohisharma5005@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Aarohi Sharma <aarohisharma5005@gmail.com>
 */

#include "ns3/aodv-helper.h"
#include "ns3/aodv-routing-protocol.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-header.h"
#include "ns3/ipv4-route.h"
#include "ns3/ipv4.h"
#include "ns3/node-container.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/test.h"

namespace ns3
{
namespace aodv
{

/**
 * @ingroup aodv-test
 *
 * @brief Base class for AODV tests on a node whose NetDevice order differs from its IPv4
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
 * therefore reversed, so a test can tell which index AODV uses as the key of its socket maps.
 *
 * See issue #1409.
 */
class AodvMultiInterfaceTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param name Test case name.
     */
    AodvMultiInterfaceTestCase(std::string name);

  protected:
    /// Create the three nodes, the two links, the IPv4 stack and AODV.
    void BuildTopology();

    /**
     * Ask node A's AODV instance for a route to a destination, without sending anything.
     *
     * @param dst Destination address.
     * @return The route AODV returns. With no valid route, this is AODV's loopback route.
     */
    Ptr<Ipv4Route> QueryRoute(Ipv4Address dst) const;

    /**
     * Check that node A has a valid route to a neighbor through the expected link.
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
     * Check the source address AODV picks for a destination it has no route to.
     *
     * With no output device given, AODV uses the first entry of its socket map.
     *
     * @param expected Expected source address.
     * @param when Description of the check, used in failure messages.
     */
    void CheckDefaultSource(Ipv4Address expected, std::string when);

    Ptr<Ipv4> m_ipv4A;                       ///< IPv4 stack of node A
    Ptr<RoutingProtocol> m_aodvA;            ///< AODV instance of node A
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
};

AodvMultiInterfaceTestCase::AodvMultiInterfaceTestCase(std::string name)
    : TestCase(name)
{
}

void
AodvMultiInterfaceTestCase::BuildTopology()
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

    AodvHelper aodv;
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.SetRoutingHelper(aodv);
    internet.Install(nodes);
    aodv.AssignStreams(nodes, 0);

    // Addresses in the opposite order: A-C gets IPv4 interface 1 on A, A-B gets 2.
    Ipv4AddressHelper address;
    address.SetBase("10.0.2.0", "255.255.255.0");
    Ipv4InterfaceContainer ifacesAC = address.Assign(linkAC);
    address.SetBase("10.0.1.0", "255.255.255.0");
    Ipv4InterfaceContainer ifacesAB = address.Assign(linkAB);

    m_ipv4A = a->GetObject<Ipv4>();
    m_aodvA = a->GetObject<RoutingProtocol>();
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
AodvMultiInterfaceTestCase::QueryRoute(Ipv4Address dst) const
{
    Ipv4Header header;
    header.SetDestination(dst);
    Socket::SocketErrno err;
    return m_aodvA->RouteOutput(Create<Packet>(), header, nullptr, err);
}

void
AodvMultiInterfaceTestCase::CheckNeighborRoute(Ipv4Address dst,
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
AodvMultiInterfaceTestCase::CheckNoRouteVia(Ipv4Address dst, Ptr<NetDevice> dev, std::string when)
{
    Ptr<Ipv4Route> route = QueryRoute(dst);
    NS_TEST_ASSERT_MSG_NE(route, nullptr, when << ": RouteOutput returned no route");
    NS_TEST_EXPECT_MSG_NE(route->GetOutputDevice(),
                          dev,
                          when << ": route to " << dst << " still uses the removed link");
}

void
AodvMultiInterfaceTestCase::CheckDefaultSource(Ipv4Address expected, std::string when)
{
    Ptr<Ipv4Route> route = QueryRoute(m_unknown);
    NS_TEST_ASSERT_MSG_NE(route, nullptr, when << ": RouteOutput returned no route");
    NS_TEST_EXPECT_MSG_EQ(route->GetSource(), expected, when << ": wrong default source address");
}

/**
 * @ingroup aodv-test
 *
 * @brief AODV keys its socket maps by NetDevice index on a node whose NetDevice and IPv4
 * interface orders differ.
 *
 * Checks that:
 * - with no route, the source address comes from the lowest NetDevice index (the A-B link),
 *   not from the lowest IPv4 interface index (the A-C link);
 * - hellos received on each link create a neighbor route through that same link, which
 *   requires RecvAodv() to find the right map entry from the socket's bound device.
 */
class AodvIndexMismatchTestCase : public AodvMultiInterfaceTestCase
{
  public:
    AodvIndexMismatchTestCase();

  private:
    void DoRun() override;
};

AodvIndexMismatchTestCase::AodvIndexMismatchTestCase()
    : AodvMultiInterfaceTestCase("AODV socket maps follow NetDevice order, not IPv4 order")
{
}

void
AodvIndexMismatchTestCase::DoRun()
{
    BuildTopology();

    Simulator::Schedule(Seconds(0.1),
                        &AodvIndexMismatchTestCase::CheckDefaultSource,
                        this,
                        m_addrAB,
                        "at start");
    Simulator::Schedule(Seconds(3),
                        &AodvIndexMismatchTestCase::CheckNeighborRoute,
                        this,
                        m_addrB,
                        m_devAB,
                        m_addrAB,
                        "after hellos");
    Simulator::Schedule(Seconds(3),
                        &AodvIndexMismatchTestCase::CheckNeighborRoute,
                        this,
                        m_addrC,
                        m_devAC,
                        m_addrAC,
                        "after hellos");

    Simulator::Stop(Seconds(4));
    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup aodv-test
 *
 * @brief AODV socket bookkeeping when an interface goes down and up, and when its address is
 * removed and added back, on a node whose NetDevice and IPv4 interface orders differ.
 *
 * Exercises NotifyInterfaceDown(), NotifyInterfaceUp(), NotifyRemoveAddress() and
 * NotifyAddAddress() on the A-B link. After each removal, the A-C link must be unaffected and
 * the A-B link must have no route. After each re-add, hellos must again create a neighbor route
 * through the A-B link. A re-add would also abort on the duplicate-entry check if the removal had
 * left an entry behind in either socket map.
 */
class AodvInterfaceChangeTestCase : public AodvMultiInterfaceTestCase
{
  public:
    AodvInterfaceChangeTestCase();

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

AodvInterfaceChangeTestCase::AodvInterfaceChangeTestCase()
    : AodvMultiInterfaceTestCase("AODV interface down and up, address removed and added back")
{
}

void
AodvInterfaceChangeTestCase::SetDownAB()
{
    m_ipv4A->SetDown(m_ifAB);
}

void
AodvInterfaceChangeTestCase::SetUpAB()
{
    m_ipv4A->SetUp(m_ifAB);
}

void
AodvInterfaceChangeTestCase::RemoveAddressAB()
{
    m_ipv4A->RemoveAddress(m_ifAB, 0);
}

void
AodvInterfaceChangeTestCase::AddAddressAB()
{
    m_ipv4A->AddAddress(m_ifAB, m_ifaceAddrAB);
}

void
AodvInterfaceChangeTestCase::DoRun()
{
    BuildTopology();
    using Self = AodvInterfaceChangeTestCase;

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
                        &Self::CheckNoRouteVia,
                        this,
                        m_addrB,
                        m_devAB,
                        "after address removal");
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
}

/**
 * @ingroup aodv-test
 *
 * @brief AODV keeps its sockets when NotifyInterfaceUp() is called for an interface that is
 * already up.
 *
 * Ipv4AddressHelper::Assign() calls Ipv4::SetUp() after adding each address, and
 * Ipv4L3Protocol::SetUp() calls NotifyInterfaceUp() even when the interface is already up.
 * Assigning a second address to the A-B device through the helper therefore calls
 * NotifyInterfaceUp() a second time for that interface. AODV must keep the existing socket map
 * entries, so the A-B link must still work and still provide the default source address.
 */
class AodvRepeatedInterfaceUpTestCase : public AodvMultiInterfaceTestCase
{
  public:
    AodvRepeatedInterfaceUpTestCase();

  private:
    void DoRun() override;

    /// Assign a second address to node A's A-B device through Ipv4AddressHelper.
    void AssignSecondAddressAB();
};

AodvRepeatedInterfaceUpTestCase::AodvRepeatedInterfaceUpTestCase()
    : AodvMultiInterfaceTestCase("AODV second address assigned to an interface that is up")
{
}

void
AodvRepeatedInterfaceUpTestCase::AssignSecondAddressAB()
{
    Ipv4AddressHelper address;
    address.SetBase("10.0.3.0", "255.255.255.0");
    address.Assign(NetDeviceContainer(m_devAB));
    NS_TEST_ASSERT_MSG_EQ(m_ipv4A->GetNAddresses(m_ifAB),
                          2U,
                          "A-B interface must have two addresses");
}

void
AodvRepeatedInterfaceUpTestCase::DoRun()
{
    BuildTopology();
    using Self = AodvRepeatedInterfaceUpTestCase;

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
 * @ingroup aodv-test
 *
 * @brief AODV multi-interface test suite
 */
class AodvMultiInterfaceTestSuite : public TestSuite
{
  public:
    AodvMultiInterfaceTestSuite()
        : TestSuite("routing-aodv-multi-interface", Type::SYSTEM)
    {
        AddTestCase(new AodvIndexMismatchTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new AodvInterfaceChangeTestCase(), TestCase::Duration::QUICK);
        AddTestCase(new AodvRepeatedInterfaceUpTestCase(), TestCase::Duration::QUICK);
    }
};

static AodvMultiInterfaceTestSuite g_aodvMultiInterfaceTestSuite; ///< the test suite

} // namespace aodv
} // namespace ns3
