/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_SIMULATOR_IMPL_H
#define ROCE_SIMULATOR_IMPL_H

#include "ns3/simulator-impl.h"

#include <list>
#include <vector>

/**
 * @file
 * @ingroup roce
 * ns3::RoceSimulatorImpl declaration.
 */

/**
 * @defgroup roce RoCEv2
 * A lean RoCEv2 fabric model following Meta PackSim's semantics, with
 * deterministic event order and window-synchronized MPI parallelism.
 */

namespace ns3
{

class Scheduler;

/**
 * @ingroup roce
 * Single-threaded simulator whose order of simultaneous events does not
 * depend on the order in which they were scheduled.
 *
 * Events are ordered by (time stamp, sort id). The sort id of an event is
 * (scheduling context index << 32 | that context's counter): the context that
 * called Schedule(), not the one the event runs in, as in PackSim's PDES
 * engine. The index is context + 1, and 0 for Simulator::NO_CONTEXT (set-up
 * code). Since each context's events are generated in the same order however
 * the topology is split across MPI ranks, a rank can order the events it
 * receives from other ranks exactly as one process would (ScheduleAt with the
 * sender's TakeSortId()).
 *
 * The sort id is carried in Scheduler::EventKey::m_uid, so any ns-3
 * Scheduler can be used.
 */
class RoceSimulatorImpl : public SimulatorImpl
{
  public:
    /**
     * Register this type.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    RoceSimulatorImpl();
    ~RoceSimulatorImpl() override;

    /**
     * @return the simulator implementation in use, or null if it is not a
     *         RoceSimulatorImpl
     */
    static Ptr<RoceSimulatorImpl> Get();

    // Inherited
    void Destroy() override;
    bool IsFinished() const override;
    void Stop() override;
    EventId Stop(const Time& delay) override;
    EventId Schedule(const Time& delay, EventImpl* event) override;
    void ScheduleWithContext(uint32_t context, const Time& delay, EventImpl* event) override;
    EventId ScheduleNow(EventImpl* event) override;
    EventId ScheduleDestroy(EventImpl* event) override;
    void Remove(const EventId& id) override;
    void Cancel(const EventId& id) override;
    bool IsExpired(const EventId& id) const override;
    void Run() override;
    Time Now() const override;
    Time GetDelayLeft(const EventId& id) const override;
    Time GetMaximumSimulationTime() const override;
    void SetScheduler(ObjectFactory schedulerFactory) override;
    uint32_t GetSystemId() const override;
    uint32_t GetContext() const override;
    uint64_t GetEventCount() const override;

    /**
     * Run every event with a time stamp before @p limit, then return; the
     * clock is left at the last event run. Used to run one window of a
     * parallel simulation.
     *
     * @param limit end of the window (absolute, exclusive)
     */
    void RunUntil(const Time& limit);

    /**
     * Consume the next sort id of the current context, as scheduling an
     * event would. A rank posting a frame to another rank calls this where a
     * single process would have scheduled the arrival.
     *
     * @return the sort id
     */
    uint64_t TakeSortId();

    /**
     * Schedule an event with a given absolute time and sort id (an event
     * posted by another rank).
     *
     * @param ts absolute time stamp (time steps), not before Now()
     * @param context context the event runs in
     * @param sortId the sort id taken by the sender (TakeSortId())
     * @param event the event; ownership is taken
     */
    void ScheduleAt(uint64_t ts, uint32_t context, uint64_t sortId, EventImpl* event);

    /**
     * @return time stamp of the earliest pending event; the maximum
     *         simulation time when there is none
     */
    Time GetNextEventTime() const;

  private:
    void DoDispose() override;

    /**
     * @return the next sort id of the current context
     */
    uint64_t NextSortId();

    /**
     * Insert an event.
     *
     * @param ts absolute time stamp (time steps)
     * @param context context the event runs in
     * @param sortId its sort id
     * @param event the event
     */
    void Insert(uint64_t ts, uint32_t context, uint64_t sortId, EventImpl* event);

    /** Process the next event. */
    void ProcessOneEvent();

    std::vector<uint32_t> m_counters; ///< Next counter per context index
    std::list<EventId> m_destroyEvents; ///< Events to run at Destroy()
    Ptr<Scheduler> m_events;            ///< Pending events
    bool m_stop;                        ///< Stop requested
    uint64_t m_currentUid;              ///< Sort id of the current event
    uint64_t m_currentTs;               ///< Time stamp of the current event
    uint32_t m_currentContext;          ///< Context of the current event
    uint64_t m_eventCount;              ///< Events run
    int64_t m_unscheduledEvents;        ///< Events inserted and not yet run
};

} // namespace ns3

#endif /* ROCE_SIMULATOR_IMPL_H */
