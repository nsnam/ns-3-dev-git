/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

/**
 * @file
 * @ingroup roce
 *
 * Run a PackSim config on several MPI processes. Nodes are split by pod
 * (RocePartition); the processes run in lockstep windows as long as the
 * smallest delay of a cut link, and after each window exchange the frames
 * that crossed processes in one batched all-to-all. Frames carry the sort
 * id the sender took, so each node sees the same events in the same order
 * on any number of processes.
 *
 * @code
 *   mpirun -np 8 build/contrib/roce/examples/ns3.49-roce-run-mpi-optimized \
 *       --config=/path/all-to-all-4pod.json --output=result.json
 * @endcode
 */

#include "ns3/command-line.h"
#include "ns3/core-module.h"
#include "ns3/roce-config.h"
#include "ns3/roce-fabric.h"
#include "ns3/roce-simulator-impl.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <mpi.h>

using namespace ns3;

namespace
{

/**
 * Frames crossing processes, packed by kind: a 24 B header (arrival ts,
 * sort id, node, port, kind, flags), then for DATA srcNode, dstNode, srcQpn,
 * dstQpn, psn, seq, the PackSim header fields (30 B, the five RoCE flags in
 * one byte) and a 2 B payload (80 B), for ACK the same without payload
 * (78 B), for PFC the quanta (26 B). Sizes follow from kind and payload;
 * inPort is set by the receiver.
 */
class FrameCodec
{
  public:
    /**
     * Append a frame.
     * @param buf byte buffer
     * @param ts arrival time (time steps)
     * @param sortId sort id
     * @param node destination node
     * @param port destination port
     * @param pkt frame
     */
    static void Pack(std::vector<uint8_t>& buf,
                     uint64_t ts,
                     uint64_t sortId,
                     uint32_t node,
                     uint32_t port,
                     const RocePacket& pkt)
    {
        uint8_t tmp[MAX_FRAME];
        uint8_t* w = tmp;
        Put(w, ts);
        Put(w, sortId);
        Put(w, node);
        Put(w, static_cast<uint16_t>(port));
        Put(w, static_cast<uint8_t>(pkt.kind));
        Put(w, pkt.flags);
        if (pkt.kind == RocePacketKind::PFC)
        {
            Put(w, pkt.pfcQuanta);
        }
        else
        {
            Put(w, pkt.srcNode);
            Put(w, pkt.dstNode);
            Put(w, pkt.srcQpn);
            Put(w, pkt.dstQpn);
            Put(w, pkt.psn);
            Put(w, pkt.seq);
            Put(w, pkt.tagPort);
            Put(w, pkt.tagPg);
            Put(w, pkt.tagColor);
            Put(w, pkt.heldCredits);
            Put(w, pkt.headerSize);
            Put(w, pkt.dscp);
            Put(w, pkt.ecn);
            Put(w, pkt.hopLimit);
            Put(w, pkt.opcode);
            Put(w, pkt.srcPort);
            Put(w, pkt.dstPort);
            Put(w, pkt.immData);
            Put(w, pkt.sendOrWriteData);
            Put(w, pkt.nackTimer);
            Put(w,
                static_cast<uint8_t>(pkt.isNack | pkt.isCnp << 1 | pkt.isWrite << 2 |
                                     pkt.isWriteImm << 3 | pkt.lossRecoveryEnabled << 4));
            Put(w, pkt.egressNicPort);
            Put(w, pkt.dstNicPort);
            if (pkt.kind == RocePacketKind::DATA)
            {
                Put(w, static_cast<uint16_t>(pkt.payload));
            }
        }
        buf.insert(buf.end(), tmp, w);
    }

    /**
     * Read the next frame.
     * @param p read position, advanced
     * @param[out] ts arrival time
     * @param[out] sortId sort id
     * @param[out] node destination node
     * @param[out] port destination port
     * @param[out] pkt frame
     */
    static void Unpack(const uint8_t*& p,
                       uint64_t& ts,
                       uint64_t& sortId,
                       uint32_t& node,
                       uint32_t& port,
                       RocePacket& pkt)
    {
        pkt = RocePacket();
        Get(p, ts);
        Get(p, sortId);
        Get(p, node);
        uint16_t port16;
        Get(p, port16);
        port = port16;
        uint8_t kind;
        Get(p, kind);
        pkt.kind = static_cast<RocePacketKind>(kind);
        Get(p, pkt.flags);
        if (pkt.kind == RocePacketKind::PFC)
        {
            Get(p, pkt.pfcQuanta);
            pkt.size = ROCE_MIN_FRAME_BYTES;
            return;
        }
        Get(p, pkt.srcNode);
        Get(p, pkt.dstNode);
        Get(p, pkt.srcQpn);
        Get(p, pkt.dstQpn);
        Get(p, pkt.psn);
        Get(p, pkt.seq);
        Get(p, pkt.tagPort);
        Get(p, pkt.tagPg);
        Get(p, pkt.tagColor);
        Get(p, pkt.heldCredits);
        Get(p, pkt.headerSize);
        Get(p, pkt.dscp);
        Get(p, pkt.ecn);
        Get(p, pkt.hopLimit);
        Get(p, pkt.opcode);
        Get(p, pkt.srcPort);
        Get(p, pkt.dstPort);
        Get(p, pkt.immData);
        Get(p, pkt.sendOrWriteData);
        Get(p, pkt.nackTimer);
        uint8_t bits;
        Get(p, bits);
        pkt.isNack = bits & 1;
        pkt.isCnp = bits & 2;
        pkt.isWrite = bits & 4;
        pkt.isWriteImm = bits & 8;
        pkt.lossRecoveryEnabled = bits & 16;
        Get(p, pkt.egressNicPort);
        Get(p, pkt.dstNicPort);
        if (pkt.kind == RocePacketKind::DATA)
        {
            uint16_t payload;
            Get(p, payload);
            pkt.payload = payload;
        }
        else
        {
            pkt.payload = ROCE_CONTROL_BYTES;
        }
        pkt.size = RoceFrameBytes(pkt.payload);
    }

  private:
    /// Largest packed frame (DATA)
    static constexpr size_t MAX_FRAME = 80;

    /**
     * @param w write position, advanced
     * @param v value written
     */
    template <typename T>
    static void Put(uint8_t*& w, T v)
    {
        std::memcpy(w, &v, sizeof(T));
        w += sizeof(T);
    }

    /**
     * @param p read position, advanced
     * @param[out] v value read
     */
    template <typename T>
    static void Get(const uint8_t*& p, T& v)
    {
        std::memcpy(&v, p, sizeof(T));
        p += sizeof(T);
    }
};

/// Collects frames for other processes until the next exchange
class MpiRemote : public RoceRemote
{
  public:
    /**
     * @param owner process of each node
     * @param processes number of processes
     */
    MpiRemote(const std::vector<uint32_t>& owner, int processes)
        : m_owner(owner),
          m_out(processes),
          m_frames(0)
    {
    }

    void Post(uint32_t node,
              uint32_t port,
              uint64_t ts,
              uint64_t sortId,
              const RocePacket& pkt) override
    {
        NS_ABORT_MSG_IF(port > 0xffff, "roce-run-mpi: port index does not fit the wire format");
        FrameCodec::Pack(m_out[m_owner[node]], ts, sortId, node, port, pkt);
        m_frames++;
    }

    /// @return packed outboxes by destination process
    std::vector<std::vector<uint8_t>>& Out()
    {
        return m_out;
    }

    /// @return frames posted so far
    uint64_t GetFrames() const
    {
        return m_frames;
    }

  private:
    const std::vector<uint32_t>& m_owner;    ///< Process of each node
    std::vector<std::vector<uint8_t>> m_out; ///< Packed outboxes
    uint64_t m_frames;                       ///< Frames posted
};

/// @return peak resident set size in bytes (Linux)
uint64_t
PeakRssBytes()
{
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line))
    {
        if (line.rfind("VmHWM:", 0) == 0)
        {
            return std::stoull(line.substr(6)) * 1024;
        }
    }
    return 0;
}

/// @return seconds on a monotonic clock
double
Seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

/**
 * Gather strings from all processes to process 0.
 * @param s this process's string
 * @param rank this process
 * @param size number of processes
 * @return on process 0, the non-empty strings joined by ",\n"
 */
std::string
GatherStrings(const std::string& s, int rank, int size)
{
    const int len = static_cast<int>(s.size());
    std::vector<int> lens(size);
    MPI_Gather(&len, 1, MPI_INT, lens.data(), 1, MPI_INT, 0, MPI_COMM_WORLD);
    std::vector<int> displs(size, 0);
    int total = 0;
    for (int i = 0; i < size; i++)
    {
        displs[i] = total;
        total += lens[i];
    }
    std::string all(rank == 0 ? total : 0, '\0');
    MPI_Gatherv(s.data(), len, MPI_CHAR, all.data(), lens.data(), displs.data(), MPI_CHAR, 0,
                MPI_COMM_WORLD);
    if (rank != 0)
    {
        return {};
    }
    std::string joined;
    for (int i = 0; i < size; i++)
    {
        if (lens[i] > 0)
        {
            joined += (joined.empty() ? "" : ",\n") + all.substr(displs[i], lens[i]);
        }
    }
    return joined;
}

} // namespace

int
main(int argc, char* argv[])
{
    MPI_Init(&argc, &argv);
    int rank = 0;
    int size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    std::string config;
    std::string output = "roce-result.json";
    int64_t seed = -1;
    CommandLine cmd(__FILE__);
    cmd.AddValue("config", "PackSim JSON config", config);
    cmd.AddValue("output", "Result file (written by process 0)", output);
    cmd.AddValue("seed", "Random seed (default: the config's random.seed)", seed);
    cmd.Parse(argc, argv);
    NS_ABORT_MSG_IF(config.empty(), "--config is required");

    Time::SetResolution(Time::FS);
    Simulator::SetImplementation(CreateObject<RoceSimulatorImpl>());
    ObjectFactory factory;
    factory.SetTypeId("ns3::HeapScheduler");
    Simulator::SetScheduler(factory);
    Ptr<RoceSimulatorImpl> sim = RoceSimulatorImpl::Get();

    double t0 = Seconds();
    RoceConfig cfg = RoceConfig::Load(config);
    if (seed >= 0)
    {
        cfg.seed = static_cast<uint64_t>(seed);
    }
    const double loadSec = Seconds() - t0;

    t0 = Seconds();
    const std::vector<uint32_t> owner = RocePartition(cfg, size);
    int64_t lookaheadNs = std::numeric_limits<int64_t>::max();
    uint64_t cutLinks = 0;
    for (const auto& l : cfg.links)
    {
        if (owner[l.node[0]] != owner[l.node[1]])
        {
            lookaheadNs = std::min(lookaheadNs, l.delayNs);
            cutLinks++;
        }
    }
    NS_ABORT_MSG_IF(cutLinks > 0 && lookaheadNs <= 0, "roce-run-mpi: a cut link has no delay");
    MpiRemote remote(owner, size);
    RoceFabric fabric(cfg, owner, rank, &remote);
    const double buildSec = Seconds() - t0;
    MPI_Barrier(MPI_COMM_WORLD);

    const Time window = NanoSeconds(cutLinks > 0 ? lookaheadNs : 1000);
    fabric.Start();
    std::vector<int> sendCounts(size);
    std::vector<int> recvCounts(size);
    std::vector<int> sendDispls(size);
    std::vector<int> recvDispls(size);
    std::vector<uint8_t> sendBuf;
    std::vector<uint8_t> recvBuf;
    const uint64_t totalRanks = fabric.GetTotalRanks();
    double runSec = 0;
    double exchangeSec = 0;
    uint64_t windows = 0;
    uint64_t bytesSent = 0;
    Time limit = window;
    const double runStart = Seconds();
    while (true)
    {
        double w0 = Seconds();
        sim->RunUntil(limit);
        double w1 = Seconds();
        runSec += w1 - w0;
        windows++;

        // Exchange the window's cross-process frames
        auto& out = remote.Out();
        sendBuf.clear();
        for (int p = 0; p < size; p++)
        {
            sendDispls[p] = static_cast<int>(sendBuf.size());
            sendCounts[p] = static_cast<int>(out[p].size());
            sendBuf.insert(sendBuf.end(), out[p].begin(), out[p].end());
            out[p].clear();
        }
        bytesSent += sendBuf.size();
        MPI_Alltoall(sendCounts.data(), 1, MPI_INT, recvCounts.data(), 1, MPI_INT, MPI_COMM_WORLD);
        int recvBytes = 0;
        for (int p = 0; p < size; p++)
        {
            recvDispls[p] = recvBytes;
            recvBytes += recvCounts[p];
        }
        recvBuf.resize(recvBytes);
        MPI_Alltoallv(sendBuf.data(), sendCounts.data(), sendDispls.data(), MPI_BYTE,
                      recvBuf.data(), recvCounts.data(), recvDispls.data(), MPI_BYTE,
                      MPI_COMM_WORLD);
        const uint8_t* pos = recvBuf.data();
        const uint8_t* end = pos + recvBuf.size();
        while (pos < end)
        {
            uint64_t ts;
            uint64_t sortId;
            uint32_t node;
            uint32_t port;
            RocePacket pkt;
            FrameCodec::Unpack(pos, ts, sortId, node, port, pkt);
            NS_ABORT_MSG_IF(ts < static_cast<uint64_t>(limit.GetTimeStep()),
                            "roce-run-mpi: frame arrives inside the window it was sent in");
            fabric.Deliver(node, port, ts, sortId, pkt);
        }
        uint64_t done = fabric.GetRanksDone();
        uint64_t allDone = 0;
        MPI_Allreduce(&done, &allDone, 1, MPI_UINT64_T, MPI_SUM, MPI_COMM_WORLD);
        exchangeSec += Seconds() - w1;
        if (allDone == totalRanks)
        {
            break;
        }
        limit += window;
    }
    const double wallSec = Seconds() - runStart;

    // Results
    RoceRunStats stats;
    uint64_t events = Simulator::GetEventCount();
    uint64_t delivered = fabric.GetBytesDelivered();
    int64_t lastDone = fabric.GetLastDoneNs();
    uint64_t rss = PeakRssBytes();
    uint64_t rssSum = 0;
    MPI_Reduce(&events, &stats.events, 1, MPI_UINT64_T, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&delivered, &stats.delivered, 1, MPI_UINT64_T, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&lastDone, &stats.endNs, 1, MPI_INT64_T, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&rss, &stats.maxRssBytes, 1, MPI_UINT64_T, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&rss, &rssSum, 1, MPI_UINT64_T, MPI_SUM, 0, MPI_COMM_WORLD);
    stats.wallSec = wallSec;
    std::vector<int64_t> times = fabric.GetRankTimes();
    std::vector<int64_t> allTimes(rank == 0 ? times.size() : 0);
    MPI_Reduce(times.data(), allTimes.data(), static_cast<int>(times.size()), MPI_INT64_T,
               MPI_MAX, 0, MPI_COMM_WORLD);
    std::string switches;
    std::string nics;
    fabric.WriteNodeStats(switches, nics);
    switches = GatherStrings(switches, rank, size);
    nics = GatherStrings(nics, rank, size);

    // Per-process instrumentation: events, run and exchange time
    double mine[5] = {static_cast<double>(events),
                      runSec,
                      exchangeSec,
                      static_cast<double>(remote.GetFrames()),
                      static_cast<double>(rss)};
    std::vector<double> all(rank == 0 ? 5 * size : 0);
    MPI_Gather(mine, 5, MPI_DOUBLE, all.data(), 5, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    if (rank == 0)
    {
        fabric.WriteResults(output, stats, allTimes, switches, nics);
        std::cout << config << ": " << size << " processes, load " << loadSec << " s, build "
                  << buildSec << " s, run " << wallSec << " s, " << stats.events << " events ("
                  << stats.events / wallSec / 1e6 << " M/s), " << windows << " windows of "
                  << window.GetNanoSeconds() << " ns, end " << stats.endNs << " ns, delivered "
                  << stats.delivered << " B, peak RSS max " << stats.maxRssBytes / 1048576.0
                  << " MB, sum " << rssSum / 1048576.0 << " MB, wire bytes from process 0 "
                  << bytesSent << std::endl;
        for (int p = 0; p < size; p++)
        {
            const double* a = &all[5 * p];
            std::cout << "  process " << p << ": " << static_cast<uint64_t>(a[0]) << " events, run "
                      << a[1] << " s, exchange " << a[2] << " s, " << static_cast<uint64_t>(a[3])
                      << " frames out, RSS " << a[4] / 1048576.0 << " MB" << std::endl;
        }
    }
    Simulator::Destroy();
    MPI_Finalize();
    return 0;
}
