/*
 * Copyright (c) 2022 Universita' degli Studi di Napoli Federico II
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Stefano Avallone <stavallo@unina.it>
 */

#ifndef WIFI_MAC_QUEUE_SCHEDULER_IMPL_H
#define WIFI_MAC_QUEUE_SCHEDULER_IMPL_H

#include "wifi-mac-queue-scheduler.h"
#include "wifi-mac-queue.h"
#include "wifi-mac.h"

#include <algorithm>
#include <array>
#include <compare>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <numeric>
#include <sstream>
#include <unordered_map>
#include <vector>

class WifiMacQueueDropOldestTest;
class WifiMacQueueFlushTest;

namespace ns3
{

class WifiMpdu;
class WifiMacQueue;

/**
 * @ingroup wifi
 *
 * Definition of priority for container queues that can be specialized by subclasses by providing
 * the type of the priority field. This definition gives precedence to control frames over frames
 * of the other types, and to management frames over data frames. In case multiple container queues
 * have precedence over others, the one with the highest priority is served.
 *
 * @tparam Prio @explicit Priority type (must provide the spaceship operator)
 */
template <class Prio>
struct WifiSchedPrecedence
{
    Prio priority;               ///< priority
    WifiContainerQueueType type; ///< type of container queue

    /**
     * Spaceship comparison operator.
     *
     * @param other WifiSchedPrecedence object to compare to this one
     * @return the result of the comparison
     */
    std::weak_ordering operator<=>(const WifiSchedPrecedence<Prio>& other) const;

    /**
     * Equality operator, needed because equality testing never invokes the spaceship operator
     * and the spaceship operator is non-defaulted.
     *
     * @return whether this object is equal to the given one
     */
    bool operator==(const WifiSchedPrecedence<Prio>&) const = default;
};

/**
 * @ingroup wifi
 *
 * WifiMacQueueSchedulerImpl is a template class enabling the definition of
 * different types of priority values for the container queues. The function to
 * compare priority values can be customized as well.
 */
template <class Priority, class Compare = std::less<Priority>>
class WifiMacQueueSchedulerImpl : public WifiMacQueueScheduler
{
  public:
    /// allow test classes access
    friend class ::WifiMacQueueDropOldestTest;
    friend class ::WifiMacQueueFlushTest;

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor
     */
    WifiMacQueueSchedulerImpl();

    /// drop policy
    enum DropPolicy
    {
        DROP_NEWEST,
        DROP_OLDEST
    };

    /** @copydoc ns3::WifiMacQueueScheduler::SetWifiMac */
    void SetWifiMac(Ptr<WifiMac> mac) override;
    /** @copydoc ns3::WifiMacQueueScheduler::SetWifiMacQueue */
    void SetWifiMacQueue(AcIndex ac, Ptr<WifiMacQueue> queue) override;
    /** @copydoc ns3::WifiMacQueueScheduler::GetNext(AcIndex,std::optional<linkId_t>,
     *           const WifiQueueSchedulerLinkMask&) */
    std::optional<WifiContainerQueueId> GetNext(
        AcIndex ac,
        std::optional<linkId_t> linkId,
        const WifiQueueSchedulerLinkMask& ignoredReasons = {}) final;
    /**
     *  @copydoc ns3::WifiMacQueueScheduler::GetNext(AcIndex,std::optional<linkId_t>,
     *           const WifiContainerQueueId&,const WifiQueueSchedulerLinkMask&)
     */
    std::optional<WifiContainerQueueId> GetNext(
        AcIndex ac,
        std::optional<linkId_t> linkId,
        const WifiContainerQueueId& prevQueueId,
        const WifiQueueSchedulerLinkMask& ignoredReasons = {}) final;
    /** @copydoc ns3::WifiMacQueueScheduler::GetLinkIds */
    std::list<linkId_t> GetLinkIds(AcIndex ac,
                                   Ptr<const WifiMpdu> mpdu,
                                   const WifiQueueSchedulerLinkMask& ignoredReasons) final;
    /** @copydoc ns3::WifiMacQueueScheduler::BlockQueues */
    void BlockQueues(WifiQueueBlockedReason reason,
                     AcIndex ac,
                     const std::list<WifiContainerQueueType>& types,
                     const Mac48Address& rxAddress,
                     const Mac48Address& txAddress,
                     const std::set<uint8_t>& tids,
                     const std::set<uint8_t>& linkIds) final;
    /** @copydoc ns3::WifiMacQueueScheduler::UnblockQueues */
    void UnblockQueues(WifiQueueBlockedReason reason,
                       AcIndex ac,
                       const std::list<WifiContainerQueueType>& types,
                       const Mac48Address& rxAddress,
                       const Mac48Address& txAddress,
                       const std::set<uint8_t>& tids,
                       const std::set<uint8_t>& linkIds) final;
    /** @copydoc ns3::WifiMacQueueScheduler::BlockAllQueues */
    void BlockAllQueues(WifiQueueBlockedReason reason,
                        const std::set<uint8_t>& linkIds,
                        const std::set<WifiRcvAddr>& addrTypes) final;
    /** @copydoc ns3::WifiMacQueueScheduler::UnblockAllQueues */
    void UnblockAllQueues(WifiQueueBlockedReason reason,
                          const std::set<uint8_t>& linkIds,
                          const std::set<WifiRcvAddr>& addrTypes) final;
    /** @copydoc ns3::WifiMacQueueScheduler::GetAllQueuesBlockedOnLink */
    bool GetAllQueuesBlockedOnLink(uint8_t linkId,
                                   WifiRcvAddr addrType,
                                   WifiQueueBlockedReason reason) final;
    /** @copydoc ns3::WifiMacQueueScheduler::GetQueueLinkMask */
    std::optional<WifiQueueSchedulerLinkMask> GetQueueLinkMask(AcIndex ac,
                                                               const WifiContainerQueueId& queueId,
                                                               linkId_t linkId) const final;
    /** @copydoc ns3::WifiMacQueueScheduler::IsQueueEligible */
    bool IsQueueEligible(AcIndex ac,
                         const WifiContainerQueueId& queueId,
                         std::optional<linkId_t> linkId,
                         const WifiQueueSchedulerLinkMask& ignoredReasons) const final;
    /** @copydoc ns3::WifiMacQueueScheduler::ResetQueueInfo */
    void ResetQueueInfo(AcIndex ac, const WifiContainerQueueId& queueId) final;
    /** @copydoc ns3::WifiMacQueueScheduler::ChangeQueueIdAddress */
    void ChangeQueueIdAddress(AcIndex ac,
                              const WifiContainerQueueId& queueId,
                              std::optional<Mac48Address> addr1,
                              std::optional<Mac48Address> addr2) final;
    /** @copydoc ns3::WifiMacQueueScheduler::HasToDropBeforeEnqueue */
    Ptr<WifiMpdu> HasToDropBeforeEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu) override;
    /** @copydoc ns3::WifiMacQueueScheduler::NotifyEnqueue */
    void NotifyEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu) final;
    /** @copydoc ns3::WifiMacQueueScheduler::NotifyDequeue */
    void NotifyDequeue(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) final;
    /** @copydoc ns3::WifiMacQueueScheduler::NotifyRemove */
    void NotifyRemove(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) final;

  protected:
    /** @copydoc ns3::Object::DoDispose */
    void DoDispose() override;

    /**
     * Set the priority for the given container queue belonging to the given Access Category.
     *
     * @param ac the Access Category of the container queue
     * @param queueId the ID of the given container queue
     * @param priority the priority value
     */
    void SetPriority(AcIndex ac, const WifiContainerQueueId& queueId, const Priority& priority);

    struct QueueInfo;

    /**
     * Map identifiers (QueueIds) to information associated with container queues.
     *
     * Empty queues shall be kept in this data structure because queue information
     * (such as the set of link IDs) may be configured just once.
     */
    using QueueInfoMap = std::unordered_map<WifiContainerQueueId, QueueInfo>;

    /// typedef for a QueueInfoMap element
    using QueueInfoPair = std::pair<const WifiContainerQueueId, QueueInfo>;

    /**
     * List of container queues sorted in decreasing order of priority.
     *
     * Empty queues shall not be kept in this data structure.
     *
     * @note We cannot store iterators to QueueInfoMap because if rehashing occurs due
     *       to an insertion, all iterators are invalidated. References are not invalidated
     *       instead. Therefore, we store reference wrappers (which can be reassigned).
     */
    using SortedQueues = std::multimap<Priority, std::reference_wrapper<QueueInfoPair>, Compare>;

    /**
     * Information associated with a container queue.
     */
    struct QueueInfo
    {
        std::optional<typename SortedQueues::iterator>
            priorityIt;                                         /**< iterator pointing to the entry
                                                                     for this queue in the sorted list */
        std::map<linkId_t, WifiQueueSchedulerLinkMask> linkIds; /**< Maps ID of each link on which
                                              packets contained in this queue can be sent to a
                                              bitset indicating whether the link is blocked (at
                                              least one bit is non-zero) and for which reason */
    };

    /**
     * Information specific to a wifi MAC queue
     */
    struct PerAcInfo
    {
        SortedQueues sortedQueues;      //!< sorted list of container queues
        QueueInfoMap queueInfoMap;      //!< information associated with container queues
        Ptr<WifiMacQueue> wifiMacQueue; //!< pointer to the WifiMacQueue object
    };

    /**
     * Get a const reference to the sorted list of container queues for the given
     * Access Category.
     *
     * @param ac the given Access Category
     * @return a const reference to the sorted list of container queues for the given Access
     * Category
     */
    const SortedQueues& GetSortedQueues(AcIndex ac) const;

    /**
     * Get the wifi MAC queue associated with the given Access Category.
     *
     * @param ac the given Access Category
     * @return the wifi MAC queue associated with the given Access Category
     */
    Ptr<WifiMacQueue> GetWifiMacQueue(AcIndex ac) const;

  private:
    /**
     * If no information for the container queue used to store the given MPDU of the given
     * Access Category is present in the queue info map, add the information for such a
     * container queue and initialize the list of the IDs of the links over which packets
     * contained in that container queue can be sent.
     *
     * @param ac the given Access Category
     * @param mpdu the given MPDU
     * @return an iterator to the information associated with the container queue used to
     *         store the given MPDU of the given Access Category
     */
    typename QueueInfoMap::iterator InitQueueInfo(AcIndex ac, Ptr<const WifiMpdu> mpdu);

    /**
     * Get the next queue to serve. The search starts from the given one. The returned queue is
     * guaranteed to contain at least an MPDU whose lifetime has not expired. Queues containing
     * MPDUs that cannot be sent over the given link, if any, or on any link, otherwise, for a
     * blocking reason (that has not to be ignored) are skipped.
     *
     * @param ac the Access Category that we want to serve
     * @param linkId the ID of the link on which MPDUs contained in the returned queue must be
     *               allowed to be sent
     * @param sortedQueuesIt iterator pointing to the queue we start the search from
     * @param ignoredReasons mask of the link blocking reasons to ignore
     * @return the ID of the selected container queue (if any)
     */
    std::optional<WifiContainerQueueId> DoGetNext(AcIndex ac,
                                                  std::optional<linkId_t> linkId,
                                                  typename SortedQueues::iterator sortedQueuesIt,
                                                  const WifiQueueSchedulerLinkMask& ignoredReasons);

    /**
     * Notify the scheduler that the given MPDU has been enqueued by the given Access
     * Category. The container queue in which the MPDU has been enqueued must be
     * assigned a priority value.
     *
     * @param ac the Access Category of the enqueued MPDU
     * @param mpdu the enqueued MPDU
     */
    virtual void DoNotifyEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu) = 0;
    /**
     * Notify the scheduler that the given list of MPDUs have been dequeued by the
     * given Access Category. The container queues which became empty after dequeuing
     * the MPDUs are removed from the sorted list of queues.
     *
     * @param ac the Access Category of the dequeued MPDUs
     * @param mpdus the list of dequeued MPDUs
     */
    virtual void DoNotifyDequeue(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) = 0;
    /**
     * Notify the scheduler that the given list of MPDUs have been removed by the
     * given Access Category. The container queues which became empty after removing
     * the MPDUs are removed from the sorted list of queues.
     *
     * @param ac the Access Category of the removed MPDUs
     * @param mpdus the list of removed MPDUs
     */
    virtual void DoNotifyRemove(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) = 0;

    /**
     * Block or unblock the given set of links for the container queues of the given types and
     * Access Category that hold frames having the given Receiver Address (RA),
     * Transmitter Address (TA) and TID (if needed) for the given reason.
     *
     * @param block true to block the queues, false to unblock
     * @param reason the reason for blocking the queues
     * @param ac the given Access Category
     * @param types the types of the queues to block
     * @param rxAddress the Receiver Address (RA) of the frames
     * @param txAddress the Transmitter Address (TA) of the frames
     * @param tids the TIDs optionally identifying the queues to block
     * @param linkIds set of links to block (empty to block all setup links)
     */
    void DoBlockQueues(bool block,
                       WifiQueueBlockedReason reason,
                       AcIndex ac,
                       const std::list<WifiContainerQueueType>& types,
                       const Mac48Address& rxAddress,
                       const Mac48Address& txAddress,
                       const std::set<uint8_t>& tids,
                       const std::set<uint8_t>& linkIds);

    /**
     * Block or unblock the given set of links for all the container queues of the given receiver
     * address types for the given reason.
     *
     * @param block true to block the queues, false to unblock
     * @param reason the reason for blocking the queues
     * @param addrTypes set of receiver address types (empty to block all types)
     * @param linkIds set of links to block (empty to block all setup links)
     */
    void DoBlockAllQueues(bool block,
                          WifiQueueBlockedReason reason,
                          const std::set<WifiRcvAddr>& addrTypes,
                          const std::set<uint8_t>& linkIds);

    /// Map a given reason to the set of links to be (un)blocked for that reason
    using ReasonLinksMap = std::map<WifiQueueBlockedReason, std::set<uint8_t>>;

    /**
     * When it is requested to block all the queues of given receiver address types, the reason and
     * the IDs of the links to block are stored in the elements of the array corresponding to the
     * receiver address types. This information is used to block queues that will be created
     * afterwards.
     */
    std::array<ReasonLinksMap, static_cast<std::size_t>(WifiRcvAddr::COUNT)> m_blockAllInfo;

    std::vector<PerAcInfo> m_perAcInfo{AC_UNDEF}; //!< vector of per-AC information
    DropPolicy m_dropPolicy;                      //!< Drop behavior of queue
    NS_LOG_TEMPLATE_DECLARE;                      //!< the log component
};

/**
 * Implementation of the templates declared above.
 */

template <class Prio>
std::weak_ordering
WifiSchedPrecedence<Prio>::operator<=>(const WifiSchedPrecedence<Prio>& other) const
{
    // Control queues have the highest precedence
    if (type == WIFI_CTL_QUEUE && other.type != WIFI_CTL_QUEUE)
    {
        return std::weak_ordering::less;
    }
    if (type != WIFI_CTL_QUEUE && other.type == WIFI_CTL_QUEUE)
    {
        return std::weak_ordering::greater;
    }
    // Management queues have the second highest precedence
    if (type == WIFI_MGT_QUEUE && other.type != WIFI_MGT_QUEUE)
    {
        return std::weak_ordering::less;
    }
    if (type != WIFI_MGT_QUEUE && other.type == WIFI_MGT_QUEUE)
    {
        return std::weak_ordering::greater;
    }
    // we get here if both priority values refer to container queues of the same type,
    // hence we can compare the time values.
    return priority <=> other.priority;
}

template <class Priority, class Compare>
WifiMacQueueSchedulerImpl<Priority, Compare>::WifiMacQueueSchedulerImpl()
    : NS_LOG_TEMPLATE_DEFINE("WifiMacQueueScheduler")
{
}

template <class Priority, class Compare>
TypeId
WifiMacQueueSchedulerImpl<Priority, Compare>::GetTypeId()
{
    static TypeId tid =
        TypeId(GetTemplateClassName<WifiMacQueueSchedulerImpl<Priority, Compare>>())
            .SetParent<WifiMacQueueScheduler>()
            .SetGroupName("Wifi")
            .AddAttribute("DropPolicy",
                          "Upon enqueue with full queue, drop oldest (DropOldest) "
                          "or newest (DropNewest) packet",
                          EnumValue(DROP_NEWEST),
                          MakeEnumAccessor<DropPolicy>(
                              &WifiMacQueueSchedulerImpl<Priority, Compare>::m_dropPolicy),
                          MakeEnumChecker(DROP_OLDEST, "DropOldest", DROP_NEWEST, "DropNewest"));
    return tid;
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::DoDispose()
{
    m_perAcInfo.clear();
    WifiMacQueueScheduler::DoDispose();
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::SetWifiMac(Ptr<WifiMac> mac)
{
    for (auto ac : {AC_BE, AC_BK, AC_VI, AC_VO, AC_BE_NQOS, AC_BEACON})
    {
        if (auto queue = mac->GetTxopQueue(ac); queue != nullptr)
        {
            SetWifiMacQueue(ac, queue);
        }
    }
    WifiMacQueueScheduler::SetWifiMac(mac);
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::SetWifiMacQueue(AcIndex ac, Ptr<WifiMacQueue> queue)
{
    NS_LOG_FUNCTION(this << ac << queue);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);
    m_perAcInfo.at(ac).wifiMacQueue = queue;
    WifiMacQueueScheduler::SetWifiMacQueue(ac, queue);
}

template <class Priority, class Compare>
Ptr<WifiMacQueue>
WifiMacQueueSchedulerImpl<Priority, Compare>::GetWifiMacQueue(AcIndex ac) const
{
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);
    return m_perAcInfo.at(ac).wifiMacQueue;
}

template <class Priority, class Compare>
const typename WifiMacQueueSchedulerImpl<Priority, Compare>::SortedQueues&
WifiMacQueueSchedulerImpl<Priority, Compare>::GetSortedQueues(AcIndex ac) const
{
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);
    return m_perAcInfo.at(ac).sortedQueues;
}

template <class Priority, class Compare>
typename WifiMacQueueSchedulerImpl<Priority, Compare>::QueueInfoMap::iterator
WifiMacQueueSchedulerImpl<Priority, Compare>::InitQueueInfo(AcIndex ac, Ptr<const WifiMpdu> mpdu)
{
    NS_LOG_FUNCTION(this << ac << *mpdu);

    auto queueId = WifiMacQueueContainer::GetQueueId(mpdu);
    // insert queueId in the queue info map if not present yet
    auto [queueInfoIt, ret] = m_perAcInfo[ac].queueInfoMap.insert({queueId, QueueInfo()});

    // Initialize/update the set of link IDs depending on the container queue type
    if (GetMac() && GetMac()->GetNLinks() > 1 &&
        mpdu->GetHeader().GetAddr2() == GetMac()->GetAddress())
    {
        // this is an MLD and the TA field of the frame contains the MLD address,
        // which means that the frame can be sent on multiple links
        const auto rxAddr = mpdu->GetHeader().GetAddr1();

        // this assert checks that the RA field also contain an MLD address, unless
        // it contains the broadcast address
        NS_ASSERT_MSG(rxAddr.IsGroup() || GetMac()->GetMldAddress(rxAddr) == rxAddr,
                      "Address 1 (" << rxAddr << ") is not an MLD address");

        // this assert checks that association (ML setup) has been established
        // between sender and receiver (unless the receiver is the broadcast address)
        NS_ASSERT_MSG(GetMac()->CanForwardPacketsTo(rxAddr),
                      "Cannot forward frame to " << rxAddr
                                                 << "; check that the receiver is associated");
        // we have to include all the links in case of broadcast frame (we are an AP)
        // and the links that have been setup with the receiver in case of unicast frame
        for (const auto linkId : GetMac()->GetLinkIds())
        {
            if (rxAddr.IsGroup() ||
                GetMac()->GetWifiRemoteStationManager(linkId)->GetAffiliatedStaAddress(rxAddr))
            {
                // the mask is not modified if linkId is already in the map
                auto [it, inserted] = queueInfoIt->second.linkIds.try_emplace(linkId);

                if (inserted)
                {
                    // linkId was not in the map, set the mask if all queues are blocked
                    for (const auto& [reason, linkIds] :
                         m_blockAllInfo[static_cast<std::size_t>(queueId.addrType)])
                    {
                        if (linkIds.contains(linkId))
                        {
                            it->second.set(static_cast<std::size_t>(reason), true);
                        }
                    }
                }
            }
            else
            {
                // this link is no (longer) setup
                queueInfoIt->second.linkIds.erase(linkId);
            }
        }
    }
    else
    {
        // the TA field of the frame contains a link address, which means that the
        // frame can only be sent on the corresponding link
        auto linkId = GetMac() ? GetMac()->GetLinkIdByAddress(mpdu->GetHeader().GetAddr2())
                               : SINGLE_LINK_OP_ID; // make unit test happy
        NS_ASSERT(linkId.has_value());
        auto& linkIdsMap = queueInfoIt->second.linkIds;
        NS_ASSERT_MSG(linkIdsMap.size() <= 1,
                      "At most one link can be associated with this container queue");
        // set the link map to contain one entry corresponding to the computed link ID;
        // unless the link map already contained such an entry (in which case the mask
        // is preserved)
        if (linkIdsMap.empty() || linkIdsMap.cbegin()->first != *linkId)
        {
            WifiQueueSchedulerLinkMask mask;
            for (const auto& [reason, linkIds] :
                 m_blockAllInfo[static_cast<std::size_t>(queueId.addrType)])
            {
                if (linkIds.contains(*linkId))
                {
                    mask.set(static_cast<std::size_t>(reason), true);
                }
            }

            linkIdsMap = {{*linkId, mask}};
        }
    }

    return queueInfoIt;
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::SetPriority(AcIndex ac,
                                                          const WifiContainerQueueId& queueId,
                                                          const Priority& priority)
{
    NS_LOG_FUNCTION(this << ac);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);

    NS_ABORT_MSG_IF(GetWifiMacQueue(ac)->GetNBytes(queueId) == 0,
                    "Cannot set the priority of an empty queue");

    auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);
    NS_ASSERT_MSG(queueInfoIt != m_perAcInfo[ac].queueInfoMap.end(),
                  "No queue info for the given container queue");
    typename SortedQueues::iterator sortedQueuesIt;

    if (queueInfoIt->second.priorityIt.has_value())
    {
        // an element for queueId is present in the set of sorted queues. If the priority
        // has not changed, do nothing. Otherwise, unlink the node containing such element,
        // change the priority and insert it back
        if (queueInfoIt->second.priorityIt.value()->first == priority)
        {
            return;
        }

        auto handle = m_perAcInfo[ac].sortedQueues.extract(queueInfoIt->second.priorityIt.value());
        handle.key() = priority;
        sortedQueuesIt = m_perAcInfo[ac].sortedQueues.insert(std::move(handle));
    }
    else
    {
        // an element for queueId is not present in the set of sorted queues
        sortedQueuesIt = m_perAcInfo[ac].sortedQueues.insert({priority, std::ref(*queueInfoIt)});
    }
    // update the stored iterator
    queueInfoIt->second.priorityIt = sortedQueuesIt;
}

template <class Priority, class Compare>
std::list<linkId_t>
WifiMacQueueSchedulerImpl<Priority, Compare>::GetLinkIds(
    AcIndex ac,
    Ptr<const WifiMpdu> mpdu,
    const WifiQueueSchedulerLinkMask& ignoredReasons)
{
    auto queueInfoIt = InitQueueInfo(ac, mpdu);
    std::list<linkId_t> linkIds;
    const auto consideredReasons = ~ignoredReasons;

    for (const auto& [linkId, mask] : queueInfoIt->second.linkIds)
    {
        if ((mask & consideredReasons).none())
        {
            linkIds.emplace_back(linkId);
        }
    }

    return linkIds;
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::DoBlockQueues(
    bool block,
    WifiQueueBlockedReason reason,
    AcIndex ac,
    const std::list<WifiContainerQueueType>& types,
    const Mac48Address& rxAddress,
    const Mac48Address& txAddress,
    const std::set<uint8_t>& tids,
    const std::set<uint8_t>& linkIds)
{
    std::stringstream ss;
    if (g_log.IsEnabled(ns3::LOG_FUNCTION))
    {
        std::copy(linkIds.cbegin(), linkIds.cend(), std::ostream_iterator<uint16_t>(ss, " "));
    }
    NS_LOG_FUNCTION(this << block << reason << ac << rxAddress << txAddress << ss.str());
    std::list<WifiMacHeader> headers;

    for (const auto queueType : types)
    {
        switch (queueType)
        {
        case WIFI_CTL_QUEUE:
            headers.emplace_back(WIFI_MAC_CTL_BACKREQ);
            break;
        case WIFI_MGT_QUEUE:
            headers.emplace_back(WIFI_MAC_MGT_ACTION);
            break;
        case WIFI_QOSDATA_QUEUE:
            NS_ASSERT_MSG(!tids.empty(),
                          "TID must be specified for queues containing QoS data frames");
            for (const auto tid : tids)
            {
                headers.emplace_back(WIFI_MAC_QOSDATA);
                headers.back().SetQosTid(tid);
            }
            break;
        case WIFI_DATA_QUEUE:
            headers.emplace_back(WIFI_MAC_DATA);
            break;
        }
    }
    for (auto& hdr : headers)
    {
        hdr.SetAddr1(rxAddress);
        hdr.SetAddr2(txAddress);

        auto queueInfoIt = InitQueueInfo(ac, Create<WifiMpdu>(Create<Packet>(), hdr));
        for (auto& [linkId, mask] : queueInfoIt->second.linkIds)
        {
            if (linkIds.empty() || linkIds.contains(linkId))
            {
                mask.set(static_cast<std::size_t>(reason), block);
            }
        }
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::BlockQueues(
    WifiQueueBlockedReason reason,
    AcIndex ac,
    const std::list<WifiContainerQueueType>& types,
    const Mac48Address& rxAddress,
    const Mac48Address& txAddress,
    const std::set<uint8_t>& tids,
    const std::set<uint8_t>& linkIds)
{
    DoBlockQueues(true, reason, ac, types, rxAddress, txAddress, tids, linkIds);
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::UnblockQueues(
    WifiQueueBlockedReason reason,
    AcIndex ac,
    const std::list<WifiContainerQueueType>& types,
    const Mac48Address& rxAddress,
    const Mac48Address& txAddress,
    const std::set<uint8_t>& tids,
    const std::set<uint8_t>& linkIds)
{
    DoBlockQueues(false, reason, ac, types, rxAddress, txAddress, tids, linkIds);
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::DoBlockAllQueues(
    bool block,
    WifiQueueBlockedReason reason,
    const std::set<WifiRcvAddr>& addrTypes,
    const std::set<uint8_t>& linkIds)
{
    const auto acList =
        GetMac()->GetQosSupported() ? edcaAcIndices : std::list<AcIndex>{AC_BE_NQOS};
    for (const auto ac : acList)
    {
        for (auto& [queueId, queueInfo] : m_perAcInfo[ac].queueInfoMap)
        {
            if (addrTypes.empty() || addrTypes.contains(queueId.addrType))
            {
                for (auto& [linkId, mask] : queueInfo.linkIds)
                {
                    if (linkIds.empty() || linkIds.contains(linkId))
                    {
                        mask.set(static_cast<std::size_t>(reason), block);
                    }
                }
            }
        }
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::BlockAllQueues(WifiQueueBlockedReason reason,
                                                             const std::set<uint8_t>& linkIds,
                                                             const std::set<WifiRcvAddr>& addrTypes)
{
    DoBlockAllQueues(true, reason, addrTypes, linkIds);

    const auto rcvAddrTypes =
        (addrTypes.empty()
             ? std::set{WifiRcvAddr::UNICAST, WifiRcvAddr::BROADCAST, WifiRcvAddr::GROUPCAST}
             : addrTypes);

    for (const auto addrType : rcvAddrTypes)
    {
        const auto index = static_cast<std::size_t>(addrType);
        if (linkIds.empty())
        {
            m_blockAllInfo[index][reason] = GetMac()->GetLinkIds(); // all links blocked
        }
        else
        {
            m_blockAllInfo[index][reason].merge(std::set{linkIds});
        }
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::UnblockAllQueues(
    WifiQueueBlockedReason reason,
    const std::set<uint8_t>& linkIds,
    const std::set<WifiRcvAddr>& addrTypes)
{
    DoBlockAllQueues(false, reason, addrTypes, linkIds);

    const auto rcvAddrTypes =
        (addrTypes.empty()
             ? std::set{WifiRcvAddr::UNICAST, WifiRcvAddr::BROADCAST, WifiRcvAddr::GROUPCAST}
             : addrTypes);

    for (const auto addrType : rcvAddrTypes)
    {
        auto& blockAllInfo = m_blockAllInfo[static_cast<std::size_t>(addrType)];
        auto infoIt = blockAllInfo.find(reason);

        if (infoIt == blockAllInfo.end())
        {
            continue; // all queues were not blocked for the given reason
        }
        std::erase_if(infoIt->second,
                      [&](uint8_t id) { return linkIds.empty() || linkIds.contains(id); });

        if (infoIt->second.empty())
        {
            // no more links blocked for the given reason
            blockAllInfo.erase(infoIt);
        }
    }
}

template <class Priority, class Compare>
bool
WifiMacQueueSchedulerImpl<Priority, Compare>::GetAllQueuesBlockedOnLink(
    uint8_t linkId,
    WifiRcvAddr addrType,
    WifiQueueBlockedReason reason)
{
    const auto rcvAddrTypes =
        (addrType == WifiRcvAddr::COUNT
             ? std::set{WifiRcvAddr::UNICAST, WifiRcvAddr::BROADCAST, WifiRcvAddr::GROUPCAST}
             : std::set{addrType});

    return std::all_of(
        rcvAddrTypes.cbegin(),
        rcvAddrTypes.cend(),
        // lambda returning whether all the container queues of the given receiver address type are
        // blocked for the given reason (or for any reason)
        [=, this](const auto rcvAddrType) {
            for (const auto& [r, linkIds] : m_blockAllInfo[static_cast<std::size_t>(rcvAddrType)])
            {
                if ((reason == WifiQueueBlockedReason::REASONS_COUNT || reason == r) &&
                    linkIds.contains(linkId))
                {
                    return true;
                }
            }
            return false;
        });
}

template <class Priority, class Compare>
std::optional<WifiQueueSchedulerLinkMask>
WifiMacQueueSchedulerImpl<Priority, Compare>::GetQueueLinkMask(AcIndex ac,
                                                               const WifiContainerQueueId& queueId,
                                                               linkId_t linkId) const
{
    NS_LOG_FUNCTION(this << ac << queueId << linkId);

    const auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);

    if (queueInfoIt == m_perAcInfo[ac].queueInfoMap.cend())
    {
        // the given container queue does not exist
        return std::nullopt;
    }

    const auto& linkIds = queueInfoIt->second.linkIds;
    if (const auto linkIt = linkIds.find(linkId); linkIt != linkIds.cend())
    {
        return linkIt->second;
    }

    return std::nullopt;
}

template <class Priority, class Compare>
bool
WifiMacQueueSchedulerImpl<Priority, Compare>::IsQueueEligible(
    AcIndex ac,
    const WifiContainerQueueId& queueId,
    std::optional<linkId_t> linkId,
    const WifiQueueSchedulerLinkMask& ignoredReasons) const
{
    NS_LOG_FUNCTION(this << ac << queueId << linkId << ignoredReasons);

    if (ignoredReasons.all())
    {
        return true;
    }

    if (const auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);
        queueInfoIt != m_perAcInfo[ac].queueInfoMap.cend())
    {
        return std::any_of(queueInfoIt->second.linkIds.cbegin(),
                           queueInfoIt->second.linkIds.cend(),
                           [&linkId, consideredReasons = ~ignoredReasons](const auto& linkIdMask) {
                               return (!linkId.has_value() || linkId == linkIdMask.first) &&
                                      (linkIdMask.second & consideredReasons).none();
                           });
    }

    return false;
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::ResetQueueInfo(AcIndex ac,
                                                             const WifiContainerQueueId& queueId)
{
    NS_LOG_FUNCTION(this << ac << queueId);

    const auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);
    if (queueInfoIt != m_perAcInfo[ac].queueInfoMap.cend())
    {
        queueInfoIt->second.linkIds.clear();
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::ChangeQueueIdAddress(
    AcIndex ac,
    const WifiContainerQueueId& queueId,
    std::optional<Mac48Address> addr1,
    std::optional<Mac48Address> addr2)
{
    NS_LOG_FUNCTION(this << ac << queueId << addr1 << addr2);

    const auto newQueueId = GetQueueIdWithReplacedAddresses(queueId, addr1, addr2);
    if (queueId == newQueueId)
    {
        return; // new addresses are equal to current addresses
    }

    auto queueInfoPairIt = m_perAcInfo[ac].queueInfoMap.find(queueId);

    if (queueInfoPairIt == m_perAcInfo[ac].queueInfoMap.end())
    {
        return; // queue not found, do nothing
    }

    // extract the element, change the address of the queue ID and re-insert
    auto nh = m_perAcInfo[ac].queueInfoMap.extract(queueInfoPairIt);
    nh.key() = newQueueId;
    const auto ret = m_perAcInfo[ac].queueInfoMap.insert(std::move(nh));
    NS_ASSERT(ret.inserted);
    // update the reference to the queue info in the sorted list
    if (auto& queueInfo = ret.position->second; queueInfo.priorityIt.has_value())
    {
        queueInfo.priorityIt.value()->second = std::ref(*ret.position);
    }
}

template <class Priority, class Compare>
std::optional<WifiContainerQueueId>
WifiMacQueueSchedulerImpl<Priority, Compare>::GetNext(
    AcIndex ac,
    std::optional<linkId_t> linkId,
    const WifiQueueSchedulerLinkMask& ignoredReasons)
{
    NS_LOG_FUNCTION(this << ac << linkId.has_value() << ignoredReasons);
    return DoGetNext(ac, linkId, m_perAcInfo[ac].sortedQueues.begin(), ignoredReasons);
}

template <class Priority, class Compare>
std::optional<WifiContainerQueueId>
WifiMacQueueSchedulerImpl<Priority, Compare>::GetNext(
    AcIndex ac,
    std::optional<linkId_t> linkId,
    const WifiContainerQueueId& prevQueueId,
    const WifiQueueSchedulerLinkMask& ignoredReasons)
{
    NS_LOG_FUNCTION(this << ac << linkId.has_value() << ignoredReasons);

    auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(prevQueueId);
    NS_ABORT_IF(queueInfoIt == m_perAcInfo[ac].queueInfoMap.end() ||
                !queueInfoIt->second.priorityIt.has_value());

    auto sortedQueuesIt = queueInfoIt->second.priorityIt.value();
    NS_ABORT_IF(sortedQueuesIt == m_perAcInfo[ac].sortedQueues.end());

    return DoGetNext(ac, linkId, ++sortedQueuesIt, ignoredReasons);
}

template <class Priority, class Compare>
std::optional<WifiContainerQueueId>
WifiMacQueueSchedulerImpl<Priority, Compare>::DoGetNext(
    AcIndex ac,
    std::optional<linkId_t> linkId,
    typename SortedQueues::iterator sortedQueuesIt,
    const WifiQueueSchedulerLinkMask& ignoredReasons)
{
    NS_LOG_FUNCTION(this << ac << linkId.has_value() << ignoredReasons);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);

    while (sortedQueuesIt != m_perAcInfo[ac].sortedQueues.end())
    {
        const auto& queueInfoPair = sortedQueuesIt->second.get();
        const auto queueId = queueInfoPair.first;

        if (IsQueueEligible(ac, queueId, linkId, ignoredReasons))
        {
            // Remove packets with expired lifetime from this queue.
            // In case the queue becomes empty, the queue is removed from the sorted
            // list and sortedQueuesIt is invalidated; thus, store an iterator to the
            // previous queue in the sorted list (if any) to resume the search afterwards.
            std::optional<typename SortedQueues::iterator> prevQueueIt;
            if (sortedQueuesIt != m_perAcInfo[ac].sortedQueues.begin())
            {
                prevQueueIt = std::prev(sortedQueuesIt);
            }

            GetWifiMacQueue(ac)->ExtractExpiredMpdus(queueId);

            if (GetWifiMacQueue(ac)->GetNBytes(queueId) == 0)
            {
                auto nextQueueIt = (prevQueueIt.has_value() ? std::next(prevQueueIt.value())
                                                            : m_perAcInfo[ac].sortedQueues.begin());
                // the container queue may be empty but it may not have been removed yet from the
                // sorted list. This may happen because the scheduler is notified after that packets
                // are dequeued and there may be a callback connected to the Dequeue trace source
                // that calls this function. In such a case, nextQueueIt actually points to the same
                // queue as sortedQueuesIt. The iterator is advanced to avoid an infinite loop.
                if (nextQueueIt != m_perAcInfo[ac].sortedQueues.end() &&
                    nextQueueIt->second.get().first == queueId)
                {
                    sortedQueuesIt = std::next(nextQueueIt);
                }
                else
                {
                    sortedQueuesIt = nextQueueIt;
                }
                continue;
            }
            return queueInfoPair.first;
        }

        sortedQueuesIt++;
    }
    return {};
}

template <class Priority, class Compare>
Ptr<WifiMpdu>
WifiMacQueueSchedulerImpl<Priority, Compare>::HasToDropBeforeEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu)
{
    NS_LOG_FUNCTION(this << ac << *mpdu);
    auto queue = GetWifiMacQueue(ac);
    if (queue->QueueBase::GetNPackets() < queue->GetMaxSize().GetValue())
    {
        // the queue is not full, do not drop anything
        return nullptr;
    }

    // Control and management frames should be prioritized
    if (m_dropPolicy == DROP_OLDEST || mpdu->GetHeader().IsCtl() || mpdu->GetHeader().IsMgt())
    {
        for (const auto& [priority, queueInfo] : GetSortedQueues(ac))
        {
            if (queueInfo.get().first.type == WIFI_MGT_QUEUE ||
                queueInfo.get().first.type == WIFI_CTL_QUEUE)
            {
                // do not drop control or management frames
                continue;
            }

            // do not drop frames that are inflight or to be retransmitted
            Ptr<WifiMpdu> item;
            while ((item = queue->PeekByQueueId(queueInfo.get().first,
                                                item,
                                                std::nullopt,
                                                WIFI_QUEUE_SCHED_ALL_REASONS_SET)))
            {
                if (!item->IsInFlight() && !item->GetHeader().IsRetry())
                {
                    NS_LOG_DEBUG("Dropping " << *item);
                    return item;
                }
            }
        }
    }
    NS_LOG_DEBUG("Dropping received MPDU: " << *mpdu);
    return mpdu;
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::NotifyEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu)
{
    NS_LOG_FUNCTION(this << ac << *mpdu);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);

    // add information for the queue storing the MPDU to the queue info map, if not present yet
    auto queueInfoIt = InitQueueInfo(ac, mpdu);

    DoNotifyEnqueue(ac, mpdu);

    if (!queueInfoIt->second.priorityIt.has_value())
    {
        NS_ABORT_MSG(
            "No info for the queue the MPDU was stored into (forgot to call SetPriority()?)");
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::NotifyDequeue(AcIndex ac,
                                                            const std::list<Ptr<WifiMpdu>>& mpdus)
{
    NS_LOG_FUNCTION(this << ac);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);

    DoNotifyDequeue(ac, mpdus);

    std::list<WifiContainerQueueId> queueIds;

    for (const auto& mpdu : mpdus)
    {
        queueIds.push_back(WifiMacQueueContainer::GetQueueId(mpdu));
    }

    for (const auto& queueId : queueIds)
    {
        if (GetWifiMacQueue(ac)->GetNBytes(queueId) == 0)
        {
            // The queue has now become empty and needs to be removed from the sorted
            // list kept by the scheduler
            auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);
            NS_ASSERT(queueInfoIt != m_perAcInfo[ac].queueInfoMap.end());
            if (queueInfoIt->second.priorityIt.has_value())
            {
                m_perAcInfo[ac].sortedQueues.erase(queueInfoIt->second.priorityIt.value());
                queueInfoIt->second.priorityIt.reset();
            }
        }
    }
}

template <class Priority, class Compare>
void
WifiMacQueueSchedulerImpl<Priority, Compare>::NotifyRemove(AcIndex ac,
                                                           const std::list<Ptr<WifiMpdu>>& mpdus)
{
    NS_LOG_FUNCTION(this << ac);
    NS_ASSERT(static_cast<uint8_t>(ac) < AC_UNDEF);

    DoNotifyRemove(ac, mpdus);

    std::list<WifiContainerQueueId> queueIds;

    for (const auto& mpdu : mpdus)
    {
        queueIds.push_back(WifiMacQueueContainer::GetQueueId(mpdu));
    }

    for (const auto& queueId : queueIds)
    {
        if (GetWifiMacQueue(ac)->GetNBytes(queueId) == 0)
        {
            // The queue has now become empty and needs to be removed from the sorted
            // list kept by the scheduler
            auto queueInfoIt = m_perAcInfo[ac].queueInfoMap.find(queueId);
            NS_ASSERT(queueInfoIt != m_perAcInfo[ac].queueInfoMap.end());
            if (queueInfoIt->second.priorityIt.has_value())
            {
                m_perAcInfo[ac].sortedQueues.erase(queueInfoIt->second.priorityIt.value());
                queueInfoIt->second.priorityIt.reset();
            }
        }
    }
}

} // namespace ns3

#endif /* WIFI_MAC_QUEUE_SCHEDULER_IMPL_H */
