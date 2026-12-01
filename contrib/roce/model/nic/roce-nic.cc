/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-nic.h"

#include "ns3/abort.h"
#include "ns3/roce-workload.h"
#include "ns3/simulator.h"

#include <cmath>

namespace ns3
{

RoceQp::RoceQp(RoceNic* nic,
               uint32_t index,
               uint32_t peerNode,
               uint32_t localQpn,
               uint32_t remoteQpn)
    : m_nic(nic),
      m_index(index),
      m_peer(peerNode),
      m_localQpn(localQpn),
      m_remoteQpn(remoteQpn)
{
}

void
RoceQp::PostSend(RoceMessage* msg)
{
    msg->seq = m_txSeq++;
    m_queued.push_back(msg);
    m_nic->QpReady(this);
}

void
RoceQp::PostRecv(RoceMessage* msg)
{
    msg->seq = m_rxSeq++;
    m_expected.emplace(msg->seq, msg);
}

uint32_t
RoceQp::SendBytes(uint32_t quota)
{
    NS_ABORT_MSG_IF(m_queued.empty(), "RoceQp: tried to send from an empty QP");
    bool moreToSend = quota > 0;
    uint32_t sentBytes = 0;
    while (moreToSend)
    {
        RoceMessage* msg = m_queued.front();
        const uint32_t remain = msg->sizeBytes - m_msgBytesSent;
        const uint32_t remainingQuota = quota - sentBytes;
        uint32_t sendSize;
        bool endOfMsg;
        if (remain <= remainingQuota)
        {
            sendSize = remain;
            m_sent.emplace(msg->seq, msg);
            m_queued.pop_front();
            m_msgBytesSent = 0;
            endOfMsg = true;
        }
        else
        {
            sendSize = remainingQuota;
            endOfMsg = false;
            m_msgBytesSent += sendSize;
        }
        sentBytes += sendSize;
        moreToSend = sentBytes < quota && !m_queued.empty();
        FetchDataAndSend(*msg, sendSize, endOfMsg, !moreToSend);
    }
    return sentBytes;
}

void
RoceQp::SetHeaders(RocePacket& pkt, uint32_t cos) const
{
    pkt.headerSize = static_cast<uint16_t>(ROCE_HEADER_BYTES);
    pkt.dscp = RoceDscpFromCos(cos);
    pkt.hopLimit = ROCE_DEFAULT_HOP_LIMIT;
    // PackSim gives each socket the transport's next ephemeral port
    pkt.srcPort = static_cast<uint16_t>(ROCE_FIRST_SRC_PORT + m_index);
    pkt.dstPort = ROCE_UDP_PORT;
}

void
RoceQp::FetchDataAndSend(const RoceMessage& msg,
                         uint32_t bytes,
                         bool endOfMsg,
                         bool endOfQuotaChunk)
{
    uint32_t left = bytes;
    bool first = true;
    while (left > 0 || first)
    {
        const uint32_t pktSize = std::min(left, ROCE_MAX_PAYLOAD);
        const bool isLast = left == pktSize;
        const Time readDelay = m_nic->ReserveTx(pktSize);
        RocePacket pkt;
        pkt.kind = RocePacketKind::DATA;
        pkt.srcNode = m_nic->GetIndex();
        pkt.dstNode = m_peer;
        pkt.srcQpn = m_localQpn;
        pkt.dstQpn = m_remoteQpn;
        pkt.psn = m_txPsn++;
        pkt.seq = msg.seq;
        pkt.payload = pktSize;
        pkt.size = RoceFrameBytes(pktSize);
        SetHeaders(pkt, m_nic->GetConfig().dataCos);
        pkt.opcode = RoceOpcode(first, isLast && endOfMsg);
        if (isLast && endOfMsg)
        {
            pkt.flags |= RocePacket::LAST | RocePacket::ACK_REQ;
        }
        if (isLast && endOfQuotaChunk)
        {
            pkt.flags |= RocePacket::TX_CALLBACK;
        }
        Simulator::Schedule(readDelay, &RoceNic::Transmit, m_nic, pkt);
        first = false;
        left -= pktSize;
    }
}

void
RoceQp::OnData(RocePacket pkt)
{
    const auto it = m_expected.find(pkt.seq);
    NS_ABORT_MSG_IF(it == m_expected.end(),
                    "RoceQp " << m_localQpn << " on " << m_nic->GetName() << ": SEND " << pkt.seq
                              << " has no posted RECV (RNR needs loss recovery)");
    RoceMessage* msg = it->second;
    const bool final = msg->rxBytes + pkt.payload == msg->sizeBytes;
    if (final)
    {
        pkt.flags |= RocePacket::RX_FINAL;
    }
    m_nic->WriteToMemory(pkt);
    RoceNicStats& stats = m_nic->GetStats();
    stats.recvdPayload += pkt.payload;
    stats.recvdDataPkts++;
    stats.recvdDataBytes += pkt.size;
    if (pkt.Has(RocePacket::ACK_REQ))
    {
        RocePacket ack;
        ack.kind = RocePacketKind::ACK;
        ack.srcNode = m_nic->GetIndex();
        ack.dstNode = m_peer;
        ack.srcQpn = m_localQpn;
        ack.dstQpn = m_remoteQpn;
        ack.psn = pkt.psn;
        ack.seq = pkt.seq;
        ack.payload = ROCE_CONTROL_BYTES;
        ack.size = RoceFrameBytes(ROCE_CONTROL_BYTES);
        SetHeaders(ack, m_nic->GetConfig().ackCos);
        ack.opcode = ROCE_OP_SEND_FIRST_AND_LAST;
        m_nic->SendAck(ack);
    }
    msg->rxBytes += pkt.payload;
    if (final)
    {
        m_expected.erase(it);
        m_finalPending.emplace(msg->seq, msg);
    }
}

void
RoceQp::OnWritten(const RocePacket& pkt)
{
    const auto it = m_finalPending.find(pkt.seq);
    NS_ABORT_MSG_IF(it == m_finalPending.end(), "RoceQp: final packet of an unknown RECV");
    RoceMessage* msg = it->second;
    m_finalPending.erase(it);
    if (msg->seq == m_nextRecvCqe)
    {
        m_nextRecvCqe++;
        m_nic->MessageReceived(msg);
    }
    else
    {
        m_completedRecv.emplace(msg->seq, msg);
    }
    while (!m_completedRecv.empty())
    {
        const auto c = m_completedRecv.find(m_nextRecvCqe);
        if (c == m_completedRecv.end())
        {
            break;
        }
        RoceMessage* done = c->second;
        m_completedRecv.erase(c);
        m_nextRecvCqe++;
        m_nic->MessageReceived(done);
    }
}

void
RoceQp::OnAck(const RocePacket& pkt)
{
    if (pkt.seq >= m_nextSendCqe && m_completedSend.count(pkt.seq) == 0)
    {
        const auto it = m_sent.find(pkt.seq);
        NS_ABORT_MSG_IF(it == m_sent.end(),
                        "RoceQp " << m_localQpn << " on " << m_nic->GetName()
                                  << ": ACK for unknown SEND " << pkt.seq);
        m_completedSend.emplace(pkt.seq, it->second);
        m_sent.erase(it);
        while (!m_completedSend.empty())
        {
            const auto c = m_completedSend.find(m_nextSendCqe);
            if (c == m_completedSend.end())
            {
                break;
            }
            RoceMessage* done = c->second;
            m_completedSend.erase(c);
            m_nextSendCqe++;
            m_nic->MessageAcked(done);
        }
    }
    m_nic->GetStats().recvdAckPkts++;
    m_nic->QpReady(this);
}

RoceNic::RoceNic(uint32_t index,
                 uint64_t seed,
                 const RoceNodeConfig& node,
                 const RoceNicConfig& cfg)
    : RoceNode(index, seed),
      m_node(&node),
      m_cfg(&cfg),
      m_readBytesPerNs(cfg.readGbps / 8.0),
      m_readLatencyNs(static_cast<double>(cfg.readLatencyNs))
{
    NS_ABORT_MSG_IF(!cfg.outOfOrder,
                    "RoceNic: only outofOrderPktSupport = true is supported");
    NS_ABORT_MSG_IF(cfg.txLatencyNs != 0 || cfg.rxLatencyNs != 0,
                    "RoceNic: tx/rx latency is not supported");
    NS_ABORT_MSG_IF(node.lpm.defaultRoute < 0 || !node.lpm.prefixLengths.empty(),
                    "RoceNic " << node.name << ": only a default route is supported");
    const RoceRoute& r = node.lpm.routes[node.lpm.defaultRoute];
    NS_ABORT_MSG_IF(r.ports.empty() || (r.ports.size() > 1 && r.tiebreak != RoceTiebreak::SPRAY),
                    "RoceNic " << node.name << ": the default route must spray");
    m_routePorts = r.ports;
    m_rx.resize(node.ports.size());
    const double eff = cfg.writeEff == 0 ? 0 : cfg.writeEff / 100.0;
    for (const auto& p : node.ports)
    {
        const auto bps = static_cast<uint64_t>(static_cast<double>(p.bitRate) * eff);
        m_rxFsPerBit.push_back(bps == 0 ? 0 : 1e15 / static_cast<double>(bps));
    }
}

RoceNic::~RoceNic() = default;

RoceQp*
RoceNic::GetQp(uint32_t peerNode, uint32_t localQpn, uint32_t remoteQpn)
{
    const auto it = m_qpByQpn.find(localQpn);
    if (it != m_qpByQpn.end())
    {
        return it->second;
    }
    m_qps.push_back(std::make_unique<RoceQp>(this,
                                             static_cast<uint32_t>(m_qps.size()),
                                             peerNode,
                                             localQpn,
                                             remoteQpn));
    m_qpByQpn.emplace(localQpn, m_qps.back().get());
    return m_qps.back().get();
}

Time
RoceNic::ReserveTx(uint32_t bytes)
{
    const auto nowNs = static_cast<uint64_t>(Simulator::Now().GetFemtoSeconds()) / 1000000;
    const auto time = static_cast<double>(nowNs);
    const double bwDelay = bytes / m_readBytesPerNs;
    const double prev = m_lastReadCompleteNs;
    if (time + m_readLatencyNs < m_lastReadCompleteNs)
    {
        m_lastReadCompleteNs += bwDelay;
    }
    else
    {
        m_lastReadCompleteNs = time + bwDelay + m_readLatencyNs;
    }
    if (std::floor(m_lastReadCompleteNs) == std::floor(prev))
    {
        m_lastReadCompleteNs += 1.0;
    }
    return NanoSeconds(static_cast<int64_t>(static_cast<uint64_t>(m_lastReadCompleteNs - time)));
}

void
RoceNic::QpReady(RoceQp* qp)
{
    m_active.emplace(qp->GetIndex(), qp);
    SendNext();
}

void
RoceNic::SendNext()
{
    if (m_activeTurns == MAX_TURNS)
    {
        return;
    }
    auto it = m_nextActive ? m_active.lower_bound(*m_nextActive) : m_active.begin();
    size_t withoutProgress = 0;
    while (m_activeTurns < MAX_TURNS && !m_active.empty() && withoutProgress < m_active.size())
    {
        if (it == m_active.end())
        {
            it = m_active.begin();
        }
        RoceQp* qp = it->second;
        const bool sent = qp->HasWork() && qp->SendBytes(TURN_BYTES) > 0;
        if (sent)
        {
            m_activeTurns++;
            withoutProgress = 0;
        }
        if (qp->HasWork())
        {
            if (!sent)
            {
                withoutProgress++;
            }
            ++it;
        }
        else
        {
            it = m_active.erase(it);
        }
    }
    m_nextActive = it != m_active.end() ? std::make_optional(it->first) : std::nullopt;
}

void
RoceNic::Route(const RocePacket& pkt)
{
    uint32_t port = m_routePorts[0];
    if (m_routePorts.size() > 1)
    {
        port = m_routePorts[GetRng().Uniform(static_cast<uint32_t>(m_routePorts.size()))];
    }
    RocePacket p = pkt;
    p.egressNicPort = static_cast<uint16_t>(port);
    p.dstNicPort = static_cast<uint16_t>(port);
    m_ports[port]->Send(p);
}

void
RoceNic::Transmit(RocePacket pkt)
{
    m_stats.sentDataPkts++;
    m_stats.sentDataBytes += pkt.size;
    Route(pkt);
}

void
RoceNic::SendAck(const RocePacket& pkt)
{
    m_stats.sentAckPkts++;
    Route(pkt);
}

void
RoceNic::Sent(RocePort* port, const RocePacket& pkt)
{
    if (pkt.Has(RocePacket::TX_CALLBACK))
    {
        NS_ABORT_MSG_IF(m_activeTurns == 0, "RoceNic: turn count underflow");
        m_activeTurns--;
        SendNext();
    }
}

void
RoceNic::Receive(RocePort* port, const RocePacket& pkt)
{
    RocePacket p = pkt;
    p.inPort = static_cast<uint16_t>(port->GetIndex());
    RoceQp* qp = GetQp(p.srcNode, p.dstQpn, p.srcQpn);
    if (p.kind == RocePacketKind::ACK)
    {
        qp->OnAck(p);
    }
    else
    {
        qp->OnData(p);
    }
}

void
RoceNic::WriteToMemory(const RocePacket& pkt)
{
    RxBuffer& rx = m_rx[pkt.inPort];
    rx.queue.Push(pkt);
    rx.bytes += pkt.size;
    UpdateRxPfc(pkt.inPort);
    SchedulePop(pkt.inPort);
}

void
RoceNic::SchedulePop(uint32_t port)
{
    RxBuffer& rx = m_rx[port];
    if (rx.sending || rx.queue.Empty())
    {
        return;
    }
    rx.sending = true;
    double fsPerBit = m_rxFsPerBit[port];
    if (fsPerBit == 0)
    {
        // writeEff 0: PackSim draws the efficiency from [85, 95] percent
        const double eff = 0.85 + 0.10 * (GetRng().Next() >> 11) * 0x1.0p-53;
        fsPerBit = 1e15 / static_cast<double>(static_cast<uint64_t>(
                              static_cast<double>(m_ports[port]->GetBitRate()) * eff));
    }
    const double bytes = rx.queue.Front().size;
    Simulator::Schedule(FemtoSeconds(std::llround(bytes * 8.0 * fsPerBit)),
                        &RoceNic::Pop,
                        this,
                        port);
}

void
RoceNic::Pop(uint32_t port)
{
    RxBuffer& rx = m_rx[port];
    const RocePacket pkt = rx.queue.Front();
    rx.queue.Pop();
    rx.bytes -= pkt.size;
    if (pkt.Has(RocePacket::RX_FINAL))
    {
        m_qpByQpn.at(pkt.dstQpn)->OnWritten(pkt);
    }
    rx.sending = false;
    UpdateRxPfc(port);
    SchedulePop(port);
}

void
RoceNic::UpdateRxPfc(uint32_t port)
{
    if (m_cfg->perCosXoff.empty() || m_cfg->perCosXon.empty())
    {
        return;
    }
    RxBuffer& rx = m_rx[port];
    if (!rx.xoff && rx.bytes >= m_cfg->perCosXoff[0])
    {
        rx.xoff = true;
        m_ports[port]->SetRxPfcState(true);
    }
    else if (rx.xoff && rx.bytes <= m_cfg->perCosXon[0])
    {
        rx.xoff = false;
        m_ports[port]->SetRxPfcState(false);
    }
}

void
RoceNic::MessageReceived(RoceMessage* msg)
{
    msg->rank->OnReceived(msg);
}

void
RoceNic::MessageAcked(RoceMessage* msg)
{
    msg->rank->OnAcked(msg);
}

} // namespace ns3
