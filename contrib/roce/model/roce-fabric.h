/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_FABRIC_H
#define ROCE_FABRIC_H

#include "ns3/roce-config.h"
#include "ns3/roce-port.h"
#include "ns3/roce-workload.h"

#include <memory>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup roce
 * Assign nodes to processes. The unit is the pod (accelerator id[1]; a T0
 * with id [2, pod, plane] goes with its pod); with more processes than pods
 * each pod is split evenly by host (accelerators) and plane (T0s). Other
 * switches (T1) are dealt round robin.
 *
 * @param cfg config
 * @param processes number of processes; at most the pod count or a multiple
 *        of it
 * @return process of each node
 */
std::vector<uint32_t> RocePartition(const RoceConfig& cfg, uint32_t processes);

/**
 * @ingroup roce
 * Run-wide numbers for the result file.
 */
struct RoceRunStats
{
    uint64_t events{0};      ///< Events run
    uint64_t delivered{0};   ///< Payload bytes delivered
    int64_t endNs{-1};       ///< Completion of the last rank
    uint64_t maxRssBytes{0}; ///< Peak resident set size (largest process)
    double wallSec{0};       ///< Wall clock of the run
};

/**
 * @ingroup roce
 * Builds the nodes, links, QPs and jobs of a PackSim config, runs them and
 * writes a result file with PackSim's field names.
 *
 * With a partition, only this process's nodes and ranks are built; frames
 * to other processes go to a RoceRemote, and arrivals from them come in
 * through Deliver(). Every process builds the same QPN assignment and takes
 * the same sort ids, so the events of each node, and thus the results, do
 * not depend on the partition.
 *
 * Time::SetResolution(Time::FS) and the RoceSimulatorImpl must be set up
 * before construction.
 */
class RoceFabric
{
  public:
    /**
     * Build everything in this process.
     * @param cfg config; must outlive the fabric
     */
    explicit RoceFabric(const RoceConfig& cfg);

    /**
     * Build this process's share.
     * @param cfg config; must outlive the fabric
     * @param owner process of each node (RocePartition)
     * @param self this process
     * @param remote sink for frames to other processes
     */
    RoceFabric(const RoceConfig& cfg,
               const std::vector<uint32_t>& owner,
               uint32_t self,
               RoceRemote* remote);
    ~RoceFabric();

    RoceFabric(const RoceFabric&) = delete;
    RoceFabric& operator=(const RoceFabric&) = delete;

    /// Schedule the starts of the local ranks.
    void Start();

    /// Start and run until every rank completed (one process).
    void Run();

    /**
     * A frame from another process: schedule its arrival.
     * @param node destination node
     * @param port destination port index
     * @param ts arrival time (time steps)
     * @param sortId sort id of the arrival event
     * @param pkt frame
     */
    void Deliver(uint32_t node, uint32_t port, uint64_t ts, uint64_t sortId, const RocePacket& pkt);

    /// @return time the last rank completed (ns) once all did, else -1 (one process)
    int64_t GetEndNs() const
    {
        return m_ranksDone == m_ranksTotal ? m_lastDoneNs : -1;
    }

    /// @return local ranks that completed
    uint64_t GetRanksDone() const
    {
        return m_ranksDone;
    }

    /// @return local ranks
    uint64_t GetLocalRanks() const
    {
        return m_ranksLocal;
    }

    /// @return ranks of all jobs, all processes
    uint64_t GetTotalRanks() const
    {
        return m_ranksTotal;
    }

    /// @return time the last local rank completed (ns), 0 if none
    int64_t GetLastDoneNs() const
    {
        return m_lastDoneNs;
    }

    /// @return jobs
    const std::vector<std::unique_ptr<RoceJob>>& GetJobs() const
    {
        return m_jobs;
    }

    /// @return nodes by index, null for nodes of other processes
    const std::vector<std::unique_ptr<RoceNode>>& GetNodes() const
    {
        return m_nodes;
    }

    /// @return payload bytes delivered to local receivers
    uint64_t GetBytesDelivered() const;

    /// @return start and end (ns) of every rank of every job, 0 for remote ranks
    std::vector<int64_t> GetRankTimes() const;

    /**
     * Result entries of the local nodes.
     * @param[out] switches "name":{...} entries of switchStats, comma separated
     * @param[out] nics "name":{...} entries of nics, comma separated
     */
    void WriteNodeStats(std::string& switches, std::string& nics) const;

    /**
     * Write a result file.
     * @param path output file
     * @param stats run-wide numbers
     * @param rankTimes start and end of every rank (GetRankTimes, all processes)
     * @param switches switchStats entries of all processes
     * @param nics nics entries of all processes
     */
    void WriteResults(const std::string& path,
                      const RoceRunStats& stats,
                      const std::vector<int64_t>& rankTimes,
                      const std::string& switches,
                      const std::string& nics) const;

    /**
     * Write the result file of a one-process run.
     * @param path output file
     * @param wallSec wall-clock time of the run
     * @param maxRssBytes peak resident set size
     */
    void WriteResults(const std::string& path, double wallSec, uint64_t maxRssBytes) const;

  private:
    /// Build the local nodes, links and ranks.
    void Build();

    /// Create the QPN pairs of every job and initialize the local ranks.
    void AssignQpns();

    /// A local rank finished.
    void RankDone();

    /**
     * @param node node index
     * @return whether it lives in this process
     */
    bool IsLocal(uint32_t node) const
    {
        return m_owner.empty() || m_owner[node] == m_self;
    }

    const RoceConfig& m_cfg;                       ///< Config
    std::vector<uint32_t> m_owner;                 ///< Process of each node, empty if one
    uint32_t m_self{0};                            ///< This process
    RoceRemote* m_remote{nullptr};                 ///< Sink for remote frames
    std::vector<RoceFlexId> m_ids;                 ///< Address of each node
    std::vector<std::unique_ptr<RoceNode>> m_nodes; ///< Nodes by index, null if remote
    std::vector<std::unique_ptr<RoceJob>> m_jobs;  ///< Jobs in config order
    uint64_t m_ranksTotal{0};                      ///< Ranks in all jobs
    uint64_t m_ranksLocal{0};                      ///< Ranks in this process
    uint64_t m_ranksDone{0};                       ///< Local ranks completed
    int64_t m_lastDoneNs{0};                       ///< Last local completion
    bool m_stopWhenDone{false};                    ///< Stop the simulator at completion
};

} // namespace ns3

#endif /* ROCE_FABRIC_H */
