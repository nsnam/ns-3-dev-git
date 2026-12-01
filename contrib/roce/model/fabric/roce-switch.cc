/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-switch.h"

#include "ns3/abort.h"
#include "ns3/simulator.h"

#include <algorithm>
#include <cmath>

namespace ns3
{

void
RoceCellStats::Add(uint32_t q, uint32_t p, uint32_t s, uint32_t h)
{
    const uint32_t total = q + p + s + h;
    bufPkts++;
    admittedPkts++;
    availCells -= total;
    usedCells += total;
    watermarkCells = std::max(watermarkCells, usedCells);
    availQueueRsvdCells -= q;
    usedQueueRsvdCells += q;
    availPortRsvdCells -= p;
    usedPortRsvdCells += p;
    availSharedCells -= s;
    usedSharedCells += s;
    watermarkSharedCells = std::max(watermarkSharedCells, usedSharedCells);
    availHdrmCells -= h;
    usedHdrmCells += h;
    watermarkHdrmCells = std::max(watermarkHdrmCells, usedHdrmCells);
}

void
RoceCellStats::Remove(uint32_t q, uint32_t p, uint32_t s, uint32_t h)
{
    const uint32_t total = q + p + s + h;
    bufPkts--;
    availCells += total;
    usedCells -= total;
    availQueueRsvdCells += q;
    usedQueueRsvdCells -= q;
    availPortRsvdCells += p;
    usedPortRsvdCells -= p;
    availSharedCells += s;
    usedSharedCells -= s;
    availHdrmCells += h;
    usedHdrmCells -= h;
}

RoceSwitchBuffer::RoceSwitchBuffer(const RoceBufferConfig& cfg)
    : m_cellSize(cfg.cellSizeBytes)
{
    NS_ABORT_MSG_IF(m_cellSize == 0, "RoceSwitchBuffer: cell size 0");
    uint64_t carved = cfg.headroomPoolCells;
    uint32_t maxPort = 0;
    for (const auto& [portNum, portCfg] : cfg.ports)
    {
        maxPort = std::max(maxPort, portNum);
    }
    m_slot.assign(cfg.ports.empty() ? 0 : maxPort + 1, -1);
    for (const auto& [portNum, portCfg] : cfg.ports)
    {
        NS_ABORT_MSG_IF(portCfg.pgs.size() != 1,
                        "RoceSwitchBuffer: port " << portNum << " needs exactly one PG");
        const RocePgConfig& pgCfg = portCfg.pgs[0];
        Pg pg;
        pg.port.availPortRsvdCells = portCfg.portRsvdCells;
        pg.port.availSharedCells = portCfg.portMaxSharedCells;
        pg.stats.availQueueRsvdCells = pgCfg.rsvdCells;
        pg.stats.availSharedCells = pgCfg.maxSharedCells;
        pg.stats.availHdrmCells = pgCfg.maxHdrmCells;
        pg.alpha = pgCfg.alpha;
        pg.xonHyst = pgCfg.xonHystCells;
        pg.canUsePortRsvd = pgCfg.canUsePortRsvd;
        pg.dynamicSharing = pgCfg.dynamicSharing;
        pg.lossless = pgCfg.lossless;
        pg.pfc = pgCfg.pfc;
        carved += portCfg.portRsvdCells;
        carved += pgCfg.rsvdCells;
        m_slot[portNum] = static_cast<int32_t>(m_pgs.size());
        m_pgs.push_back(pg);
    }
    NS_ABORT_MSG_IF(carved > cfg.totalCells,
                    "RoceSwitchBuffer: headroom and reserves exceed totalCells");
    m_stats.availCells = cfg.totalCells;
    m_stats.availHdrmCells = cfg.headroomPoolCells;
    m_stats.availSharedCells = static_cast<uint32_t>(cfg.totalCells - carved);
}

uint32_t
RoceSwitchBuffer::AvailShared(const Pg& pg) const
{
    uint32_t avail = m_stats.availSharedCells;
    if (pg.dynamicSharing)
    {
        const auto limit = static_cast<uint32_t>(std::floor(pg.alpha * avail));
        avail = limit >= pg.stats.usedSharedCells ? limit - pg.stats.usedSharedCells : 0;
    }
    avail = std::min(avail, pg.stats.availSharedCells);
    return std::min(avail, pg.port.availSharedCells);
}

bool
RoceSwitchBuffer::Admit(uint32_t portNum, uint32_t bytes, PfcChange& change)
{
    change = PfcChange::NONE;
    Pg& pg = m_pgs[m_slot[portNum]];
    uint32_t left = Cells(bytes);
    const uint32_t q = std::min(left, pg.stats.availQueueRsvdCells);
    left -= q;
    uint32_t p = 0;
    if (left > 0 && pg.canUsePortRsvd)
    {
        p = std::min(left, pg.port.availPortRsvdCells);
        left -= p;
    }
    uint32_t s = 0;
    if (left > 0)
    {
        s = std::min(left, AvailShared(pg));
        left -= s;
    }
    uint32_t h = 0;
    if (left > 0 && pg.lossless)
    {
        h = std::min({left,
                      pg.stats.availHdrmCells,
                      pg.port.availHdrmCells,
                      m_stats.availHdrmCells});
        left -= h;
    }
    if (left > 0)
    {
        pg.stats.droppedPkts++;
        pg.port.droppedPkts++;
        m_stats.droppedPkts++;
        return false;
    }
    pg.stats.Add(q, p, s, h);
    pg.port.Add(q, p, s, h);
    m_stats.Add(q, p, s, h);
    if (pg.pfc)
    {
        change = UpdatePfc(pg);
    }
    return true;
}

RoceSwitchBuffer::PfcChange
RoceSwitchBuffer::Release(uint32_t portNum, uint32_t bytes)
{
    Pg& pg = m_pgs[m_slot[portNum]];
    uint32_t left = Cells(bytes);
    NS_ABORT_MSG_IF(left > pg.stats.usedCells,
                    "RoceSwitchBuffer: releasing more cells than port " << portNum << " holds");
    const uint32_t h = std::min(left, pg.stats.usedHdrmCells);
    left -= h;
    const uint32_t s = std::min(left, pg.stats.usedSharedCells);
    left -= s;
    const uint32_t p = std::min(left, pg.stats.usedPortRsvdCells);
    left -= p;
    const uint32_t q = std::min(left, pg.stats.usedQueueRsvdCells);
    left -= q;
    NS_ABORT_MSG_IF(left != 0, "RoceSwitchBuffer: cell classes do not add up on port " << portNum);
    pg.stats.Remove(q, p, s, h);
    pg.port.Remove(q, p, s, h);
    m_stats.Remove(q, p, s, h);
    return pg.pfc ? UpdatePfc(pg) : PfcChange::NONE;
}

RoceSwitchBuffer::PfcChange
RoceSwitchBuffer::UpdatePfc(Pg& pg)
{
    if (!pg.xoff)
    {
        if (pg.stats.usedHdrmCells > 0)
        {
            pg.xoff = true;
            return PfcChange::XOFF;
        }
        return PfcChange::NONE;
    }
    if (pg.stats.usedHdrmCells > 0)
    {
        return PfcChange::NONE;
    }
    uint32_t avail = m_stats.availSharedCells;
    if (pg.dynamicSharing)
    {
        const auto limit = static_cast<uint32_t>(std::floor(pg.alpha * avail));
        avail = limit >= pg.stats.usedSharedCells ? limit - pg.stats.usedSharedCells : 0;
    }
    if (avail >= pg.xonHyst && avail > 0)
    {
        pg.xoff = false;
        return PfcChange::XON;
    }
    return PfcChange::NONE;
}

RoceSwitch::RoceSwitch(uint32_t index,
                       uint64_t seed,
                       const RoceNodeConfig& node,
                       const RoceSwitchConfig& cfg,
                       const std::vector<RoceFlexId>* ids)
    : RoceNode(index, seed),
      m_node(&node),
      m_ids(ids),
      m_pipelineDelay(NanoSeconds(cfg.pipelineDelayNs)),
      m_fatalOnDrop(cfg.fatalOnDrop)
{
    for (const auto& b : cfg.bufs)
    {
        m_bufs.emplace_back(b);
    }
    for (const auto& p : node.ports)
    {
        m_portNum.push_back(p.portNum);
        const auto it = cfg.portToBuf.find(p.portNum);
        NS_ABORT_MSG_IF(it == cfg.portToBuf.end() || it->second >= m_bufs.size() ||
                            !m_bufs[it->second].HasPort(p.portNum),
                        "RoceSwitch " << node.name << ": port " << p.portNum
                                      << " has no ingress buffer");
        m_portBuf.push_back(it->second);
    }
}

void
RoceSwitch::Receive(RocePort* port, const RocePacket& pkt)
{
    Simulator::Schedule(m_pipelineDelay, &RoceSwitch::Pipeline, this, port->GetIndex(), pkt);
}

const RoceRoute*
RoceSwitch::Route(uint32_t dstNode)
{
    const auto it = m_routes.find(dstNode);
    if (it != m_routes.end())
    {
        return it->second;
    }
    const RoceRoute* r = m_node->lpm.Lookup((*m_ids)[dstNode]);
    NS_ABORT_MSG_IF(r == nullptr || r->ports.empty(),
                    "RoceSwitch " << m_node->name << ": no route to "
                                  << (*m_ids)[dstNode].ToString());
    m_routes.emplace(dstNode, r);
    return r;
}

void
RoceSwitch::ApplyPfc(uint32_t port, RoceSwitchBuffer::PfcChange change)
{
    if (change != RoceSwitchBuffer::PfcChange::NONE)
    {
        m_ports[port]->SetRxPfcState(change == RoceSwitchBuffer::PfcChange::XOFF);
    }
}

void
RoceSwitch::Pipeline(uint32_t inPort, RocePacket pkt)
{
    pkt.inPort = static_cast<uint16_t>(inPort);
    pkt.hopLimit--;
    pkt.tagPort = static_cast<uint16_t>(m_portNum[inPort]);
    pkt.tagPg = static_cast<uint8_t>(pkt.dscp >> 3);
    pkt.heldCredits = 0;
    const RoceRoute* r = Route(pkt.dstNode);
    uint32_t out = r->ports[0];
    if (r->ports.size() > 1)
    {
        NS_ABORT_MSG_IF(r->tiebreak != RoceTiebreak::SPRAY,
                        "RoceSwitch: multi-port ECMP routes are not supported");
        out = r->ports[GetRng().Uniform(static_cast<uint32_t>(r->ports.size()))];
    }
    RoceSwitchBuffer::PfcChange change;
    if (!m_bufs[m_portBuf[inPort]].Admit(m_portNum[inPort], pkt.size, change))
    {
        m_drops++;
        NS_ABORT_MSG_IF(m_fatalOnDrop,
                        "RoceSwitch " << m_node->name << ": buffer full, dropped " << pkt.size
                                      << " B from port " << m_portNum[inPort] << " to port "
                                      << m_portNum[out] << " at "
                                      << Simulator::Now().GetNanoSeconds() << " ns");
        return;
    }
    ApplyPfc(inPort, change);
    m_ports[out]->Send(pkt);
}

void
RoceSwitch::Sent(RocePort* port, const RocePacket& pkt)
{
    const uint32_t in = pkt.inPort;
    ApplyPfc(in, m_bufs[m_portBuf[in]].Release(m_portNum[in], pkt.size));
}

} // namespace ns3
