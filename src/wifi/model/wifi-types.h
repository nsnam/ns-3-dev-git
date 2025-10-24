/*
 * Copyright (c) 2023 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#ifndef WIFI_TYPES_H
#define WIFI_TYPES_H

#include "wifi-phy-band.h"
#include "wifi-standards.h"
#include "wifi-units.h"

#include "ns3/fatal-error.h"
#include "ns3/nstime.h"
#include "ns3/wifi-export.h"

#include <compare>
#include <list>
#include <map>
#include <optional>
#include <ostream>
#include <tuple>
#include <vector>

namespace ns3
{

/**
 * @ingroup wifi
 * Enumeration of the possible channel widths
 */
enum class WifiChannelWidthType : uint8_t
{
    UNKNOWN = 0,
    CW_20MHZ,
    CW_22MHZ,
    CW_5MHZ,
    CW_10MHZ,
    CW_40MHZ,
    CW_80MHZ,
    CW_160MHZ,
    CW_80_PLUS_80MHZ,
    CW_320MHZ,
    CW_2160MHZ,
    MAX,
};

/**
 * @ingroup wifi
 * The type of an MPDU.
 */
enum MpduType
{
    /** The MPDU is not part of an A-MPDU */
    NORMAL_MPDU,
    /** The MPDU is a single MPDU */
    SINGLE_MPDU,
    /** The MPDU is the first aggregate in an A-MPDU with multiple MPDUs, but is not the last
     * aggregate */
    FIRST_MPDU_IN_AGGREGATE,
    /** The MPDU is part of an A-MPDU with multiple MPDUs, but is neither the first nor the last
     * aggregate */
    MIDDLE_MPDU_IN_AGGREGATE,
    /** The MPDU is the last aggregate in an A-MPDU with multiple MPDUs */
    LAST_MPDU_IN_AGGREGATE
};

/// SignalNoiseDbm structure
struct WIFI_EXPORT SignalNoiseDbm
{
    dBm_u signal; ///< signal strength
    dBm_u noise;  ///< noise power
};

/// MpduInfo structure
struct WIFI_EXPORT MpduInfo
{
    MpduType type{};          ///< type of MPDU
    uint32_t mpduRefNumber{}; ///< MPDU ref number
};

/// RxSignalInfo structure containing info on the received signal
struct WIFI_EXPORT RxSignalInfo
{
    double snr; ///< SNR in linear scale
    dBm_u rssi; ///< RSSI
};

/**
 * Struct defining a frequency range between minFrequency (MHz) and maxFrequency (MHz).
 */
struct WIFI_EXPORT FrequencyRange
{
    MHz_u minFrequency{0.0}; ///< the minimum frequency
    MHz_u maxFrequency{0.0}; ///< the maximum frequency

    /**
     * @brief spaceship operator.
     *
     * @param range the frequency range
     * @returns -1 if the provided range is located at a lower minimum frequency, 0 if the provided
     * range is identical or 1 if the provided range is located at a higher minimum frequency
     */
    auto operator<=>(const FrequencyRange& range) const = default;
};

/**
 * Serialize FrequencyRange values to ostream (human-readable).
 *
 * @param os the output stream
 * @param freqRange the FrequencyRange
 *
 * @return std::ostream
 */
inline std::ostream&
operator<<(std::ostream& os, const FrequencyRange& freqRange)
{
    os << "[" << freqRange.minFrequency << " MHz - " << freqRange.maxFrequency << " MHz]";
    return os;
}

/// Identifier for the frequency range covering the whole wifi spectrum
constexpr FrequencyRange WHOLE_WIFI_SPECTRUM = {2401, 7125};

/// Identifier for the frequency range covering the wifi spectrum in the 2.4 GHz band
constexpr FrequencyRange WIFI_SPECTRUM_2_4_GHZ = {2401, 2483};

/// Identifier for the frequency range covering the wifi spectrum in the 5 GHz band
constexpr FrequencyRange WIFI_SPECTRUM_5_GHZ = {5170, 5915};

/// Identifier for the frequency range covering the wifi spectrum in the 6 GHz band
constexpr FrequencyRange WIFI_SPECTRUM_6_GHZ = {5945, 7125};

/**
 * Struct defining the configuration of a wifi channel, which can be made of one or multiple
 * channel segments.
 */
struct WIFI_EXPORT WifiChannelConfig
{
    /// a channel segment, as a struct without units for channel width (to be deprecated when using
    /// strong types)
    struct WIFI_EXPORT SegmentWithoutUnits
    {
        uint8_t number{};                            ///< channel number
        MHz_u width{};                               ///< channel width in MHz
        WifiPhyBand band{WIFI_PHY_BAND_UNSPECIFIED}; ///< PHY band
        uint8_t p20Index{};                          ///< primary20 index

        /**
         * Constructor.
         *
         * @param n the channel number
         * @param w the channel width
         * @param b the PHY band
         * @param i the primary20 index
         */
        SegmentWithoutUnits(uint8_t n, MHz_u w, WifiPhyBand b, uint8_t i)
            : number(n),
              width(w),
              band(b),
              p20Index(i)
        {
        }
    };

    /// a channel segment, as a struct with units for channel width
    struct WIFI_EXPORT Segment
    {
        uint8_t number{};                            ///< channel number
        MHz_u width{};                               ///< channel width
        WifiPhyBand band{WIFI_PHY_BAND_UNSPECIFIED}; ///< PHY band
        uint8_t p20Index{};                          ///< primary20 index

        /**
         * Constructor.
         *
         * @param n the channel number
         * @param w the channel width
         * @param b the PHY band
         * @param i the primary20 index
         */
        Segment(uint8_t n, MHz_u w, WifiPhyBand b, uint8_t i)
            : number(n),
              width(w),
              band(b),
              p20Index(i)
        {
        }

        /**
         * Converting constructor (to be deprecated when using strong types)
         *
         * @param s a channel segment as a struct without units for channel width
         */
        Segment(const SegmentWithoutUnits& s)
            : number(s.number),
              width(MHz_u{s.width}),
              band(s.band),
              p20Index(s.p20Index)
        {
        }

        /**
         * Three-way comparison operator
         *
         * @param rhs right hand side
         * @return deduced comparison type
         */
        auto operator<=>(const Segment& rhs) const = default;
    };

    std::vector<Segment> segments; ///< channel config

    WifiChannelConfig() = default;

    /**
     * Construct a channel config from a channel segment
     *
     * @param segment the channel segment
     */
    WifiChannelConfig(const Segment& segment)
        : segments(std::vector<Segment>{segment})
    {
    }

    /**
     * Construct a channel config from a segment without units for channel width
     *
     * @param s the segment without units for channel width
     */
    WifiChannelConfig(const SegmentWithoutUnits& s)
        : WifiChannelConfig(Segment(s))
    {
    }

    /// a channel segment, as a tuple without units for channel width (to be deprecated when using
    /// strong types)
    using TupleWithoutUnits = std::tuple<uint64_t /* channel number */,
                                         uint64_t /* channel width in MHz */,
                                         WifiPhyBand /* PHY band */,
                                         uint64_t /* primary20 index*/>;

    /**
     * Construct a channel config from a list of tuples without units for channel width
     *
     * @param tuples the list of tuples without units for channel width
     */
    WifiChannelConfig(const std::list<TupleWithoutUnits>& tuples);

    /**
     * Get the wifi channel config from a WifiPhy::ChannelSettings string
     *
     * @param settings the WifiPhy::ChannelSettings string
     * @param standard the Wi-Fi standard
     * @return the wifi channel config object
     */
    static WifiChannelConfig FromString(const std::string& settings,
                                        WifiStandard standard = WIFI_STANDARD_UNSPECIFIED);

    /// @return a const reference to the first channel segment
    const Segment& front() const
    {
        return segments.front();
    }

    /// @return a reference to the first channel segment
    Segment& front()
    {
        return segments.front();
    }

    /**
     * Three-way comparison operator
     *
     * @param rhs right hand side
     * @return deduced comparison type
     */
    auto operator<=>(const WifiChannelConfig& rhs) const = default;
};

/**
 * The different Resource Unit (RU) types.
 */
enum class RuType : uint8_t
{
    RU_26_TONE = 0,
    RU_52_TONE,
    RU_106_TONE,
    RU_242_TONE,
    RU_484_TONE,
    RU_996_TONE,
    RU_2x996_TONE,
    RU_4x996_TONE,
    RU_TYPE_MAX
};

/**
 * @brief Stream insertion operator.
 *
 * @param os the stream
 * @param ruType the RU type
 * @returns a reference to the stream
 */
inline std::ostream&
operator<<(std::ostream& os, const RuType& ruType)
{
    switch (ruType)
    {
    case RuType::RU_26_TONE:
        os << "26-tones";
        break;
    case RuType::RU_52_TONE:
        os << "52-tones";
        break;
    case RuType::RU_106_TONE:
        os << "106-tones";
        break;
    case RuType::RU_242_TONE:
        os << "242-tones";
        break;
    case RuType::RU_484_TONE:
        os << "484-tones";
        break;
    case RuType::RU_996_TONE:
        os << "996-tones";
        break;
    case RuType::RU_2x996_TONE:
        os << "2x996-tones";
        break;
    case RuType::RU_4x996_TONE:
        os << "4x996-tones";
        break;
    default:
        NS_FATAL_ERROR("Unknown RU type");
    }
    return os;
}

/// (lowest index, highest index) pair defining a subcarrier range
using SubcarrierRange = std::pair<int16_t, int16_t>;

/// a vector of subcarrier ranges defining a subcarrier group
using SubcarrierGroup = std::vector<SubcarrierRange>;

/// (bandwidth, number of tones) pair
using BwTonesPair = std::pair<MHz_u, RuType>;

/// map (bandwidth, number of tones) pairs to the group of subcarrier ranges
using SubcarrierGroups = std::map<BwTonesPair, std::vector<SubcarrierGroup>>;

/**
 * Enumeration for channel access status. The state machine is as follows:
 *
   \verbatim
   ┌──────────────────────────┐      [1]      ┌─────────────┐      [5]         ┌─────────┐
   │ NOT_REQUESTED_NO_BACKOFF ├──────────────►│  REQUESTED  ├─────────────────►│ GRANTED │
   └─▲───┬───────▲────────────┘               └───▲─────────┘                  └────┬────┘
     │   │[2]    │[4]                             │                                 │
     │   │     ┌─┴──────────────────────────┐     │[3]                              │
     │   └────►│ NOT_REQUESTED_WITH_BACKOFF ├─────┘                                 │
     │         └────────────────────────────┘          [6]                          │
     └──────────────────────────────────────────────────────────────────────────────┘
   \endverbatim
 *
 * [1] Channel access is requested (e.g., a packet is queued) and there is no need to generate
 *     a backoff value (e.g., backoff is zero, medium is idle and no other packet is queued)
 * [2] A backoff value is generated. This happens, e.g., when a packet is queued and a backoff
 *     value must be generated because, e.g., medium is busy (in this case, channel access is also
 *     requested, thus the status immediately transitions to REQUESTED [3]), or the channel has been
 *     just released after a TXOP, or the medium gets busy while the backoff is zero and the
 *     ProactiveBackoff attribute of the channel access manager is set to true
 * [3] Channel access is requested (e.g., a packet is queued) before the backoff counter reaches
 *     zero
 * [4] The backoff counter reaches zero and channel access has not been requested
 * [5] The channel access manager grants channel access to the Txop
 * [6] The Txop releases the channel after terminating the TXOP
 */
enum class WifiChannelAccessStatus : uint8_t
{
    NOT_REQUESTED_NO_BACKOFF = 0,
    NOT_REQUESTED_WITH_BACKOFF,
    REQUESTED,
    GRANTED
};

/**
 * Stream insertion operator.
 *
 * @param os the stream
 * @param status the channel access status
 * @returns a reference to the stream
 */
std::ostream& operator<<(std::ostream& os, WifiChannelAccessStatus status);

/// Information fed to the Txop::ChannelAccessStatus trace
struct ChannelAccessStatusTrace
{
    uint8_t linkId{}; ///< link ID
    WifiChannelAccessStatus prevStatus{
        WifiChannelAccessStatus::NOT_REQUESTED_NO_BACKOFF}; ///< previous channel access status
    WifiChannelAccessStatus currStatus{
        WifiChannelAccessStatus::NOT_REQUESTED_NO_BACKOFF}; ///< current channel access status
};

/**
 * Information used to describe the amount of time available for a frame exchange:
 * - <i>limit</i> indicates a limit on the amount of available time, if any, deriving from the TXOP
 *   Limit: this limit equals the TXOP Limit, if the TXOP Limit is non-zero, and has no value,
 *   otherwise. As such, this limit (if any) may be exceeded under the circumstances defined in
 *   Sec. 10.23.2.9 of 802.11-2024
 * - if defined, <i>hardLimit</i> indicates a limit on the amount of available time that cannot be
 *   exceeded. For example, this limit could be a hard limit deriving from other constraints (e.g.,
 *   in-device coexistence issues).
 */
struct WifiAvailTime
{
    std::optional<Time> limit;     ///< the TXOP Limit, if non-zero, or no value, otherwise
    std::optional<Time> hardLimit; ///< maximum amount of available time, which cannot be exceeded

    /**
     * Get the limit to be applied depending on whether the TXOP Limit can be exceeded.
     *
     * @param canExceed whether the TXOP Limit can be exceeded
     * @return if the TXOP Limit can be exceeded, return the hardLimit; if the TXOP cannot be
     *         exceeded, return the minimum between limit and hardLimit, if any has a value, or
     *         no value, otherwise
     */
    std::optional<Time> GetLimit(bool canExceed) const;
};

/**
 * Print the limit on the time available to complete a frame exchange.
 *
 * @param os the stream
 * @param availTime the limit on the time available to complete a frame exchange
 * @return a reference to the stream
 */
inline std::ostream&
operator<<(std::ostream& os, const WifiAvailTime& availTime)
{
    if (!availTime.limit && !availTime.hardLimit)
    {
        return (os << "no limit");
    }

    if (availTime.limit)
    {
        os << "limit=" << *availTime.limit << (availTime.hardLimit ? ", " : "");
    }

    if (availTime.hardLimit)
    {
        os << "hardLimit=" << *availTime.hardLimit;
    }
    return os;
}

} // namespace ns3

#endif /* WIFI_TYPES_H */
