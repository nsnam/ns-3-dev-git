/*
 * Copyright (c) 2025 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#ifndef COMMON_INFO_RECONFIGURATION_MLE_H
#define COMMON_INFO_RECONFIGURATION_MLE_H

#include "ns3/buffer.h"
#include "ns3/mac48-address.h"
#include "ns3/wifi-export.h"

#include <cstdint>
#include <optional>
#include <ostream>

namespace ns3
{

/**
 * Common Info field of Multi-link Element Reconfiguration variant.
 * IEEE 802.11bn D2.2 9.4.2.323.4
 */
struct WIFI_EXPORT CommonInfoReconfigurationMle
{
    /**
     * Reconfiguration Operation Type subfield values
     * See IEEE 802.11bn D2.2 Table 9-469
     */
    enum class ReconfigOpType : uint8_t
    {
        AP_REMOVAL = 0,
        OPERATION_PARAMETER_UPDATE = 1,
        ADD_LINK = 2,
        DELETE_LINK = 3,
        NSTR_STATUS_UPDATE = 4,
        UHR_OPERATING_MODE_AND_PARAMETERS_UPDATE = 5,
        DELETE_ST_PREPARATION = 6,
        LINK_DISABLEMENT_AT_TARGET_AP_MLD = 7,
    };

    std::optional<Mac48Address> m_mldMacAddress;         ///< MLD MAC Address
    std::optional<Mac48Address> m_targetApMldMacAddress; ///< Target AP MLD MAC Address

    /**
     * Get the Presence Bitmap subfield of the Common Info field
     *
     * @return the Presence Bitmap subfield of the Common Info field
     */
    uint16_t GetPresenceBitmap() const;

    /**
     * Get the size of the serialized Common Info field
     *
     * @return the size of the serialized Common Info field
     */
    uint8_t GetSize() const;

    /**
     * Serialize the Common Info field
     *
     * @param start iterator pointing to where the Common Info field should be written to
     */
    void Serialize(Buffer::Iterator& start) const;

    /**
     * Deserialize the Common Info field
     *
     * @param start iterator pointing to where the Common Info field should be read from
     * @param presence the value of the Presence Bitmap field indicating which subfields
     *                 are present in the Common Info field
     * @return the number of bytes read
     */
    uint8_t Deserialize(Buffer::Iterator start, uint16_t presence);

    /**
     * Print the Common Info field.
     *
     * @param os the output stream
     */
    void Print(std::ostream& os) const;
};

} // namespace ns3

#endif // COMMON_INFO_RECONFIGURATION_MLE_H
