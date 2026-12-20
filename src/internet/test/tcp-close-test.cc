/*
 * Copyright (c) 2016 Natale Patriciello <natale.patriciello@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#include "tcp-error-model.h"
#include "tcp-general-test.h"

#include "ns3/config.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/string.h"
#include "ns3/tcp-socket-factory.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("TcpCloseTestSuite");

/**
 * @brief Check if the TCP correctly close the connection after receiving
 * previously lost data
 */
class TcpCloseWithLossTestCase : public TcpGeneralTest
{
  public:
    /**
     * @brief Constructor
     * @param sackEnabled Enable or disable SACK
     */
    TcpCloseWithLossTestCase(bool sackEnabled);

  protected:
    Ptr<ErrorModel> CreateReceiverErrorModel() override;
    void ConfigureProperties() override;
    void Tx(const Ptr<const Packet> p, const TcpHeader& h, SocketWho who) override;
    void Rx(const Ptr<const Packet> p, const TcpHeader& h, SocketWho who) override;
    void FinalChecks() override;

    void NormalClose(SocketWho who) override
    {
        if (who == SENDER)
        {
            m_sendClose = true;
        }
        else
        {
            m_recvClose = true;
        }
    }

    /**
     * Called when a packet is dropped.
     * @param ipH IP header
     * @param tcpH TCP header
     * @param pkt packet
     */
    void PktDropped(const Ipv4Header& ipH, const TcpHeader& tcpH, Ptr<const Packet> pkt);

  private:
    Ptr<TcpSeqErrorModel> m_errorModel; //!< The error model
    bool m_sendClose;                   //!< true when the sender has closed
    bool m_recvClose;                   //!< true when the receiver has closed
    bool m_synReceived;                 //!< true when the receiver gets SYN
    bool m_sackEnabled;                 //!< true if sack should be enabled
};

TcpCloseWithLossTestCase::TcpCloseWithLossTestCase(bool sackEnabled)
    : TcpGeneralTest("Testing connection closing with retransmissions")
{
    m_sendClose = false;
    m_recvClose = false;
    m_synReceived = false;
    m_sackEnabled = sackEnabled;
}

void
TcpCloseWithLossTestCase::ConfigureProperties()
{
    TcpGeneralTest::ConfigureProperties();
    SetAppPktSize(1400);
    SetAppPktCount(1);
    SetAppPktInterval(MilliSeconds(0));
    SetInitialCwnd(SENDER, 4);
    SetMTU(1452);
    SetSegmentSize(SENDER, 700);
    GetSenderSocket()->SetAttribute("Timestamp", BooleanValue(false));
    GetReceiverSocket()->SetAttribute("Timestamp", BooleanValue(false));
    GetSenderSocket()->SetAttribute("Sack", BooleanValue(m_sackEnabled));
}

void
TcpCloseWithLossTestCase::FinalChecks()
{
    NS_TEST_ASSERT_MSG_EQ(m_sendClose, true, "Sender has not closed successfully the connection");
    NS_TEST_ASSERT_MSG_EQ(m_recvClose, true, "Recv has not closed successfully the connection");
}

Ptr<ErrorModel>
TcpCloseWithLossTestCase::CreateReceiverErrorModel()
{
    m_errorModel = CreateObject<TcpSeqErrorModel>();
    m_errorModel->AddSeqToKill(SequenceNumber32(1));

    m_errorModel->SetDropCallback(MakeCallback(&TcpCloseWithLossTestCase::PktDropped, this));

    return m_errorModel;
}

void
TcpCloseWithLossTestCase::PktDropped(const Ipv4Header& ipH,
                                     const TcpHeader& tcpH,
                                     Ptr<const Packet> pkt)
{
    NS_LOG_INFO("Dropped " << tcpH);
}

void
TcpCloseWithLossTestCase::Tx(const Ptr<const Packet> p, const TcpHeader& h, SocketWho who)
{
    if (who == SENDER)
    {
        NS_LOG_INFO("Sender TX: " << h << " size " << p->GetSize());
    }
    else
    {
        NS_LOG_INFO("Receiver TX: " << h << " size " << p->GetSize());
    }
}

void
TcpCloseWithLossTestCase::Rx(const Ptr<const Packet> p, const TcpHeader& h, SocketWho who)
{
    if (who == SENDER)
    {
        NS_LOG_INFO("Sender RX: " << h << " size " << p->GetSize());
    }
    else
    {
        NS_LOG_INFO("Receiver RX: " << h << " size " << p->GetSize());
    }
}

/**
 * Check if the TCP is correctly closing its state
 */
/**
 * @brief Check that data sent after ShutdownSend() is rejected, not buffered.
 *
 * The sender queues data, shuts down the sending direction while that data is
 * still in the transmission buffer, and then tries to send more. The second
 * Send() must fail with ERROR_SHUTDOWN, and the receiver must get only the
 * data queued before the shutdown, followed by the FIN.
 */
class TcpSendAfterShutdownTestCase : public TestCase
{
  public:
    TcpSendAfterShutdownTestCase()
        : TestCase("Send after ShutdownSend is rejected and not transmitted")
    {
    }

  private:
    void DoRun() override;

    /**
     * @brief Queue data, shut down the sending direction, and send again.
     * @param socket The sending socket
     */
    void SendAndShutdown(Ptr<Socket> socket);

    /**
     * @brief Accept a connection on the receiver.
     * @param socket The accepted socket
     * @param from The address of the peer
     */
    void Accepted(Ptr<Socket> socket, const Address& from);

    /**
     * @brief Read the data available on the receiver.
     * @param socket The receiving socket
     */
    void Receive(Ptr<Socket> socket);

    /**
     * @brief Note that the receiver saw the FIN.
     * @param socket The receiving socket
     */
    void PeerClosed(Ptr<Socket> socket);

    const uint32_t m_queued{20000}; //!< Bytes queued before the shutdown
    int m_sendResult{0};            //!< Return value of the Send() after the shutdown
    Socket::SocketErrno m_errno{Socket::ERROR_NOTERROR}; //!< Error of that Send()
    uint32_t m_received{0};                              //!< Bytes received
    bool m_peerClosed{false};                            //!< Whether the receiver saw the FIN
};

void
TcpSendAfterShutdownTestCase::SendAndShutdown(Ptr<Socket> socket)
{
    NS_TEST_ASSERT_MSG_EQ(socket->Send(Create<Packet>(m_queued)),
                          static_cast<int>(m_queued),
                          "Data not queued before the shutdown");
    socket->ShutdownSend();
    m_sendResult = socket->Send(Create<Packet>(1000));
    m_errno = socket->GetErrno();
}

void
TcpSendAfterShutdownTestCase::Accepted(Ptr<Socket> socket, const Address& /* from */)
{
    socket->SetRecvCallback(MakeCallback(&TcpSendAfterShutdownTestCase::Receive, this));
    socket->SetCloseCallbacks(MakeCallback(&TcpSendAfterShutdownTestCase::PeerClosed, this),
                              MakeNullCallback<void, Ptr<Socket>>());
}

void
TcpSendAfterShutdownTestCase::Receive(Ptr<Socket> socket)
{
    while (Ptr<Packet> p = socket->Recv())
    {
        if (p->GetSize() == 0)
        {
            break;
        }
        m_received += p->GetSize();
    }
}

void
TcpSendAfterShutdownTestCase::PeerClosed(Ptr<Socket> /* socket */)
{
    m_peerClosed = true;
}

void
TcpSendAfterShutdownTestCase::DoRun()
{
    NodeContainer nodes(2);
    InternetStackHelper internet;
    internet.Install(nodes);
    SimpleNetDeviceHelper simple;
    simple.SetChannelAttribute("Delay", TimeValue(MilliSeconds(10)));
    simple.SetDeviceAttribute("DataRate", StringValue("10Mbps"));
    NetDeviceContainer devices = simple.Install(nodes);
    Ipv4AddressHelper address("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);

    const uint16_t port = 5000;
    Ptr<Socket> server = Socket::CreateSocket(nodes.Get(1), TcpSocketFactory::GetTypeId());
    server->Bind(InetSocketAddress(Ipv4Address::GetAny(), port));
    server->Listen();
    server->SetAcceptCallback(MakeNullCallback<bool, Ptr<Socket>, const Address&>(),
                              MakeCallback(&TcpSendAfterShutdownTestCase::Accepted, this));

    Ptr<Socket> client = Socket::CreateSocket(nodes.Get(0), TcpSocketFactory::GetTypeId());
    client->Bind();
    client->Connect(InetSocketAddress(interfaces.GetAddress(1), port));
    Simulator::Schedule(Seconds(1), &TcpSendAfterShutdownTestCase::SendAndShutdown, this, client);

    Simulator::Stop(Seconds(10));
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_ASSERT_MSG_EQ(m_sendResult, -1, "Send() after ShutdownSend() did not fail");
    NS_TEST_ASSERT_MSG_EQ(m_errno, Socket::ERROR_SHUTDOWN, "Wrong error for Send() after shutdown");
    NS_TEST_ASSERT_MSG_EQ(m_received, m_queued, "Data sent after the shutdown was transmitted");
    NS_TEST_ASSERT_MSG_EQ(m_peerClosed, true, "The receiver did not see the FIN");
}

/**
 * @brief TCP close TestSuite
 */
class TcpTcpCloseTestSuite : public TestSuite
{
  public:
    TcpTcpCloseTestSuite()
        : TestSuite("tcp-close", Type::UNIT)
    {
        AddTestCase(new TcpCloseWithLossTestCase(true), TestCase::Duration::QUICK);
        AddTestCase(new TcpCloseWithLossTestCase(false), TestCase::Duration::QUICK);
        AddTestCase(new TcpSendAfterShutdownTestCase(), TestCase::Duration::QUICK);
    }
};

static TcpTcpCloseTestSuite g_tcpTcpCloseTestSuite; //!< Static variable for test initialization

} // namespace ns3
