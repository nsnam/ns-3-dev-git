/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-port.h"

#include "ns3/abort.h"
#include "ns3/roce-simulator-impl.h"
#include "ns3/simulator.h"

#include <cmath>

namespace ns3
{

RoceNode::RoceNode(uint32_t index, uint64_t seed)
    : m_index(index)
{
    m_rng.Seed(seed, index);
}

RoceNode::~RoceNode() = default;

RocePort*
RoceNode::AddPort(uint64_t bitRate, int64_t delayNs)
{
    m_ports.push_back(
        std::make_unique<RocePort>(this, static_cast<uint32_t>(m_ports.size()), bitRate, delayNs));
    return m_ports.back().get();
}

RocePort::RocePort(RoceNode* node, uint32_t index, uint64_t bitRate, int64_t delayNs)
    : m_node(node),
      m_index(index),
      m_bitRate(bitRate),
      m_fsPerBit(1e15 / static_cast<double>(bitRate)),
      m_delay(NanoSeconds(delayNs))
{
    NS_ABORT_MSG_IF(bitRate == 0, "RocePort: zero link rate");
}

void
RocePort::Connect(RocePort* peer)
{
    m_peer = peer;
}

void
RocePort::ConnectRemote(uint32_t peerNode, uint32_t peerPort, RoceRemote* remote)
{
    m_peer = nullptr;
    m_peerNode = peerNode;
    m_peerPort = peerPort;
    m_remote = remote;
    m_sim = PeekPointer(RoceSimulatorImpl::Get());
    NS_ABORT_MSG_IF(m_sim == nullptr, "RocePort: remote peers need RoceSimulatorImpl");
}

Time
RocePort::BytesToTime(double bytes) const
{
    return FemtoSeconds(std::llround(bytes * 8.0 * m_fsPerBit));
}

uint64_t
RocePort::NowNs()
{
    return static_cast<uint64_t>(Simulator::Now().GetFemtoSeconds()) / 1000000;
}

void
RocePort::Send(const RocePacket& pkt)
{
    m_queue.Push(pkt);
    m_queueBytes += pkt.size;
    StartNext();
}

void
RocePort::StartNext()
{
    if (m_busy)
    {
        return;
    }
    RocePacket pkt;
    if (m_pfcPending)
    {
        pkt.kind = RocePacketKind::PFC;
        pkt.size = ROCE_MIN_FRAME_BYTES;
        pkt.pfcQuanta = m_pfcQuanta;
        m_pfcQuanta == 0 ? m_stats.txXon++ : m_stats.txXoff++;
        m_pfcPending = false;
    }
    else if (!m_queue.Empty() && !m_txPaused)
    {
        pkt = m_queue.Front();
        m_queue.Pop();
        m_queueBytes -= pkt.size;
    }
    else
    {
        return;
    }
    m_busy = true;
    Time t = BytesToTime(pkt.size + ROCE_PREAMBLE_BYTES);
    if (t.IsZero())
    {
        t = NanoSeconds(1);
    }
    Simulator::Schedule(t, &RocePort::TxComplete, this, pkt);
}

void
RocePort::TxComplete(RocePacket pkt)
{
    if (m_peer != nullptr)
    {
        Simulator::ScheduleWithContext(m_peer->m_node->GetIndex(),
                                       m_delay,
                                       &RocePort::Receive,
                                       m_peer,
                                       pkt);
    }
    else
    {
        // Same sort id as the local schedule would have taken
        const uint64_t sortId = m_sim->TakeSortId();
        const auto ts = static_cast<uint64_t>((Simulator::Now() + m_delay).GetTimeStep());
        m_remote->Post(m_peerNode, m_peerPort, ts, sortId, pkt);
    }
    m_busy = false;
    m_stats.txPkts++;
    m_stats.txBytes += pkt.size;
    if (pkt.kind != RocePacketKind::PFC)
    {
        m_node->Sent(this, pkt);
    }
    StartNext();
}

void
RocePort::Receive(RocePacket pkt)
{
    if (pkt.kind == RocePacketKind::PFC)
    {
        pkt.pfcQuanta == 0 ? m_stats.rxXon++ : m_stats.rxXoff++;
        UpdateTxState(pkt.pfcQuanta);
        return;
    }
    m_stats.rxPkts++;
    m_stats.rxBytes += pkt.size;
    m_node->Receive(this, pkt);
}

void
RocePort::UpdateTxState(uint16_t quanta)
{
    const bool xoff = quanta != 0;
    if (!m_txPaused && !xoff)
    {
        return;
    }
    if (m_txPaused)
    {
        m_resumeEvent.Cancel();
    }
    if (xoff)
    {
        m_txPauseStartNs = NowNs();
        m_resumeEvent = Simulator::Schedule(
            FemtoSeconds(std::llround(static_cast<double>(BITS_PER_QUANTUM) * quanta * m_fsPerBit)),
            &RocePort::ResumeTx,
            this);
    }
    else
    {
        m_stats.txPauseNs += NowNs() - m_txPauseStartNs;
    }
    m_txPaused = xoff;
    if (!xoff)
    {
        StartNext();
    }
}

void
RocePort::ResumeTx()
{
    if (!m_txPaused)
    {
        return;
    }
    UpdateTxState(0);
}

void
RocePort::SetRxPfcState(bool xoff)
{
    if (m_rxXoff == xoff)
    {
        return;
    }
    if (xoff)
    {
        m_stats.rxXoff++;
        m_rxPauseStartNs = NowNs();
    }
    else
    {
        m_stats.rxXon++;
        m_stats.rxPauseNs += NowNs() - m_rxPauseStartNs;
    }
    m_rxXoff = xoff;
    MarkPfc(xoff);
}

void
RocePort::MarkPfc(bool xoff)
{
    if (xoff)
    {
        m_pfcQuanta = XOFF_QUANTA;
        m_refreshEvent = Simulator::Schedule(
            FemtoSeconds(std::llround(static_cast<double>(BITS_PER_QUANTUM) * REFRESH_QUANTA *
                                      m_fsPerBit)),
            &RocePort::RefreshPause,
            this);
    }
    else
    {
        m_pfcQuanta = 0;
        m_refreshEvent.Cancel();
    }
    m_pfcPending = true;
    StartNext();
}

void
RocePort::RefreshPause()
{
    MarkPfc(true);
}

} // namespace ns3
