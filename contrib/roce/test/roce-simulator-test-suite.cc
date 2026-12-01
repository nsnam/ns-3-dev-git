/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/roce-simulator-impl.h"
#include "ns3/simulator.h"
#include "ns3/test.h"

#include <string>
#include <utility>
#include <vector>

/**
 * @file
 * @ingroup roce-tests
 * RoceSimulatorImpl test suite.
 */

/**
 * @ingroup roce
 * @defgroup roce-tests RoCE module tests
 * @ingroup tests
 */

using namespace ns3;

namespace
{

/**
 * Install a fresh RoceSimulatorImpl with the given scheduler.
 *
 * @param scheduler scheduler TypeId name
 */
void
InstallSimulator(const std::string& scheduler)
{
    Simulator::Destroy();
    Simulator::SetImplementation(CreateObject<RoceSimulatorImpl>());
    ObjectFactory factory;
    factory.SetTypeId(scheduler);
    Simulator::SetScheduler(factory);
}

} // namespace

/**
 * @ingroup roce-tests
 * Simultaneous events run in (scheduling context, counter) order, not in
 * insertion order.
 */
class RoceTieOrderTestCase : public TestCase
{
  public:
    /**
     * @param scheduler scheduler TypeId name
     */
    RoceTieOrderTestCase(const std::string& scheduler);

  private:
    void DoRun() override;

    /**
     * Record that an event ran.
     *
     * @param tag the event's tag
     */
    void Record(int tag);

    /**
     * Schedule two events at t = 20 ns into context 100, tagged by this
     * context.
     */
    void Fanout();

    std::string m_scheduler; ///< Scheduler TypeId name
    std::vector<int> m_order; ///< Tags in the order they ran
};

RoceTieOrderTestCase::RoceTieOrderTestCase(const std::string& scheduler)
    : TestCase("Tie order with " + scheduler),
      m_scheduler(scheduler)
{
}

void
RoceTieOrderTestCase::Record(int tag)
{
    m_order.push_back(tag);
}

void
RoceTieOrderTestCase::Fanout()
{
    const auto ctx = static_cast<int>(Simulator::GetContext());
    Simulator::ScheduleWithContext(100,
                                   NanoSeconds(10),
                                   &RoceTieOrderTestCase::Record,
                                   this,
                                   ctx * 10);
    Simulator::ScheduleWithContext(100,
                                   NanoSeconds(10),
                                   &RoceTieOrderTestCase::Record,
                                   this,
                                   ctx * 10 + 1);
}

void
RoceTieOrderTestCase::DoRun()
{
    InstallSimulator(m_scheduler);
    // Set-up events run at 10 ns in insertion order (one scheduling
    // context): 5, 2, 9. Their fan-outs at 20 ns must run by scheduling
    // context 2, 5, 9, each in its own order.
    for (uint32_t ctx : {5U, 2U, 9U})
    {
        Simulator::ScheduleWithContext(ctx,
                                       NanoSeconds(10),
                                       &RoceTieOrderTestCase::Fanout,
                                       this);
    }
    Simulator::Run();
    const std::vector<int> expected{20, 21, 50, 51, 90, 91};
    NS_TEST_ASSERT_MSG_EQ(m_order.size(), expected.size(), "events lost");
    for (size_t i = 0; i < expected.size(); i++)
    {
        NS_TEST_ASSERT_MSG_EQ(m_order[i], expected[i], "wrong order at " << i);
    }
    Simulator::Destroy();
}

/**
 * @ingroup roce-tests
 * An event posted with TakeSortId() / ScheduleAt() is ordered as if the
 * sender had scheduled it directly (what a rank boundary does).
 */
class RoceSortIdTestCase : public TestCase
{
  public:
    RoceSortIdTestCase();

  private:
    void DoRun() override;

    /**
     * Run the pattern once.
     *
     * @param posted true to deliver context 7's event through ScheduleAt
     * @return tags in the order they ran
     */
    std::vector<int> RunPattern(bool posted);

    /**
     * Record that an event ran.
     *
     * @param tag the event's tag
     */
    void Record(int tag);

    /**
     * Send one event to context 50 at t = 30 ns.
     *
     * @param posted true to take a sort id and insert it with ScheduleAt
     */
    void Send(bool posted);

    std::vector<int> m_order; ///< Tags in the order they ran
};

RoceSortIdTestCase::RoceSortIdTestCase()
    : TestCase("Posted events keep the sender's sort id")
{
}

void
RoceSortIdTestCase::Record(int tag)
{
    m_order.push_back(tag);
}

void
RoceSortIdTestCase::Send(bool posted)
{
    const auto ctx = Simulator::GetContext();
    const auto tag = static_cast<int>(ctx);
    if (posted && ctx == 7)
    {
        auto impl = RoceSimulatorImpl::Get();
        const uint64_t sortId = impl->TakeSortId();
        const uint64_t ts = NanoSeconds(30).GetTimeStep();
        impl->ScheduleAt(ts, 50, sortId, MakeEvent(&RoceSortIdTestCase::Record, this, tag));
    }
    else
    {
        Simulator::ScheduleWithContext(50,
                                       NanoSeconds(30) - Simulator::Now(),
                                       &RoceSortIdTestCase::Record,
                                       this,
                                       tag);
    }
}

std::vector<int>
RoceSortIdTestCase::RunPattern(bool posted)
{
    InstallSimulator("ns3::HeapScheduler");
    m_order.clear();
    // Context 7 sends last in time but has the middle context index
    Simulator::ScheduleWithContext(9, NanoSeconds(1), &RoceSortIdTestCase::Send, this, posted);
    Simulator::ScheduleWithContext(3, NanoSeconds(2), &RoceSortIdTestCase::Send, this, posted);
    Simulator::ScheduleWithContext(7, NanoSeconds(5), &RoceSortIdTestCase::Send, this, posted);
    Simulator::Run();
    Simulator::Destroy();
    return m_order;
}

void
RoceSortIdTestCase::DoRun()
{
    const auto direct = RunPattern(false);
    const auto posted = RunPattern(true);
    const std::vector<int> expected{3, 7, 9};
    NS_TEST_ASSERT_MSG_EQ(direct.size(), expected.size(), "events lost");
    NS_TEST_ASSERT_MSG_EQ(posted.size(), expected.size(), "events lost");
    for (size_t i = 0; i < expected.size(); i++)
    {
        NS_TEST_ASSERT_MSG_EQ(direct[i], expected[i], "direct order at " << i);
        NS_TEST_ASSERT_MSG_EQ(posted[i], expected[i], "posted order at " << i);
    }
}

/**
 * @ingroup roce-tests
 * RunUntil() runs exactly the events before its limit, and the next call
 * continues from there.
 */
class RoceRunUntilTestCase : public TestCase
{
  public:
    RoceRunUntilTestCase();

  private:
    void DoRun() override;

    /**
     * Record that an event ran.
     *
     * @param tag the event's tag
     */
    void Record(int tag);

    std::vector<int> m_order; ///< Tags in the order they ran
};

RoceRunUntilTestCase::RoceRunUntilTestCase()
    : TestCase("RunUntil windows")
{
}

void
RoceRunUntilTestCase::Record(int tag)
{
    m_order.push_back(tag);
}

void
RoceRunUntilTestCase::DoRun()
{
    InstallSimulator("ns3::HeapScheduler");
    auto impl = RoceSimulatorImpl::Get();
    for (int t : {1, 9, 10, 15, 25})
    {
        Simulator::Schedule(NanoSeconds(t), &RoceRunUntilTestCase::Record, this, t);
    }
    impl->RunUntil(NanoSeconds(10));
    NS_TEST_ASSERT_MSG_EQ(m_order.size(), 2, "first window");
    NS_TEST_ASSERT_MSG_EQ(impl->GetNextEventTime(), NanoSeconds(10), "next event");
    impl->RunUntil(NanoSeconds(20));
    NS_TEST_ASSERT_MSG_EQ(m_order.size(), 4, "second window");
    NS_TEST_ASSERT_MSG_EQ(Simulator::Now(), NanoSeconds(15), "clock at last event");
    impl->RunUntil(NanoSeconds(30));
    NS_TEST_ASSERT_MSG_EQ(m_order.size(), 5, "third window");
    NS_TEST_ASSERT_MSG_EQ(impl->GetNextEventTime(),
                          impl->GetMaximumSimulationTime(),
                          "no events left");
    Simulator::Destroy();
}

/**
 * @ingroup roce-tests
 * Cancel, Remove and IsExpired with sort ids.
 */
class RoceCancelTestCase : public TestCase
{
  public:
    RoceCancelTestCase();

  private:
    void DoRun() override;

    /**
     * Record that an event ran.
     *
     * @param tag the event's tag
     */
    void Record(int tag);

    std::vector<int> m_order; ///< Tags in the order they ran
};

RoceCancelTestCase::RoceCancelTestCase()
    : TestCase("Cancel and Remove")
{
}

void
RoceCancelTestCase::Record(int tag)
{
    m_order.push_back(tag);
}

void
RoceCancelTestCase::DoRun()
{
    InstallSimulator("ns3::HeapScheduler");
    EventId a = Simulator::Schedule(NanoSeconds(5), &RoceCancelTestCase::Record, this, 1);
    EventId b = Simulator::Schedule(NanoSeconds(5), &RoceCancelTestCase::Record, this, 2);
    EventId c = Simulator::Schedule(NanoSeconds(5), &RoceCancelTestCase::Record, this, 3);
    NS_TEST_ASSERT_MSG_EQ(b.IsPending(), true, "b pending");
    Simulator::Cancel(b);
    Simulator::Remove(c);
    NS_TEST_ASSERT_MSG_EQ(b.IsExpired(), true, "b cancelled");
    NS_TEST_ASSERT_MSG_EQ(c.IsExpired(), true, "c removed");
    Simulator::Run();
    NS_TEST_ASSERT_MSG_EQ(m_order.size(), 1, "only a ran");
    NS_TEST_ASSERT_MSG_EQ(m_order[0], 1, "a ran");
    NS_TEST_ASSERT_MSG_EQ(a.IsExpired(), true, "a expired");
    NS_TEST_ASSERT_MSG_EQ(Simulator::GetEventCount(), 2, "a and the cancelled b were run");
    Simulator::Destroy();
}

/**
 * @ingroup roce-tests
 * RoceSimulatorImpl test suite.
 */
class RoceSimulatorTestSuite : public TestSuite
{
  public:
    RoceSimulatorTestSuite();
};

RoceSimulatorTestSuite::RoceSimulatorTestSuite()
    : TestSuite("roce-simulator", Type::UNIT)
{
    for (const char* scheduler : {"ns3::HeapScheduler",
                                  "ns3::MapScheduler",
                                  "ns3::ListScheduler",
                                  "ns3::CalendarScheduler",
                                  "ns3::PriorityQueueScheduler"})
    {
        AddTestCase(new RoceTieOrderTestCase(scheduler), Duration::QUICK);
    }
    AddTestCase(new RoceSortIdTestCase, Duration::QUICK);
    AddTestCase(new RoceRunUntilTestCase, Duration::QUICK);
    AddTestCase(new RoceCancelTestCase, Duration::QUICK);
}

/// Static instance
static RoceSimulatorTestSuite g_roceSimulatorTestSuite;
