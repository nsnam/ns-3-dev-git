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
#include "ns3/node-container.h"
#include "ns3/nstime.h"
#include "ns3/olsr-helper.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/test.h"
#include "ns3/udp-header.h"
#include "ns3/udp-socket-factory.h"

#include <vector>

using namespace ns3;

/**
 * @ingroup olsr-test
 * @ingroup tests
 *
 * @brief Check that OLSR sends each packet on the interfaces of a multi-interface node in
 * IPv4 interface index order.
 *
 * Node A is connected to nodes B, C and D by three separate links:
 *
 * @verbatim
                      B
                      |
                 10.0.1.0/24
                      |
     D --- 10.0.3.0/24 --- A --- 10.0.2.0/24 --- C
   @endverbatim
 *
 * On node A, the devices are created in the order A-B, A-C, A-D, but the IPv4 addresses are
 * assigned in the opposite order, so that the NetDevice and IPv4 interface index orders are
 * reversed. Every OLSR packet that node A sends must then go out on its IPv4 interfaces 1, 2
 * and 3, in that order, whatever the heap layout. The scenario is run several times, each
 * with a different heap layout.
 *
 * See issue #1409.
 */
class OlsrMultiInterfaceSendOrderTestCase : public TestCase
{
  public:
    OlsrMultiInterfaceSendOrderTestCase();

  private:
    void DoRun() override;

    /**
     * Set up and run the scenario once, then check the order of the OLSR packets sent by
     * node A.
     *
     * @param nFreed Number of freed UDP sockets to leave on the heap of node A.
     */
    void RunOnce(uint32_t nFreed);

    /**
     * Record the IPv4 interface index of each OLSR packet sent by node A.
     *
     * @param header IPv4 header of the packet.
     * @param packet Packet, starting with its UDP header.
     * @param interface IPv4 interface index the packet is sent on.
     */
    void SendOutgoing(const Ipv4Header& header, Ptr<const Packet> packet, uint32_t interface);

    std::vector<uint32_t> m_sentOn; ///< IPv4 interface of each OLSR packet sent by A, in order
};

OlsrMultiInterfaceSendOrderTestCase::OlsrMultiInterfaceSendOrderTestCase()
    : TestCase("OLSR sends on the interfaces of a multi-interface node in IPv4 interface order")
{
}

void
OlsrMultiInterfaceSendOrderTestCase::SendOutgoing(const Ipv4Header& header,
                                                  Ptr<const Packet> packet,
                                                  uint32_t interface)
{
    if (header.GetProtocol() != iana::internetprotocolnumbers::UDP)
    {
        return;
    }
    UdpHeader udp;
    packet->PeekHeader(udp);
    if (udp.GetDestinationPort() == 698)
    {
        m_sentOn.push_back(interface);
    }
}

void
OlsrMultiInterfaceSendOrderTestCase::DoRun()
{
    // The allocator does not always place the sockets in the same order, so a single run
    // could pass by chance without the fix.
    for (uint32_t nFreed = 3; nFreed <= 15 && !IsStatusFailure(); nFreed += 3)
    {
        m_sentOn.clear();
        RunOnce(nFreed);
    }
}

void
OlsrMultiInterfaceSendOrderTestCase::RunOnce(uint32_t nFreed)
{
    NodeContainer nodes;
    nodes.Create(4);
    Ptr<Node> a = nodes.Get(0);

    // Devices before the IPv4 stack: A-B, A-C and A-D get NetDevice indexes 0, 1 and 2 on A.
    SimpleNetDeviceHelper simple;
    NetDeviceContainer linkAB = simple.Install(NodeContainer(a, nodes.Get(1)));
    NetDeviceContainer linkAC = simple.Install(NodeContainer(a, nodes.Get(2)));
    NetDeviceContainer linkAD = simple.Install(NodeContainer(a, nodes.Get(3)));

    OlsrHelper olsr;
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.SetRoutingHelper(olsr);
    internet.Install(nodes);
    olsr.AssignStreams(nodes, 0);

    // Addresses in the opposite order: A-D gets IPv4 interface 1 on A, A-C 2 and A-B 3.
    Ipv4AddressHelper address;
    address.SetBase("10.0.3.0", "255.255.255.0");
    address.Assign(linkAD);
    address.SetBase("10.0.2.0", "255.255.255.0");
    address.Assign(linkAC);
    address.SetBase("10.0.1.0", "255.255.255.0");
    address.Assign(linkAB);

    Ptr<Ipv4> ipv4A = a->GetObject<Ipv4>();
    const std::vector<uint32_t> expected{
        static_cast<uint32_t>(ipv4A->GetInterfaceForDevice(linkAD.Get(0))),
        static_cast<uint32_t>(ipv4A->GetInterfaceForDevice(linkAC.Get(0))),
        static_cast<uint32_t>(ipv4A->GetInterfaceForDevice(linkAB.Get(0)))};

    // The test is only meaningful if the two index orders really are reversed.
    NS_TEST_ASSERT_MSG_EQ(expected[0], 1, "A-D must be IPv4 interface 1 on node A");
    NS_TEST_ASSERT_MSG_EQ(expected[1], 2, "A-C must be IPv4 interface 2 on node A");
    NS_TEST_ASSERT_MSG_EQ(expected[2], 3, "A-B must be IPv4 interface 3 on node A");
    NS_TEST_ASSERT_MSG_GT(linkAD.Get(0)->GetIfIndex(),
                          linkAB.Get(0)->GetIfIndex(),
                          "A-D must have a higher NetDevice index than A-B on node A");

    // Leave freed sockets on the heap before OLSR opens its own, as earlier activity in a
    // larger simulation would. On a fresh heap, OLSR's sockets would get increasing
    // addresses in interface order, and a map keyed by socket address would pass by chance.
    // A UDP socket is only freed once it has been bound and closed.
    std::vector<Ptr<Socket>> freed;
    for (uint32_t k = 0; k < nFreed; ++k)
    {
        freed.push_back(Socket::CreateSocket(a, UdpSocketFactory::GetTypeId()));
        freed.back()->Bind();
    }
    for (auto& socket : freed)
    {
        socket->Close();
        socket = nullptr;
    }

    ipv4A->TraceConnectWithoutContext(
        "SendOutgoing",
        MakeCallback(&OlsrMultiInterfaceSendOrderTestCase::SendOutgoing, this));

    Simulator::Stop(Seconds(10));
    Simulator::Run();
    Simulator::Destroy();

    // SendPacket() sends each packet on every interface in one loop, so the sends come in
    // groups of three, one group per packet.
    NS_TEST_ASSERT_MSG_GT(m_sentOn.size(), 0, "node A sent no OLSR packet");
    NS_TEST_ASSERT_MSG_EQ(m_sentOn.size() % expected.size(),
                          0,
                          "node A did not send every OLSR packet on all three interfaces");
    for (std::size_t k = 0; k < m_sentOn.size(); ++k)
    {
        NS_TEST_ASSERT_MSG_EQ(m_sentOn[k],
                              expected[k % expected.size()],
                              "with " << nFreed << " freed sockets, OLSR packet "
                                      << k / expected.size() << " of node A: send "
                                      << k % expected.size() << " is on the wrong IPv4 interface");
    }
}

/**
 * @ingroup olsr-test
 * @ingroup tests
 *
 * OLSR multi-interface test suite.
 */
class OlsrMultiInterfaceTestSuite : public TestSuite
{
  public:
    OlsrMultiInterfaceTestSuite();
};

OlsrMultiInterfaceTestSuite::OlsrMultiInterfaceTestSuite()
    : TestSuite("routing-olsr-multi-interface", Type::UNIT)
{
    AddTestCase(new OlsrMultiInterfaceSendOrderTestCase(), TestCase::Duration::QUICK);
}

static OlsrMultiInterfaceTestSuite
    g_olsrMultiInterfaceTestSuite; ///< Static variable for test initialization
