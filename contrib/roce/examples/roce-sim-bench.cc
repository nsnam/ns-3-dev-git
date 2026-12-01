/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

/**
 * @file
 * @ingroup roce
 *
 * Event-rate microbenchmark for simulator implementations and schedulers.
 *
 * Each of --contexts contexts holds one pending event; running it schedules
 * the next one, on another context, after a pseudo-random delay of 100 to
 * 1100 ns, so --contexts events are pending throughout (about one per frame
 * in flight in a fabric of that many ports). Prints events per second.
 *
 * @code
 *   ./ns3 run 'roce-sim-bench --impl=roce --scheduler=ns3::HeapScheduler'
 * @endcode
 */

#include "ns3/command-line.h"
#include "ns3/core-module.h"
#include "ns3/roce-simulator-impl.h"

#include <chrono>
#include <cstdint>
#include <iostream>

using namespace ns3;

namespace
{

uint32_t g_contexts = 0;  ///< Number of contexts
uint64_t g_remaining = 0; ///< Events still to schedule
uint64_t g_state = 1;     ///< LCG state

/// One event: schedule the next one on another context
void
Step()
{
    if (g_remaining == 0)
    {
        return;
    }
    g_remaining--;
    g_state = g_state * 6364136223846793005ULL + 1442695040888963407ULL;
    const uint32_t next = static_cast<uint32_t>((g_state >> 33) % g_contexts);
    const auto delayPs = 100000 + static_cast<int64_t>((g_state >> 13) % 1000000);
    Simulator::ScheduleWithContext(next, PicoSeconds(delayPs), &Step);
}

} // namespace

int
main(int argc, char* argv[])
{
    std::string impl = "roce";
    std::string scheduler = "ns3::HeapScheduler";
    uint32_t contexts = 100000;
    uint64_t events = 20000000;

    CommandLine cmd(__FILE__);
    cmd.AddValue("impl", "Simulator implementation: roce or default", impl);
    cmd.AddValue("scheduler", "Scheduler TypeId", scheduler);
    cmd.AddValue("contexts", "Contexts, each with one pending event", contexts);
    cmd.AddValue("events", "Events to run", events);
    cmd.Parse(argc, argv);

    Time::SetResolution(Time::FS);
    if (impl == "roce")
    {
        Simulator::SetImplementation(CreateObject<RoceSimulatorImpl>());
    }
    else
    {
        NS_ABORT_MSG_IF(impl != "default", "unknown --impl " << impl);
    }
    ObjectFactory factory;
    factory.SetTypeId(scheduler);
    Simulator::SetScheduler(factory);

    g_contexts = contexts;
    g_remaining = events;
    for (uint32_t c = 0; c < contexts && g_remaining > 0; c++)
    {
        g_remaining--;
        Simulator::ScheduleWithContext(c, PicoSeconds(c % 1000), &Step);
    }

    const auto t0 = std::chrono::steady_clock::now();
    Simulator::Run();
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const uint64_t ran = Simulator::GetEventCount();
    std::cout << impl << " " << scheduler << " contexts " << contexts << ": " << ran
              << " events in " << sec << " s, " << ran / sec / 1e6 << " M events/s, "
              << sec / ran * 1e9 << " ns/event, simulated " << Simulator::Now().As(Time::US)
              << std::endl;
    Simulator::Destroy();
    return 0;
}
