/*
 * Copyright (c) 2024 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#ifndef UHR_FRAME_EXCHANGE_MANAGER_H
#define UHR_FRAME_EXCHANGE_MANAGER_H

#include "ns3/eht-frame-exchange-manager.h"
#include "ns3/wifi-export.h"

#include <variant>

namespace ns3
{

class UhrLinkReconfigurationRequest;
class UhrLinkReconfigurationResponse;
class UhrLinkReconfigurationNotify;

/**
 * @ingroup wifi
 *
 * UhrFrameExchangeManager handles the frame exchange sequences
 * for UHR stations.
 */
class WIFI_EXPORT UhrFrameExchangeManager : public EhtFrameExchangeManager
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    UhrFrameExchangeManager();
    ~UhrFrameExchangeManager() override;

    /// Typedef for UHR Link Reconfiguration frames
    using UhrLinkReconfigFrame = std::variant<UhrLinkReconfigurationRequest,
                                              UhrLinkReconfigurationResponse,
                                              UhrLinkReconfigurationNotify>;

    /**
     * Send a UHR Link Reconfiguration frame to the given destination.
     *
     * @param dest the MAC address of the receiver
     * @param action the action field value
     * @param frame the UHR Link Reconfiguration frame to send
     * @return the enqueued MPDU carrying the UHR Link Reconfiguration frame
     */
    Ptr<WifiMpdu> EnqueueUhrLinkReconfig(Mac48Address dest,
                                         uint8_t action,
                                         const UhrLinkReconfigFrame& frame);
};

} // namespace ns3

#endif /* UHR_FRAME_EXCHANGE_MANAGER_H */
