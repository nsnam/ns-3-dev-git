/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_PORT_H
#define ROCE_PORT_H

#include "roce-packet.h"

#include "ns3/event-id.h"
#include "ns3/nstime.h"

#include <memory>
#include <vector>

namespace ns3
{

class RocePort;
class RoceSimulatorImpl;

/**
 * @ingroup roce
 * Receives frames whose destination port lives in another process (the
 * MPI driver implements it; the library does not depend on MPI).
 */
class RoceRemote
{
  public:
    virtual ~RoceRemote() = default;

    /**
     * A frame leaves for a remote port.
     * @param node destination node index
     * @param port destination port index
     * @param ts arrival time (time steps)
     * @param sortId sort id of the arrival event, taken from the sender
     * @param pkt frame
     */
    virtual void Post(uint32_t node,
                      uint32_t port,
                      uint64_t ts,
                      uint64_t sortId,
                      const RocePacket& pkt) = 0;
};

/**
 * @ingroup roce
 * A switch or an endpoint; one simulation context per node (the node index).
 */
class RoceNode
{
  public:
    /**
     * @param index node index (simulation context)
     * @param seed global random seed
     */
    RoceNode(uint32_t index, uint64_t seed);
    virtual ~RoceNode();

    RoceNode(const RoceNode&) = delete;
    RoceNode& operator=(const RoceNode&) = delete;

    /// @return node index, also its simulation context
    uint32_t GetIndex() const
    {
        return m_index;
    }

    /// @return the node's random stream
    RoceRng& GetRng()
    {
        return m_rng;
    }

    /// @return ports, by index
    const std::vector<std::unique_ptr<RocePort>>& GetPorts() const
    {
        return m_ports;
    }

    /**
     * Add a port.
     * @param bitRate rate (bit/s)
     * @param delayNs propagation delay to the peer
     * @return the port
     */
    RocePort* AddPort(uint64_t bitRate, int64_t delayNs);

    /**
     * A data or ACK frame arrived on a port (PackSim
     * IPortObserver::onPacketRcvdByMove).
     * @param port ingress port
     * @param pkt frame
     */
    virtual void Receive(RocePort* port, const RocePacket& pkt) = 0;

    /**
     * A data or ACK frame finished transmission (PackSim
     * IPortObserver::onPacketSent).
     * @param port egress port
     * @param pkt frame
     */
    virtual void Sent(RocePort* port, const RocePacket& pkt) = 0;

  protected:
    std::vector<std::unique_ptr<RocePort>> m_ports; ///< Ports by index

  private:
    uint32_t m_index; ///< Node index and context
    RoceRng m_rng;    ///< Random stream
};

/**
 * @ingroup roce
 * Per-port counters (PackSim PortStats).
 */
struct RocePortStats
{
    uint64_t txPkts{0};     ///< Frames sent, PFC included
    uint64_t txBytes{0};    ///< Bytes sent (frame sizes)
    uint64_t rxPkts{0};     ///< Data and ACK frames received
    uint64_t rxBytes{0};    ///< Bytes received
    uint64_t txXoff{0};     ///< XOFF frames sent
    uint64_t txXon{0};      ///< XON frames sent
    uint64_t rxXoff{0};     ///< XOFF frames received or XOFF states entered
    uint64_t rxXon{0};      ///< XON frames received or XON states entered
    uint64_t txPauseNs{0};  ///< Time the queue was paused by the peer
    uint64_t rxPauseNs{0};  ///< Time this port held the peer paused
};

/**
 * @ingroup roce
 * Ethernet port with one FIFO egress queue and PFC for one class
 * (PackSim EthernetPort, LinkLayerScheduler, TxArbiter, PfcController,
 * EthernetChannel).
 *
 * A frame takes llround(8 * (size + preamble) * fs per bit) fs to serialize
 * (at least 1 ns); its tx-complete event schedules the receive event at the
 * peer after the propagation delay. Pending PFC frames go before data at the
 * next frame boundary.
 */
class RocePort
{
  public:
    /// PFC pause quanta of an XOFF
    static constexpr uint16_t XOFF_QUANTA = 65535;
    /// Quanta after which an XOFF is sent again while the pause holds
    static constexpr uint32_t REFRESH_QUANTA = 26214;
    /// Bits in a pause quantum
    static constexpr uint32_t BITS_PER_QUANTUM = 512;

    /**
     * @param node owner
     * @param index port index on the owner
     * @param bitRate rate (bit/s)
     * @param delayNs propagation delay to the peer
     */
    RocePort(RoceNode* node, uint32_t index, uint64_t bitRate, int64_t delayNs);

    /**
     * Attach the other end of the link.
     * @param peer peer port
     */
    void Connect(RocePort* peer);

    /**
     * Attach the other end of the link when it lives in another process.
     * @param peerNode node index of the peer
     * @param peerPort port index on the peer
     * @param remote where frames for the peer go
     */
    void ConnectRemote(uint32_t peerNode, uint32_t peerPort, RoceRemote* remote);

    /// @return owner
    RoceNode* GetNode() const
    {
        return m_node;
    }

    /// @return port index on the owner
    uint32_t GetIndex() const
    {
        return m_index;
    }

    /// @return peer port, null if it lives in another process
    RocePort* GetPeer() const
    {
        return m_peer;
    }

    /// @return link rate (bit/s)
    uint64_t GetBitRate() const
    {
        return m_bitRate;
    }

    /// @return counters
    const RocePortStats& GetStats() const
    {
        return m_stats;
    }

    /// @return bytes in the egress queue
    uint64_t GetQueueBytes() const
    {
        return m_queueBytes;
    }

    /**
     * Queue a data or ACK frame for transmission.
     * @param pkt frame
     */
    void Send(const RocePacket& pkt);

    /**
     * Pause (XOFF) or resume (XON) the peer's transmission to this port
     * (PackSim PfcController::setRxState).
     * @param xoff true for XOFF
     */
    void SetRxPfcState(bool xoff);

    /**
     * @param bytes byte count
     * @return serialization time at the port rate (PackSim DataRate::bytesToTime)
     */
    Time BytesToTime(double bytes) const;

    /**
     * Frame arrival, scheduled by the peer in this port's context.
     * @param pkt frame
     */
    void Receive(RocePacket pkt);

  private:
    /// Start the next frame if idle (PackSim txDriver loop).
    void StartNext();

    /**
     * End of serialization.
     * @param pkt frame
     */
    void TxComplete(RocePacket pkt);

    /**
     * Apply quanta received from the peer (PackSim updateTxStateFromPeer).
     * @param quanta pause quanta, 0 for XON
     */
    void UpdateTxState(uint16_t quanta);

    /// Pause timer expiry.
    void ResumeTx();

    /**
     * Mark a PFC frame pending (PackSim markState).
     * @param xoff true for XOFF
     */
    void MarkPfc(bool xoff);

    /// XOFF refresh timer.
    void RefreshPause();

    /// @return current time in ns (truncated)
    static uint64_t NowNs();

    RoceNode* m_node;              ///< Owner
    RocePort* m_peer{nullptr};     ///< Other end of the link, null if remote
    RoceRemote* m_remote{nullptr}; ///< Sink for a remote peer
    RoceSimulatorImpl* m_sim{nullptr}; ///< Simulator, for sort ids of remote frames
    uint32_t m_peerNode{0};        ///< Peer node index (remote peer)
    uint32_t m_peerPort{0};        ///< Peer port index (remote peer)
    uint32_t m_index;              ///< Port index
    uint64_t m_bitRate;            ///< Rate (bit/s)
    double m_fsPerBit;             ///< 1e15 / rate
    Time m_delay;                  ///< Propagation delay
    RoceRing<RocePacket> m_queue;  ///< Egress FIFO
    uint64_t m_queueBytes{0};      ///< Bytes queued
    bool m_busy{false};            ///< A frame is being serialized
    bool m_txPaused{false};        ///< Paused by the peer
    EventId m_resumeEvent;         ///< Pause expiry
    uint64_t m_txPauseStartNs{0};  ///< When the current pause began
    bool m_rxXoff{false};          ///< This port holds the peer paused
    uint64_t m_rxPauseStartNs{0};  ///< When it began
    EventId m_refreshEvent;        ///< XOFF refresh
    bool m_pfcPending{false};      ///< A PFC frame waits to be sent
    uint16_t m_pfcQuanta{0};       ///< Quanta of the pending frame
    RocePortStats m_stats;         ///< Counters
};

} // namespace ns3

#endif /* ROCE_PORT_H */
