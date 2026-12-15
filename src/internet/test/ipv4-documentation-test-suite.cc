/*
 * Copyright (c) 2026 Ankur Kumar Pal
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Ankur Kumar Pal <ankurpal7389@gmail.com>
 */

#include "ns3/boolean.h"
#include "ns3/iana-internet-protocol-numbers.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-l3-protocol.h"
#include "ns3/ipv4-raw-socket-factory.h"
#include "ns3/ipv4-route.h"
#include "ns3/ipv4-static-routing-helper.h"
#include "ns3/ipv4-static-routing.h"
#include "ns3/node-container.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/test.h"
#include "ns3/udp-header.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/uinteger.h"

#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ns3;

namespace tests
{

constexpr uint32_t UNFRAGMENTED_PAYLOAD_SIZE{32}; ///< Unfragmented packet payload size in bytes.
constexpr uint32_t FRAGMENTED_PAYLOAD_SIZE{256};  ///< Fragmented packet payload size in bytes.

/**
 * @ingroup internet-test
 * @ingroup tests
 * @brief Verify documentation filtering through the public IPv4 and socket APIs.
 */
class Ipv4DocumentationTest : public TestCase
{
  public:
    /** Paths exercised by the test. */
    enum class Path
    {
        UDP,        //!< UDP output and local delivery.
        RAW,        //!< Raw socket output without an IPv4 header.
        RAW_HEADER, //!< Raw socket output with an IPv4 header.
        UNICAST,    //!< Unicast forwarding.
        MULTICAST,  //!< Multicast forwarding to two interfaces.
        LOOPBACK,   //!< Local output through the loopback device.
        NO_ROUTE    //!< Reception without a route to the destination.
    };

    /**
     * Construct a documentation address policy test.
     *
     * @param name Test description.
     * @param path Packet path to exercise.
     * @param source Packet source address.
     * @param destination Packet destination address.
     * @param isBlocked Whether reception must be blocked.
     * @param isFragmented Whether to fragment the outgoing datagram.
     * @param ttl Initial packet TTL.
     */
    Ipv4DocumentationTest(const std::string& name,
                          Path path,
                          Ipv4Address source,
                          Ipv4Address destination,
                          bool isBlocked,
                          bool isFragmented = false,
                          uint8_t ttl = 64);

  private:
    /**
     * Count and check locally generated IPv4 transmissions.
     *
     * @param packet Packet including its IPv4 header.
     */
    void CheckSourceTx(Ptr<const Packet> packet, Ptr<Ipv4>, uint32_t);

    /**
     * Count transmissions from the receiving host or router, including ICMP errors.
     */
    void CountReceiverTx(Ptr<const Packet>, Ptr<Ipv4>, uint32_t);

    /**
     * Check a documentation drop before routing, TTL changes, and reassembly.
     *
     * @param header Dropped IPv4 header.
     * @param packet Dropped payload.
     * @param reason Drop reason.
     * @param interface Incoming interface.
     */
    void Drop(const Ipv4Header& header,
              Ptr<const Packet> packet,
              Ipv4L3Protocol::DropReason reason,
              Ptr<Ipv4>,
              uint32_t interface);

    /**
     * Count forwarding or local delivery callbacks.
     */
    void CountDeliveryOrForwarding(const Ipv4Header&, Ptr<const Packet>, uint32_t);

    /**
     * Check that accepted packets reach the UDP socket.
     *
     * @param socket Receiving UDP socket.
     */
    void ReceiveUdp(Ptr<Socket> socket);

    /**
     * Check that accepted packets also reach raw sockets.
     *
     * @param socket Receiving raw socket.
     */
    void ReceiveRaw(Ptr<Socket> socket);

    void DoRun() override;
    void DoTeardown() override;

    Path m_path;                             //!< Packet path under test.
    Ipv4Address m_source;                    //!< Packet source.
    Ipv4Address m_destination;               //!< Packet destination.
    bool m_isBlocked;                        //!< Expected documentation filtering result.
    bool m_isFragmented;                     //!< Whether to fragment the original datagram.
    uint8_t m_ttl;                           //!< Initial TTL.
    uint32_t m_inputInterface{0};            //!< Expected receiving interface.
    uint32_t m_sourceTxCount{0};             //!< Number of locally generated transmissions.
    uint32_t m_receiverTxCount{0};           //!< Number of transmissions from the receiving node.
    uint32_t m_dropCount{0};                 //!< Number of drops at the receiving node.
    uint32_t m_deliveryOrForwardingCount{0}; ///< Number of local delivery or forwarding events.
    uint32_t m_udpReceiveCount{0};           //!< Datagrams delivered to the receiving UDP socket.
    uint32_t m_rawReceiveCount{0};           //!< Datagrams delivered to the receiving raw socket.
};

Ipv4DocumentationTest::Ipv4DocumentationTest(const std::string& name,
                                             Path path,
                                             Ipv4Address source,
                                             Ipv4Address destination,
                                             bool isBlocked,
                                             bool isFragmented,
                                             uint8_t ttl)
    : TestCase(name),
      m_path(path),
      m_source(source),
      m_destination(destination),
      m_isBlocked(isBlocked),
      m_isFragmented(isFragmented),
      m_ttl(ttl)
{
}

void
Ipv4DocumentationTest::CheckSourceTx(Ptr<const Packet> packet, Ptr<Ipv4>, uint32_t)
{
    ++m_sourceTxCount;
    Ipv4Header header;
    packet->PeekHeader(header);
    NS_TEST_EXPECT_MSG_EQ(header.GetSource(), m_source, "Unexpected outgoing source");
    NS_TEST_EXPECT_MSG_EQ(header.GetDestination(),
                          m_destination,
                          "Unexpected outgoing destination");
}

void
Ipv4DocumentationTest::CountReceiverTx(Ptr<const Packet>, Ptr<Ipv4>, uint32_t)
{
    ++m_receiverTxCount;
}

void
Ipv4DocumentationTest::Drop(const Ipv4Header& header,
                            Ptr<const Packet> packet,
                            Ipv4L3Protocol::DropReason reason,
                            Ptr<Ipv4>,
                            uint32_t interface)
{
    ++m_dropCount;
    NS_TEST_EXPECT_MSG_EQ(m_isBlocked, true, "Ordinary traffic must not be dropped");
    NS_TEST_EXPECT_MSG_EQ(reason, Ipv4L3Protocol::DROP_ROUTE_ERROR, "Unexpected drop reason");
    NS_TEST_EXPECT_MSG_EQ(interface, m_inputInterface, "Drop must identify the incoming interface");
    NS_TEST_EXPECT_MSG_EQ(header.GetSource(), m_source, "Drop changed the source");
    NS_TEST_EXPECT_MSG_EQ(header.GetDestination(), m_destination, "Drop changed the destination");
    NS_TEST_EXPECT_MSG_EQ(header.GetTtl(), m_ttl, "Filtering must precede TTL processing");
    NS_TEST_EXPECT_MSG_EQ(packet->GetSize(),
                          header.GetPayloadSize(),
                          "Drop trace must contain the payload without the IPv4 header");
}

void
Ipv4DocumentationTest::CountDeliveryOrForwarding(const Ipv4Header&, Ptr<const Packet>, uint32_t)
{
    ++m_deliveryOrForwardingCount;
}

void
Ipv4DocumentationTest::ReceiveUdp(Ptr<Socket> socket)
{
    while (auto packet = socket->Recv())
    {
        ++m_udpReceiveCount;
        NS_TEST_EXPECT_MSG_EQ(packet->GetSize(),
                              m_isFragmented ? FRAGMENTED_PAYLOAD_SIZE : UNFRAGMENTED_PAYLOAD_SIZE,
                              "Unexpected UDP payload size");
    }
}

void
Ipv4DocumentationTest::ReceiveRaw(Ptr<Socket> socket)
{
    while (auto packet = socket->Recv())
    {
        ++m_rawReceiveCount;
        Ipv4Header header;
        packet->RemoveHeader(header);
        NS_TEST_EXPECT_MSG_EQ(header.GetSource(), m_source, "Unexpected raw socket source");
        NS_TEST_EXPECT_MSG_EQ(header.GetDestination(),
                              m_destination,
                              "Unexpected raw socket destination");
    }
}

void
Ipv4DocumentationTest::DoRun()
{
    NodeContainer nodes;
    nodes.Create(4);
    SimpleNetDeviceHelper devices;
    devices.SetNetDevicePointToPointMode(true);
    const auto ingress = devices.Install(NodeContainer(nodes.Get(0), nodes.Get(1)));
    const auto egress = devices.Install(NodeContainer(nodes.Get(1), nodes.Get(2)));
    const auto secondEgress = devices.Install(NodeContainer(nodes.Get(1), nodes.Get(3)));
    InternetStackHelper internet;
    internet.SetIpv6StackInstall(false);
    internet.Install(nodes);

    // Use /32 to avoid connected subnet routes in NO_ROUTE cases; Ipv4AddressHelper rejects /32.
    auto addInterface = [](Ptr<Node> node, Ptr<NetDevice> device, Ipv4Address address) {
        auto ipv4 = node->GetObject<Ipv4>();
        const auto interface = ipv4->AddInterface(device);
        ipv4->AddAddress(interface, Ipv4InterfaceAddress(address, Ipv4Mask("/32")));
        ipv4->SetUp(interface);
        return interface;
    };

    const bool isForwarding =
        m_path == Path::UNICAST || m_path == Path::MULTICAST || m_path == Path::NO_ROUTE;
    const auto sourceInterface = addInterface(nodes.Get(0), ingress.Get(0), m_source);
    m_inputInterface = addInterface(nodes.Get(1),
                                    ingress.Get(1),
                                    isForwarding ? Ipv4Address("10.0.0.2") : m_destination);
    const auto output = addInterface(nodes.Get(1), egress.Get(0), "10.0.1.1");
    const auto secondOutput = addInterface(nodes.Get(1), secondEgress.Get(0), "10.0.2.1");
    addInterface(nodes.Get(2),
                 egress.Get(1),
                 m_path == Path::UNICAST ? m_destination : Ipv4Address("10.0.1.2"));
    addInterface(nodes.Get(3), secondEgress.Get(1), "10.0.2.2");

    auto sourceIpv4 = nodes.Get(0)->GetObject<Ipv4L3Protocol>();
    auto filterIpv4 = nodes.Get(1)->GetObject<Ipv4L3Protocol>();
    Ipv4StaticRoutingHelper routing;
    auto sourceRouting = routing.GetStaticRouting(sourceIpv4);
    auto filterRouting = routing.GetStaticRouting(filterIpv4);
    sourceRouting->SetDefaultRoute(Ipv4Address::GetAny(), sourceInterface);
    filterRouting->AddHostRouteTo(m_source, m_inputInterface);
    if (m_path == Path::UNICAST)
    {
        filterRouting->SetDefaultRoute(Ipv4Address::GetAny(), output);
    }
    if (m_path == Path::MULTICAST)
    {
        sourceRouting->SetDefaultMulticastRoute(sourceInterface);
        filterRouting->AddMulticastRoute(m_source,
                                         m_destination,
                                         m_inputInterface,
                                         {output, secondOutput});
    }

    filterIpv4->TraceConnectWithoutContext(
        "Tx",
        MakeCallback(&Ipv4DocumentationTest::CountReceiverTx, this));
    filterIpv4->TraceConnectWithoutContext("Drop",
                                           MakeCallback(&Ipv4DocumentationTest::Drop, this));
    std::string trace = "LocalDeliver";
    if (m_path == Path::UNICAST)
    {
        trace = "UnicastForward";
    }
    else if (m_path == Path::MULTICAST)
    {
        trace = "MulticastForward";
    }
    filterIpv4->TraceConnectWithoutContext(
        trace,
        MakeCallback(&Ipv4DocumentationTest::CountDeliveryOrForwarding, this));

    std::vector<Ptr<Socket>> receivers;
    receivers.reserve(nodes.GetN() - 1);
    for (uint32_t i = 1; i < nodes.GetN(); ++i)
    {
        auto socket = Socket::CreateSocket(nodes.Get(i), UdpSocketFactory::GetTypeId());
        NS_TEST_ASSERT_MSG_EQ(socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), 9)),
                              0,
                              "Cannot bind receiving UDP socket");
        if (i == 1)
        {
            socket->SetRecvCallback(MakeCallback(&Ipv4DocumentationTest::ReceiveUdp, this));
        }
        receivers.emplace_back(socket);
    }
    auto rawReceiver = Socket::CreateSocket(nodes.Get(1), Ipv4RawSocketFactory::GetTypeId());
    rawReceiver->SetAttribute("Protocol", UintegerValue(iana::internetprotocolnumbers::UDP));
    NS_TEST_ASSERT_MSG_EQ(rawReceiver->Bind(InetSocketAddress(Ipv4Address::GetAny(), 0)),
                          0,
                          "Cannot bind receiving raw socket");
    rawReceiver->SetRecvCallback(MakeCallback(&Ipv4DocumentationTest::ReceiveRaw, this));

    auto packet =
        Create<Packet>(m_isFragmented ? FRAGMENTED_PAYLOAD_SIZE : UNFRAGMENTED_PAYLOAD_SIZE);
    if (m_path == Path::LOOPBACK)
    {
        sourceIpv4 = filterIpv4;
        m_inputInterface = 0;
    }
    sourceIpv4->TraceConnectWithoutContext(
        "Tx",
        MakeCallback(&Ipv4DocumentationTest::CheckSourceTx, this));
    if (m_isFragmented)
    {
        ingress.Get(0)->SetMtu(128);
    }
    const bool isRaw = m_path == Path::RAW || m_path == Path::RAW_HEADER;
    if (isRaw || m_path == Path::LOOPBACK)
    {
        UdpHeader udp;
        udp.SetSourcePort(9);
        udp.SetDestinationPort(9);
        packet->AddHeader(udp);
    }
    if (m_path == Path::LOOPBACK)
    {
        auto route = Create<Ipv4Route>();
        route->SetSource(m_source);
        route->SetDestination(m_destination);
        route->SetGateway(Ipv4Address::GetAny());
        route->SetOutputDevice(filterIpv4->GetNetDevice(0));
        filterIpv4->Send(packet,
                         m_source,
                         m_destination,
                         iana::internetprotocolnumbers::UDP,
                         route);
    }
    else
    {
        auto sender = Socket::CreateSocket(nodes.Get(0),
                                           isRaw ? Ipv4RawSocketFactory::GetTypeId()
                                                 : UdpSocketFactory::GetTypeId());
        if (isRaw)
        {
            sender->SetAttribute("Protocol", UintegerValue(iana::internetprotocolnumbers::UDP));
        }
        NS_TEST_ASSERT_MSG_EQ(sender->Bind(InetSocketAddress(m_source, 0)),
                              0,
                              "Cannot bind the source, including documentation addresses");
        sender->SetIpTtl(m_ttl);
        if (m_path == Path::RAW_HEADER)
        {
            sender->SetAttribute("IpHeaderInclude", BooleanValue(true));
            Ipv4Header header;
            header.SetSource(m_source);
            header.SetDestination(m_destination);
            header.SetProtocol(iana::internetprotocolnumbers::UDP);
            header.SetPayloadSize(packet->GetSize());
            header.SetTtl(m_ttl);
            packet->AddHeader(header);
        }
        const auto size = static_cast<int>(packet->GetSize());
        NS_TEST_EXPECT_MSG_EQ(sender->SendTo(packet, 0, InetSocketAddress(m_destination, 9)),
                              size,
                              "Locally generated traffic must be accepted for transmission");
    }

    Simulator::Stop(Seconds(1));
    Simulator::Run();
    const uint32_t fragments = m_isFragmented ? 3 : 1;
    const uint32_t forwards = m_path == Path::MULTICAST ? 2 : 1;
    const bool isLocalDelivery = !isForwarding || m_path == Path::MULTICAST;
    uint32_t expectedTransmissions = 0;
    uint32_t expectedDeliveryOrForwardingCount = 0;
    if (!m_isBlocked)
    {
        expectedTransmissions = isForwarding ? forwards : 0;
        expectedDeliveryOrForwardingCount = isForwarding ? forwards : 1;
    }
    if (m_path == Path::LOOPBACK)
    {
        expectedTransmissions = 1;
    }
    NS_TEST_EXPECT_MSG_EQ(m_sourceTxCount,
                          fragments,
                          "All locally generated fragments must be sent");
    NS_TEST_EXPECT_MSG_EQ(m_dropCount,
                          m_isBlocked ? fragments : 0,
                          "Each received documentation packet must be dropped once");
    NS_TEST_EXPECT_MSG_EQ(m_receiverTxCount,
                          expectedTransmissions,
                          "Unexpected forwarding or ICMP error transmission");
    NS_TEST_EXPECT_MSG_EQ(m_deliveryOrForwardingCount,
                          expectedDeliveryOrForwardingCount,
                          "Unexpected local delivery or forwarding trace");
    NS_TEST_EXPECT_MSG_EQ(m_udpReceiveCount,
                          !m_isBlocked && isLocalDelivery ? 1 : 0,
                          "Documentation packets must not reach UDP");
    NS_TEST_EXPECT_MSG_EQ(m_rawReceiveCount,
                          !m_isBlocked && isLocalDelivery ? 1 : 0,
                          "Documentation packets must not reach raw sockets");
}

void
Ipv4DocumentationTest::DoTeardown()
{
    Simulator::Destroy();
}

/**
 * @ingroup internet-test
 * @ingroup tests
 * @brief Documentation prefix policy regression tests.
 */
class Ipv4DocumentationTestSuite : public TestSuite
{
  public:
    Ipv4DocumentationTestSuite();
};

Ipv4DocumentationTestSuite::Ipv4DocumentationTestSuite()
    : TestSuite("ipv4-documentation", Type::UNIT)
{
    using Path = Ipv4DocumentationTest::Path;
    const Ipv4Address ordinarySource("10.0.0.1");
    for (const auto& [path, pathName] : {
             std::pair{Path::UDP, "UDP local delivery"},
             std::pair{Path::RAW, "raw socket local delivery"},
             std::pair{Path::RAW_HEADER, "raw socket with IPv4 header"},
             std::pair{Path::UNICAST, "unicast forwarding"},
             std::pair{Path::LOOPBACK, "loopback delivery"},
         })
    {
        const Ipv4Address ordinaryDestination(path == Path::UNICAST ? "10.0.1.2" : "10.0.0.2");
        AddTestCase(new Ipv4DocumentationTest(std::string(pathName) + " with ordinary addresses",
                                              path,
                                              ordinarySource,
                                              ordinaryDestination,
                                              false),
                    TestCase::Duration::QUICK);
        for (const auto documentation : {
                 "192.0.2.1",
                 "198.51.100.1",
                 "203.0.113.1",
             })
        {
            const Ipv4Address documentationSource(documentation);
            const Ipv4Address documentationDestination(documentationSource.Get() + 1);
            for (const auto& [source, destination] : {
                     std::pair{documentationSource, ordinaryDestination},
                     std::pair{ordinarySource, documentationDestination},
                     std::pair{documentationSource, documentationDestination},
                 })
            {
                std::ostringstream name;
                name << pathName << ": " << source << " -> " << destination;
                AddTestCase(new Ipv4DocumentationTest(name.str(), path, source, destination, true),
                            TestCase::Duration::QUICK);
            }
        }
    }
    AddTestCase(new Ipv4DocumentationTest("ordinary multicast forwarding",
                                          Path::MULTICAST,
                                          "10.0.0.1",
                                          "239.1.2.3",
                                          false),
                TestCase::Duration::QUICK);
    AddTestCase(new Ipv4DocumentationTest("ordinary fragmented local delivery",
                                          Path::UDP,
                                          "10.0.0.1",
                                          "10.0.0.2",
                                          false,
                                          true),
                TestCase::Duration::QUICK);
    for (const auto documentation : {
             "192.0.2.1",
             "198.51.100.1",
             "203.0.113.1",
         })
    {
        AddTestCase(new Ipv4DocumentationTest(std::string("multicast source ") + documentation,
                                              Path::MULTICAST,
                                              documentation,
                                              "239.1.2.3",
                                              true),
                    TestCase::Duration::QUICK);
        const Ipv4Address documentationSource(documentation);
        const Ipv4Address documentationDestination(documentationSource.Get() + 1);
        for (const auto& [path, pathName] : {
                 std::pair{Path::UNICAST, "filter before TTL expiry"},
                 std::pair{Path::NO_ROUTE, "filter before route lookup failure"},
             })
        {
            for (const auto& [source, destination] : {
                     std::pair{documentationSource, Ipv4Address("10.0.1.2")},
                     std::pair{ordinarySource, documentationDestination},
                     std::pair{documentationSource, documentationDestination},
                 })
            {
                std::ostringstream name;
                name << pathName << ": " << source << " -> " << destination;
                AddTestCase(new Ipv4DocumentationTest(name.str(),
                                                      path,
                                                      source,
                                                      destination,
                                                      true,
                                                      false,
                                                      path == Path::UNICAST ? 1 : 64),
                            TestCase::Duration::QUICK);
            }
        }
        AddTestCase(new Ipv4DocumentationTest(std::string("fragmented source ") + documentation,
                                              Path::UDP,
                                              documentation,
                                              "10.0.0.2",
                                              true,
                                              true),
                    TestCase::Duration::QUICK);
    }
}

static Ipv4DocumentationTestSuite g_ipv4DocumentationTestSuite; //!< Register the test suite.

} // namespace tests
