/*
 * Copyright (c) 2024 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#include "uhr-configuration.h"

#include "ns3/abort.h"
#include "ns3/log.h"

namespace ns3
{

namespace
{

/**
 * Check whether an OMP Update Timeout can be encoded.
 *
 * IEEE 802.11bn Table 9-bb3 encodes this field as 0 or 2^(6+n) microseconds
 * for n = 1..11 (128 us through 128 TUs).
 *
 * @param timeout the OMP Update Timeout
 * @return true if the timeout can be encoded, false otherwise
 */
bool
IsEncodableOmpUpdateTimeout(const Time& timeout)
{
    // IEEE 802.11bn Table 9-bb3: 0, or 2^(6+n) us with n = 1..11 (128 us .. 128 TUs).
    const auto timeoutUs = timeout.GetMicroSeconds();
    if (timeoutUs == 0)
    {
        return true;
    }
    for (uint8_t n = 1; n <= 11; ++n)
    {
        if (timeoutUs == (static_cast<int64_t>(1) << (6 + n)))
        {
            return true;
        }
    }
    return false;
}

} // namespace

NS_LOG_COMPONENT_DEFINE("UhrConfiguration");

NS_OBJECT_ENSURE_REGISTERED(UhrConfiguration);

UhrConfiguration::UhrConfiguration()
{
    NS_LOG_FUNCTION(this);
}

UhrConfiguration::~UhrConfiguration()
{
    NS_LOG_FUNCTION(this);
}

void
UhrConfiguration::SetOmpUpdateTimeout(const Time& timeout)
{
    NS_ABORT_MSG_UNLESS(IsEncodableOmpUpdateTimeout(timeout),
                        "OmpUpdateTimeout must be 0 or 2^(6+n) us for n = 1..11 "
                        "(128 us, 256 us, 512 us, or 1, 2, 4, 8, 16, 32, 64, 128 TUs), got "
                            << timeout.As(Time::US));
    m_ompUpdateTimeout = timeout;
}

const Time&
UhrConfiguration::GetOmpUpdateTimeout() const
{
    return m_ompUpdateTimeout;
}

TypeId
UhrConfiguration::GetTypeId()
{
    static ns3::TypeId tid =
        ns3::TypeId("ns3::UhrConfiguration")
            .SetParent<Object>()
            .SetGroupName("Wifi")
            .AddConstructor<UhrConfiguration>()
            .AddAttribute(
                "OmpUpdateTimeout",
                "The transition timeout interval that starts at the end of a PPDU carrying the "
                "acknowledgment to an UHR OMP request. "
                "Possible values are 0, 128 us, 256 us, 512 us, or 1, 2, 4, 8, 16, 32, 64, 128 "
                "TUs.",
                TimeValue(MicroSeconds(0)),
                MakeTimeAccessor(&UhrConfiguration::GetOmpUpdateTimeout,
                                 &UhrConfiguration::SetOmpUpdateTimeout),
                MakeTimeChecker());
    return tid;
}

} // namespace ns3
