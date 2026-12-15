/*
 * Copyright (c) 2022 Universita' degli Studi di Napoli Federico II
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Stefano Avallone <stavallo@unina.it>
 */

#ifndef WIFI_MAC_QUEUE_SCHEDULER_H
#define WIFI_MAC_QUEUE_SCHEDULER_H

#include "qos-utils.h"
#include "wifi-mac-queue-container.h"

#include "ns3/object.h"
#include "ns3/wifi-export.h"

#include <bitset>
#include <initializer_list>
#include <optional>

namespace ns3
{

class WifiMpdu;
class WifiMac;
class WifiMacQueue;

/**
 * @ingroup wifi
 *
 * Enumeration of the reasons to block container queues.
 */
enum class WifiQueueBlockedReason : uint8_t
{
    WAITING_ADDBA_RESP = 0,
    POWER_SAVE_MODE,
    DISASSOCIATION,
    USING_OTHER_EMLSR_LINK,
    WAITING_EMLSR_TRANSITION_DELAY,
    TID_NOT_MAPPED,
    WAIT_UNTIL_DTIM,
    TX_GROUP_AFTER_DTIM,
    REASONS_COUNT
};

/// Bitset identifying the reasons to block individual links for a container queue
using WifiQueueSchedulerLinkMask =
    std::bitset<static_cast<std::size_t>(WifiQueueBlockedReason::REASONS_COUNT)>;

/**
 * Create a link mask with the given blocking reasons set.
 *
 * @param reasons the blocking reasons to set, excluding REASONS_COUNT
 * @return the mask of the given blocking reasons
 */
constexpr WifiQueueSchedulerLinkMask
MakeWifiQueueSchedulerLinkMask(std::initializer_list<WifiQueueBlockedReason> reasons)
{
    unsigned long long bits{0};
    for (const auto reason : reasons)
    {
        bits |= 1ULL << static_cast<std::size_t>(reason);
    }
    return WifiQueueSchedulerLinkMask{bits};
}

/**
 * Mask of queue blocking reasons that are "temporary" and can be ignored, for example, when
 * requesting channel access on a link or determining whether an AP has buffered frames to transmit
 */
constexpr auto WIFI_QUEUE_SCHED_TEMP_REASONS_SET =
    MakeWifiQueueSchedulerLinkMask({WifiQueueBlockedReason::USING_OTHER_EMLSR_LINK,
                                    WifiQueueBlockedReason::WAITING_EMLSR_TRANSITION_DELAY});

/**
 * Mask with all queue blocking reasons set.
 */
constexpr auto WIFI_QUEUE_SCHED_ALL_REASONS_SET = WifiQueueSchedulerLinkMask{~0ULL};

/**
 * @brief Stream insertion operator.
 *
 * @param os the stream
 * @param reason the reason to block container queues
 * @returns a reference to the stream
 */
inline std::ostream&
operator<<(std::ostream& os, WifiQueueBlockedReason reason)
{
    switch (reason)
    {
    case WifiQueueBlockedReason::WAITING_ADDBA_RESP:
        return (os << "WAITING_ADDBA_RESP");
    case WifiQueueBlockedReason::POWER_SAVE_MODE:
        return (os << "POWER_SAVE_MODE");
    case WifiQueueBlockedReason::DISASSOCIATION:
        return (os << "DISASSOCIATION");
    case WifiQueueBlockedReason::USING_OTHER_EMLSR_LINK:
        return (os << "USING_OTHER_EMLSR_LINK");
    case WifiQueueBlockedReason::WAITING_EMLSR_TRANSITION_DELAY:
        return (os << "WAITING_EMLSR_TRANSITION_DELAY");
    case WifiQueueBlockedReason::TID_NOT_MAPPED:
        return (os << "TID_NOT_MAPPED");
    case WifiQueueBlockedReason::WAIT_UNTIL_DTIM:
        return (os << "WAIT_UNTIL_DTIM");
    case WifiQueueBlockedReason::TX_GROUP_AFTER_DTIM:
        return (os << "TX_GROUP_AFTER_DTIM");
    case WifiQueueBlockedReason::REASONS_COUNT:
        return (os << "REASONS_COUNT");
    default:
        NS_ABORT_MSG("Unknown queue blocked reason");
        return (os << "unknown");
    }
}

/**
 * @ingroup wifi
 *
 * WifiMacQueueScheduler is an abstract base class defining the public interface
 * for a wifi MAC queue scheduler.
 */
class WIFI_EXPORT WifiMacQueueScheduler : public Object
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Set the wifi MAC.
     *
     * @param mac the wifi MAC
     */
    virtual void SetWifiMac(Ptr<WifiMac> mac);

    /**
     * Set the Wifi MAC queue associated with the given Access Category.
     *
     * @param ac the Access Category
     * @param queue the Wifi MAC queue
     */
    virtual void SetWifiMacQueue(AcIndex ac, Ptr<WifiMacQueue> queue);

    /**
     * Get the next queue to serve, which is guaranteed to contain at least an MPDU whose lifetime
     * has not expired. Queues containing MPDUs that cannot be sent over the given link, if any, or
     * on any link, otherwise, for a blocking reason (that has not to be ignored) are skipped.
     *
     * @param ac the Access Category that we want to serve
     * @param linkId the ID of the link on which MPDUs contained in the returned queue must be
     *               allowed to be sent
     * @param ignoredReasons mask of the link blocking reasons to ignore
     * @return the ID of the selected container queue (if any)
     */
    virtual std::optional<WifiContainerQueueId> GetNext(
        AcIndex ac,
        std::optional<linkId_t> linkId,
        const WifiQueueSchedulerLinkMask& ignoredReasons = {}) = 0;
    /**
     * Get the next queue to serve after the given one. The returned queue is guaranteed to contain
     * at least an MPDU whose lifetime has not expired. Queues containing MPDUs that cannot be sent
     * over the given link, if any, or on any link, otherwise, for a blocking reason (that has not
     * to be ignored) are skipped.
     *
     * @param ac the Access Category that we want to serve
     * @param linkId the ID of the link on which MPDUs contained in the returned queue must be
     *               allowed to be sent
     * @param prevQueueId the ID of the container queue served previously
     * @param ignoredReasons mask of the link blocking reasons to ignore
     * @return the ID of the selected container queue (if any)
     */
    virtual std::optional<WifiContainerQueueId> GetNext(
        AcIndex ac,
        std::optional<linkId_t> linkId,
        const WifiContainerQueueId& prevQueueId,
        const WifiQueueSchedulerLinkMask& ignoredReasons = {}) = 0;

    /**
     * Get the list of the IDs of the links the given MPDU (belonging to the given
     * Access Category) can be sent over.
     *
     * @param ac the given Access Category
     * @param mpdu the given MPDU
     * @param ignoredReasons mask of the link blocking reasons to ignore
     * @return the list of the IDs of the links the given MPDU can be sent over
     */
    virtual std::list<linkId_t> GetLinkIds(
        AcIndex ac,
        Ptr<const WifiMpdu> mpdu,
        const WifiQueueSchedulerLinkMask& ignoredReasons = {}) = 0;

    /**
     * Block the given set of links for the container queues of the given types and
     * Access Category that hold frames having the given Receiver Address (RA),
     * Transmitter Address (TA) and TID (if needed) for the given reason, such that
     * frames in these queues are not transmitted on the given set of links.
     *
     * @param reason the reason for blocking the queues
     * @param ac the given Access Category
     * @param types the types of the queues to block
     * @param rxAddress the Receiver Address (RA) of the frames
     * @param txAddress the Transmitter Address (TA) of the frames
     * @param tids the TIDs optionally identifying the queues to block
     * @param linkIds set of links to block (empty to block all setup links)
     */
    virtual void BlockQueues(WifiQueueBlockedReason reason,
                             AcIndex ac,
                             const std::list<WifiContainerQueueType>& types,
                             const Mac48Address& rxAddress,
                             const Mac48Address& txAddress,
                             const std::set<uint8_t>& tids = {},
                             const std::set<uint8_t>& linkIds = {}) = 0;
    /**
     * Unblock the given set of links for the container queues of the given types and
     * Access Category that hold frames having the given Receiver Address (RA),
     * Transmitter Address (TA) and TID (if needed) for the given reason, such that
     * frames in these queues can be transmitted on the given set of links.
     *
     * @param reason the reason for unblocking the queues
     * @param ac the given Access Category
     * @param types the types of the queues to unblock
     * @param rxAddress the Receiver Address (RA) of the frames
     * @param txAddress the Transmitter Address (TA) of the frames
     * @param tids the TIDs optionally identifying the queues to unblock
     * @param linkIds set of links to unblock (empty to unblock all setup links)
     */
    virtual void UnblockQueues(WifiQueueBlockedReason reason,
                               AcIndex ac,
                               const std::list<WifiContainerQueueType>& types,
                               const Mac48Address& rxAddress,
                               const Mac48Address& txAddress,
                               const std::set<uint8_t>& tids = {},
                               const std::set<uint8_t>& linkIds = {}) = 0;

    /**
     * Block the given set of links for all the container queues of the given receiver
     * address types for the given reason.
     *
     * @param reason the reason for blocking the queues
     * @param linkIds set of links to block (empty to block all setup links)
     * @param addrTypes set of receiver address types (empty to block all types)
     */
    virtual void BlockAllQueues(WifiQueueBlockedReason reason,
                                const std::set<uint8_t>& linkIds = {},
                                const std::set<WifiRcvAddr>& addrTypes = {}) = 0;

    /**
     * Unblock the given set of links for all the container queues of the given receiver
     * address types for the given reason.
     *
     * @param reason the reason for unblocking the queues
     * @param linkIds set of links to unblock (empty to unblock all setup links)
     * @param addrTypes set of receiver address types (empty to unblock all types)
     */
    virtual void UnblockAllQueues(WifiQueueBlockedReason reason,
                                  const std::set<uint8_t>& linkIds = {},
                                  const std::set<WifiRcvAddr>& addrTypes = {}) = 0;

    /**
     * Return whether all the container queues of the given receiver address type (if different
     * than COUNT, or of any receiver address type, otherwise) are blocked for the given link for
     * the given reason (if different than REASONS_COUNT, or for any reason, otherwise).
     *
     * @param linkId the ID of the given link
     * @param addrType receiver address types (empty to block all types)
     * @param reason the reason to check (if different than REASONS_COUNT)
     * @return whether all the container queues are blocked for the given link
     */
    virtual bool GetAllQueuesBlockedOnLink(
        uint8_t linkId,
        WifiRcvAddr addrType = WifiRcvAddr::COUNT,
        WifiQueueBlockedReason reason = WifiQueueBlockedReason::REASONS_COUNT) = 0;

    /**
     * Get the mask associated with the given container queue indicating whether the given link
     * is blocked and for which reason, provided that the given container queue exists and has
     * a mask for the given link.
     *
     * @param ac the given Access Category
     * @param queueId the ID of the given container queue
     * @param linkId the ID of the given link
     * @return the mask associated with the given container queue for the given link
     */
    virtual std::optional<WifiQueueSchedulerLinkMask> GetQueueLinkMask(
        AcIndex ac,
        const WifiContainerQueueId& queueId,
        linkId_t linkId) const = 0;

    /**
     * Check whether the container queue has an eligible link after applying the ignore mask.
     * When all blocking reasons are ignored, return true without checking for a queue or link
     * entry.
     *
     * @param ac the given Access Category
     * @param queueId the ID of the given container queue
     * @param linkId the link to check, or std::nullopt to check for any eligible link
     * @param ignoredReasons mask of the link blocking reasons to ignore
     * @return true if a matching link has no remaining block, or if all reasons are ignored
     */
    virtual bool IsQueueEligible(AcIndex ac,
                                 const WifiContainerQueueId& queueId,
                                 std::optional<linkId_t> linkId,
                                 const WifiQueueSchedulerLinkMask& ignoredReasons) const = 0;

    /**
     * If a container queue having the given ID exists, reset the information that indicates which
     * links can be used to transmit the packets stored in the container queue and for which reason
     * (if any) transmission on each such links is blocked. Otherwise, do nothing.
     *
     * @param ac the Access Category
     * @param queueId the container queue ID
     */
    virtual void ResetQueueInfo(AcIndex ac, const WifiContainerQueueId& queueId) = 0;

    /**
     * Change the addresses that are part of the given queue ID with the given addresses.
     *
     * @param ac the Access Category
     * @param queueId the given queue ID
     * @param addr1 the address to write in the Address 1 field (if given)
     * @param addr2 the address to write in the Address 2 field (if given)
     */
    virtual void ChangeQueueIdAddress(AcIndex ac,
                                      const WifiContainerQueueId& queueId,
                                      std::optional<Mac48Address> addr1,
                                      std::optional<Mac48Address> addr2) = 0;

    /**
     * Check whether an MPDU has to be dropped before enqueuing the given MPDU.
     *
     * @param ac the Access Category of the MPDU being enqueued
     * @param mpdu the MPDU to enqueue
     * @return a pointer to the MPDU to drop, if any, or a null pointer, otherwise
     */
    virtual Ptr<WifiMpdu> HasToDropBeforeEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu) = 0;
    /**
     * Notify the scheduler that the given MPDU has been enqueued by the given Access
     * Category. The container queue in which the MPDU has been enqueued must be
     * assigned a priority value.
     *
     * @param ac the Access Category of the enqueued MPDU
     * @param mpdu the enqueued MPDU
     */
    virtual void NotifyEnqueue(AcIndex ac, Ptr<WifiMpdu> mpdu) = 0;
    /**
     * Notify the scheduler that the given list of MPDUs have been dequeued by the
     * given Access Category. The container queues which became empty after dequeuing
     * the MPDUs are removed from the sorted list of queues.
     *
     * @param ac the Access Category of the dequeued MPDUs
     * @param mpdus the list of dequeued MPDUs
     */
    virtual void NotifyDequeue(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) = 0;
    /**
     * Notify the scheduler that the given list of MPDUs have been removed by the
     * given Access Category. The container queues which became empty after removing
     * the MPDUs are removed from the sorted list of queues.
     *
     * @param ac the Access Category of the removed MPDUs
     * @param mpdus the list of removed MPDUs
     */
    virtual void NotifyRemove(AcIndex ac, const std::list<Ptr<WifiMpdu>>& mpdus) = 0;

  protected:
    void DoDispose() override;

    /**
     * Get the wifi MAC.
     *
     * @return the wifi MAC
     */
    Ptr<WifiMac> GetMac() const;

  private:
    Ptr<WifiMac> m_mac; //!< MAC layer
};

} // namespace ns3

#endif /* WIFI_MAC_QUEUE_SCHEDULER_H */
