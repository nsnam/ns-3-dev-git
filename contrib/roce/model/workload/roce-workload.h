/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_WORKLOAD_H
#define ROCE_WORKLOAD_H

#include "ns3/roce-config.h"
#include "ns3/roce-nic.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ns3
{

/**
 * @ingroup roce
 * Local and remote QPN of one QP of a rank pair.
 */
struct RoceQpnPair
{
    uint32_t local{0};  ///< QPN at this rank
    uint32_t remote{0}; ///< QPN at the peer
};

/**
 * @ingroup roce
 * The two QPs a rank has to a peer (PackSim qpnPairMap: data first, notify
 * last).
 */
struct RocePeerQps
{
    uint32_t peer{0};    ///< Peer rank
    RoceQpnPair data;    ///< Data QP
    RoceQpnPair notify;  ///< Notify QP
};

class RoceJob;

/**
 * @ingroup roce
 * One rank of a job, on one NIC (PackSim WorkloadRank: SEND/RECV through
 * the data and notify QPs, notify bookkeeping).
 */
class RoceRank
{
  public:
    /**
     * @param job owning job
     * @param rank rank number
     * @param nic NIC the rank runs on
     */
    RoceRank(RoceJob* job, uint32_t rank, RoceNic* nic);
    virtual ~RoceRank();

    RoceRank(const RoceRank&) = delete;
    RoceRank& operator=(const RoceRank&) = delete;

    /**
     * Set the QPs to each peer and post the notify RECVs (PackSim's rank
     * constructor).
     * @param peers QPs by peer, sorted by peer rank
     */
    void Init(std::vector<RocePeerQps> peers);

    /// Start event, in the NIC's context (PackSim WorkloadRank::run).
    virtual void Run() = 0;

    /**
     * A RECV completed.
     * @param msg message
     */
    virtual void OnReceived(RoceMessage* msg) = 0;

    /**
     * A SEND completed.
     * @param msg message
     */
    virtual void OnAcked(RoceMessage* msg) = 0;

    /// @return rank number
    uint32_t GetRank() const
    {
        return m_rank;
    }

    /// @return NIC
    RoceNic* GetNic() const
    {
        return m_nic;
    }

    /// @return whether the rank finished
    bool IsComplete() const
    {
        return m_completed;
    }

    /// @return start time (ns)
    int64_t GetStartNs() const
    {
        return m_startNs;
    }

    /// @return end time (ns)
    int64_t GetEndNs() const
    {
        return m_endNs;
    }

  protected:
    /**
     * Post a SEND on the data QP.
     * @param peer destination rank
     * @param size bytes
     * @param chunk chunk id
     * @return the message
     */
    std::unique_ptr<RoceMessage> Send(uint32_t peer, uint32_t size, uint32_t chunk);

    /**
     * Post a RECV on the data QP.
     * @param peer source rank
     * @param size bytes
     * @param chunk chunk id
     * @return the message
     */
    std::unique_ptr<RoceMessage> Recv(uint32_t peer, uint32_t size, uint32_t chunk);

    /**
     * Send a notify to a peer.
     * @param peer rank
     */
    void Notify(uint32_t peer);

    /**
     * Post a notify RECV unless one is posted.
     * @param peer rank
     */
    void PostRecvNotify(uint32_t peer);

    /**
     * A notify from a peer arrived.
     * @param peer rank
     */
    void NotifyReceived(uint32_t peer);

    /**
     * A notify to a peer was ACKed.
     * @param peer rank
     */
    void NotifyAcked(uint32_t peer);

    /**
     * Take one received notify of a peer.
     * @param peer rank
     * @return whether there was one
     */
    bool CheckNotifyReceived(uint32_t peer);

    /**
     * @param peer rank
     * @return whether the peer shares this rank's NVLink domain
     */
    bool InSameNvDomain(uint32_t peer) const;

    /// React to a notify (PackSim WorkloadRank::progress).
    virtual void Progress();

    /// Record the end and tell the job.
    void Complete();

    /// @return current time (ns)
    static int64_t NowNs();

    RoceJob* m_job;        ///< Owning job
    uint32_t m_rank;       ///< Rank number
    uint32_t m_numRanks;   ///< Ranks in the job
    RoceNic* m_nic;        ///< NIC
    int64_t m_startNs{0};  ///< Start time
    int64_t m_endNs{0};    ///< End time
    bool m_completed{false}; ///< Done

  private:
    /**
     * @param peer rank
     * @return its QPs
     */
    const RocePeerQps& Peer(uint32_t peer) const;

    /**
     * Make a message on a QP.
     * @param peer peer rank
     * @param qpn QP
     * @param size bytes
     * @param chunk chunk id
     * @param send SEND (true) or RECV
     * @param notify on the notify QP
     * @return message, posted
     */
    std::unique_ptr<RoceMessage> Post(uint32_t peer,
                                      const RoceQpnPair& qpn,
                                      uint32_t size,
                                      uint32_t chunk,
                                      bool send,
                                      bool notify);

    std::vector<RocePeerQps> m_peers;                              ///< QPs by peer
    std::vector<std::deque<std::unique_ptr<RoceMessage>>> m_sendNotify; ///< By peer index
    std::vector<std::deque<std::unique_ptr<RoceMessage>>> m_recvNotify; ///< By peer index
    std::vector<uint32_t> m_notifyRecvCount;                       ///< By peer index
};

/**
 * @ingroup roce
 * PackSim AllToAllRank (SEND/RECV mode): post every RECV, notify every
 * peer, then send each peer its chunks once its notify arrived, at most
 * maxChunksInFlight per peer, visiting peers in a shuffled order.
 */
class RoceAllToAllRank : public RoceRank
{
  public:
    /**
     * @param job owning job
     * @param rank rank number
     * @param nic NIC
     */
    RoceAllToAllRank(RoceJob* job, uint32_t rank, RoceNic* nic);

    void Run() override;
    void OnReceived(RoceMessage* msg) override;
    void OnAcked(RoceMessage* msg) override;

  private:
    void Progress() override;

    /// Notify all peers (PackSim sendNotifies).
    void SendNotifies();

    /// Finish or continue (PackSim checkCompletionAndContinue).
    void CheckCompletionAndContinue();

    /**
     * @param peer rank
     * @return whether the rank exchanges nothing with the peer
     */
    bool IsPeerSkipped(uint32_t peer) const;

    uint32_t m_messageSize;   ///< Chunk size
    uint32_t m_numChunks;     ///< Chunks per peer
    uint32_t m_maxInFlight;   ///< Chunks in flight per peer
    uint32_t m_remRecvs{0};   ///< RECVs not complete
    uint32_t m_remSends{0};   ///< SENDs not complete
    bool m_notifiesSent{false}; ///< Notifies went out
    std::vector<uint32_t> m_nextChunk;                       ///< By peer
    std::vector<uint8_t> m_notifyRcvd;                       ///< By peer
    std::vector<uint32_t> m_sendsInFlight;                   ///< By peer
    std::vector<std::vector<std::unique_ptr<RoceMessage>>> m_sendMsgs; ///< By peer, chunk
    std::vector<std::vector<std::unique_ptr<RoceMessage>>> m_recvMsgs; ///< By peer, chunk
};

/**
 * @ingroup roce
 * PackSim RingRank for a one-rail ring AllReduce: (2N - 2) x numChunks
 * chunks flow to the right neighbour; each received chunk queues one more
 * send; at most maxChunksInFlight SENDs outstanding.
 */
class RoceRingRank : public RoceRank
{
  public:
    /**
     * @param job owning job
     * @param rank rank number
     * @param nic NIC
     */
    RoceRingRank(RoceJob* job, uint32_t rank, RoceNic* nic);

    void Run() override;
    void OnReceived(RoceMessage* msg) override;
    void OnAcked(RoceMessage* msg) override;

  private:
    /**
     * Send queued chunks within the window.
     * @param begin first call, records the start time
     */
    void TrySendChunks(bool begin);

    /// @return whether all sends were ACKed and all RECVs completed
    bool Done() const;

    uint32_t m_left;               ///< Left neighbour
    uint32_t m_right;              ///< Right neighbour
    bool m_skipSend;               ///< Right neighbour shares the NVLink domain
    bool m_skipRecv;               ///< Left neighbour shares the NVLink domain
    uint32_t m_chunkSize;          ///< Chunk bytes
    uint32_t m_localChunks;        ///< numChunks
    uint32_t m_totalChunks;        ///< Chunks to send and receive
    uint32_t m_maxInFlight;        ///< Window
    uint32_t m_sentChunks{0};      ///< Chunks sent
    uint32_t m_inFlight{0};        ///< SENDs outstanding
    uint32_t m_queuedChunks{0};    ///< Chunks ready to send
    uint32_t m_postedRecvs{0};     ///< RECVs posted
    bool m_started{false};         ///< Sending started
    std::unordered_map<uint32_t, std::unique_ptr<RoceMessage>> m_sendMsgs; ///< By chunk
    std::unordered_map<uint32_t, std::unique_ptr<RoceMessage>> m_recvMsgs; ///< By chunk
};

/**
 * @ingroup roce
 * A job: its config and the ranks on this process; reports each rank that
 * finished.
 */
class RoceJob
{
  public:
    /**
     * @param cfg workload config
     * @param onRankDone called each time one of its ranks completes
     */
    RoceJob(const RoceWorkloadConfig& cfg, std::function<void()> onRankDone);
    ~RoceJob();

    /// @return config
    const RoceWorkloadConfig& GetConfig() const
    {
        return *m_cfg;
    }

    /**
     * Create the rank objects of this process.
     * @param nics NIC of each rank, null for ranks of other processes
     */
    void CreateRanks(const std::vector<RoceNic*>& nics);

    /// @return ranks by rank number, null for ranks of other processes
    const std::vector<std::unique_ptr<RoceRank>>& GetRanks() const
    {
        return m_ranks;
    }

    /**
     * @param rank rank number
     * @return the peers PackSim creates QPs to (genA2APeers, genArAgRsPeers)
     */
    std::vector<uint32_t> GetPeers(uint32_t rank) const;

    /// A rank finished.
    void RankCompleted();

    /// @return start (max local rank start, ns) as PackSim reports it
    int64_t GetStartNs() const;

    /// @return end (max local rank end, ns)
    int64_t GetEndNs() const;

  private:
    const RoceWorkloadConfig* m_cfg;          ///< Config
    std::function<void()> m_onRankDone;       ///< Rank completion callback
    std::vector<std::unique_ptr<RoceRank>> m_ranks; ///< Ranks, null if remote
};

} // namespace ns3

#endif /* ROCE_WORKLOAD_H */
