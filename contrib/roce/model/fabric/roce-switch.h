/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_SWITCH_H
#define ROCE_SWITCH_H

#include "roce-port.h"

#include "ns3/roce-config.h"

#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace ns3
{

/**
 * @ingroup roce
 * Cell counters of a buffer, a port or a priority group (PackSim SwitchStats).
 * "avail" counts start at UINT32_MAX where PackSim leaves them unlimited.
 */
struct RoceCellStats
{
    static constexpr uint32_t UNLIMITED = std::numeric_limits<uint32_t>::max(); ///< No limit

    uint32_t bufPkts{0};                          ///< Packets held
    uint32_t availCells{UNLIMITED};               ///< Cells left
    uint32_t usedCells{0};                        ///< Cells held
    uint32_t watermarkCells{0};                   ///< Peak usedCells
    uint32_t availQueueRsvdCells{UNLIMITED};      ///< PG reserve left
    uint32_t usedQueueRsvdCells{0};               ///< PG reserve held
    uint32_t availPortRsvdCells{UNLIMITED};       ///< Port reserve left
    uint32_t usedPortRsvdCells{0};                ///< Port reserve held
    uint32_t availSharedCells{UNLIMITED};         ///< Shared cells left
    uint32_t usedSharedCells{0};                  ///< Shared cells held
    uint32_t watermarkSharedCells{0};             ///< Peak usedSharedCells
    uint32_t availHdrmCells{UNLIMITED};           ///< Headroom left
    uint32_t usedHdrmCells{0};                    ///< Headroom held
    uint32_t watermarkHdrmCells{0};               ///< Peak usedHdrmCells
    uint64_t admittedPkts{0};                     ///< Packets admitted
    uint64_t droppedPkts{0};                      ///< Packets refused

    /**
     * Account an admitted packet.
     * @param q PG reserve cells
     * @param p port reserve cells
     * @param s shared cells
     * @param h headroom cells
     */
    void Add(uint32_t q, uint32_t p, uint32_t s, uint32_t h);

    /**
     * Account a released packet.
     * @param q PG reserve cells
     * @param p port reserve cells
     * @param s shared cells
     * @param h headroom cells
     */
    void Remove(uint32_t q, uint32_t p, uint32_t s, uint32_t h);
};

/**
 * @ingroup roce
 * One ingress buffer of a switch (PackSim SimpleSwitchBuffer and
 * BufferTracker with one priority group per port): a packet takes cells from
 * the PG reserve, then the port reserve, then the shared pool (dynamic
 * threshold alpha * free), then headroom, and releases them in the reverse
 * order. The PG asks for XOFF as soon as it holds headroom and for XON when
 * it holds none and at least xonHystCells shared cells are available to it.
 */
class RoceSwitchBuffer
{
  public:
    /**
     * @param cfg buffer config
     */
    explicit RoceSwitchBuffer(const RoceBufferConfig& cfg);

    /// Result of an admission or a release
    enum class PfcChange : uint8_t
    {
        NONE, ///< Unchanged
        XOFF, ///< Now XOFF
        XON,  ///< Now XON
    };

    /**
     * @param portNum ingress port number
     * @param bytes frame size
     * @param[out] change PFC transition of the port's PG
     * @return whether the packet was admitted
     */
    bool Admit(uint32_t portNum, uint32_t bytes, PfcChange& change);

    /**
     * @param portNum ingress port number
     * @param bytes frame size
     * @return PFC transition of the port's PG
     */
    PfcChange Release(uint32_t portNum, uint32_t bytes);

    /// @return buffer-wide counters
    const RoceCellStats& GetStats() const
    {
        return m_stats;
    }

    /**
     * @param portNum port number
     * @return whether the buffer serves the port
     */
    bool HasPort(uint32_t portNum) const
    {
        return portNum < m_slot.size() && m_slot[portNum] >= 0;
    }

    /**
     * @param portNum port number
     * @return the port's PG counters
     */
    const RoceCellStats& GetPgStats(uint32_t portNum) const
    {
        return m_pgs[m_slot[portNum]].stats;
    }

  private:
    /// A port with its priority group
    struct Pg
    {
        RoceCellStats port;      ///< Port counters
        RoceCellStats stats;     ///< PG counters
        double alpha{0};         ///< Dynamic sharing factor
        uint32_t xonHyst{0};     ///< XON hysteresis
        bool canUsePortRsvd{true}; ///< May use the port reserve
        bool dynamicSharing{true}; ///< Dynamic shared limit
        bool lossless{true};     ///< May use headroom
        bool pfc{true};          ///< Sends PFC
        bool xoff{false};        ///< PFC state
    };

    /**
     * @param pg priority group
     * @return shared cells it may take (PackSim getAvailSharedCells)
     */
    uint32_t AvailShared(const Pg& pg) const;

    /**
     * Update the PG's PFC state (PackSim QueueTracker::updatePfc).
     * @param pg priority group
     * @return transition
     */
    PfcChange UpdatePfc(Pg& pg);

    /**
     * @param bytes byte count
     * @return cells needed
     */
    uint32_t Cells(uint32_t bytes) const
    {
        return (bytes + m_cellSize - 1) / m_cellSize;
    }

    uint32_t m_cellSize;        ///< Cell size
    RoceCellStats m_stats;      ///< Buffer counters
    std::vector<int32_t> m_slot; ///< Port number -> m_pgs index, -1 if absent
    std::vector<Pg> m_pgs;      ///< Ports of this buffer
};

/**
 * @ingroup roce
 * Switch (PackSim FbSwitch with ingress buffers only): receive, pipeline
 * event after pipelineDelayNs, LPM route (spray picks a random port),
 * ingress admission, egress FIFO; cells are released when the frame finishes
 * transmission.
 */
class RoceSwitch : public RoceNode
{
  public:
    /**
     * @param index node index
     * @param seed global seed
     * @param node node config
     * @param cfg switch config of the node's role
     * @param ids address of every node, by node index
     */
    RoceSwitch(uint32_t index,
               uint64_t seed,
               const RoceNodeConfig& node,
               const RoceSwitchConfig& cfg,
               const std::vector<RoceFlexId>* ids);

    void Receive(RocePort* port, const RocePacket& pkt) override;
    void Sent(RocePort* port, const RocePacket& pkt) override;

    /// @return ingress buffers
    const std::vector<RoceSwitchBuffer>& GetBuffers() const
    {
        return m_bufs;
    }

    /**
     * @param port port index
     * @return PackSim port number
     */
    uint32_t GetPortNum(uint32_t port) const
    {
        return m_portNum[port];
    }

    /// @return name
    const std::string& GetName() const
    {
        return m_node->name;
    }

  private:
    /**
     * Pipeline event: route and admit.
     * @param inPort ingress port index
     * @param pkt frame
     */
    void Pipeline(uint32_t inPort, RocePacket pkt);

    /**
     * @param dstNode destination node index
     * @return route (cached per destination, as PackSim does)
     */
    const RoceRoute* Route(uint32_t dstNode);

    /**
     * Apply a PFC transition to an ingress port.
     * @param port port index
     * @param change transition
     */
    void ApplyPfc(uint32_t port, RoceSwitchBuffer::PfcChange change);

    const RoceNodeConfig* m_node;            ///< Config (name, LPM)
    const std::vector<RoceFlexId>* m_ids;    ///< Node addresses
    Time m_pipelineDelay;                    ///< Ingress pipeline delay
    bool m_fatalOnDrop;                      ///< Abort on a drop
    std::vector<RoceSwitchBuffer> m_bufs;    ///< Ingress buffers
    std::vector<uint32_t> m_portNum;         ///< Port index -> port number
    std::vector<uint32_t> m_portBuf;         ///< Port index -> buffer
    std::unordered_map<uint32_t, const RoceRoute*> m_routes; ///< Route cache
    uint64_t m_drops{0};                     ///< Packets dropped
};

} // namespace ns3

#endif /* ROCE_SWITCH_H */
