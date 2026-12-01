/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-workload.h"

#include "ns3/abort.h"
#include "ns3/simulator.h"

#include <algorithm>
#include <numeric>

namespace ns3
{

RoceRank::RoceRank(RoceJob* job, uint32_t rank, RoceNic* nic)
    : m_job(job),
      m_rank(rank),
      m_numRanks(static_cast<uint32_t>(job->GetConfig().rankToNode.size())),
      m_nic(nic)
{
}

RoceRank::~RoceRank() = default;

int64_t
RoceRank::NowNs()
{
    return Simulator::Now().GetFemtoSeconds() / 1000000;
}

void
RoceRank::Init(std::vector<RocePeerQps> peers)
{
    m_peers = std::move(peers);
    m_sendNotify.resize(m_peers.size());
    m_recvNotify.resize(m_peers.size());
    m_notifyRecvCount.assign(m_peers.size(), 0);
    for (const auto& p : m_peers)
    {
        PostRecvNotify(p.peer);
    }
}

const RocePeerQps&
RoceRank::Peer(uint32_t peer) const
{
    const auto it =
        std::lower_bound(m_peers.begin(), m_peers.end(), peer, [](const RocePeerQps& p, uint32_t r) {
            return p.peer < r;
        });
    NS_ABORT_MSG_IF(it == m_peers.end() || it->peer != peer,
                    "RoceRank " << m_rank << ": no QP to rank " << peer);
    return *it;
}

std::unique_ptr<RoceMessage>
RoceRank::Post(uint32_t peer,
               const RoceQpnPair& qpn,
               uint32_t size,
               uint32_t chunk,
               bool send,
               bool notify)
{
    auto msg = std::make_unique<RoceMessage>();
    msg->sizeBytes = size;
    msg->chunk = chunk;
    msg->srcRank = send ? m_rank : peer;
    msg->dstRank = send ? peer : m_rank;
    msg->notify = notify;
    msg->rank = this;
    RoceQp* qp = m_nic->GetQp(m_job->GetConfig().rankToNode[peer], qpn.local, qpn.remote);
    if (send)
    {
        qp->PostSend(msg.get());
    }
    else
    {
        qp->PostRecv(msg.get());
    }
    return msg;
}

std::unique_ptr<RoceMessage>
RoceRank::Send(uint32_t peer, uint32_t size, uint32_t chunk)
{
    return Post(peer, Peer(peer).data, size, chunk, true, false);
}

std::unique_ptr<RoceMessage>
RoceRank::Recv(uint32_t peer, uint32_t size, uint32_t chunk)
{
    return Post(peer, Peer(peer).data, size, chunk, false, false);
}

void
RoceRank::Notify(uint32_t peer)
{
    const auto idx = static_cast<size_t>(&Peer(peer) - m_peers.data());
    m_sendNotify[idx].push_back(Post(peer, m_peers[idx].notify, ROCE_CONTROL_BYTES, 0, true, true));
}

void
RoceRank::PostRecvNotify(uint32_t peer)
{
    const auto idx = static_cast<size_t>(&Peer(peer) - m_peers.data());
    if (!m_recvNotify[idx].empty())
    {
        return;
    }
    m_recvNotify[idx].push_back(
        Post(peer, m_peers[idx].notify, ROCE_CONTROL_BYTES, 0, false, true));
}

void
RoceRank::NotifyReceived(uint32_t peer)
{
    const auto idx = static_cast<size_t>(&Peer(peer) - m_peers.data());
    NS_ABORT_MSG_IF(m_recvNotify[idx].empty(), "RoceRank: notify without a posted RECV");
    m_recvNotify[idx].pop_front();
    m_notifyRecvCount[idx]++;
    if (!m_completed)
    {
        PostRecvNotify(peer);
    }
    Progress();
}

void
RoceRank::NotifyAcked(uint32_t peer)
{
    const auto idx = static_cast<size_t>(&Peer(peer) - m_peers.data());
    m_sendNotify[idx].pop_front();
    Progress();
}

bool
RoceRank::CheckNotifyReceived(uint32_t peer)
{
    const auto idx = static_cast<size_t>(&Peer(peer) - m_peers.data());
    if (m_notifyRecvCount[idx] == 0)
    {
        return false;
    }
    m_notifyRecvCount[idx]--;
    return true;
}

bool
RoceRank::InSameNvDomain(uint32_t peer) const
{
    const auto& domains = m_job->GetConfig().rankToNvDomain;
    if (domains.empty())
    {
        return false;
    }
    return peer == m_rank || domains[m_rank] == domains[peer];
}

void
RoceRank::Progress()
{
}

void
RoceRank::Complete()
{
    if (m_completed)
    {
        return;
    }
    m_completed = true;
    m_job->RankCompleted();
}

RoceAllToAllRank::RoceAllToAllRank(RoceJob* job, uint32_t rank, RoceNic* nic)
    : RoceRank(job, rank, nic)
{
    const RoceWorkloadConfig& cfg = job->GetConfig();
    m_numChunks = cfg.numChunks;
    m_maxInFlight = cfg.maxChunksInFlight;
    NS_ABORT_MSG_IF(m_numChunks == 0 || m_maxInFlight == 0,
                    "RoceAllToAllRank: numChunks and maxChunksInFlight must be positive");
    m_messageSize =
        static_cast<uint32_t>(cfg.sizeBytes / (static_cast<uint64_t>(m_numRanks) * m_numChunks));
    m_nextChunk.assign(m_numRanks, 0);
    m_notifyRcvd.assign(m_numRanks, 0);
    m_sendsInFlight.assign(m_numRanks, 0);
    m_sendMsgs.resize(m_numRanks);
    m_recvMsgs.resize(m_numRanks);
}

bool
RoceAllToAllRank::IsPeerSkipped(uint32_t peer) const
{
    return peer == m_rank || InSameNvDomain(peer);
}

void
RoceAllToAllRank::Run()
{
    NS_ABORT_MSG_IF(m_messageSize == 0, "RoceAllToAllRank: chunks of 0 bytes are not supported");
    for (uint32_t off = 1; off < m_numRanks; off++)
    {
        const uint32_t peer = (m_rank + off) % m_numRanks;
        if (IsPeerSkipped(peer))
        {
            continue;
        }
        m_sendMsgs[peer].resize(m_numChunks);
        m_recvMsgs[peer].resize(m_numChunks);
        for (uint32_t chunk = 0; chunk < m_numChunks; chunk++)
        {
            m_recvMsgs[peer][chunk] = Recv(peer, m_messageSize, chunk);
            m_remRecvs++;
            m_remSends++;
        }
    }
    Simulator::Schedule(Seconds(0), &RoceAllToAllRank::SendNotifies, this);
}

void
RoceAllToAllRank::SendNotifies()
{
    m_startNs = NowNs();
    for (uint32_t peer = 0; peer < m_numRanks; peer++)
    {
        if (!IsPeerSkipped(peer))
        {
            Notify(peer);
        }
    }
    m_notifiesSent = true;
    Progress();
}

void
RoceAllToAllRank::Progress()
{
    std::vector<uint32_t> offsets(m_numRanks - 1);
    std::iota(offsets.begin(), offsets.end(), 1U);
    m_nic->GetRng().Shuffle(offsets.begin(), offsets.end());
    for (const uint32_t off : offsets)
    {
        const uint32_t peer = (m_rank + off) % m_numRanks;
        if (IsPeerSkipped(peer))
        {
            continue;
        }
        if (!m_notifyRcvd[peer])
        {
            m_notifyRcvd[peer] = CheckNotifyReceived(peer);
        }
        if (!m_notifyRcvd[peer])
        {
            continue;
        }
        while (m_sendsInFlight[peer] < m_maxInFlight && m_nextChunk[peer] < m_numChunks)
        {
            const uint32_t chunk = m_nextChunk[peer]++;
            m_sendMsgs[peer][chunk] = Send(peer, m_messageSize, chunk);
            m_sendsInFlight[peer]++;
        }
    }
}

void
RoceAllToAllRank::OnReceived(RoceMessage* msg)
{
    if (msg->notify)
    {
        NotifyReceived(msg->srcRank);
        return;
    }
    const uint32_t peer = msg->srcRank;
    NS_ABORT_MSG_IF(!m_recvMsgs[peer][msg->chunk], "RoceAllToAllRank: unexpected RECV");
    m_recvMsgs[peer][msg->chunk].reset();
    m_remRecvs--;
    CheckCompletionAndContinue();
}

void
RoceAllToAllRank::OnAcked(RoceMessage* msg)
{
    if (msg->notify)
    {
        NotifyAcked(msg->dstRank);
        return;
    }
    const uint32_t peer = msg->dstRank;
    NS_ABORT_MSG_IF(!m_sendMsgs[peer][msg->chunk], "RoceAllToAllRank: unexpected SEND");
    m_sendMsgs[peer][msg->chunk].reset();
    m_sendsInFlight[peer]--;
    m_remSends--;
    CheckCompletionAndContinue();
}

void
RoceAllToAllRank::CheckCompletionAndContinue()
{
    if (m_remRecvs == 0 && m_remSends == 0 && m_notifiesSent)
    {
        m_endNs = NowNs();
        Complete();
    }
    else
    {
        Progress();
    }
}

RoceRingRank::RoceRingRank(RoceJob* job, uint32_t rank, RoceNic* nic)
    : RoceRank(job, rank, nic)
{
    const RoceWorkloadConfig& cfg = job->GetConfig();
    NS_ABORT_MSG_IF(cfg.rankToNvDomain.empty() && m_numRanks < 2,
                    "RoceRingRank: a ring needs at least two ranks");
    m_left = (m_rank + m_numRanks - 1) % m_numRanks;
    m_right = (m_rank + 1) % m_numRanks;
    m_skipSend = InSameNvDomain(m_right);
    m_skipRecv = InSameNvDomain(m_left);
    m_localChunks = cfg.numChunks;
    m_maxInFlight = cfg.maxChunksInFlight;
    NS_ABORT_MSG_IF(m_localChunks == 0 || m_maxInFlight == 0,
                    "RoceRingRank: numChunks and maxChunksInFlight must be positive");
    const uint64_t div = static_cast<uint64_t>(m_localChunks) * m_numRanks;
    m_chunkSize = static_cast<uint32_t>((cfg.sizeBytes + div - 1) / div);
    m_totalChunks = (2 * m_numRanks - 2) * m_localChunks;
}

void
RoceRingRank::Run()
{
    if (m_skipSend && m_skipRecv)
    {
        m_startNs = NowNs();
        m_endNs = m_startNs;
        Complete();
        return;
    }
    if (!m_skipRecv)
    {
        const uint32_t initial = !m_job->GetConfig().rankToNvDomain.empty()
                                     ? m_totalChunks
                                     : std::min(m_totalChunks, m_maxInFlight);
        for (uint32_t chunk = 0; chunk < initial; chunk++)
        {
            m_recvMsgs.emplace(chunk, Recv(m_left, m_chunkSize, chunk));
        }
        m_postedRecvs = initial;
    }
    if (!m_skipSend)
    {
        m_queuedChunks = m_skipRecv ? m_totalChunks : m_localChunks;
        Simulator::Schedule(Seconds(0), &RoceRingRank::TrySendChunks, this, true);
    }
    else
    {
        m_startNs = NowNs();
        m_started = true;
    }
}

void
RoceRingRank::TrySendChunks(bool begin)
{
    m_started |= begin;
    if (!m_started)
    {
        return;
    }
    if (begin)
    {
        m_startNs = NowNs();
    }
    const uint32_t n = std::min(m_maxInFlight - m_inFlight, m_queuedChunks);
    for (uint32_t i = 0; i < n; i++)
    {
        const uint32_t chunk = m_sentChunks++;
        m_sendMsgs.emplace(chunk, Send(m_right, m_chunkSize, chunk));
        m_queuedChunks--;
        m_inFlight++;
    }
}

bool
RoceRingRank::Done() const
{
    const bool sendsDone =
        m_skipSend || (m_sentChunks == m_totalChunks && m_inFlight == 0 && m_sendMsgs.empty());
    const bool recvsDone = m_skipRecv || m_recvMsgs.empty();
    return sendsDone && recvsDone;
}

void
RoceRingRank::OnReceived(RoceMessage* msg)
{
    NS_ABORT_MSG_IF(m_recvMsgs.erase(msg->chunk) != 1, "RoceRingRank: unexpected RECV");
    if (!m_skipSend && m_queuedChunks + m_sentChunks < m_totalChunks)
    {
        m_queuedChunks++;
        TrySendChunks(false);
    }
    if (m_postedRecvs < m_totalChunks)
    {
        m_recvMsgs.emplace(m_postedRecvs, Recv(m_left, m_chunkSize, m_postedRecvs));
        m_postedRecvs++;
    }
    if (Done())
    {
        m_endNs = NowNs();
        Complete();
    }
}

void
RoceRingRank::OnAcked(RoceMessage* msg)
{
    NS_ABORT_MSG_IF(m_sendMsgs.erase(msg->chunk) != 1, "RoceRingRank: unexpected SEND");
    m_inFlight--;
    if (Done())
    {
        m_endNs = NowNs();
        Complete();
    }
    else
    {
        TrySendChunks(false);
    }
}

RoceJob::RoceJob(const RoceWorkloadConfig& cfg, std::function<void()> onRankDone)
    : m_cfg(&cfg),
      m_onRankDone(std::move(onRankDone))
{
}

RoceJob::~RoceJob() = default;

void
RoceJob::CreateRanks(const std::vector<RoceNic*>& nics)
{
    for (uint32_t r = 0; r < nics.size(); r++)
    {
        if (nics[r] == nullptr)
        {
            m_ranks.push_back(nullptr);
        }
        else if (m_cfg->type == RoceWorkloadType::ALL_TO_ALL)
        {
            m_ranks.push_back(std::make_unique<RoceAllToAllRank>(this, r, nics[r]));
        }
        else
        {
            m_ranks.push_back(std::make_unique<RoceRingRank>(this, r, nics[r]));
        }
    }
}

std::vector<uint32_t>
RoceJob::GetPeers(uint32_t rank) const
{
    const auto n = static_cast<uint32_t>(m_cfg->rankToNode.size());
    std::vector<uint32_t> peers;
    if (m_cfg->type == RoceWorkloadType::ALL_TO_ALL)
    {
        for (uint32_t p = 0; p < n; p++)
        {
            if (p != rank)
            {
                peers.push_back(p);
            }
        }
    }
    else if (n > 1)
    {
        peers.push_back((rank + n - 1) % n);
        peers.push_back((rank + 1) % n);
        std::sort(peers.begin(), peers.end());
        peers.erase(std::unique(peers.begin(), peers.end()), peers.end());
    }
    return peers;
}

void
RoceJob::RankCompleted()
{
    m_onRankDone();
}

int64_t
RoceJob::GetStartNs() const
{
    int64_t start = 0;
    for (const auto& r : m_ranks)
    {
        if (r)
        {
            start = std::max(start, r->GetStartNs());
        }
    }
    return start;
}

int64_t
RoceJob::GetEndNs() const
{
    int64_t end = 0;
    for (const auto& r : m_ranks)
    {
        if (r)
        {
            end = std::max(end, r->GetEndNs());
        }
    }
    return end;
}

} // namespace ns3
