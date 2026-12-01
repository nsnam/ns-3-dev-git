/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-fabric.h"

#include "ns3/abort.h"
#include "ns3/make-event.h"
#include "ns3/roce-nic.h"
#include "ns3/roce-simulator-impl.h"
#include "ns3/roce-switch.h"
#include "ns3/simulator.h"

#include <fstream>
#include <map>
#include <sstream>
#include <unordered_set>

namespace ns3
{

namespace
{

/**
 * Write port counters as a PackSim PortStats object.
 * @param os stream
 * @param s counters
 */
void
WritePortStats(std::ostream& os, const RocePortStats& s)
{
    os << "{\"txPkts\":" << s.txPkts << ",\"txBytes\":" << s.txBytes << ",\"rxPkts\":" << s.rxPkts
       << ",\"rxBytes\":" << s.rxBytes << ",\"txXon\":" << s.txXon << ",\"txXoff\":" << s.txXoff
       << ",\"txPauseDurationNs\":" << s.txPauseNs << ",\"rxXon\":" << s.rxXon
       << ",\"rxXoff\":" << s.rxXoff << ",\"rxPauseDurationNs\":" << s.rxPauseNs << "}";
}

/**
 * @param s string
 * @return s as a JSON string literal (names hold no characters to escape)
 */
std::string
Quote(const std::string& s)
{
    return "\"" + s + "\"";
}

/**
 * @param id address
 * @return its components as a JSON array
 */
std::string
IdJson(const RoceFlexId& id)
{
    std::string s = "[";
    for (uint8_t i = 0; i < id.len; i++)
    {
        s += (i ? "," : "") + std::to_string(id.v[i]);
    }
    return s + "]";
}

/// @return current time in ns
int64_t
NowNs()
{
    return Simulator::Now().GetFemtoSeconds() / 1000000;
}

} // namespace

std::vector<uint32_t>
RocePartition(const RoceConfig& cfg, uint32_t processes)
{
    NS_ABORT_MSG_IF(processes == 0, "RocePartition: no processes");
    std::map<uint32_t, uint32_t> podIndex;
    std::map<uint32_t, uint32_t> maxHost;
    std::map<uint32_t, uint32_t> maxPlane;
    auto isT0 = [](const RoceNodeConfig& n) {
        return n.kind == RoceNodeKind::SWITCH && n.role == "T0" && n.id.len == 3;
    };
    for (const auto& n : cfg.nodes)
    {
        if (n.kind == RoceNodeKind::ACCEL)
        {
            NS_ABORT_MSG_IF(n.id.len != 4,
                            "RocePartition: accelerator " << n.name << " has no [1, pod, host, gpu] id");
            podIndex[n.id.v[1]] = 0;
            maxHost[n.id.v[1]] = std::max(maxHost[n.id.v[1]], n.id.v[2]);
        }
        else if (isT0(n))
        {
            maxPlane[n.id.v[1]] = std::max(maxPlane[n.id.v[1]], n.id.v[2]);
        }
    }
    const auto pods = static_cast<uint32_t>(podIndex.size());
    uint32_t next = 0;
    for (auto& [pod, index] : podIndex)
    {
        index = next++;
    }
    NS_ABORT_MSG_IF(pods > 0 && processes > pods && processes % pods != 0,
                    "RocePartition: " << processes << " processes do not divide " << pods
                                      << " pods evenly");
    const uint32_t perPod = pods > 0 && processes > pods ? processes / pods : 1;
    // Process of slot s (0 <= s < slots) of a pod with that many slots
    auto place = [&](uint32_t pod, uint32_t pos, uint32_t slots) {
        const uint32_t p = podIndex.at(pod);
        if (processes <= pods)
        {
            return static_cast<uint32_t>(static_cast<uint64_t>(p) * processes / pods);
        }
        return p * perPod + static_cast<uint32_t>(static_cast<uint64_t>(pos) * perPod / slots);
    };
    std::vector<uint32_t> owner(cfg.nodes.size(), 0);
    uint32_t rr = 0;
    for (size_t i = 0; i < cfg.nodes.size(); i++)
    {
        const RoceNodeConfig& n = cfg.nodes[i];
        if (n.kind == RoceNodeKind::ACCEL)
        {
            owner[i] = place(n.id.v[1], n.id.v[2] - 1, maxHost.at(n.id.v[1]));
        }
        else if (isT0(n) && podIndex.count(n.id.v[1]))
        {
            owner[i] = place(n.id.v[1], n.id.v[2] - 1, maxPlane.at(n.id.v[1]));
        }
        else
        {
            owner[i] = rr++ % processes;
        }
    }
    return owner;
}

RoceFabric::RoceFabric(const RoceConfig& cfg)
    : m_cfg(cfg)
{
    Build();
}

RoceFabric::RoceFabric(const RoceConfig& cfg,
                       const std::vector<uint32_t>& owner,
                       uint32_t self,
                       RoceRemote* remote)
    : m_cfg(cfg),
      m_owner(owner),
      m_self(self),
      m_remote(remote)
{
    NS_ABORT_MSG_IF(owner.size() != cfg.nodes.size(), "RoceFabric: partition size mismatch");
    Build();
}

RoceFabric::~RoceFabric() = default;

void
RoceFabric::Build()
{
    NS_ABORT_MSG_IF(Time::GetResolution() != Time::FS,
                    "RoceFabric: call Time::SetResolution(Time::FS) first");
    const RoceConfig& cfg = m_cfg;
    m_ids.reserve(cfg.nodes.size());
    for (const auto& n : cfg.nodes)
    {
        m_ids.push_back(n.id);
    }
    m_nodes.resize(cfg.nodes.size());
    for (uint32_t i = 0; i < cfg.nodes.size(); i++)
    {
        if (!IsLocal(i))
        {
            continue;
        }
        const RoceNodeConfig& n = cfg.nodes[i];
        std::unique_ptr<RoceNode> node;
        if (n.kind == RoceNodeKind::SWITCH)
        {
            const auto it = cfg.switches.find(n.role);
            NS_ABORT_MSG_IF(it == cfg.switches.end(),
                            "RoceFabric: no switch config for role " << n.role);
            node = std::make_unique<RoceSwitch>(i, cfg.seed, n, it->second, &m_ids);
        }
        else
        {
            node = std::make_unique<RoceNic>(i, cfg.seed, n, cfg.nic);
        }
        for (const auto& p : n.ports)
        {
            node->AddPort(p.bitRate, p.delayNs);
        }
        m_nodes[i] = std::move(node);
    }
    for (uint32_t i = 0; i < cfg.nodes.size(); i++)
    {
        if (!m_nodes[i])
        {
            continue;
        }
        const auto& ports = cfg.nodes[i].ports;
        for (uint32_t j = 0; j < ports.size(); j++)
        {
            RocePort* port = m_nodes[i]->GetPorts()[j].get();
            if (IsLocal(ports[j].peerNode))
            {
                port->Connect(m_nodes[ports[j].peerNode]->GetPorts()[ports[j].peerPort].get());
            }
            else
            {
                NS_ABORT_MSG_IF(m_remote == nullptr, "RoceFabric: remote peer without a sink");
                port->ConnectRemote(ports[j].peerNode, ports[j].peerPort, m_remote);
            }
        }
    }
    for (const auto& w : cfg.workloads)
    {
        auto job = std::make_unique<RoceJob>(w, [this]() { RankDone(); });
        std::vector<RoceNic*> nics;
        for (const uint32_t node : w.rankToNode)
        {
            NS_ABORT_MSG_IF(cfg.nodes[node].kind != RoceNodeKind::ACCEL,
                            "RoceFabric: workload " << w.name << " places a rank on switch "
                                                    << cfg.nodes[node].name);
            auto* nic = IsLocal(node) ? static_cast<RoceNic*>(m_nodes[node].get()) : nullptr;
            m_ranksLocal += nic != nullptr;
            nics.push_back(nic);
        }
        m_ranksTotal += w.rankToNode.size();
        job->CreateRanks(nics);
        m_jobs.push_back(std::move(job));
    }
    AssignQpns();
}

void
RoceFabric::AssignQpns()
{
    // PackSim buildQPNMap: per workload, rank pairs in (rank, peer list)
    // order, two QPs per pair (data, then notify), QPNs counted per device
    std::vector<uint32_t> nextQpn(m_nodes.size(), 0);
    for (const auto& job : m_jobs)
    {
        const RoceWorkloadConfig& w = job->GetConfig();
        const auto n = static_cast<uint32_t>(w.rankToNode.size());
        std::vector<std::map<uint32_t, RocePeerQps>> qps(n);
        std::unordered_set<uint64_t> done;
        for (uint32_t r1 = 0; r1 < n; r1++)
        {
            for (const uint32_t r2 : job->GetPeers(r1))
            {
                const uint64_t key = (static_cast<uint64_t>(std::min(r1, r2)) << 32) | std::max(r1, r2);
                if (!done.insert(key).second)
                {
                    continue;
                }
                const bool keep1 = job->GetRanks()[r1] != nullptr;
                const bool keep2 = job->GetRanks()[r2] != nullptr;
                for (int i = 0; i < 2; i++)
                {
                    const uint32_t q1 = ++nextQpn[w.rankToNode[r1]];
                    const uint32_t q2 = ++nextQpn[w.rankToNode[r2]];
                    if (keep1)
                    {
                        RocePeerQps& a = qps[r1][r2];
                        a.peer = r2;
                        (i == 0 ? a.data : a.notify) = {q1, q2};
                    }
                    if (keep2)
                    {
                        RocePeerQps& b = qps[r2][r1];
                        b.peer = r1;
                        (i == 0 ? b.data : b.notify) = {q2, q1};
                    }
                }
            }
        }
        for (uint32_t r = 0; r < n; r++)
        {
            if (!job->GetRanks()[r])
            {
                continue;
            }
            std::vector<RocePeerQps> peers;
            peers.reserve(qps[r].size());
            for (const auto& [peer, q] : qps[r])
            {
                peers.push_back(q);
            }
            job->GetRanks()[r]->Init(std::move(peers));
        }
    }
}

void
RoceFabric::Start()
{
    for (const auto& job : m_jobs)
    {
        for (const auto& rank : job->GetRanks())
        {
            if (rank)
            {
                Simulator::ScheduleWithContext(rank->GetNic()->GetIndex(),
                                               NanoSeconds(job->GetConfig().startTimeNs),
                                               &RoceRank::Run,
                                               rank.get());
            }
            else
            {
                // Keep the setup sort ids those of a one-process run
                RoceSimulatorImpl::Get()->TakeSortId();
            }
        }
    }
}

void
RoceFabric::Run()
{
    m_stopWhenDone = true;
    Start();
    if (m_ranksDone < m_ranksTotal)
    {
        Simulator::Run();
    }
}

void
RoceFabric::RankDone()
{
    m_ranksDone++;
    m_lastDoneNs = NowNs();
    if (m_stopWhenDone && m_ranksDone == m_ranksTotal)
    {
        Simulator::Stop();
    }
}

void
RoceFabric::Deliver(uint32_t node,
                    uint32_t port,
                    uint64_t ts,
                    uint64_t sortId,
                    const RocePacket& pkt)
{
    NS_ABORT_MSG_IF(node >= m_nodes.size() || !m_nodes[node],
                    "RoceFabric: frame for node " << node << " of another process");
    RoceSimulatorImpl::Get()->ScheduleAt(
        ts,
        node,
        sortId,
        MakeEvent(&RocePort::Receive, m_nodes[node]->GetPorts()[port].get(), pkt));
}

uint64_t
RoceFabric::GetBytesDelivered() const
{
    uint64_t bytes = 0;
    for (const auto& node : m_nodes)
    {
        if (auto* nic = dynamic_cast<RoceNic*>(node.get()))
        {
            bytes += nic->GetStats().recvdPayload;
        }
    }
    return bytes;
}

std::vector<int64_t>
RoceFabric::GetRankTimes() const
{
    std::vector<int64_t> times;
    for (const auto& job : m_jobs)
    {
        for (const auto& rank : job->GetRanks())
        {
            times.push_back(rank ? rank->GetStartNs() : 0);
            times.push_back(rank ? rank->GetEndNs() : 0);
        }
    }
    return times;
}

void
RoceFabric::WriteNodeStats(std::string& switches, std::string& nics) const
{
    std::ostringstream sw;
    std::ostringstream nc;
    for (const auto& node : m_nodes)
    {
        if (const auto* s = dynamic_cast<const RoceSwitch*>(node.get()))
        {
            sw << (sw.tellp() > 0 ? ",\n" : "") << Quote(s->GetName()) << ":{\"intfStats\":{";
            const auto& ports = s->GetPorts();
            for (uint32_t p = 0; p < ports.size(); p++)
            {
                sw << (p ? "," : "") << "\"" << s->GetPortNum(p) << "\":[";
                WritePortStats(sw, ports[p]->GetStats());
                sw << "]";
            }
            sw << "},\"ingressBuffers\":[";
            const auto& bufs = s->GetBuffers();
            for (size_t b = 0; b < bufs.size(); b++)
            {
                const RoceCellStats& c = bufs[b].GetStats();
                sw << (b ? "," : "") << "{\"bufStats\":{\"watermarkCells\":" << c.watermarkCells
                   << ",\"watermarkSharedCells\":" << c.watermarkSharedCells
                   << ",\"watermarkHdrmCells\":" << c.watermarkHdrmCells
                   << ",\"admittedPkts\":" << c.admittedPkts
                   << ",\"droppedPkts\":" << c.droppedPkts << "},\"bufferIdx\":" << b << "}";
            }
            sw << "]}";
        }
        else if (auto* nic = dynamic_cast<RoceNic*>(node.get()))
        {
            const RoceNicStats& s = nic->GetStats();
            nc << (nc.tellp() > 0 ? ",\n" : "") << Quote(nic->GetName() + ".ep0")
               << ":{\"flexId\":" << IdJson(m_ids[nic->GetIndex()])
               << ",\"nicStats\":{\"perCosStats\":[{\"sentAckPkts\":" << s.sentAckPkts
               << ",\"recvdAckPkts\":" << s.recvdAckPkts << "},{\"sentDataPkts\":" << s.sentDataPkts
               << ",\"sentDataBytes\":" << s.sentDataBytes
               << ",\"recvdDataPkts\":" << s.recvdDataPkts
               << ",\"recvdDataBytes\":" << s.recvdDataBytes << "}]},\"macStats\":[";
            const auto& ports = nic->GetPorts();
            for (uint32_t p = 0; p < ports.size(); p++)
            {
                nc << (p ? "," : "") << "{\"cosStats\":[";
                WritePortStats(nc, ports[p]->GetStats());
                nc << "]}";
            }
            nc << "]}";
        }
    }
    switches = sw.str();
    nics = nc.str();
}

void
RoceFabric::WriteResults(const std::string& path,
                         const RoceRunStats& stats,
                         const std::vector<int64_t>& rankTimes,
                         const std::string& switches,
                         const std::string& nics) const
{
    std::ofstream os(path);
    NS_ABORT_MSG_IF(!os, "RoceFabric: cannot write " << path);
    os << "{\"stats\":{\"desEvents\":" << stats.events
       << ",\"totalBytesDelivered\":" << stats.delivered << ",\"endTimeNs\":" << stats.endNs
       << ",\"maxRssBytes\":" << stats.maxRssBytes << ",\"wallClockSec\":" << stats.wallSec
       << "}";
    os << ",\n\"workloads\":{";
    size_t t = 0;
    for (size_t i = 0; i < m_jobs.size(); i++)
    {
        const RoceWorkloadConfig& w = m_jobs[i]->GetConfig();
        int64_t start = 0;
        int64_t end = 0;
        for (size_t r = 0; r < w.rankToNode.size(); r++, t += 2)
        {
            start = std::max(start, rankTimes.at(t));
            end = std::max(end, rankTimes.at(t + 1));
        }
        os << (i ? ",\n" : "") << Quote(w.name) << ":{\"workloadId\":" << w.id
           << ",\"startTimeNs\":" << start << ",\"endTimeNs\":" << end
           << ",\"runTimeNs\":" << end - start << ",\"workCfg\":{\"rankToId\":{";
        for (size_t r = 0; r < w.rankToNode.size(); r++)
        {
            os << (r ? "," : "") << "\"" << r << "\":" << IdJson(m_ids[w.rankToNode[r]]);
        }
        os << "}}}";
    }
    os << "},\n\"switchStats\":{" << switches << "},\n\"nics\":{" << nics << "}}\n";
}

void
RoceFabric::WriteResults(const std::string& path, double wallSec, uint64_t maxRssBytes) const
{
    RoceRunStats stats;
    stats.events = Simulator::GetEventCount();
    stats.delivered = GetBytesDelivered();
    stats.endNs = GetEndNs();
    stats.maxRssBytes = maxRssBytes;
    stats.wallSec = wallSec;
    std::string switches;
    std::string nics;
    WriteNodeStats(switches, nics);
    WriteResults(path, stats, GetRankTimes(), switches, nics);
}

} // namespace ns3
