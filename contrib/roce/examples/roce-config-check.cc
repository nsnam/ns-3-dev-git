/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

/**
 * @file
 * @ingroup roce
 *
 * Load a PackSim config and print what the model will build from it: node
 * and link counts, ports per role, switch buffers, workloads, load time and
 * memory. Also checks that every T0 routes each accelerator of its pod to
 * the port of the link between them.
 *
 * @code
 *   ./ns3 run 'roce-config-check --config=/path/all-to-all-2pod.json'
 * @endcode
 */

#include "ns3/command-line.h"
#include "ns3/core-module.h"
#include "ns3/roce-config.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

using namespace ns3;

namespace
{

/// @return peak resident set size in MB (Linux)
double
PeakRssMb()
{
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line))
    {
        if (line.rfind("VmHWM:", 0) == 0)
        {
            return std::stod(line.substr(6)) / 1024.0;
        }
    }
    return 0;
}

} // namespace

int
main(int argc, char* argv[])
{
    std::string path;
    CommandLine cmd(__FILE__);
    cmd.AddValue("config", "PackSim JSON config", path);
    cmd.Parse(argc, argv);
    NS_ABORT_MSG_IF(path.empty(), "--config is required");

    const auto t0 = std::chrono::steady_clock::now();
    const RoceConfig cfg = RoceConfig::Load(path);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    std::cout << path << ": loaded in " << sec << " s, peak RSS " << PeakRssMb() << " MB\n";
    std::cout << "seed " << cfg.seed << ", " << cfg.nodes.size() << " nodes, " << cfg.links.size()
              << " links, " << cfg.workloads.size() << " workloads\n";

    std::map<std::string, std::pair<uint64_t, std::set<size_t>>> roles;
    for (const auto& n : cfg.nodes)
    {
        auto& r = roles[n.role];
        r.first++;
        r.second.insert(n.ports.size());
    }
    for (const auto& [role, r] : roles)
    {
        std::cout << "  " << role << ": " << r.first << " nodes, ports per node:";
        for (auto p : r.second)
        {
            std::cout << " " << p;
        }
        std::cout << "\n";
    }
    for (const auto& [role, s] : cfg.switches)
    {
        std::cout << "  switch " << role << ": pipeline " << s.pipelineDelayNs << " ns, "
                  << s.bufs.size() << " buffers (cells " << s.bufs[0].cellSizeBytes << " B x "
                  << s.bufs[0].totalCells << ", headroom pool " << s.bufs[0].headroomPoolCells
                  << "), fatal on drop " << s.fatalOnDrop << "\n";
    }
    std::cout << "  nic: read " << cfg.nic.readGbps << " Gbps + " << cfg.nic.readLatencyNs
              << " ns, writeEff " << cfg.nic.writeEff << ", out of order " << cfg.nic.outOfOrder
              << "\n";
    std::map<std::string, uint64_t> kinds;
    for (const auto& w : cfg.workloads)
    {
        std::string k = w.type == RoceWorkloadType::ALL_TO_ALL ? "all-to-all" : "ring all-reduce";
        k += " " + std::to_string(w.rankToNode.size()) + " ranks, " + std::to_string(w.sizeBytes) +
             " B, " + std::to_string(w.numChunks) + " chunks, " +
             std::to_string(w.maxChunksInFlight) + " in flight";
        kinds[k]++;
    }
    for (const auto& [k, n] : kinds)
    {
        std::cout << "  " << n << " x " << k << "\n";
    }

    // Each switch's route to each directly attached accelerator must be the
    // port of that link
    uint64_t checked = 0;
    for (const auto& n : cfg.nodes)
    {
        if (n.kind != RoceNodeKind::SWITCH)
        {
            continue;
        }
        for (uint32_t i = 0; i < n.ports.size(); i++)
        {
            const RoceNodeConfig& peer = cfg.nodes[n.ports[i].peerNode];
            if (peer.kind != RoceNodeKind::ACCEL)
            {
                continue;
            }
            const RoceRoute* r = n.lpm.Lookup(peer.id);
            NS_ABORT_MSG_IF(r == nullptr || r->ports.size() != 1 || r->ports[0] != i,
                            n.name << " does not route " << peer.name << " to its own port");
            checked++;
        }
    }
    std::cout << "routes checked: " << checked << " switch-to-accelerator ports\n";
    return 0;
}
