/*
 * Copyright (c) 2011 The Boeing Company
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Gary Pei <guangyu.pei@boeing.com>
 */
#include "lr-wpan-error-model.h"

#include "ns3/log.h"

#include <cmath>

namespace ns3
{
namespace lrwpan
{

NS_LOG_COMPONENT_DEFINE("LrWpanErrorModel");
NS_OBJECT_ENSURE_REGISTERED(LrWpanErrorModel);

TypeId
LrWpanErrorModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::lrwpan::LrWpanErrorModel")
                            .AddDeprecatedName("ns3::LrWpanErrorModel")
                            .SetParent<Object>()
                            .SetGroupName("LrWpan")
                            .AddConstructor<LrWpanErrorModel>();
    return tid;
}

LrWpanErrorModel::LrWpanErrorModel()
{
    m_binomialCoefficients[0] = 1;
    m_binomialCoefficients[1] = -16;
    m_binomialCoefficients[2] = 120;
    m_binomialCoefficients[3] = -560;
    m_binomialCoefficients[4] = 1820;
    m_binomialCoefficients[5] = -4368;
    m_binomialCoefficients[6] = 8008;
    m_binomialCoefficients[7] = -11440;
    m_binomialCoefficients[8] = 12870;
    m_binomialCoefficients[9] = -11440;
    m_binomialCoefficients[10] = 8008;
    m_binomialCoefficients[11] = -4368;
    m_binomialCoefficients[12] = 1820;
    m_binomialCoefficients[13] = -560;
    m_binomialCoefficients[14] = 120;
    m_binomialCoefficients[15] = -16;
    m_binomialCoefficients[16] = 1;
}

double
LrWpanErrorModel::GetChunkSuccessRateOQPSK(double snr,
                                           uint32_t nbits,
                                           double chipRate,
                                           double symbolRate) const
{
    double ber = 0.0;

    // The symbol energy to noise power spectral density ratio (Es/N0). The 0.625 factor
    // is the equivalent noise bandwidth of the chip matched filter as a fraction of the
    // chip rate, assuming half-sine pulse shaping. Equation (E.9) gives this conversion
    // per bit (Eb/N0 = 0.625 * Rc / Rb * SNR). The ratio obtained per unit of SNR is 20
    // in the 2450 MHz band and 10 in the 868 MHz and 915 MHz bands.
    double esN0 = (0.625 * chipRate / symbolRate) * snr;

    for (uint32_t k = 2; k <= 16; k++)
    {
        ber += m_binomialCoefficients[k] * exp(esN0 * (1.0 / k - 1.0));
    }

    ber = ber * 8.0 / 15.0 / 16.0;

    ber = std::min(ber, 1.0);
    double retval = pow(1.0 - ber, nbits);
    return retval;
}

double
LrWpanErrorModel::GetChunkSuccessRateBPSK(double snr,
                                          uint32_t nbits,
                                          double chipRate,
                                          double symbolRate) const
{
    // The bit energy to noise power spectral density ratio (Eb/N0). The 0.75 factor is
    // the equivalent noise bandwidth of the chip matched filter as a fraction of the
    // chip rate, assuming raised cosine pulse shaping. A single bit is transmitted per
    // symbol in these PHYs, therefore the bit rate is equal to the symbol rate. The
    // ratio obtained per unit of SNR is 11.25 in the 868 MHz and 915 MHz bands.
    double ebN0 = (0.75 * chipRate / symbolRate) * snr;

    double ber = 0.5 * exp(-ebN0);

    ber = std::min(ber, 1.0);
    double retval = pow(1.0 - ber, nbits);
    return retval;
}
} // namespace lrwpan
} // namespace ns3
