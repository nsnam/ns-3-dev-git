/*
 * Copyright (c) 2025 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#include "common-info-reconfiguration-mle.h"

#include "ns3/abort.h"
#include "ns3/address-utils.h"

#include <ostream>

namespace ns3
{

uint16_t
CommonInfoReconfigurationMle::GetPresenceBitmap() const
{
    // IEEE 802.11bn D2.2 Figure 9-1180
    uint16_t presenceBm{0};
    if (m_mldMacAddress.has_value())
    {
        presenceBm |= 0x0001;
    }
    if (m_targetApMldMacAddress.has_value())
    {
        presenceBm |= 0x0010;
    }
    return presenceBm;
}

uint8_t
CommonInfoReconfigurationMle::GetSize() const
{
    uint8_t size = 1; // Common Info Length
    size += (m_mldMacAddress.has_value() ? 6 : 0);
    size += (m_targetApMldMacAddress.has_value() ? 6 : 0);
    return size;
}

void
CommonInfoReconfigurationMle::Serialize(Buffer::Iterator& start) const
{
    start.WriteU8(GetSize()); // Common Info Length
    if (m_mldMacAddress.has_value())
    {
        WriteTo(start, m_mldMacAddress.value());
    }
    if (m_targetApMldMacAddress.has_value())
    {
        WriteTo(start, m_targetApMldMacAddress.value());
    }
}

uint8_t
CommonInfoReconfigurationMle::Deserialize(Buffer::Iterator start, uint16_t presence)
{
    auto i = start;
    auto length = i.ReadU8();
    uint8_t count = 1;

    if (presence & 0x1)
    {
        m_mldMacAddress = Mac48Address();
        ReadFrom(i, *m_mldMacAddress);
        count += 6;
    }
    if (presence & 0x10)
    {
        m_targetApMldMacAddress = Mac48Address();
        ReadFrom(i, *m_targetApMldMacAddress);
        count += 6;
    }
    NS_ABORT_MSG_IF(count != length,
                    "Common Info Length (" << +length
                                           << ") differs "
                                              "from actual number of bytes read ("
                                           << +count << ")");
    return count;
}

void
CommonInfoReconfigurationMle::Print(std::ostream& os) const
{
    os << "Common Info=[";
    bool first{true};
    if (m_mldMacAddress.has_value())
    {
        os << "MLD MAC Address: " << *m_mldMacAddress;
        first = false;
    }
    if (m_targetApMldMacAddress.has_value())
    {
        if (!first)
        {
            os << ", ";
        }
        os << "Target AP MLD MAC Address: " << *m_targetApMldMacAddress;
    }
    os << "]";
}

} // namespace ns3
