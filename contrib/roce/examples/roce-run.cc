/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

/**
 * @file
 * @ingroup roce
 *
 * Run a PackSim config on one process and write a result file with
 * PackSim's field names.
 *
 * @code
 *   ./ns3 run 'roce-run --config=/path/all-to-all-2pod.json --output=result.json'
 * @endcode
 */

#include "ns3/command-line.h"
#include "ns3/core-module.h"
#include "ns3/roce-config.h"
#include "ns3/roce-fabric.h"
#include "ns3/roce-simulator-impl.h"

#include <chrono>
#include <fstream>
#include <iostream>

using namespace ns3;

namespace
{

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

/**
 * @param t0 start
 * @return seconds since t0
 */
double
Since(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace

int
main(int argc, char* argv[])
{
    std::string config;
    std::string output = "roce-result.json";
    std::string scheduler = "ns3::HeapScheduler";
    int64_t seed = -1;

    CommandLine cmd(__FILE__);
    cmd.AddValue("config", "PackSim JSON config", config);
    cmd.AddValue("output", "Result file", output);
    cmd.AddValue("scheduler", "Scheduler TypeId", scheduler);
    cmd.AddValue("seed", "Random seed (default: the config's random.seed)", seed);
    cmd.Parse(argc, argv);
    NS_ABORT_MSG_IF(config.empty(), "--config is required");

    Time::SetResolution(Time::FS);
    Simulator::SetImplementation(CreateObject<RoceSimulatorImpl>());
    ObjectFactory factory;
    factory.SetTypeId(scheduler);
    Simulator::SetScheduler(factory);

    auto t0 = std::chrono::steady_clock::now();
    RoceConfig cfg = RoceConfig::Load(config);
    if (seed >= 0)
    {
        cfg.seed = static_cast<uint64_t>(seed);
    }
    const double loadSec = Since(t0);

    t0 = std::chrono::steady_clock::now();
    RoceFabric fabric(cfg);
    const double buildSec = Since(t0);

    t0 = std::chrono::steady_clock::now();
    fabric.Run();
    const double runSec = Since(t0);
    const uint64_t events = Simulator::GetEventCount();

    fabric.WriteResults(output, runSec, PeakRssBytes());
    std::cout << config << ": load " << loadSec << " s, build " << buildSec << " s, run " << runSec
              << " s, " << events << " events (" << events / runSec / 1e6 << " M/s), end "
              << fabric.GetEndNs() << " ns, delivered " << fabric.GetBytesDelivered()
              << " B, peak RSS " << PeakRssBytes() / 1048576.0 << " MB" << std::endl;
    for (const auto& job : fabric.GetJobs())
    {
        if (job->GetEndNs() == 0 && fabric.GetEndNs() < 0)
        {
            std::cout << "  " << job->GetConfig().name << " did not complete" << std::endl;
        }
    }
    Simulator::Destroy();
    return fabric.GetEndNs() < 0 ? 1 : 0;
}
