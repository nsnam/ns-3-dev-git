/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_NIC_H
#define ROCE_NIC_H

#include "ns3/roce-config.h"
#include "ns3/roce-port.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace ns3
{

class RoceNic;
class RoceRank;

/**
 * @ingroup roce
 * A work request: a SEND posted on the sender's QP or a RECV posted on the
 * receiver's (PackSim Message, fields used by SEND/RECV).
 */
struct RoceMessage
{
    uint32_t sizeBytes{0};     ///< Message size
    uint32_t seq{0};           ///< Sequence number on its QP (set when posted)
    uint32_t chunk{0};         ///< Workload chunk id (connectionMessageId)
    uint32_t srcRank{0};       ///< Sending rank
    uint32_t dstRank{0};       ///< Receiving rank
    uint32_t rxBytes{0};       ///< Bytes received so far (RECV)
    bool notify{false};        ///< On the notify QP
    RoceRank* rank{nullptr};   ///< Rank to tell on completion
};

/**
 * @ingroup roce
 * Per-NIC transport counters (PackSim IntfPktStats, summed over QPs).
 */
struct RoceNicStats
{
    uint64_t sentDataPkts{0};   ///< Data packets created
    uint64_t sentDataBytes{0};  ///< Their frame bytes
    uint64_t recvdDataPkts{0};  ///< Data packets accepted
    uint64_t recvdDataBytes{0}; ///< Their frame bytes
    uint64_t recvdPayload{0};   ///< Their payload bytes (PackSim dataRcvd)
    uint64_t sentAckPkts{0};    ///< ACKs sent
    uint64_t recvdAckPkts{0};   ///< ACKs received
};

/**
 * @ingroup roce
 * RoCEv2 queue pair, SEND/RECV, out-of-order packet support, no congestion
 * control or loss recovery (PackSim RoceSocketBase with dummy CC and LR).
 */
class RoceQp
{
  public:
    /**
     * @param nic owner
     * @param index creation index on the NIC (round-robin order)
     * @param peerNode remote node index
     * @param localQpn local QPN
     * @param remoteQpn remote QPN
     */
    RoceQp(RoceNic* nic, uint32_t index, uint32_t peerNode, uint32_t localQpn, uint32_t remoteQpn);

    /// @return creation index
    uint32_t GetIndex() const
    {
        return m_index;
    }

    /// @return whether SENDs wait to be transmitted
    bool HasWork() const
    {
        return !m_queued.empty();
    }

    /**
     * Post a SEND (PackSim RoceSocketBase::send).
     * @param msg message
     */
    void PostSend(RoceMessage* msg);

    /**
     * Post a RECV (PackSim RoceSocketBase::recv).
     * @param msg message
     */
    void PostRecv(RoceMessage* msg);

    /**
     * Start transmitting up to quota bytes (PackSim sendBytes).
     * @param quota byte quota of the turn
     * @return bytes handed to the memory read model
     */
    uint32_t SendBytes(uint32_t quota);

    /**
     * A data packet arrived for this QP.
     * @param pkt packet
     */
    void OnData(RocePacket pkt);

    /**
     * An ACK arrived for this QP.
     * @param pkt ACK
     */
    void OnAck(const RocePacket& pkt);

    /**
     * The packet that completes a RECV was written to memory.
     * @param pkt packet
     */
    void OnWritten(const RocePacket& pkt);

  private:
    /**
     * Schedule the packets of a turn after their memory read (PackSim
     * fetchDataAndSend).
     * @param msg message
     * @param bytes bytes of the message in this turn
     * @param endOfMsg turn ends the message
     * @param endOfQuotaChunk turn ends here
     */
    void FetchDataAndSend(const RoceMessage& msg, uint32_t bytes, bool endOfMsg, bool endOfQuotaChunk);

    /**
     * Set the IPv6/UDP/RoCE header fields PackSim's encap functions set
     * (roceEncap, udpEncap, ipv6Encap) that are the same for every packet of
     * this QP.
     * @param pkt packet
     * @param cos class of service
     */
    void SetHeaders(RocePacket& pkt, uint32_t cos) const;

    RoceNic* m_nic;          ///< Owner
    uint32_t m_index;        ///< Creation index
    uint32_t m_peer;         ///< Remote node
    uint32_t m_localQpn;     ///< Local QPN
    uint32_t m_remoteQpn;    ///< Remote QPN
    uint32_t m_txPsn{1};     ///< Next PSN
    uint32_t m_txSeq{0};     ///< Next SEND sequence number
    uint32_t m_rxSeq{0};     ///< Next RECV sequence number
    uint32_t m_msgBytesSent{0};   ///< Bytes of the head SEND already started
    uint32_t m_nextSendCqe{0};    ///< Next SEND to complete in order
    uint32_t m_nextRecvCqe{0};    ///< Next RECV to complete in order
    std::deque<RoceMessage*> m_queued;             ///< SENDs not fully started
    std::map<uint32_t, RoceMessage*> m_sent;       ///< SENDs waiting for an ACK
    std::map<uint32_t, RoceMessage*> m_expected;   ///< Posted RECVs
    std::map<uint32_t, RoceMessage*> m_completedSend; ///< ACKed out of order
    std::map<uint32_t, RoceMessage*> m_finalPending;  ///< Complete, final packet not yet in memory
    std::map<uint32_t, RoceMessage*> m_completedRecv; ///< In memory, out of order
};

/**
 * @ingroup roce
 * Endpoint NIC with RoCEv2 transport (PackSim Endpoint, RoceTransportBase,
 * SimpleNicDatapath with SimpleMemory, NicRxBuffer).
 *
 * Transmit: QPs with queued SENDs take 64 KiB turns round robin, at most 8
 * turns outstanding; each packet waits for its memory read, then is sprayed
 * over the ports. A turn ends when its last packet finishes transmission.
 * Receive: one buffer per port drains at link rate x writeEff, one event per
 * packet; a RECV completes when its last byte is drained.
 */
class RoceNic : public RoceNode
{
  public:
    /// Bytes per QP turn (PackSim byteQuota_)
    static constexpr uint32_t TURN_BYTES = 65536;
    /// Turns outstanding (PackSim maxActiveSends_)
    static constexpr uint32_t MAX_TURNS = 8;

    /**
     * @param index node index
     * @param seed global seed
     * @param node node config
     * @param cfg NIC config
     */
    RoceNic(uint32_t index, uint64_t seed, const RoceNodeConfig& node, const RoceNicConfig& cfg);
    ~RoceNic() override;

    void Receive(RocePort* port, const RocePacket& pkt) override;
    void Sent(RocePort* port, const RocePacket& pkt) override;

    /**
     * @param peerNode remote node
     * @param localQpn local QPN
     * @param remoteQpn remote QPN
     * @return the QP with this local QPN, created on first use
     */
    RoceQp* GetQp(uint32_t peerNode, uint32_t localQpn, uint32_t remoteQpn);

    /**
     * A QP has SENDs or an ACK freed a turn (PackSim socketReady).
     * @param qp queue pair
     */
    void QpReady(RoceQp* qp);

    /**
     * Reserve memory read bandwidth (PackSim SimpleMemory::getReadDelayNs).
     * @param bytes payload bytes
     * @return delay until the data is read
     */
    Time ReserveTx(uint32_t bytes);

    /**
     * Memory read done: send a data packet (PackSim createAndSendPkt).
     * @param pkt packet
     */
    void Transmit(RocePacket pkt);

    /**
     * Send an ACK now.
     * @param pkt ACK
     */
    void SendAck(const RocePacket& pkt);

    /**
     * Queue a received data packet for the memory write.
     * @param pkt packet (inPort set)
     */
    void WriteToMemory(const RocePacket& pkt);

    /**
     * @param msg RECV that completed
     */
    void MessageReceived(RoceMessage* msg);

    /**
     * @param msg SEND that completed
     */
    void MessageAcked(RoceMessage* msg);

    /// @return transport counters
    RoceNicStats& GetStats()
    {
        return m_stats;
    }

    /// @return name
    const std::string& GetName() const
    {
        return m_node->name;
    }

    /// @return NIC config
    const RoceNicConfig& GetConfig() const
    {
        return *m_cfg;
    }

    /// @return number of QPs
    size_t GetQpCount() const
    {
        return m_qps.size();
    }

  private:
    /// Receive buffer of one port
    struct RxBuffer
    {
        RoceRing<RocePacket> queue; ///< Packets to write
        uint64_t bytes{0};          ///< Bytes queued
        bool sending{false};        ///< A drain event is pending
        bool xoff{false};           ///< PFC state
    };

    /// Start turns on ready QPs (PackSim RoceTransportBase::sendNext).
    void SendNext();

    /**
     * Spray a packet over the ports (PackSim FlexNode::routePacket).
     * @param pkt packet
     */
    void Route(const RocePacket& pkt);

    /**
     * @param port port index
     */
    void SchedulePop(uint32_t port);

    /**
     * Drain event.
     * @param port port index
     */
    void Pop(uint32_t port);

    /**
     * Receive buffer PFC (PackSim NicRxBuffer::updatePfc).
     * @param port port index
     */
    void UpdateRxPfc(uint32_t port);

    const RoceNodeConfig* m_node;                  ///< Config
    const RoceNicConfig* m_cfg;                    ///< NIC config
    double m_readBytesPerNs;                       ///< Memory read rate
    double m_readLatencyNs;                        ///< Memory read latency
    double m_lastReadCompleteNs{0};                ///< Memory model state
    std::vector<uint32_t> m_routePorts;            ///< Default route ports
    std::vector<std::unique_ptr<RoceQp>> m_qps;    ///< QPs by creation index
    std::unordered_map<uint32_t, RoceQp*> m_qpByQpn; ///< Local QPN -> QP
    std::map<uint32_t, RoceQp*> m_active;          ///< QPs that may have work, by index
    std::optional<uint32_t> m_nextActive;          ///< Round-robin position
    uint32_t m_activeTurns{0};                     ///< Turns outstanding
    std::vector<RxBuffer> m_rx;                    ///< Receive buffers by port
    std::vector<double> m_rxFsPerBit;              ///< Drain rate per port
    RoceNicStats m_stats;                          ///< Counters
};

} // namespace ns3

#endif /* ROCE_NIC_H */
