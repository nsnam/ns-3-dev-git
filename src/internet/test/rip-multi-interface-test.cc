/*
 * Copyright (c) 2026 Aarohi Sharma <aarohisharma5005@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Aarohi Sharma <aarohisharma5005@gmail.com>
 */

#include "ns3/iana-internet-protocol-numbers.h"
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

#include <string>
#include <vector>

using namespace ns3;

/**
 * @ingroup internet-test
 *
 * @brief Base class for the RIP and RIPng multi-interface send order tests.
 *
 * Node A is connected to nodes B, C and D by three separate links:
 *
 * @verbatim
                      B
                      |
                    link 1
                      |
     D --- link 3 --- A --- link 2 --- C
   @endverbatim
 *
 * On node A, the devices are created in the order A-B, A-C, A-D, but the addresses are
 * assigned in the opposite order, so that the NetDevice and IP interface index orders are
 * reversed. Every round of RIP (or RIPng) messages that node A sends must then go out on its
 * IP interfaces in increasing index order, whatever the heap layout. The scenario is run
 * several times, each with a different heap layout.
 *
 * See issue #1409.
 */
class RipMultiInterfaceTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     *
     * @param name Test case name.
     * @param port UDP destination port of the messages to record.
     */
    RipMultiInterfaceTestCase(std::string name, uint16_t port);

  protected:
    /**
     * Set up and run the scenario once, then check the order of the messages sent by node A.
     *
     * @param nFreed Number of freed UDP sockets to leave on the heap of node A.
     */
    virtual void RunOnce(uint32_t nFreed) = 0;

    /**
     * Record the IP interface index of a packet sent by node A, if it is a RIP (or RIPng)
     * message.
     *
     * @param protocol Protocol number of the IP payload.
     * @param packet Packet, starting with the IP payload.
     * @param interface IP interface index the packet is sent on.
     */
    void Record(uint8_t protocol, Ptr<const Packet> packet, uint32_t interface);

    /**
     * Leave freed UDP sockets on the heap of node A before the routing protocol opens its
     * own, as earlier activity in a larger simulation would. On a fresh heap, the protocol's
     * sockets would get increasing addresses in interface order, and a container ordered by
     * socket address would pass by chance. A UDP socket is only freed once it has been bound
     * and closed.
     *
     * @param node Node A.
     * @param ipv6 Whether to bind the sockets to IPv6 instead of IPv4.
     * @param nFreed Number of sockets to leave.
     */
    static void LeaveFreedSockets(Ptr<Node> node, bool ipv6, uint32_t nFreed);

    /**
     * Run the simulation and check the order of every round of messages sent by node A.
     *
     * @param nInterfaces Number of non-loopback IP interfaces on node A.
     */
    void RunAndCheck(uint32_t nInterfaces);

  private:
    void DoRun() override;

    uint16_t m_port; ///< UDP destination port of the messages to record
    std::vector<std::pair<Time, uint32_t>> m_sentOn; ///< Send time and IP interface of each
                                                     ///< message sent by A, in order
};

RipMultiInterfaceTestCase::RipMultiInterfaceTestCase(std::string name, uint16_t port)
    : TestCase(name),
      m_port(port)
{
}

void
RipMultiInterfaceTestCase::DoRun()
{
    // Shared by the two tests of this suite. Node A runs the routing protocol on three links
    // whose NetDevice index order is the reverse of their IP interface index order.
    // - RIP test: every round of RIP messages (requests and updates) that node A sends goes
    //   out on its IPv4 interfaces in increasing interface index order, and at least one
    //   round is sent on all three interfaces.
    // - RIPng test: the same checks for RIPng messages on the IPv6 interfaces of node A.
    //
    // The allocator does not always place the sockets in the same order, so a single run
    // could pass by chance without the fix.
    for (uint32_t nFreed = 3; nFreed <= 15; nFreed += 3)
    {
        m_sentOn.clear();
        RunOnce(nFreed);
    }
}

void
RipMultiInterfaceTestCase::Record(uint8_t protocol, Ptr<const Packet> packet, uint32_t interface)
{
    if (protocol != iana::internetprotocolnumbers::UDP)
    {
        return;
    }
    UdpHeader udp;
    packet->PeekHeader(udp);
    if (udp.GetDestinationPort() == m_port)
    {
        m_sentOn.emplace_back(Simulator::Now(), interface);
    }
}

void
RipMultiInterfaceTestCase::LeaveFreedSockets(Ptr<Node> node, bool ipv6, uint32_t nFreed)
{
    std::vector<Ptr<Socket>> freed;
    for (uint32_t k = 0; k < nFreed; ++k)
    {
        freed.push_back(Socket::CreateSocket(node, UdpSocketFactory::GetTypeId()));
        if (ipv6)
        {
            freed.back()->Bind6();
        }
        else
        {
            freed.back()->Bind();
        }
    }
    for (auto& socket : freed)
    {
        socket->Close();
        socket = nullptr;
    }
}

void
RipMultiInterfaceTestCase::RunAndCheck(uint32_t nInterfaces)
{
    Simulator::Stop(Seconds(60));
    Simulator::Run();
    Simulator::Destroy();

    // A round of messages (a request or an update) is sent on all the interfaces at the
    // same time. An update skips the interfaces it has nothing to advertise on, and a reply
    // to a request is sent on one interface only.
    std::vector<std::vector<uint32_t>> rounds;
    for (std::size_t k = 0; k < m_sentOn.size(); ++k)
    {
        if (k == 0 || m_sentOn[k].first != m_sentOn[k - 1].first)
        {
            rounds.emplace_back();
        }
        rounds.back().push_back(m_sentOn[k].second);
    }

    uint32_t fullRounds = 0;
    for (std::size_t r = 0; r < rounds.size(); ++r)
    {
        if (rounds[r].size() == nInterfaces)
        {
            ++fullRounds;
        }
        for (std::size_t k = 1; k < rounds[r].size(); ++k)
        {
            NS_TEST_EXPECT_MSG_GT(rounds[r][k],
                                  rounds[r][k - 1],
                                  "round " << r << " of node A: send " << k
                                           << " is not in IP interface index order");
        }
    }
    NS_TEST_EXPECT_MSG_GT(fullRounds, 0, "node A sent no round on all its interfaces");
}

/**
 * @ingroup internet-test
 *
 * @brief Check that RIP sends each round of messages on the interfaces of a multi-interface
 * node in IPv4 interface index order.
 */
class RipMultiInterfaceSendOrderTestCase : public RipMultiInterfaceTestCase
{
  public:
    RipMultiInterfaceSendOrderTestCase();

  private:
    void RunOnce(uint32_t nFreed) override;

    /**
     * Record the IPv4 interface index of each RIP message sent by node A.
     *
     * @param header IPv4 header of the packet.
     * @param packet Packet, starting with its UDP header.
     * @param interface IPv4 interface index the packet is sent on.
     */
    void SendOutgoing(const Ipv4Header& header, Ptr<const Packet> packet, uint32_t interface);
};

RipMultiInterfaceSendOrderTestCase::RipMultiInterfaceSendOrderTestCase()
    : RipMultiInterfaceTestCase(
          "RIP sends on the interfaces of a multi-interface node in IPv4 interface order",
          520)
{
}

void
RipMultiInterfaceSendOrderTestCase::SendOutgoing(const Ipv4Header& header,
                                                 Ptr<const Packet> packet,
                                                 uint32_t interface)
{
    Record(header.GetProtocol(), packet, interface);
}

void
RipMultiInterfaceSendOrderTestCase::RunOnce(uint32_t nFreed)
{
    NodeContainer nodes;
    nodes.Create(4);
    Ptr<Node> a = nodes.Get(0);

    // Devices before the IP stack: A-B, A-C and A-D get NetDevice indexes 0, 1 and 2 on A.
    SimpleNetDeviceHelper simple;
    NetDeviceContainer linkAB = simple.Install(NodeContainer(a, nodes.Get(1)));
    NetDeviceContainer linkAC = simple.Install(NodeContainer(a, nodes.Get(2)));
    NetDeviceContainer linkAD = simple.Install(NodeContainer(a, nodes.Get(3)));

    RipHelper rip;
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.SetRoutingHelper(rip);
    internet.Install(nodes);
    rip.AssignStreams(nodes, 0);

    // Addresses in the opposite order: A-D gets IPv4 interface 1 on A, A-C 2 and A-B 3.
    Ipv4AddressHelper address;
    address.SetBase("10.0.3.0", "255.255.255.0");
    address.Assign(linkAD);
    address.SetBase("10.0.2.0", "255.255.255.0");
    address.Assign(linkAC);
    address.SetBase("10.0.1.0", "255.255.255.0");
    address.Assign(linkAB);

    // The test is only meaningful if the two index orders really are reversed.
    Ptr<Ipv4> ipv4A = a->GetObject<Ipv4>();
    NS_TEST_ASSERT_MSG_EQ(ipv4A->GetInterfaceForDevice(linkAD.Get(0)),
                          1,
                          "A-D must be IPv4 interface 1 on node A");
    NS_TEST_ASSERT_MSG_EQ(ipv4A->GetInterfaceForDevice(linkAB.Get(0)),
                          3,
                          "A-B must be IPv4 interface 3 on node A");

    LeaveFreedSockets(a, false, nFreed);

    ipv4A->TraceConnectWithoutContext(
        "SendOutgoing",
        MakeCallback(&RipMultiInterfaceSendOrderTestCase::SendOutgoing, this));

    RunAndCheck(3);
}

/**
 * @ingroup internet-test
 *
 * @brief Check that RIPng sends each round of messages on the interfaces of a
 * multi-interface node in IPv6 interface index order.
 */
class RipNgMultiInterfaceSendOrderTestCase : public RipMultiInterfaceTestCase
{
  public:
    RipNgMultiInterfaceSendOrderTestCase();

  private:
    void RunOnce(uint32_t nFreed) override;

    /**
     * Record the IPv6 interface index of each RIPng message sent by node A.
     *
     * @param header IPv6 header of the packet.
     * @param packet Packet, starting with its UDP header.
     * @param interface IPv6 interface index the packet is sent on.
     */
    void SendOutgoing(const Ipv6Header& header, Ptr<const Packet> packet, uint32_t interface);
};

RipNgMultiInterfaceSendOrderTestCase::RipNgMultiInterfaceSendOrderTestCase()
    : RipMultiInterfaceTestCase(
          "RIPng sends on the interfaces of a multi-interface node in IPv6 interface order",
          521)
{
}

void
RipNgMultiInterfaceSendOrderTestCase::SendOutgoing(const Ipv6Header& header,
                                                   Ptr<const Packet> packet,
                                                   uint32_t interface)
{
    Record(header.GetNextHeader(), packet, interface);
}

void
RipNgMultiInterfaceSendOrderTestCase::RunOnce(uint32_t nFreed)
{
    NodeContainer nodes;
    nodes.Create(4);
    Ptr<Node> a = nodes.Get(0);

    // Devices before the IP stack: A-B, A-C and A-D get NetDevice indexes 0, 1 and 2 on A.
    SimpleNetDeviceHelper simple;
    NetDeviceContainer linkAB = simple.Install(NodeContainer(a, nodes.Get(1)));
    NetDeviceContainer linkAC = simple.Install(NodeContainer(a, nodes.Get(2)));
    NetDeviceContainer linkAD = simple.Install(NodeContainer(a, nodes.Get(3)));

    RipNgHelper ripNg;
    InternetStackHelper internet;
    internet.SetIpv4StackInstall(false);
    internet.SetRoutingHelper(ripNg);
    internet.Install(nodes);
    ripNg.AssignStreams(nodes, 0);

    // Addresses in the opposite order: A-D gets IPv6 interface 1 on A, A-C 2 and A-B 3.
    Ipv6AddressHelper address;
    address.SetBase(Ipv6Address("2001:3::"), Ipv6Prefix(64));
    address.Assign(linkAD);
    address.SetBase(Ipv6Address("2001:2::"), Ipv6Prefix(64));
    address.Assign(linkAC);
    address.SetBase(Ipv6Address("2001:1::"), Ipv6Prefix(64));
    address.Assign(linkAB);

    // The test is only meaningful if the two index orders really are reversed.
    Ptr<Ipv6L3Protocol> ipv6A = a->GetObject<Ipv6L3Protocol>();
    NS_TEST_ASSERT_MSG_EQ(ipv6A->GetInterfaceForDevice(linkAD.Get(0)),
                          1,
                          "A-D must be IPv6 interface 1 on node A");
    NS_TEST_ASSERT_MSG_EQ(ipv6A->GetInterfaceForDevice(linkAB.Get(0)),
                          3,
                          "A-B must be IPv6 interface 3 on node A");

    LeaveFreedSockets(a, true, nFreed);

    ipv6A->TraceConnectWithoutContext(
        "SendOutgoing",
        MakeCallback(&RipNgMultiInterfaceSendOrderTestCase::SendOutgoing, this));

    RunAndCheck(3);
}

/**
 * @ingroup internet-test
 *
 * RIP and RIPng multi-interface test suite.
 */
class RipMultiInterfaceTestSuite : public TestSuite
{
  public:
    RipMultiInterfaceTestSuite();
};

RipMultiInterfaceTestSuite::RipMultiInterfaceTestSuite()
    : TestSuite("rip-multi-interface", Type::UNIT)
{
    AddTestCase(new RipMultiInterfaceSendOrderTestCase(), TestCase::Duration::QUICK);
    AddTestCase(new RipNgMultiInterfaceSendOrderTestCase(), TestCase::Duration::QUICK);
}

static RipMultiInterfaceTestSuite
    g_ripMultiInterfaceTestSuite; ///< Static variable for test initialization
