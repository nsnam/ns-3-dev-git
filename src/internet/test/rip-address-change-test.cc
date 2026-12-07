/*
 * Copyright (c) 2026 Aarohi Sharma <aarohisharma5005@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Aarohi Sharma <aarohisharma5005@gmail.com>
 */

#include "ns3/iana-internet-protocol-numbers.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-header.h"
#include "ns3/ipv4.h"
#include "ns3/ipv6-address-helper.h"
#include "ns3/ipv6-header.h"
#include "ns3/ipv6-l3-protocol.h"
#include "ns3/node-container.h"
#include "ns3/nstime.h"
#include "ns3/rip-helper.h"
#include "ns3/ripng-helper.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/test.h"
#include "ns3/udp-header.h"
#include "ns3/udp-socket-factory.h"

#include <set>
#include <string>

using namespace ns3;

namespace
{

/**
 * @ingroup internet-test
 *
 * Change made to an interface of node A during the simulation.
 */
enum class AddressChange
{
    DOWN_UP, //!< Set the interface down, then up again
    REMOVE,  //!< Remove the second address of the interface
    ADD,     //!< Add a second address to the interface
};

/**
 * Get a short name for an address change.
 *
 * @param change The address change.
 * @return The name.
 */
std::string
ChangeName(AddressChange change)
{
    switch (change)
    {
    case AddressChange::DOWN_UP:
        return "interface down and up";
    case AddressChange::REMOVE:
        return "address removed";
    case AddressChange::ADD:
        return "address added";
    }
    return "";
}

const Time CHANGE_TIME = Seconds(20); //!< Time of the change (the interface goes up 5 s later)
const Time CHECK_TIME = Seconds(40);  //!< Start of the time window that is checked
const Time STOP_TIME = Seconds(100);  //!< End of the simulation

} // namespace

/**
 * @ingroup internet-test
 *
 * @brief Check that RIP sends from exactly the addresses of an interface after the interface
 * goes down and up, or after an address is removed from it or added to it.
 *
 * @verbatim
     B --- link 1 --- A --- link 2 --- C
   @endverbatim
 *
 * The interface of A on link 1 has a second address, or gets one during the simulation. RIP
 * opens one socket per address, so after the change, the RIP messages that A sends on link 1
 * must come from the addresses that the interface has, and only from them. When an address is
 * removed, IPv4 drops the messages that a socket still bound to it would send, so the test
 * also checks that RIP has released the address and port of that socket.
 */
class RipAddressChangeTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param change The change made to the interface of A on link 1.
     */
    RipAddressChangeTestCase(AddressChange change);

  private:
    void DoRun() override;

    /**
     * Record the source address of each RIP message sent by node A on link 1.
     *
     * @param header IPv4 header of the packet.
     * @param packet Packet, starting with its UDP header.
     * @param interface IPv4 interface index the packet is sent on.
     */
    void SendOutgoing(const Ipv4Header& header, Ptr<const Packet> packet, uint32_t interface);

    AddressChange m_change;             //!< Change made to the interface of A on link 1
    uint32_t m_interface{0};            //!< IPv4 interface of A on link 1
    std::set<Ipv4Address> m_sentFrom{}; //!< Sources of the messages sent on it after CHECK_TIME
    int m_bindAfterRemove{0}; //!< Result of binding a socket to the removed address and RIP port
};

RipAddressChangeTestCase::RipAddressChangeTestCase(AddressChange change)
    : TestCase("RIP sends from the addresses of an interface after " + ChangeName(change)),
      m_change(change)
{
}

void
RipAddressChangeTestCase::SendOutgoing(const Ipv4Header& header,
                                       Ptr<const Packet> packet,
                                       uint32_t interface)
{
    if (header.GetProtocol() != iana::internetprotocolnumbers::UDP || interface != m_interface ||
        Simulator::Now() < CHECK_TIME)
    {
        return;
    }
    UdpHeader udp;
    packet->PeekHeader(udp);
    if (udp.GetDestinationPort() == 520)
    {
        m_sentFrom.insert(header.GetSource());
    }
}

void
RipAddressChangeTestCase::DoRun()
{
    // Node A runs RIP on two links. Its interface on link 1 has two addresses, or gets the
    // second one during the simulation, and then the interface goes down and up, the second
    // address is removed, or the second address is added. From CHECK_TIME on, check that the
    // RIP messages A sends on link 1 come from exactly the addresses that the interface then
    // has. After a removal, also check that RIP no longer holds a socket bound to the removed
    // address and the RIP port.
    NodeContainer nodes;
    nodes.Create(3);
    Ptr<Node> a = nodes.Get(0);

    SimpleNetDeviceHelper simple;
    NetDeviceContainer link1 = simple.Install(NodeContainer(a, nodes.Get(1)));
    NetDeviceContainer link2 = simple.Install(NodeContainer(a, nodes.Get(2)));

    // Periodic updates carry all the routes, so that every update after the change is sent.
    RipHelper rip;
    rip.Set("UnsolicitedRoutingUpdate", TimeValue(Seconds(10)));
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.SetRoutingHelper(rip);
    internet.Install(nodes);
    rip.AssignStreams(nodes, 0);

    Ipv4AddressHelper address;
    address.SetBase("10.0.1.0", "255.255.255.0");
    address.Assign(link1);
    address.SetBase("10.0.2.0", "255.255.255.0");
    address.Assign(link2);

    Ptr<Ipv4> ipv4A = a->GetObject<Ipv4>();
    m_interface = ipv4A->GetInterfaceForDevice(link1.Get(0));
    const Ipv4Address first("10.0.1.1");
    const Ipv4InterfaceAddress second(Ipv4Address("10.0.9.1"), Ipv4Mask("255.255.255.0"));

    std::set<Ipv4Address> expected{first};
    switch (m_change)
    {
    case AddressChange::DOWN_UP:
        ipv4A->AddAddress(m_interface, second);
        Simulator::Schedule(CHANGE_TIME, &Ipv4::SetDown, ipv4A, m_interface);
        Simulator::Schedule(CHANGE_TIME + Seconds(5), &Ipv4::SetUp, ipv4A, m_interface);
        expected.insert(second.GetLocal());
        break;
    case AddressChange::REMOVE:
        ipv4A->AddAddress(m_interface, second);
        Simulator::Schedule(CHANGE_TIME, [ipv4A, interface = m_interface, second]() {
            ipv4A->RemoveAddress(interface, second.GetLocal());
        });
        Simulator::Schedule(CHANGE_TIME + Seconds(1), [this, a, ipv4A, second]() {
            Ptr<Socket> socket = Socket::CreateSocket(a, UdpSocketFactory::GetTypeId());
            socket->BindToNetDevice(ipv4A->GetNetDevice(m_interface));
            m_bindAfterRemove = socket->Bind(InetSocketAddress(second.GetLocal(), 520));
            socket->Close();
        });
        break;
    case AddressChange::ADD:
        Simulator::Schedule(CHANGE_TIME, [ipv4A, interface = m_interface, second]() {
            ipv4A->AddAddress(interface, second);
        });
        expected.insert(second.GetLocal());
        break;
    }

    ipv4A->TraceConnectWithoutContext("SendOutgoing",
                                      MakeCallback(&RipAddressChangeTestCase::SendOutgoing, this));

    Simulator::Stop(STOP_TIME);
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_EXPECT_MSG_EQ(m_bindAfterRemove,
                          0,
                          "RIP still holds a socket bound to the removed address");
    NS_TEST_EXPECT_MSG_EQ(m_sentFrom.size(),
                          expected.size(),
                          "wrong number of source addresses used by node A on link 1");
    for (const auto& source : expected)
    {
        NS_TEST_EXPECT_MSG_EQ(m_sentFrom.contains(source),
                              true,
                              "node A sent no RIP message from " << source);
    }
    for (const auto& source : m_sentFrom)
    {
        NS_TEST_EXPECT_MSG_EQ(expected.contains(source),
                              true,
                              "node A sent a RIP message from " << source
                                                                << ", not an address of link 1");
    }
}

/**
 * @ingroup internet-test
 *
 * @brief Check that RIPng sends from exactly the link-local addresses of an interface after
 * the interface goes down and up, or after a link-local address is removed from it or added
 * to it.
 *
 * Same topology as RipAddressChangeTestCase. The interface of A on link 1 has a second
 * link-local address, or gets one during the simulation. RIPng opens one socket per
 * link-local address. When an IPv6 interface goes down it loses all its addresses, and when
 * it goes up again it only gets its automatic link-local address back.
 */
class RipNgAddressChangeTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param change The change made to the interface of A on link 1.
     */
    RipNgAddressChangeTestCase(AddressChange change);

  private:
    void DoRun() override;

    /**
     * Record the source address of each RIPng message sent by node A on link 1.
     *
     * @param header IPv6 header of the packet.
     * @param packet Packet, starting with its UDP header.
     * @param interface IPv6 interface index the packet is sent on.
     */
    void SendOutgoing(const Ipv6Header& header, Ptr<const Packet> packet, uint32_t interface);

    AddressChange m_change;             //!< Change made to the interface of A on link 1
    uint32_t m_interface{0};            //!< IPv6 interface of A on link 1
    std::set<Ipv6Address> m_sentFrom{}; //!< Sources of the messages sent on it after CHECK_TIME
};

RipNgAddressChangeTestCase::RipNgAddressChangeTestCase(AddressChange change)
    : TestCase("RIPng sends from the link-local addresses of an interface after " +
               ChangeName(change)),
      m_change(change)
{
}

void
RipNgAddressChangeTestCase::SendOutgoing(const Ipv6Header& header,
                                         Ptr<const Packet> packet,
                                         uint32_t interface)
{
    if (header.GetNextHeader() != iana::internetprotocolnumbers::UDP || interface != m_interface ||
        Simulator::Now() < CHECK_TIME)
    {
        return;
    }
    UdpHeader udp;
    packet->PeekHeader(udp);
    if (udp.GetDestinationPort() == 521)
    {
        m_sentFrom.insert(header.GetSource());
    }
}

void
RipNgAddressChangeTestCase::DoRun()
{
    // Same scenario as the RIP test, with RIPng and IPv6 link-local addresses. The interface
    // of node A on link 1 has a second link-local address, or gets it during the simulation,
    // and then the interface goes down and up, the second address is removed, or it is added.
    // From CHECK_TIME on, check that the RIPng messages A sends on link 1 come from exactly
    // the link-local addresses that the interface then has. After going down and up, that is
    // only the automatic link-local address.
    NodeContainer nodes;
    nodes.Create(3);
    Ptr<Node> a = nodes.Get(0);

    SimpleNetDeviceHelper simple;
    NetDeviceContainer link1 = simple.Install(NodeContainer(a, nodes.Get(1)));
    NetDeviceContainer link2 = simple.Install(NodeContainer(a, nodes.Get(2)));

    // Periodic updates carry all the routes, so that every update after the change is sent.
    RipNgHelper ripNg;
    ripNg.Set("UnsolicitedRoutingUpdate", TimeValue(Seconds(10)));
    InternetStackHelper internet;
    internet.SetIpv4StackInstall(false);
    internet.SetRoutingHelper(ripNg);
    internet.Install(nodes);
    ripNg.AssignStreams(nodes, 0);

    Ipv6AddressHelper address;
    address.SetBase(Ipv6Address("2001:1::"), Ipv6Prefix(64));
    address.Assign(link1);
    address.SetBase(Ipv6Address("2001:2::"), Ipv6Prefix(64));
    address.Assign(link2);

    Ptr<Ipv6L3Protocol> ipv6A = a->GetObject<Ipv6L3Protocol>();
    m_interface = ipv6A->GetInterfaceForDevice(link1.Get(0));
    const Ipv6Address first = ipv6A->GetAddress(m_interface, 0).GetAddress();
    NS_TEST_ASSERT_MSG_EQ(first.IsLinkLocal(),
                          true,
                          "the first address of A on link 1 must be its link-local address");
    const Ipv6InterfaceAddress second(Ipv6Address("fe80::100"), Ipv6Prefix(64));

    std::set<Ipv6Address> expected{first};
    switch (m_change)
    {
    case AddressChange::DOWN_UP:
        ipv6A->AddAddress(m_interface, second);
        Simulator::Schedule(CHANGE_TIME, &Ipv6L3Protocol::SetDown, ipv6A, m_interface);
        Simulator::Schedule(CHANGE_TIME + Seconds(5), &Ipv6L3Protocol::SetUp, ipv6A, m_interface);
        break;
    case AddressChange::REMOVE:
        ipv6A->AddAddress(m_interface, second);
        Simulator::Schedule(CHANGE_TIME, [ipv6A, interface = m_interface, second]() {
            ipv6A->RemoveAddress(interface, second.GetAddress());
        });
        break;
    case AddressChange::ADD:
        Simulator::Schedule(CHANGE_TIME, [ipv6A, interface = m_interface, second]() {
            ipv6A->AddAddress(interface, second);
        });
        expected.insert(second.GetAddress());
        break;
    }

    ipv6A->TraceConnectWithoutContext(
        "SendOutgoing",
        MakeCallback(&RipNgAddressChangeTestCase::SendOutgoing, this));

    Simulator::Stop(STOP_TIME);
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_EXPECT_MSG_EQ(m_sentFrom.size(),
                          expected.size(),
                          "wrong number of source addresses used by node A on link 1");
    for (const auto& source : expected)
    {
        NS_TEST_EXPECT_MSG_EQ(m_sentFrom.contains(source),
                              true,
                              "node A sent no RIPng message from " << source);
    }
    for (const auto& source : m_sentFrom)
    {
        NS_TEST_EXPECT_MSG_EQ(expected.contains(source),
                              true,
                              "node A sent a RIPng message from "
                                  << source << ", not a link-local address of link 1");
    }
}

/**
 * @ingroup internet-test
 *
 * RIP and RIPng interface address change test suite.
 */
class RipAddressChangeTestSuite : public TestSuite
{
  public:
    RipAddressChangeTestSuite();
};

RipAddressChangeTestSuite::RipAddressChangeTestSuite()
    : TestSuite("rip-address-change", Type::UNIT)
{
    for (auto change : {AddressChange::DOWN_UP, AddressChange::REMOVE, AddressChange::ADD})
    {
        AddTestCase(new RipAddressChangeTestCase(change), TestCase::Duration::QUICK);
        AddTestCase(new RipNgAddressChangeTestCase(change), TestCase::Duration::QUICK);
    }
}

static RipAddressChangeTestSuite
    g_ripAddressChangeTestSuite; ///< Static variable for test initialization
