/*
 * Copyright (c) 2024 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#ifndef UHR_CONFIGURATION_H
#define UHR_CONFIGURATION_H

#include "ns3/nstime.h"
#include "ns3/object.h"
#include "ns3/wifi-export.h"

namespace ns3
{

/**
 * @brief UHR configuration
 * @ingroup wifi
 *
 * This object stores UHR configuration information, for use in modifying
 * AP or STA behavior and for constructing UHR-related information elements.
 *
 */
class WIFI_EXPORT UhrConfiguration : public Object
{
  public:
    UhrConfiguration();
    ~UhrConfiguration() override;

    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Set the OMP Update Timeout.
     *
     * IEEE 802.11bn encodes this field as 0 or 2^(6+n) microseconds for n = 1..11
     * (128 us through 128 TUs). Any other value is rejected here.
     *
     * @param timeout the OMP Update Timeout
     */
    void SetOmpUpdateTimeout(const Time& timeout);

    /**
     * @return the OMP Update Timeout
     */
    const Time& GetOmpUpdateTimeout() const;

  private:
    Time m_ompUpdateTimeout; //!< OMP update timeout
};

} // namespace ns3

#endif /* UHR_CONFIGURATION_H */
