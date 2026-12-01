/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-simulator-impl.h"

#include "ns3/abort.h"
#include "ns3/assert.h"
#include "ns3/log.h"
#include "ns3/scheduler.h"
#include "ns3/simulator.h"

#include <limits>

/**
 * @file
 * @ingroup roce
 * ns3::RoceSimulatorImpl implementation.
 */

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("RoceSimulatorImpl");

NS_OBJECT_ENSURE_REGISTERED(RoceSimulatorImpl);

TypeId
RoceSimulatorImpl::GetTypeId()
{
    static TypeId tid = TypeId("ns3::RoceSimulatorImpl")
                            .SetParent<SimulatorImpl>()
                            .SetGroupName("Roce")
                            .AddConstructor<RoceSimulatorImpl>();
    return tid;
}

RoceSimulatorImpl::RoceSimulatorImpl()
    : m_counters(1, EventId::UID::VALID),
      m_stop(false),
      m_currentUid(EventId::UID::INVALID),
      m_currentTs(0),
      m_currentContext(Simulator::NO_CONTEXT),
      m_eventCount(0),
      m_unscheduledEvents(0)
{
    NS_LOG_FUNCTION(this);
}

RoceSimulatorImpl::~RoceSimulatorImpl()
{
    NS_LOG_FUNCTION(this);
}

Ptr<RoceSimulatorImpl>
RoceSimulatorImpl::Get()
{
    return DynamicCast<RoceSimulatorImpl>(Simulator::GetImplementation());
}

void
RoceSimulatorImpl::DoDispose()
{
    NS_LOG_FUNCTION(this);
    while (!m_events->IsEmpty())
    {
        Scheduler::Event next = m_events->RemoveNext();
        next.impl->Unref();
    }
    m_events = nullptr;
    SimulatorImpl::DoDispose();
}

void
RoceSimulatorImpl::Destroy()
{
    NS_LOG_FUNCTION(this);
    while (!m_destroyEvents.empty())
    {
        Ptr<EventImpl> ev = m_destroyEvents.front().PeekEventImpl();
        m_destroyEvents.pop_front();
        if (!ev->IsCancelled())
        {
            ev->Invoke();
        }
    }
}

void
RoceSimulatorImpl::SetScheduler(ObjectFactory schedulerFactory)
{
    NS_LOG_FUNCTION(this << schedulerFactory);
    Ptr<Scheduler> scheduler = schedulerFactory.Create<Scheduler>();
    if (m_events)
    {
        while (!m_events->IsEmpty())
        {
            scheduler->Insert(m_events->RemoveNext());
        }
    }
    m_events = scheduler;
}

uint32_t
RoceSimulatorImpl::GetSystemId() const
{
    return 0;
}

uint64_t
RoceSimulatorImpl::NextSortId()
{
    // NO_CONTEXT + 1 wraps to index 0
    const uint32_t index = m_currentContext + 1;
    if (index >= m_counters.size())
    {
        m_counters.resize(index + 1, 0);
    }
    uint32_t& counter = m_counters[index];
    NS_ABORT_MSG_IF(counter == std::numeric_limits<uint32_t>::max(),
                    "RoceSimulatorImpl: event counter of context " << m_currentContext
                                                                   << " overflowed");
    return (static_cast<uint64_t>(index) << 32) | counter++;
}

uint64_t
RoceSimulatorImpl::TakeSortId()
{
    return NextSortId();
}

void
RoceSimulatorImpl::Insert(uint64_t ts, uint32_t context, uint64_t sortId, EventImpl* event)
{
    Scheduler::Event ev;
    ev.impl = event;
    ev.key.m_ts = ts;
    ev.key.m_uid = sortId;
    ev.key.m_context = context;
    m_unscheduledEvents++;
    m_events->Insert(ev);
}

void
RoceSimulatorImpl::ProcessOneEvent()
{
    Scheduler::Event next = m_events->RemoveNext();

    PreEventHook(EventId(next.impl, next.key.m_ts, next.key.m_context, next.key.m_uid));

    NS_ASSERT(next.key.m_ts >= m_currentTs);
    m_unscheduledEvents--;
    m_eventCount++;

    m_currentTs = next.key.m_ts;
    m_currentContext = next.key.m_context;
    m_currentUid = next.key.m_uid;
    next.impl->Invoke();
    next.impl->Unref();
}

bool
RoceSimulatorImpl::IsFinished() const
{
    return m_events->IsEmpty() || m_stop;
}

void
RoceSimulatorImpl::Run()
{
    NS_LOG_FUNCTION(this);
    m_stop = false;
    while (!m_events->IsEmpty() && !m_stop)
    {
        ProcessOneEvent();
    }
    NS_ASSERT(!m_events->IsEmpty() || m_unscheduledEvents == 0);
}

void
RoceSimulatorImpl::RunUntil(const Time& limit)
{
    NS_LOG_FUNCTION(this << limit);
    const auto end = static_cast<uint64_t>(limit.GetTimeStep());
    m_stop = false;
    while (!m_events->IsEmpty() && !m_stop && m_events->PeekNext().key.m_ts < end)
    {
        ProcessOneEvent();
    }
}

Time
RoceSimulatorImpl::GetNextEventTime() const
{
    if (m_events->IsEmpty())
    {
        return GetMaximumSimulationTime();
    }
    return TimeStep(m_events->PeekNext().key.m_ts);
}

void
RoceSimulatorImpl::Stop()
{
    NS_LOG_FUNCTION(this);
    m_stop = true;
}

EventId
RoceSimulatorImpl::Stop(const Time& delay)
{
    NS_LOG_FUNCTION(this << delay.GetTimeStep());
    return Simulator::Schedule(delay, &Simulator::Stop);
}

EventId
RoceSimulatorImpl::Schedule(const Time& delay, EventImpl* event)
{
    NS_ASSERT_MSG(delay.IsPositive(), "RoceSimulatorImpl::Schedule(): negative delay");
    const auto ts = static_cast<uint64_t>((delay + TimeStep(m_currentTs)).GetTimeStep());
    const uint64_t sortId = NextSortId();
    Insert(ts, m_currentContext, sortId, event);
    return EventId(event, ts, m_currentContext, sortId);
}

void
RoceSimulatorImpl::ScheduleWithContext(uint32_t context, const Time& delay, EventImpl* event)
{
    NS_ASSERT_MSG(delay.IsPositive(), "RoceSimulatorImpl::ScheduleWithContext(): negative delay");
    const auto ts = static_cast<uint64_t>((delay + TimeStep(m_currentTs)).GetTimeStep());
    Insert(ts, context, NextSortId(), event);
}

void
RoceSimulatorImpl::ScheduleAt(uint64_t ts, uint32_t context, uint64_t sortId, EventImpl* event)
{
    NS_ASSERT_MSG(ts >= m_currentTs, "RoceSimulatorImpl::ScheduleAt(): time in the past");
    Insert(ts, context, sortId, event);
}

EventId
RoceSimulatorImpl::ScheduleNow(EventImpl* event)
{
    return Schedule(Time(0), event);
}

EventId
RoceSimulatorImpl::ScheduleDestroy(EventImpl* event)
{
    EventId id(Ptr<EventImpl>(event, false), m_currentTs, 0xffffffff, EventId::UID::DESTROY);
    m_destroyEvents.push_back(id);
    return id;
}

Time
RoceSimulatorImpl::Now() const
{
    return TimeStep(m_currentTs);
}

Time
RoceSimulatorImpl::GetDelayLeft(const EventId& id) const
{
    if (IsExpired(id))
    {
        return TimeStep(0);
    }
    return TimeStep(id.GetTs() - m_currentTs);
}

void
RoceSimulatorImpl::Remove(const EventId& id)
{
    if (id.GetUid() == EventId::UID::DESTROY)
    {
        for (auto i = m_destroyEvents.begin(); i != m_destroyEvents.end(); i++)
        {
            if (*i == id)
            {
                m_destroyEvents.erase(i);
                break;
            }
        }
        return;
    }
    if (IsExpired(id))
    {
        return;
    }
    Scheduler::Event event;
    event.impl = id.PeekEventImpl();
    event.key.m_ts = id.GetTs();
    event.key.m_context = id.GetContext();
    event.key.m_uid = id.GetUid();
    m_events->Remove(event);
    event.impl->Cancel();
    event.impl->Unref();
    m_unscheduledEvents--;
}

void
RoceSimulatorImpl::Cancel(const EventId& id)
{
    if (!IsExpired(id))
    {
        id.PeekEventImpl()->Cancel();
    }
}

bool
RoceSimulatorImpl::IsExpired(const EventId& id) const
{
    if (id.GetUid() == EventId::UID::DESTROY)
    {
        if (id.PeekEventImpl() == nullptr || id.PeekEventImpl()->IsCancelled())
        {
            return true;
        }
        for (const auto& d : m_destroyEvents)
        {
            if (d == id)
            {
                return false;
            }
        }
        return true;
    }
    // Events before the current one in (ts, sort id) order have run
    return id.PeekEventImpl() == nullptr || id.GetTs() < m_currentTs ||
           (id.GetTs() == m_currentTs && id.GetUid() <= m_currentUid) ||
           id.PeekEventImpl()->IsCancelled();
}

Time
RoceSimulatorImpl::GetMaximumSimulationTime() const
{
    return TimeStep(0x7fffffffffffffffLL);
}

uint32_t
RoceSimulatorImpl::GetContext() const
{
    return m_currentContext;
}

uint64_t
RoceSimulatorImpl::GetEventCount() const
{
    return m_eventCount;
}

} // namespace ns3
