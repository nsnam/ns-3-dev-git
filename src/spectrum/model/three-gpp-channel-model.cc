/*
 * Copyright (c) 2019 SIGNET Lab, Department of Information Engineering,
 * University of Padova
 * Copyright (c) 2015, NYU WIRELESS, Tandon School of Engineering,
 * New York University
 * Copyright (c) 2026, CTTC, Centre Tecnologic de Telecomunicacions de Catalunya
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */
#include "three-gpp-channel-model.h"

#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/geocentric-constant-position-mobility-model.h"
#include "ns3/integer.h"
#include "ns3/log.h"
#include "ns3/mobility-model.h"
#include "ns3/node.h"
#include "ns3/phased-array-model.h"
#include "ns3/pointer.h"
#include "ns3/shuffle.h"
#include "ns3/simulator.h"
#include "ns3/spatial-gaussian-field.h"
#include "ns3/string.h"
#include "ns3/three-gpp-propagation-loss-model.h"
#include "ns3/uinteger.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <random>
#include <utility>

namespace ns3
{
NS_LOG_COMPONENT_DEFINE("ThreeGppChannelModel");

NS_OBJECT_ENSURE_REGISTERED(ThreeGppChannelModel);

/// Conversion factor: degrees to radians
constexpr double DEG2RAD = M_PI / 180.0;

/**
 * LSP, cluster and ray random fields (TR 38.901 Sec. 7.6.3.1), see
 * SpatialGaussianField. Irwin-Hall cells are used because a channel generation
 * draws thousands of field samples of hundreds of cells each.
 */
const SpatialGaussianField kClusterField{SpatialGaussianField::Salt::CHANNEL_PARAMETERS,
                                         SpatialGaussianField::CellGenerator::IrwinHall};

/**
 * Maximum 2D displacement (in meters) allowed for a single channel-consistency update step.
 *
 * This value reflects the TR 38.901 guidance to limit the update displacement to within 1 m.
 * If the effective endpoint displacement exceeds this threshold, ns-3 regenerates the channel
 * parameters (fallback) rather than attempting a consistency update over a larger step.
 */
constexpr double kMaxConsistencyStepMeters = 1.0;

/**
 * Small threshold (in meters) used to treat very small displacements as zero.
 *
 * This avoids triggering channel-consistency updates due to numerical noise when the effective
 * endpoint displacement is negligible.
 */
static constexpr double kNoDisplacementEpsMeters = 1e-6;

/**
 * Weight of a ray power in one dimension, Equation (7.6-6) of TR 38.901.
 *
 * @param x The ray delay, or the scaled absolute offset angle of the ray.
 * @param spread The intra-cluster spread in that dimension.
 * @return exp(-x / spread), or 1 if the spread is zero.
 */
static double
RayPowerWeight(double x, double spread)
{
    return spread > 0 ? std::exp(-x / spread) : 1.0;
}

/// The ray offset angles within a cluster, given for rms angle spread normalized to 1.
/// (Table 7.5-3)
static constexpr std::array offSetAlpha = {
    0.0447, -0.0447, 0.1413, -0.1413, 0.2492, -0.2492, 0.3715, -0.3715, 0.5129, -0.5129,
    0.6797, -0.6797, 0.8844, -0.8844, 1.1481, -1.1481, 1.5195, -1.5195, 2.1551, -2.1551,
};

/**
 * The square root matrix for <em>RMa LOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 2 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_RMa_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0, 0, 0, 1, 0, 0, 0},
    {0, 0, 0, 0, 1, 0, 0},
    {0.01, 0, -0.0519615, 0.73, -0.2, 0.651383, 0},
    {-0.17, -0.02, 0.21362, -0.14, 0.24, 0.142773, 0.909661},
}};

/**
 * The square root matrix for <em>RMa NLOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 2 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no K-factor).
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_RMa_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0.6, 0, -0.11547, 0.791623, 0, 0, 0},
    {0, 0, 0, 0, 1, 0, 0},
    {-0.04, 0, -0.138564, 0.540662, -0.18, 0.809003, 0},
    {-0.25, 0, -0.606218, -0.240013, 0.26, -0.231685, 0.625392},
}};

/**
 * The square root matrix for <em>RMa O2I</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 2 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_RMa_O2I = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {0, 0, 1, 0, 0, 0, 0},
    {0, 0, 0, 1, 0, 0, 0},
    {0, 0, 0, -0.7, 0.714143, 0, 0},
    {0, 0, 0, 0.66, -0.123225, 0.741091, 0},
    {0, 0, 0, 0.47, 0.152631, -0.393194, 0.775373},
}};

/**
 * The square root matrix for <em>UMa LOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMa_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, -0.4, 0.824621, 0, 0, 0, 0},
    {-0.5, 0, 0.242536, 0.83137, 0, 0, 0},
    {-0.5, -0.2, 0.630593, -0.484671, 0.278293, 0, 0},
    {0, 0, -0.242536, 0.672172, 0.642214, 0.27735, 0},
    {-0.8, 0, -0.388057, -0.367926, 0.238537, -3.58949e-15, 0.130931},
}};

/**
 * The square root matrix for <em>UMa NLOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMa_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, 0, 0.916515, 0, 0, 0, 0},
    {-0.6, 0, 0.174574, 0.78072, 0, 0, 0},
    {0, 0, 0.654654, 0.365963, 0.661438, 0, 0},
    {0, 0, -0.545545, 0.762422, 0.118114, 0.327327, 0},
    {-0.4, 0, -0.174574, -0.396459, 0.392138, 0.49099, 0.507445},
}};

/**
 * The square root matrix for <em>UMa O2I</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMa_O2I = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0.2, 0, 0.57735, 0.791623, 0, 0, 0},
    {0, 0, 0.46188, -0.336861, 0.820482, 0, 0},
    {0, 0, -0.69282, 0.252646, 0.493742, 0.460857, 0},
    {0, 0, -0.23094, 0.16843, 0.808554, -0.220827, 0.464515},
}};

/**
 * The square root matrix for <em>UMi LOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMi_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0.5, 0.866025, 0, 0, 0, 0, 0},
    {-0.4, -0.57735, 0.711805, 0, 0, 0, 0},
    {-0.5, 0.057735, 0.468293, 0.726201, 0, 0, 0},
    {-0.4, -0.11547, 0.805464, -0.23482, 0.350363, 0, 0},
    {0, 0, 0, 0.688514, 0.461454, 0.559471, 0},
    {0, 0, 0.280976, 0.231921, -0.490509, 0.11916, 0.782603},
}};

/**
 * The square root matrix for <em>UMi NLOS</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMi_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.7, 0, 0.714143, 0, 0, 0, 0},
    {0, 0, 0, 1, 0, 0, 0},
    {-0.4, 0, 0.168034, 0, 0.90098, 0, 0},
    {0, 0, -0.70014, 0.5, 0.130577, 0.4927, 0},
    {0, 0, 0, 0.5, 0.221981, -0.566238, 0.616522},
}};

/**
 * The square root matrix for <em>UMi O2I</em>, which is generated using the
 * Cholesky decomposition according to table 7.5-6 Part 1 and follows the order
 * of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_UMi_O2I = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0.2, 0, 0.57735, 0.791623, 0, 0, 0},
    {0, 0, 0.46188, -0.336861, 0.820482, 0, 0},
    {0, 0, -0.69282, 0.252646, 0.493742, 0.460857, 0},
    {0, 0, -0.23094, 0.16843, 0.808554, -0.220827, 0.464515},
}};

/**
 * The square root matrix for <em>Indoor-Office LOS</em>, which is generated
 * using the Cholesky decomposition according to table 7.5-6 Part 2 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_office_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0.5, 0.866025, 0, 0, 0, 0, 0},
    {-0.8, -0.11547, 0.588784, 0, 0, 0, 0},
    {-0.4, 0.23094, 0.520847, 0.717903, 0, 0, 0},
    {-0.5, 0.288675, 0.73598, -0.348236, 0.0610847, 0, 0},
    {0.2, -0.11547, 0.418943, 0.541106, 0.219905, 0.655744, 0},
    {0.3, -0.057735, 0.73598, -0.348236, 0.0610847, -0.304997, 0.383375},
}};

/**
 * The square root matrix for <em>Indoor-Office NLOS</em>, which is generated
 * using the Cholesky decomposition according to table 7.5-6 Part 2 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_office_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0, 0, 0.46188, 0.886942, 0, 0, 0},
    {-0.4, 0, -0.23094, 0.120263, 0.878751, 0, 0},
    {0, 0, -0.311769, 0.55697, -0.249198, 0.728344, 0},
    {0, 0, -0.069282, 0.295397, 0.430696, 0.468462, 0.709214},
}};

/**
 * The square root matrix for <em>NTN Dense Urban LOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-1 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_DenseUrban_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, -0.4, 0.824621, 0, 0, 0, 0},
    {-0.5, 0, 0.242536, 0.83137, 0, 0, 0},
    {-0.5, -0.2, 0.630593, -0.484671, 0.278293, 0, 0},
    {0, 0, -0.242536, 0.672172, 0.642214, 0.27735, 0},
    {-0.8, 0, -0.388057, -0.367926, 0.238537, -4.09997e-15, 0.130931},
}};

/**
 * The square root matrix for <em>NTN Dense Urban NLOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-2 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_DenseUrban_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, 0, 0.916515, 0, 0, 0, 0},
    {-0.6, 0, 0.174574, 0.78072, 0, 0, 0},
    {0, 0, 0.654654, 0.365963, 0.661438, 0, 0},
    {0, 0, -0.545545, 0.762422, 0.118114, 0.327327, 0},
    {-0.4, 0, -0.174574, -0.396459, 0.392138, 0.49099, 0.507445},
}};

/**
 * The square root matrix for <em>NTN Urban LOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-3 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_Urban_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, -0.4, 0.824621, 0, 0, 0, 0},
    {-0.5, 0, 0.242536, 0.83137, 0, 0, 0},
    {-0.5, -0.2, 0.630593, -0.484671, 0.278293, 0, 0},
    {0, 0, -0.242536, 0.672172, 0.642214, 0.27735, 0},
    {-0.8, 0, -0.388057, -0.367926, 0.238537, -4.09997e-15, 0.130931},
}};

/**
 * The square root matrix for <em>NTN Urban NLOS S Band</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-4a and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The square root matrix is dependent on the elevation angle, thus requiring a map.
 */
static const std::map<int, std::array<std::array<double, 7>, 7>> sqrtC_NTN_Urban_NLOS_S{
    {10,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.22, 0, 0.9755, 0, 0, 0, 0},
         {-0.48, 0, 0.44531, 0.755843, 0, 0, 0},
         {-0.05, 0, 0.378268, 0.287829, 0.878389, 0, 0},
         {-0.02, 0, 0.702819, 0.261202, 0.0659899, 0.658076, 0},
         {-0.31, 0, -0.0186571, -0.119723, 0.075157, 0.00490036, 0.939971},
     }}},
    {20,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.26, 0, 0.965609, 0, 0, 0, 0},
         {-0.53, 0, 0.333676, 0.77959, 0, 0, 0},
         {-0.04, 0, 0.362051, 0.330933, 0.870518, 0, 0},
         {0, 0, 0.745644, 0.296562, 0.0251532, 0.596183, 0},
         {-0.33, 0, 0.00434959, -0.0851106, 0.164719, 0.0970409, 0.920482},
     }}},
    {30,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.21, 0, 0.977701, 0, 0, 0, 0},
         {-0.52, 0, 0.461081, 0.71903, 0, 0, 0},
         {-0.04, 0, 0.267566, 0.258446, 0.927369, 0, 0},
         {0.01, 0, 0.697657, 0.394314, 0.0558805, 0.595457, 0},
         {-0.33, 0, 0.0211721, -0.0714325, 0.172096, 0.129445, 0.916066},
     }}},
    {40,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.25, 0, 0.968246, 0, 0, 0, 0},
         {-0.52, 0, 0.40279, 0.753233, 0, 0, 0},
         {-0.04, 0, 0.289183, 0.308961, 0.905161, 0, 0},
         {0, 0, 0.702301, 0.367907, 0.0588155, 0.606596, 0},
         {-0.33, 0, 0.00774597, -0.0460946, 0.142297, 0.12059, 0.924189},
     }}},
    {50,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.21, 0, 0.977701, 0, 0, 0, 0},
         {-0.54, 0, 0.497698, 0.678746, 0, 0, 0},
         {-0.03, 0, 0.208346, 0.162221, 0.964042, 0, 0},
         {0.01, 0, 0.656744, 0.43984, 0.105928, 0.603247, 0},
         {-0.38, 0, -0.112304, -0.24944, 0.189268, 0.260623, 0.822813},
     }}},
    {60,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.19, 0, 0.981784, 0, 0, 0, 0},
         {-0.51, 0, 0.502249, 0.698317, 0, 0, 0},
         {-0.05, 0, 0.234777, 0.123989, 0.962812, 0, 0},
         {0.01, 0, 0.663995, 0.388948, 0.0793343, 0.633589, 0},
         {-0.39, 0, -0.228258, -0.27818, 0.216637, 0.199614, 0.794756},
     }}},
    {70,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.19, 0, 0.981784, 0, 0, 0, 0},
         {-0.5, 0, 0.51437, 0.696724, 0, 0, 0},
         {-0.02, 0, 0.220211, 0.138835, 0.965314, 0, 0},
         {-0.02, 0, 0.648004, 0.440184, 0.0267157, 0.620657, 0},
         {-0.37, 0, -0.204016, -0.301497, 0.061519, 0.170584, 0.83528},
     }}},
    {80,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.2, 0, 0.979796, 0, 0, 0, 0},
         {-0.48, 0, 0.483774, 0.731821, 0, 0, 0},
         {-0.01, 0, 0.242908, 0.14715, 0.958771, 0, 0},
         {-0.08, 0, 0.606249, 0.352972, 0.0104276, 0.708071, 0},
         {-0.37, 0, -0.371506, -0.352374, -0.0642556, -0.0272949, 0.772038},
     }}},
    {90,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.2, 0, 0.979796, 0, 0, 0, 0},
         {-0.43, 0, 0.565424, 0.703844, 0, 0, 0},
         {0, 0, 0.244949, 0.101585, 0.964199, 0, 0},
         {-0.12, 0, 0.516434, 0.42111, 0.114833, 0.726894, 0},
         {-0.36, 0, -0.267403, -0.31769, -0.375677, -0.121313, 0.736287},
     }}},
};

/**
 * The square root matrix for <em>NTN Urban NLOS Ka Band</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-4b and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The square root matrix is dependent on the elevation angle, thus requiring a map.
 */
static const std::map<int, std::array<std::array<double, 7>, 7>> sqrtC_NTN_Urban_NLOS_Ka{
    {10,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.21, 0, 0.977701, 0, 0, 0, 0},
         {-0.48, 0, 0.459445, 0.747335, 0, 0, 0},
         {-0.05, 0, 0.377927, 0.28416, 0.879729, 0, 0},
         {-0.02, 0, 0.691213, 0.258017, 0.073265, 0.670734, 0},
         {-0.31, 0, -0.00521632, -0.115615, 0.0788023, 0.00218104, 0.940368},
     }}},
    {20,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.25, 0, 0.968246, 0, 0, 0, 0},
         {-0.52, 0, 0.35115, 0.778648, 0, 0, 0},
         {-0.04, 0, 0.371806, 0.345008, 0.860889, 0, 0},
         {0, 0, 0.743613, 0.281102, 0.0424415, 0.605161, 0},
         {-0.32, 0, 0.0206559, -0.0689057, 0.154832, 0.061865, 0.929852},
     }}},
    {30,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.21, 0, 0.977701, 0, 0, 0, 0},
         {-0.52, 0, 0.450853, 0.725487, 0, 0, 0},
         {-0.04, 0, 0.288023, 0.260989, 0.920504, 0, 0},
         {0.01, 0, 0.697657, 0.386856, 0.0418183, 0.601472, 0},
         {-0.33, 0, 0.0416283, -0.0694268, 0.166137, 0.139937, 0.915075},
     }}},
    {40,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.26, 0, 0.965609, 0, 0, 0, 0},
         {-0.53, 0, 0.395813, 0.749955, 0, 0, 0},
         {-0.04, 0, 0.299914, 0.320139, 0.897754, 0, 0},
         {0.01, 0, 0.696556, 0.372815, 0.0580784, 0.610202, 0},
         {-0.33, 0, 0.0457742, -0.0173584, 0.154417, 0.129332, 0.920941},
     }}},
    {50,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.25, 0, 0.968246, 0, 0, 0, 0},
         {-0.57, 0, 0.420864, 0.705672, 0, 0, 0},
         {-0.03, 0, 0.229797, 0.235501, 0.943839, 0, 0},
         {0.03, 0, 0.679063, 0.384466, 0.0681379, 0.6209, 0},
         {-0.41, 0, -0.147173, -0.229228, 0.270707, 0.293002, 0.773668},
     }}},
    {60,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.2, 0, 0.979796, 0, 0, 0, 0},
         {-0.53, 0, 0.473568, 0.703444, 0, 0, 0},
         {-0.05, 0, 0.204124, 0.109225, 0.971547, 0, 0},
         {0.03, 0, 0.68994, 0.411073, 0.0676935, 0.591202, 0},
         {-0.4, 0, -0.224537, -0.292371, 0.275609, 0.301835, 0.732828},
     }}},
    {70,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.19, 0, 0.981784, 0, 0, 0, 0},
         {-0.5, 0, 0.524555, 0.689088, 0, 0, 0},
         {-0.03, 0, 0.228462, 0.18163, 0.955989, 0, 0},
         {-0.02, 0, 0.637818, 0.428725, 0.00608114, 0.639489, 0},
         {-0.36, 0, -0.18171, -0.282523, 0.106726, 0.123808, 0.854894},
     }}},
    {80,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.2, 0, 0.979796, 0, 0, 0, 0},
         {-0.49, 0, 0.502145, 0.712566, 0, 0, 0},
         {-0.01, 0, 0.232702, 0.151916, 0.960558, 0, 0},
         {-0.05, 0, 0.612372, 0.376106, 0.0206792, 0.693265, 0},
         {-0.37, 0, -0.320475, -0.365405, -0.00376264, 0.0364343, 0.790907},
     }}},
    {90,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.19, 0, 0.981784, 0, 0, 0, 0},
         {-0.38, 0, 0.58852, 0.713613, 0, 0, 0},
         {-0.03, 0, 0.360874, 0.12082, 0.924269, 0, 0},
         {-0.12, 0, 0.526796, 0.34244, 0.0594196, 0.766348, 0},
         {-0.33, 0, -0.257389, -0.24372, -0.257035, -0.176521, 0.817451},
     }}},
};

/**
 * The square root matrix for <em>NTN Suburban LOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-5 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_Suburban_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, -0.4, 0.824621, 0, 0, 0, 0},
    {-0.5, 0, 0.242536, 0.83137, 0, 0, 0},
    {-0.5, -0.2, 0.630593, -0.484671, 0.278293, 0, 0},
    {0, 0, -0.242536, 0.672172, 0.642214, 0.27735, 0},
    {-0.8, 0, -0.388057, -0.367926, 0.238537, -4.09997e-15, 0.130931},
}};

/**
 * The square root matrix for <em>NTN Suburban NLOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-6 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_Suburban_NLOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.4, 0, 0.916515, 0, 0, 0, 0},
    {-0.6, 0, 0.174574, 0.78072, 0, 0, 0},
    {0, 0, 0.654654, 0.365963, 0.661438, 0, 0},
    {0, 0, -0.545545, 0.762422, 0.118114, 0.327327, 0},
    {-0.4, 0, -0.174574, -0.396459, 0.392138, 0.49099, 0.507445},
}};

/**
 * The square root matrix for <em>NTN Rural LOS</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-7 and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA].
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static constexpr std::array<std::array<double, 7>, 7> sqrtC_NTN_Rural_LOS = {{
    {1, 0, 0, 0, 0, 0, 0},
    {0, 1, 0, 0, 0, 0, 0},
    {-0.5, 0, 0.866025, 0, 0, 0, 0},
    {0, 0, 0, 1, 0, 0, 0},
    {0, 0, 0, 0, 1, 0, 0},
    {0.01, 0, -0.0519615, 0.73, -0.2, 0.651383, 0},
    {-0.17, -0.02, 0.21362, -0.14, 0.24, 0.142773, 0.909661},
}};

/**
 * The square root matrix for <em>NTN Rural NLOS S Band</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-8a and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The square root matrix is dependent on the elevation angle, thus requiring a map.
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static const std::map<int, std::array<std::array<double, 7>, 7>> sqrtC_NTN_Rural_NLOS_S{
    {10,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.36, 0, 0.932952, 0, 0, 0, 0},
         {0.45, 0, 0.516639, 0.728412, 0, 0, 0},
         {0.02, 0, 0.329277, 0.371881, 0.867687, 0, 0},
         {-0.06, 0, 0.59853, 0.436258, -0.0324062, 0.668424, 0},
         {-0.07, 0, 0.0373009, 0.305087, -0.0280496, -0.225204, 0.921481},
     }}},
    {20,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.39, 0, 0.920815, 0, 0, 0, 0},
         {0.52, 0, 0.426579, 0.740021, 0, 0, 0},
         {0, 0, 0.347518, -0.0381664, 0.936896, 0, 0},
         {-0.04, 0, 0.710675, 0.172483, 0.116993, 0.670748, 0},
         {-0.17, 0, -0.0394216, 0.115154, 0.243458, -0.0702635, 0.944498},
     }}},
    {30,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.41, 0, 0.912086, 0, 0, 0, 0},
         {0.54, 0, 0.49491, 0.680782, 0, 0, 0},
         {0, 0, 0.350844, -0.152231, 0.923977, 0, 0},
         {-0.04, 0, 0.694672, 0.0702137, 0.0832998, 0.709903, 0},
         {-0.19, 0, -0.0854087, 0.0805978, 0.283811, -0.137441, 0.922318},
     }}},
    {40,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.37, 0, 0.929032, 0, 0, 0, 0},
         {0.53, 0, 0.480177, 0.698949, 0, 0, 0},
         {0.01, 0, 0.434538, 0.00864797, 0.900556, 0, 0},
         {-0.05, 0, 0.765851, -0.0303947, 0.0421641, 0.63896, 0},
         {-0.17, 0, -0.16458, 0.0989022, 0.158081, -0.150425, 0.941602},
     }}},
    {50,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.4, 0, 0.916515, 0, 0, 0, 0},
         {0.55, 0, 0.403703, 0.731111, 0, 0, 0},
         {0.02, 0, 0.499719, -0.0721341, 0.862947, 0, 0},
         {-0.06, 0, 0.835775, -0.156481, 0.0373835, 0.521534, 0},
         {-0.19, 0, -0.301141, 0.145082, 0.144564, -0.0238067, 0.911427},
     }}},
    {60,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.41, 0, 0.912086, 0, 0, 0, 0},
         {0.56, 0, 0.339442, 0.755764, 0, 0, 0},
         {0.02, 0, 0.436582, -0.0256617, 0.899076, 0, 0},
         {-0.07, 0, 0.856608, -0.12116, 0.0715303, 0.491453, 0},
         {-0.2, 0, -0.331109, 0.15136, 0.036082, 0.031313, 0.908391},
     }}},
    {70,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.4, 0, 0.916515, 0, 0, 0, 0},
         {0.56, 0, 0.386246, 0.732949, 0, 0, 0},
         {0.04, 0, 0.573913, -0.0601289, 0.815726, 0, 0},
         {-0.11, 0, 0.813953, -0.0720183, 0.0281118, 0.565158, 0},
         {-0.19, 0, -0.432071, 0.236423, -0.0247788, -0.0557206, 0.847113},
     }}},
    {80,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.46, 0, 0.887919, 0, 0, 0, 0},
         {0.58, 0, 0.469412, 0.665772, 0, 0, 0},
         {0.01, 0, 0.309262, -0.286842, 0.90663, 0, 0},
         {-0.05, 0, 0.762457, -0.268721, -0.0467443, 0.584605, 0},
         {-0.23, 0, -0.580909, 0.399665, 0.0403629, 0.326208, 0.584698},
     }}},
    {90,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.3, 0, 0.953939, 0, 0, 0, 0},
         {0.47, 0, 0.81871, 0.329868, 0, 0, 0},
         {0.06, 0, 0.0712834, -0.595875, 0.797654, 0, 0},
         {-0.1, 0, 0.408831, -0.0233859, 0.0412736, 0.905873, 0},
         {-0.13, 0, -0.407783, 0.439436, -0.0768289, -0.212875, 0.756631},
     }}},
};

/**
 * The square root matrix for <em>NTN Rural NLOS Ka Band</em>, which is generated
 * using the Cholesky decomposition according to 3GPP TR 38.811 v15.4.0 table 6.7.2-8b and follows
 * the order of [SF, K, DS, ASD, ASA, ZSD, ZSA], with an uncorrelated K entry (no
 * K-factor).
 *
 * The square root matrix is dependent on the elevation angle, which acts as the corresponding map's
 * key.
 *
 * The Matlab file to generate the matrices can be found in
 * https://github.com/nyuwireless-unipd/ns3-mmwave/blob/master/src/mmwave/model/BeamFormingMatrix/SqrtMatrix.m
 */
static const std::map<int, std::array<std::array<double, 7>, 7>> sqrtC_NTN_Rural_NLOS_Ka{
    {10,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.36, 0, 0.932952, 0, 0, 0, 0},
         {0.45, 0, 0.527358, 0.72069, 0, 0, 0},
         {0.02, 0, 0.350715, 0.355282, 0.866241, 0, 0},
         {-0.07, 0, 0.562515, 0.478504, 0.0162932, 0.670406, 0},
         {-0.06, 0, 0.0411597, 0.270982, 0.0121094, -0.159927, 0.946336},
     }}},
    {20,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.38, 0, 0.924986, 0, 0, 0, 0},
         {0.52, 0, 0.473088, 0.711188, 0, 0, 0},
         {0, 0, 0.367573, -0.0617198, 0.927944, 0, 0},
         {-0.04, 0, 0.68628, 0.149228, 0.115257, 0.701332, 0},
         {-0.16, 0, -0.0441088, 0.118207, 0.251641, -0.0752458, 0.943131},
     }}},
    {30,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.42, 0, 0.907524, 0, 0, 0, 0},
         {0.54, 0, 0.48131, 0.690464, 0, 0, 0},
         {0, 0, 0.363627, -0.137613, 0.921324, 0, 0},
         {-0.04, 0, 0.686704, 0.117433, 0.104693, 0.708581, 0},
         {-0.19, 0, -0.0438556, 0.0922685, 0.269877, -0.136292, 0.928469},
     }}},
    {40,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.36, 0, 0.932952, 0, 0, 0, 0},
         {0.53, 0, 0.483197, 0.696865, 0, 0, 0},
         {0.01, 0, 0.464761, -0.0285153, 0.88492, 0, 0},
         {-0.05, 0, 0.763169, 0.140255, 0.0562856, 0.626286, 0},
         {-0.16, 0, -0.126051, 0.0942905, 0.195354, -0.217188, 0.92967},
     }}},
    {50,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.39, 0, 0.920815, 0, 0, 0, 0},
         {0.55, 0, 0.406705, 0.729446, 0, 0, 0},
         {0.01, 0, 0.503793, -0.123923, 0.854831, 0, 0},
         {-0.06, 0, 0.821664, -0.207246, 0.0245302, 0.526988, 0},
         {-0.19, 0, -0.254231, 0.10679, 0.190931, -0.0665276, 0.920316},
     }}},
    {60,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.42, 0, 0.907524, 0, 0, 0, 0},
         {0.56, 0, 0.391395, 0.730213, 0, 0, 0},
         {0.02, 0, 0.427978, -0.0393147, 0.902712, 0, 0},
         {-0.06, 0, 0.820694, -0.119986, 0.105509, 0.545281, 0},
         {-0.2, 0, -0.279882, 0.180145, 0.0563477, -0.0121631, 0.919723},
     }}},
    {70,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.36, 0, 0.932952, 0, 0, 0, 0},
         {0.54, 0, 0.519212, 0.662434, 0, 0, 0},
         {0.04, 0, 0.412025, -0.0234416, 0.909992, 0, 0},
         {-0.09, 0, 0.758452, -0.0682296, 0.0214276, 0.64151, 0},
         {-0.17, 0, -0.387158, 0.306169, -0.0291255, -0.109344, 0.845378},
     }}},
    {80,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.44, 0, 0.897998, 0, 0, 0, 0},
         {0.57, 0, 0.43519, 0.696928, 0, 0, 0},
         {0.01, 0, 0.316705, -0.248988, 0.915207, 0, 0},
         {-0.06, 0, 0.805793, -0.296262, -0.0419182, 0.507514, 0},
         {-0.22, 0, -0.497551, 0.289742, 0.0785823, 0.328773, 0.711214},
     }}},
    {90,
     {{
         {1, 0, 0, 0, 0, 0, 0},
         {0, 1, 0, 0, 0, 0, 0},
         {-0.27, 0, 0.96286, 0, 0, 0, 0},
         {0.46, 0, 0.741748, 0.488067, 0, 0, 0},
         {0.04, 0, 0.0735309, -0.374828, 0.923308, 0, 0},
         {-0.08, 0, 0.517624, 0.128779, 0.0795063, 0.838308, 0},
         {-0.11, 0, -0.321646, 0.0802763, -0.131981, -0.193429, 0.907285},
     }}},
};

/**
 * The enumerator used for code clarity when performing parameter assignment in GetThreeGppTable
 */
enum Table3gppParams
{
    uLgDS,
    sigLgDS,
    uLgASD,
    sigLgASD,
    uLgASA,
    sigLgASA,
    uLgZSA,
    sigLgZSA,
    uLgZSD,
    sigLgZSD,
    uK,
    sigK,
    rTau,
    uXpr,
    sigXpr,
    numOfCluster,
    raysPerCluster,
    cDS,
    cASD,
    cASA,
    cZSA,
    perClusterShadowingStd
};

/**
 * The nested map containing the 3GPP value tables for the NTN Dense Urban LOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNDenseUrbanLOS{
    {"S",
     {
         {10, {-7.12, 0.8, -3.06, 0.48, 0.94, 0.7,  0.82, 0.03, -2.52, 0.5, 4.4,
               3.3,   2.5, 24.4,  3.8,  3.0,  20.0, 3.9,  0.0,  11.0,  7.0, 3.0}},
         {20, {-7.28, 0.67, -2.68, 0.36, 0.87, 0.66, 0.5, 0.09, -2.29, 0.53, 9.0,
               6.6,   2.5,  23.6,  4.7,  3.0,  20.0, 3.9, 0.0,  11.0,  7.0,  3.0}},
         {30, {-7.45, 0.68, -2.51, 0.38, 0.92, 0.68, 0.82, 0.05, -2.19, 0.58, 9.3,
               6.1,   2.5,  23.2,  4.6,  3.0,  20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
         {40, {-7.73, 0.66, -2.4, 0.32, 0.79, 0.64, 1.23, 0.03, -2.24, 0.51, 7.9,
               4.0,   2.5,  22.6, 4.9,  3.0,  20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
         {50, {-7.91, 0.62, -2.31, 0.33, 0.72, 0.63, 1.43, 0.06, -2.3, 0.46, 7.4,
               3.0,   2.5,  21.8,  5.7,  3.0,  20.0, 3.9,  0.0,  11.0, 7.0,  3.0}},
         {60, {-8.14, 0.51, -2.2, 0.39, 0.6, 0.54, 1.56, 0.05, -2.48, 0.35, 7.0,
               2.6,   2.5,  20.5, 6.9,  3.0, 20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
         {70, {-8.23, 0.45, -2.0, 0.4, 0.55, 0.52, 1.66, 0.05, -2.64, 0.31, 6.9,
               2.2,   2.5,  19.3, 8.1, 3.0,  20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
         {80, {-8.28, 0.31, -1.64, 0.32, 0.71, 0.53, 1.73, 0.02, -2.68, 0.39, 6.5,
               2.1,   2.5,  17.4,  10.3, 3.0,  20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
         {90, {-8.36, 0.08, -0.63, 0.53, 0.81, 0.62, 1.79, 0.01, -2.61, 0.28, 6.8,
               1.9,   2.5,  12.3,  15.2, 3.0,  20.0, 3.9,  0.0,  11.0,  7.0,  3.0}},
     }},
    {"Ka",
     {
         {10, {-7.43, 0.9, -3.43, 0.54, 0.65, 0.82, 0.82, 0.05, -2.75, 0.55, 6.1,
               2.6,   2.5, 24.7,  2.1,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {20, {-7.62, 0.78, -3.06, 0.41, 0.53, 0.78, 0.47, 0.11, -2.64, 0.64, 13.7,
               6.8,   2.5,  24.4,  2.8,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {30, {-7.76, 0.8, -2.91, 0.42, 0.6, 0.83, 0.8, 0.05, -2.49, 0.69, 12.9,
               6.0,   2.5, 24.4,  2.7,  3.0, 20.0, 1.6, 0.0,  11.0,  7.0,  3.0}},
         {40, {-8.02, 0.72, -2.81, 0.34, 0.43, 0.78, 1.23, 0.04, -2.51, 0.57, 10.3,
               3.3,   2.5,  24.2,  2.7,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {50, {-8.13, 0.61, -2.74, 0.34, 0.36, 0.77, 1.42, 0.1, -2.54, 0.5, 9.2,
               2.2,   2.5,  23.9,  3.1,  3.0,  20.0, 1.6,  0.0, 11.0,  7.0, 3.0}},
         {60, {-8.3, 0.47, -2.72, 0.7, 0.16, 0.84, 1.56, 0.06, -2.71, 0.37, 8.4,
               1.9,  2.5,  23.3,  3.9, 3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {70, {-8.34, 0.39, -2.46, 0.4, 0.18, 0.64, 1.65, 0.07, -2.85, 0.31, 8.0,
               1.5,   2.5,  22.6,  4.8, 3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {80, {-8.39, 0.26, -2.3, 0.78, 0.24, 0.81, 1.73, 0.02, -3.01, 0.45, 7.4,
               1.6,   2.5,  21.2, 6.8,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {90, {-8.45, 0.01, -1.11, 0.51, 0.36, 0.65, 1.79, 0.01, -3.08, 0.27, 7.6,
               1.3,   2.5,  17.6,  12.7, 3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Dense Urban NLOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNDenseUrbanNLOS{
    {"S",
     {
         {10, {-6.84, 0.82, -2.08, 0.87, 1.0, 1.6,  1.0, 0.63, -2.08, 0.58, 0.0,
               0.0,   2.3,  23.8,  4.4,  4.0, 20.0, 3.9, 0.0,  15.0,  7.0,  3.0}},
         {20, {-6.81, 0.61, -1.68, 0.73, 1.44, 0.87, 0.94, 0.65, -1.66, 0.5, 0.0,
               0.0,   2.3,  21.9,  6.3,  4.0,  20.0, 3.9,  0.0,  15.0,  7.0, 3.0}},
         {30, {-6.94, 0.49, -1.46, 0.53, 1.54, 0.64, 1.15, 0.42, -1.48, 0.4, 0.0,
               0.0,   2.3,  19.7,  8.1,  4.0,  20.0, 3.9,  0.0,  15.0,  7.0, 3.0}},
         {40, {-7.14, 0.49, -1.43, 0.5, 1.53, 0.56, 1.35, 0.28, -1.46, 0.37, 0.0,
               0.0,   2.3,  18.1,  9.3, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {50, {-7.34, 0.51, -1.44, 0.58, 1.48, 0.54, 1.44, 0.25, -1.53, 0.47, 0.0,
               0.0,   2.3,  16.3,  11.5, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {60, {-7.53, 0.47, -1.33, 0.49, 1.39, 0.68, 1.56, 0.16, -1.61, 0.43, 0.0,
               0.0,   2.3,  14.0,  13.3, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {70, {-7.67, 0.44, -1.31, 0.65, 1.42, 0.55, 1.64, 0.18, -1.77, 0.5, 0.0,
               0.0,   2.3,  12.1,  14.9, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0, 3.0}},
         {80, {-7.82, 0.42, -1.11, 0.69, 1.38, 0.6,  1.7, 0.09, -1.9, 0.42, 0.0,
               0.0,   2.3,  8.7,   17.0, 4.0,  20.0, 3.9, 0.0,  15.0, 7.0,  3.0}},
         {90, {-7.84, 0.55, -0.11, 0.53, 1.23, 0.6,  1.7, 0.17, -1.99, 0.5, 0.0,
               0.0,   2.3,  6.4,   12.3, 4.0,  20.0, 3.9, 0.0,  15.0,  7.0, 3.0}},
     }},
    {"Ka",
     {
         {10, {-6.86, 0.81, -2.12, 0.94, 1.02, 1.44, 1.01, 0.56, -2.11, 0.59, 0.0,
               0.0,   2.3,  23.7,  4.5,  4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {20, {-6.84, 0.61, -1.74, 0.79, 1.44, 0.77, 0.96, 0.55, -1.69, 0.51, 0.0,
               0.0,   2.3,  21.8,  6.3,  4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {30, {-7.0, 0.56, -1.56, 0.66, 1.48, 0.7,  1.13, 0.43, -1.52, 0.46, 0.0,
               0.0,  2.3,  19.6,  8.2,  4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {40, {-7.21, 0.56, -1.54, 0.63, 1.46, 0.6,  1.3, 0.37, -1.51, 0.43, 0.0,
               0.0,   2.3,  18.0,  9.4,  4.0,  20.0, 3.9, 0.0,  15.0,  7.0,  3.0}},
         {50, {-7.42, 0.57, -1.45, 0.56, 1.4, 0.59, 1.4, 0.32, -1.54, 0.45, 0.0,
               0.0,   2.3,  16.3,  11.5, 4.0, 20.0, 3.9, 0.0,  15.0,  7.0,  3.0}},
         {60, {-7.86, 0.55, -1.64, 0.78, 0.97, 1.27, 1.41, 0.45, -1.84, 0.63, 0.0,
               0.0,   2.3,  15.9,  12.4, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {70, {-7.76, 0.47, -1.37, 0.56, 1.33, 0.56, 1.63, 0.17, -1.86, 0.51, 0.0,
               0.0,   2.3,  12.3,  15.0, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {80, {-8.07, 0.42, -1.29, 0.76, 1.12, 1.04, 1.68, 0.14, -2.16, 0.74, 0.0,
               0.0,   2.3,  10.5,  15.7, 4.0,  20.0, 3.9,  0.0,  15.0,  7.0,  3.0}},
         {90, {-7.95, 0.59, -0.41, 0.59, 1.04, 0.63, 1.7, 0.17, -2.21, 0.61, 0.0,
               0.0,   2.3,  10.5,  15.7, 4.0,  20.0, 3.9, 0.0,  15.0,  7.0,  3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Urban LOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNUrbanLOS{
    {"S",
     {
         {10, {-7.97, 1.0, -2.6, 0.79, 0.18, 0.74, -0.63, 2.6,  -2.54, 2.62, 31.83,
               13.84, 2.5, 8.0,  4.0,  4.0,  20.0, 3.9,   0.09, 12.55, 1.25, 3.0}},
         {20, {-8.12, 0.83, -2.48, 0.8, 0.42, 0.9,  -0.15, 3.31, -2.67, 2.96, 18.78,
               13.78, 2.5,  8.0,   4.0, 3.0,  20.0, 3.9,   0.09, 12.76, 3.23, 3.0}},
         {30, {-8.21, 0.68, -2.44, 0.91, 0.41, 1.3,  0.54, 1.1,  -2.03, 0.86, 10.49,
               10.42, 2.5,  8.0,   4.0,  3.0,  20.0, 3.9,  0.12, 14.36, 4.39, 3.0}},
         {40, {-8.31, 0.48, -2.6, 1.02, 0.18, 1.69, 0.35, 1.59, -2.28, 1.19, 7.46,
               8.01,  2.5,  8.0,  4.0,  3.0,  20.0, 3.9,  0.16, 16.42, 5.72, 3.0}},
         {50, {-8.37, 0.38, -2.71, 1.17, -0.07, 2.04, 0.27, 1.62, -2.48, 1.4,  6.52,
               8.27,  2.5,  8.0,   4.0,  3.0,   20.0, 3.9,  0.2,  17.13, 6.17, 3.0}},
         {60, {-8.39, 0.24, -2.76, 1.17, -0.43, 2.54, 0.26, 0.97, -2.56, 0.85, 5.47,
               7.26,  2.5,  8.0,   4.0,  3.0,   20.0, 3.9,  0.28, 19.01, 7.36, 3.0}},
         {70, {-8.38, 0.18, -2.78, 1.2, -0.64, 2.47, -0.12, 1.99, -2.96, 1.61, 4.54,
               5.53,  2.5,  8.0,   4.0, 3.0,   20.0, 3.9,   0.44, 19.31, 7.3,  3.0}},
         {80, {-8.35, 0.13, -2.65, 1.45, -0.91, 2.69, -0.21, 1.82, -3.08, 1.49, 4.03,
               4.49,  2.5,  8.0,   4.0,  3.0,   20.0, 3.9,   0.9,  22.39, 7.7,  3.0}},
         {90, {-8.34, 0.09, -2.27, 1.85, -0.54, 1.66, -0.07, 1.43, -3.0, 1.09, 3.68,
               3.14,  2.5,  8.0,   4.0,  3.0,   20.0, 3.9,   2.87, 27.8, 9.25, 3.0}},
     }},
    {"Ka",
     {
         {10, {-8.52, 0.92, -3.18, 0.79, -0.4, 0.77, -0.67, 2.22, -2.61, 2.41, 40.18,
               16.99, 2.5,  8.0,   4.0,  4.0,  20.0, 1.6,   0.09, 11.78, 1.14, 3.0}},
         {20, {-8.59, 0.79, -3.05, 0.87, -0.15, 0.97, -0.34, 3.04, -2.82, 2.59, 23.62,
               18.96, 2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   0.09, 11.6,  2.78, 3.0}},
         {30, {-8.51, 0.65, -2.98, 1.04, -0.18, 1.58, 0.07, 1.33, -2.48, 1.02, 12.48,
               14.23, 2.5,  8.0,   4.0,  3.0,   20.0, 1.6,  0.11, 13.05, 3.87, 3.0}},
         {40, {-8.49, 0.48, -3.11, 1.06, -0.31, 1.69, -0.08, 1.45, -2.76, 1.27, 8.56,
               11.06, 2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   0.15, 14.56, 4.94, 3.0}},
         {50, {-8.48, 0.46, -3.19, 1.12, -0.58, 2.13, -0.21, 1.62, -2.93, 1.38, 7.42,
               11.21, 2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   0.18, 15.35, 5.41, 3.0}},
         {60, {-8.44, 0.34, -3.25, 1.14, -0.9, 2.51, -0.25, 1.06, -3.05, 0.96, 5.97,
               9.47,  2.5,  8.0,   4.0,  3.0,  20.0, 1.6,   0.27, 16.97, 6.31, 3.0}},
         {70, {-8.4, 0.27, -3.33, 1.25, -1.16, 2.47, -0.61, 1.88, -3.45, 1.51, 4.88,
               7.24, 2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   0.42, 17.96, 6.66, 3.0}},
         {80, {-8.37, 0.19, -3.22, 1.35, -1.48, 2.61, -0.79, 1.87, -3.66, 1.49, 4.22,
               5.79,  2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   0.86, 20.68, 7.31, 3.0}},
         {90, {-8.35, 0.14, -2.83, 1.62, -1.14, 1.7,  -0.58, 1.19, -3.56, 0.89, 3.81,
               4.25,  2.5,  8.0,   4.0,  3.0,   20.0, 1.6,   2.55, 25.08, 9.23, 3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Urban NLOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNUrbanNLOS{
    {"S",
     {
         {10, {-7.21, 1.19, -1.55, 0.87, 0.17, 2.97, -0.97, 2.35, -2.86, 2.77, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9,   0.08, 15.07, 1.66, 3.0}},
         {20, {-7.63, 0.98, -1.61, 0.88, 0.32, 2.99, 0.49, 2.11, -2.64, 2.79, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9,  0.1,  16.2,  4.71, 3.0}},
         {30, {-7.75, 0.84, -1.73, 1.15, 0.52, 2.71, 1.03, 1.29, -2.05, 1.53, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9,  0.14, 18.14, 7.33, 3.0}},
         {40, {-7.97, 0.73, -1.95, 1.13, 0.61, 2.26, 1.12, 1.45, -2.18, 1.67, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9,  0.23, 19.96, 9.82, 3.0}},
         {50, {-7.99, 0.73, -1.94, 1.21, 0.68, 2.08, 1.3, 1.07, -2.24, 1.95,  0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9, 0.33, 21.53, 11.52, 3.0}},
         {60, {-8.01, 0.72, -1.88, 0.99, 0.64, 1.93, 1.32, 1.2,  -2.21, 1.87,  0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 3.9,  0.53, 22.44, 11.75, 3.0}},
         {70, {-8.09, 0.71, -2.1, 1.77, 0.58, 1.71, 1.35, 1.1, -2.69, 2.72,  0.0,
               0.0,   2.3,  7.0,  3.0,  2.0,  20.0, 3.9,  1.0, 23.59, 10.93, 3.0}},
         {80, {-7.97, 0.78, -1.8, 1.54, 0.71, 0.96, 1.31, 1.35, -2.81, 2.98,  0.0,
               0.0,   2.3,  7.0,  3.0,  2.0,  20.0, 3.9,  1.4,  26.57, 12.19, 3.0}},
         {90, {-8.17, 0.67, -1.77, 1.4, 0.49, 1.16, 1.5, 0.56, -4.29, 4.37,  0.0,
               0.0,   2.3,  7.0,   3.0, 2.0,  20.0, 3.9, 6.63, 32.7,  16.68, 3.0}},
     }},
    {"Ka",
     {
         {10, {-7.24, 1.26, -1.58, 0.89, 0.13, 2.99, -1.13, 2.66, -2.87, 2.76, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 1.6,   0.08, 14.72, 1.57, 3.0}},
         {20, {-7.7, 0.99, -1.67, 0.89, 0.19, 3.12, 0.49, 2.03, -2.68, 2.76, 0.0,
               0.0,  2.3,  7.0,   3.0,  3.0,  20.0, 1.6,  0.1,  14.62, 4.3,  3.0}},
         {30, {-7.82, 0.86, -1.84, 1.3, 0.44, 2.69, 0.95, 1.54, -2.12, 1.54, 0.0,
               0.0,   2.3,  7.0,   3.0, 3.0,  20.0, 1.6,  0.14, 16.4,  6.64, 3.0}},
         {40, {-8.04, 0.75, -2.02, 1.15, 0.48, 2.45, 1.15, 1.02, -2.27, 1.77, 0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 1.6,  0.22, 17.86, 9.21, 3.0}},
         {50, {-8.08, 0.77, -2.06, 1.23, 0.56, 2.17, 1.14, 1.61, -2.5,  2.36,  0.0,
               0.0,   2.3,  7.0,   3.0,  3.0,  20.0, 1.6,  0.31, 19.74, 10.32, 3.0}},
         {60, {-8.1, 0.76, -1.99, 1.02, 0.55, 1.93, 1.13, 1.84, -2.47, 2.33, 0.0,
               0.0,  2.3,  7.0,   3.0,  3.0,  20.0, 1.6,  0.49, 19.73, 10.3, 3.0}},
         {70, {-8.16, 0.73, -2.19, 1.78, 0.48, 1.72, 1.16, 1.81, -2.83, 2.84, 0.0,
               0.0,   2.3,  7.0,   3.0,  2.0,  20.0, 1.6,  0.97, 20.5,  10.2, 3.0}},
         {80, {-8.03, 0.79, -1.88, 1.55, 0.53, 1.51, 1.28, 1.35, -2.82, 2.87,  0.0,
               0.0,   2.3,  7.0,   3.0,  2.0,  20.0, 1.6,  1.52, 26.16, 12.27, 3.0}},
         {90, {-8.33, 0.7, -2.0, 1.4, 0.32, 1.2,  1.42, 0.6,  -4.55, 4.27,  0.0,
               0.0,   2.3, 7.0,  3.0, 2.0,  20.0, 1.6,  5.36, 25.83, 12.75, 3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Suburban LOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNSuburbanLOS{
    {"S",
     {
         {10, {-8.16, 0.99, -3.57, 1.62, 0.05, 1.84, -1.78, 0.62, -1.06, 0.96, 11.4,
               6.26,  2.2,  21.3,  7.6,  3.0,  20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {20, {-8.56, 0.96, -3.8, 1.74, -0.38, 1.94, -1.84, 0.81, -1.21, 0.95, 19.45,
               10.32, 3.36, 21.0, 8.9,  3.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {30, {-8.72, 0.79, -3.77, 1.72, -0.56, 1.75, -1.67, 0.57, -1.28, 0.49, 20.8,
               16.34, 3.5,  21.2,  8.5,  3.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {40, {-8.71, 0.81, -3.57, 1.6, -0.59, 1.82, -1.59, 0.86, -1.32, 0.79, 21.2,
               15.63, 2.81, 21.1,  8.4, 3.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {50, {-8.72, 1.12, -3.42, 1.49, -0.58, 1.87, -1.55, 1.05, -1.39, 0.97, 21.6,
               14.22, 2.39, 20.7,  9.2,  3.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {60, {-8.66, 1.23, -3.27, 1.43, -0.55, 1.92, -1.51, 1.23, -1.36, 1.17, 19.75,
               14.19, 2.73, 20.6,  9.8,  3.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {70, {-8.38, 0.55, -3.08, 1.36, -0.28, 1.16, -1.27, 0.54, -1.08, 0.62, 12.0,
               5.7,   2.07, 20.3,  10.8, 2.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {80, {-8.34, 0.63, -2.75, 1.26, -0.17, 1.09, -1.28, 0.67, -1.31, 0.76, 12.85,
               9.91,  2.04, 19.8,  12.2, 2.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
         {90, {-8.34, 0.63, -2.75, 1.26, -0.17, 1.09, -1.28, 0.67, -1.31, 0.76, 12.85,
               9.91,  2.04, 19.1,  13.0, 2.0,   20.0, 1.6,   0.0,  11.0,  7.0,  3.0}},
     }},
    {"Ka",
     {
         {10, {-8.07, 0.46, -3.55, 0.48, 0.89, 0.67, 0.63, 0.35, -3.37, 0.28, 8.9,
               4.4,   2.5,  23.2,  5.0,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {20, {-8.61, 0.45, -3.69, 0.41, 0.31, 0.78, 0.76, 0.3, -3.28, 0.27, 14.0,
               4.6,   2.5,  23.6,  4.5,  3.0,  20.0, 1.6,  0.0, 11.0,  7.0,  3.0}},
         {30, {-8.72, 0.28, -3.59, 0.41, 0.02, 0.75, 1.11, 0.28, -3.04, 0.26, 11.3,
               3.7,   2.5,  23.5,  4.7,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {40, {-8.63, 0.17, -3.38, 0.35, -0.1, 0.65, 1.37, 0.23, -2.88, 0.21, 9.0,
               3.5,   2.5,  23.4,  5.2,  3.0,  20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {50, {-8.54, 0.14, -3.23, 0.35, -0.19, 0.55, 1.53, 0.23, -2.83, 0.18, 7.5,
               3.0,   2.5,  23.2,  5.7,  3.0,   20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {60, {-8.48, 0.15, -3.19, 0.43, -0.54, 0.96, 1.65, 0.17, -2.86, 0.17, 6.6,
               2.6,   2.5,  23.3,  5.9,  3.0,   20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {70, {-8.42, 0.09, -2.83, 0.33, -0.24, 0.43, 1.74, 0.11, -2.95, 0.1, 5.9,
               1.7,   2.5,  23.4,  6.2,  2.0,   20.0, 1.6,  0.0,  11.0,  7.0, 3.0}},
         {80, {-8.39, 0.05, -2.66, 0.44, -0.52, 0.93, 1.82, 0.05, -3.21, 0.07, 5.5,
               0.7,   2.5,  23.2,  7.0,  2.0,   20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
         {90, {-8.37, 0.02, -1.22, 0.31, -0.15, 0.44, 1.87, 0.02, -3.49, 0.24, 5.4,
               0.3,   2.5,  23.1,  7.6,  2.0,   20.0, 1.6,  0.0,  11.0,  7.0,  3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Suburban NLOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNSuburbanNLOS{
    {"S",
     {
         {10, {-7.91, 1.42, -3.54, 1.8, 0.91, 1.7,  -1.9, 1.63, -2.01, 1.79, 0.0,
               0.0,   2.28, 20.6,  8.5, 4.0,  20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {20, {-8.39, 1.46, -3.63, 1.43, 0.7, 1.33, -1.7, 1.24, -1.67, 1.31, 0.0,
               0.0,   2.33, 16.7,  12.0, 4.0, 20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {30, {-8.69, 1.46, -3.66, 1.68, 0.38, 1.52, -1.75, 1.54, -1.75, 1.42, 0.0,
               0.0,   2.43, 13.2,  12.8, 4.0,  20.0, 1.6,   0.0,  15.0,  7.0,  3.0}},
         {40, {-8.59, 1.21, -3.66, 1.48, 0.3, 1.46, -1.8, 1.25, -1.49, 1.28, 0.0,
               0.0,   2.26, 11.3,  13.8, 4.0, 20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {50, {-8.64, 1.18, -3.66, 1.55, 0.28, 1.44, -1.8, 1.21, -1.53, 1.4, 0.0,
               0.0,   2.71, 9.6,   12.5, 4.0,  20.0, 1.6,  0.0,  15.0,  7.0, 3.0}},
         {60, {-8.74, 1.13, -3.57, 1.38, 0.23, 1.44, -1.85, 1.2, -1.57, 1.24, 0.0,
               0.0,   2.1,  7.5,   11.2, 3.0,  20.0, 1.6,   0.0, 15.0,  7.0,  3.0}},
         {70, {-8.98, 1.37, -3.18, 1.62, 0.1, 1.24, -1.45, 1.38, -1.48, 0.98, 0.0,
               0.0,   2.19, 9.1,   10.1, 3.0, 20.0, 1.6,   0.0,  15.0,  7.0,  3.0}},
         {80, {-9.28, 1.5,  -2.71, 1.63, 0.04, 1.04, -1.19, 1.58, -1.62, 0.88, 0.0,
               0.0,   2.06, 11.7,  13.1, 3.0,  20.0, 1.6,   0.0,  15.0,  7.0,  3.0}},
         {90, {-9.28, 1.5,  -2.71, 1.63, 0.04, 1.04, -1.19, 1.58, -1.62, 0.88, 0.0,
               0.0,   2.06, 11.7,  13.1, 3.0,  20.0, 1.6,   0.0,  15.0,  7.0,  3.0}},
     }},
    {"Ka",
     {
         {10, {-7.43, 0.5, -2.89, 0.41, 1.49, 0.4,  0.81, 0.36, -3.09, 0.32, 0.0,
               0.0,   2.3, 22.5,  5.0,  4.0,  20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {20, {-7.63, 0.61, -2.76, 0.41, 1.24, 0.82, 1.06, 0.41, -2.93, 0.47, 0.0,
               0.0,   2.3,  19.4,  8.5,  4.0,  20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {30, {-7.86, 0.56, -2.64, 0.41, 1.06, 0.71, 1.12, 0.4, -2.91, 0.46, 0.0,
               0.0,   2.3,  15.5,  10.0, 4.0,  20.0, 1.6,  0.0, 15.0,  7.0,  3.0}},
         {40, {-7.96, 0.58, -2.41, 0.52, 0.91, 0.55, 1.14, 0.39, -2.78, 0.54, 0.0,
               0.0,   2.3,  13.9,  10.6, 4.0,  20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {50, {-7.98, 0.59, -2.42, 0.7,  0.98, 0.58, 1.29, 0.35, -2.7, 0.45, 0.0,
               0.0,   2.3,  11.7,  10.0, 4.0,  20.0, 1.6,  0.0,  15.0, 7.0,  3.0}},
         {60, {-8.45, 0.47, -2.53, 0.5, 0.49, 1.37, 1.38, 0.36, -3.03, 0.36, 0.0,
               0.0,   2.3,  9.8,   9.1, 3.0,  20.0, 1.6,  0.0,  15.0,  7.0,  3.0}},
         {70, {-8.21, 0.36, -2.35, 0.58, 0.73, 0.49, 1.36, 0.29, -2.9, 0.42, 0.0,
               0.0,   2.3,  10.3,  9.1,  3.0,  20.0, 1.6,  0.0,  15.0, 7.0,  3.0}},
         {80, {-8.69, 0.29, -2.31, 0.73, -0.04, 1.48, 1.38, 0.2, -3.2, 0.3, 0.0,
               0.0,   2.3,  15.6,  9.1,  3.0,   20.0, 1.6,  0.0, 15.0, 7.0, 3.0}},
         {90, {-8.69, 0.29, -2.31, 0.73, -0.04, 1.48, 1.38, 0.2, -3.2, 0.3, 0.0,
               0.0,   2.3,  15.6,  9.1,  3.0,   20.0, 1.6,  0.0, 15.0, 7.0, 3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Rural LOS scenario.
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNRuralLOS{
    {"S",
     {
         {10, {-9.55, 0.66, -3.42, 0.89, -9.45, 7.83, -4.2, 6.3,  -6.03, 5.19, 24.72,
               5.07,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,  0.39, 10.81, 1.94, 3.0}},
         {20, {-8.68, 0.44, -3.0, 0.63, -4.45, 6.86, -2.31, 5.04, -4.31, 4.18, 12.31,
               5.75,  3.8,  12.0, 4.0,  2.0,   20.0, 0.0,   0.31, 8.09,  1.83, 3.0}},
         {30, {-8.46, 0.28, -2.86, 0.52, -2.39, 5.14, -0.28, 0.81, -2.57, 0.61, 8.05,
               5.46,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.29, 13.7,  2.28, 3.0}},
         {40, {-8.36, 0.19, -2.78, 0.45, -1.28, 3.44, -0.38, 1.16, -2.59, 0.79, 6.21,
               5.23,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.37, 20.05, 2.93, 3.0}},
         {50, {-8.29, 0.14, -2.7, 0.42, -0.99, 2.59, -0.38, 0.82, -2.59, 0.65, 5.04,
               3.95,  3.8,  12.0, 4.0,  2.0,   20.0, 0.0,   0.61, 24.51, 2.84, 3.0}},
         {60, {-8.26, 0.1, -2.66, 0.41, -1.05, 2.42, -0.46, 0.67, -2.65, 0.52, 4.42,
               3.75,  3.8, 12.0,  4.0,  2.0,   20.0, 0.0,   0.9,  26.35, 3.17, 3.0}},
         {70, {-8.22, 0.1, -2.53, 0.42, -0.9, 1.78, -0.49, 1.0,  -2.69, 0.78, 3.92,
               2.56,  3.8, 12.0,  4.0,  2.0,  20.0, 0.0,   1.43, 31.84, 3.88, 3.0}},
         {80, {-8.2, 0.05, -2.21, 0.5, -0.89, 1.65, -0.53, 1.18, -2.65, 1.01, 3.65,
               1.77, 3.8,  12.0,  4.0, 2.0,   20.0, 0.0,   2.87, 36.62, 4.17, 3.0}},
         {90, {-8.19, 0.06, -1.78, 0.91, -0.81, 1.26, -0.46, 0.91, -2.65, 0.71, 3.59,
               1.77,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   5.48, 36.77, 4.29, 3.0}},
     }},
    {"Ka",
     {
         {10, {-9.68, 0.46, -4.03, 0.91, -9.74, 7.52, -5.85, 6.51, -7.45, 5.3,  25.43,
               7.04,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.36, 4.63,  0.75, 3.0}},
         {20, {-8.86, 0.29, -3.55, 0.7, -4.88, 6.67, -3.27, 5.36, -5.25, 4.42, 12.72,
               7.47,  3.8,  12.0,  4.0, 2.0,   20.0, 0.0,   0.3,  6.83,  1.25, 3.0}},
         {30, {-8.59, 0.18, -3.45, 0.55, -2.6, 4.63, -0.88, 0.93, -3.16, 0.68, 8.4,
               7.18,  3.8,  12.0,  4.0,  2.0,  20.0, 0.0,   0.25, 12.91, 1.93, 3.0}},
         {40, {-8.46, 0.19, -3.38, 0.52, -1.92, 3.45, -0.93, 0.96, -3.15, 0.73, 6.52,
               6.88,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.35, 18.9,  2.37, 3.0}},
         {50, {-8.36, 0.14, -3.33, 0.46, -1.56, 2.44, -0.99, 0.97, -3.2,  0.77, 5.24,
               5.28,  3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.53, 22.44, 2.66, 3.0}},
         {60, {-8.3, 0.15, -3.29, 0.43, -1.66, 2.38, -1.04, 0.83, -3.27, 0.61, 4.57,
               4.92, 3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   0.88, 25.69, 3.23, 3.0}},
         {70, {-8.26, 0.13, -3.24, 0.46, -1.59, 1.67, -1.17, 1.01, -3.42, 0.74, 4.02,
               3.4,   3.8,  12.0,  4.0,  2.0,   20.0, 0.0,   1.39, 27.95, 3.71, 3.0}},
         {80, {-8.22, 0.03, -2.9, 0.44, -1.58, 1.44, -1.19, 1.01, -3.36, 0.79, 3.7,
               2.22,  3.8,  12.0, 4.0,  2.0,   20.0, 0.0,   2.7,  31.45, 4.17, 3.0}},
         {90, {-8.21, 0.07, -2.5, 0.82, -1.51, 1.13, -1.13, 0.85, -3.35, 0.65, 3.62,
               2.28,  3.8,  12.0, 4.0,  2.0,   20.0, 0.0,   4.97, 28.01, 4.14, 3.0}},
     }},
};

/**
 * The nested map containing the 3GPP value tables for the NTN Rural NLOS scenario
 * The outer key specifies the band (either "S" or "Ka"), while the inner key represents
 * the quantized elevation angle.
 * The inner vector collects the table3gpp values.
 */
static const std::map<std::string, std::map<int, std::array<float, 22>>> NTNRuralNLOS{
    {"S",
     {
         {10, {-9.01, 1.59, -2.9, 1.34, -3.33, 6.22, -0.88, 3.26, -4.92, 3.96, 0.0,
               0.0,   1.7,  7.0,  3.0,  3.0,   20.0, 0.0,   0.03, 18.16, 2.32, 3.0}},
         {20, {-8.37, 0.95, -2.5, 1.18, -0.74, 4.22, -0.07, 3.29, -4.06, 4.07, 0.0,
               0.0,   1.7,  7.0,  3.0,  3.0,   20.0, 0.0,   0.05, 26.82, 7.34, 3.0}},
         {30, {-8.05, 0.92, -2.12, 1.08, 0.08, 3.02, 0.75, 1.92, -2.33, 1.7,  0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.07, 21.99, 8.28, 3.0}},
         {40, {-7.92, 0.92, -1.99, 1.06, 0.32, 2.45, 0.72, 1.92, -2.24, 2.01, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.1,  22.86, 8.76, 3.0}},
         {50, {-7.92, 0.87, -1.9, 1.05, 0.53, 1.63, 0.95, 1.45, -2.24, 2.0,  0.0,
               0.0,   1.7,  7.0,  3.0,  2.0,  20.0, 0.0,  0.15, 25.93, 9.68, 3.0}},
         {60, {-7.96, 0.87, -1.85, 1.06, 0.33, 2.08, 0.97, 1.62, -2.22, 1.82, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.22, 27.79, 9.94, 3.0}},
         {70, {-7.91, 0.82, -1.69, 1.14, 0.55, 1.58, 1.1, 1.43, -2.19, 1.66, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0, 0.5,  28.5,  8.9,  3.0}},
         {80, {-7.79, 0.86, -1.46, 1.16, 0.45, 2.01, 0.97, 1.88, -2.41, 2.58,  0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  1.04, 37.53, 13.74, 3.0}},
         {90, {-7.74, 0.81, -1.32, 1.3, 0.4, 2.19, 1.35, 0.62, -2.45, 2.52,  0.0,
               0.0,   1.7,  7.0,   3.0, 2.0, 20.0, 0.0,  2.11, 29.23, 12.16, 3.0}},
     }},
    {"Ka",
     {
         {10, {-9.13, 1.91, -2.9, 1.32, -3.4, 6.28, -1.19, 3.81, -5.47, 4.39, 0.0,
               0.0,   1.7,  7.0,  3.0,  3.0,  20.0, 0.0,   0.03, 18.21, 2.13, 3.0}},
         {20, {-8.39, 0.94, -2.53, 1.18, -0.51, 3.75, -0.11, 3.33, -4.06, 4.04, 0.0,
               0.0,   1.7,  7.0,   3.0,  3.0,   20.0, 0.0,   0.05, 24.08, 6.52, 3.0}},
         {30, {-8.1, 0.92, -2.16, 1.08, 0.06, 2.95, 0.72, 1.93, -2.32, 1.54, 0.0,
               0.0,  1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.07, 22.06, 7.72, 3.0}},
         {40, {-7.96, 0.94, -2.04, 1.09, 0.2, 2.65, 0.69, 1.91, -2.19, 1.73, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0, 20.0, 0.0,  0.09, 21.4,  8.45, 3.0}},
         {50, {-7.99, 0.89, -1.99, 1.08, 0.4, 1.85, 0.84, 1.7,  -2.16, 1.5,  0.0,
               0.0,   1.7,  7.0,   3.0,  2.0, 20.0, 0.0,  0.16, 24.26, 8.92, 3.0}},
         {60, {-8.05, 0.87, -1.95, 1.06, 0.32, 1.83, 0.99, 1.27, -2.24, 1.64, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.22, 24.15, 8.76, 3.0}},
         {70, {-8.01, 0.82, -1.81, 1.17, 0.46, 1.57, 0.95, 1.86, -2.29, 1.66, 0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  0.51, 25.99, 9.0,  3.0}},
         {80, {-8.05, 1.65, -1.56, 1.2, 0.33, 1.99, 0.92, 1.84, -2.65, 2.86, 0.0,
               0.0,   1.7,  7.0,   3.0, 2.0,  20.0, 0.0,  0.89, 36.07, 13.6, 3.0}},
         {90, {-7.91, 0.76, -1.53, 1.27, 0.24, 2.18, 1.29, 0.59, -2.23, 1.12,  0.0,
               0.0,   1.7,  7.0,   3.0,  2.0,  20.0, 0.0,  1.68, 24.51, 10.56, 3.0}},
     }},
};

/**
 * According to table 7.5-6, only cluster number equal to 8, 10, 11, 12, 19 and 20 is valid.
 * (38.901) Not sure why the other cases are in Table 7.5-2. Added case 2 and 3 for the NTN
 * according to table 6.7.2-1aa (28.811)
 */
static const std::unordered_map<int, double> cNlosTablePhi = {
    {2, 0.501},
    {3, 0.680},
    {4, 0.779},
    {5, 0.860},
    {8, 1.018},
    {10, 1.090},
    {11, 1.123},
    {12, 1.146},
    {14, 1.190},
    {15, 1.211},
    {16, 1.226},
    {19, 1.273},
    {20, 1.289},
};
/**
 * Table 7.5-4 (38.901)
 * Added case 2, 3 and 4 for the NTN according to table 6.7.2-1ab (28.811)
 */
static const std::unordered_map<int, double> cNlosTableTheta = {
    {2, 0.430},
    {3, 0.594},
    {4, 0.697},
    {8, 0.889},
    {10, 0.957},
    {11, 1.031},
    {12, 1.104},
    {15, 1.1088},
    {19, 1.184},
    {20, 1.178},
};

ThreeGppChannelModel::ThreeGppChannelModel()
{
    NS_LOG_FUNCTION(this);
    m_uniformRv = CreateObject<UniformRandomVariable>();
    m_uniformRvShuffle = CreateObject<UniformRandomVariable>();
    m_uniformRvDoppler = CreateObject<UniformRandomVariable>();

    m_normalRv = CreateObject<NormalRandomVariable>();
    m_normalRv->SetAttribute("Mean", DoubleValue(0.0));
    m_normalRv->SetAttribute("Variance", DoubleValue(1.0));
}

ThreeGppChannelModel::~ThreeGppChannelModel()
{
    NS_LOG_FUNCTION(this);
    m_clearCachesEvent.Cancel();
}

void
ThreeGppChannelModel::ScheduleClearCaches()
{
    if (!m_clearCachesScheduled)
    {
        m_clearCachesScheduled = true;
        m_clearCachesEvent =
            Simulator::ScheduleDestroy(&ThreeGppChannelModel::HandleSimulatorDestroy, this);
    }
}

void
ThreeGppChannelModel::HandleSimulatorDestroy()
{
    NS_LOG_FUNCTION(this);
    m_clearCachesScheduled = false;
    m_channelMatrixMap.clear();
    m_channelParamsMap.clear();
}

void
ThreeGppChannelModel::DoDispose()
{
    NS_LOG_FUNCTION(this);
    if (m_channelConditionModel)
    {
        m_channelConditionModel->Dispose();
    }
    m_channelMatrixMap.clear();
    m_channelParamsMap.clear();
    m_fieldWindowCache.clear();
    m_channelConditionModel = nullptr;
}

TypeId
ThreeGppChannelModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::ThreeGppChannelModel")
            .SetGroupName("Spectrum")
            .SetParent<MatrixBasedChannelModel>()
            .AddConstructor<ThreeGppChannelModel>()
            .AddAttribute("Frequency",
                          "The operating Frequency in Hz",
                          DoubleValue(500.0e6),
                          MakeDoubleAccessor(&ThreeGppChannelModel::SetFrequency,
                                             &ThreeGppChannelModel::GetFrequency),
                          MakeDoubleChecker<double>())
            .AddAttribute(
                "Scenario",
                "The 3GPP scenario (RMa, UMa, UMi-StreetCanyon, InH-OfficeOpen, InH-OfficeMixed, "
                "NTN-DenseUrban, NTN-Urban, NTN-Suburban, NTN-Rural)",
                StringValue("UMa"),
                MakeStringAccessor(&ThreeGppChannelModel::SetScenario,
                                   &ThreeGppChannelModel::GetScenario),
                MakeStringChecker())
            .AddAttribute("ChannelConditionModel",
                          "Pointer to the channel condition model",
                          PointerValue(),
                          MakePointerAccessor(&ThreeGppChannelModel::SetChannelConditionModel,
                                              &ThreeGppChannelModel::GetChannelConditionModel),
                          MakePointerChecker<ChannelConditionModel>())
            .AddAttribute(
                "UpdatePeriod",
                "Spatial-consistency update period. When non-zero, ns-3 attempts to evolve cached "
                "channel parameters using update equations aligned with 3GPP TR 38.901 "
                "Procedure A (Sec. 7.6.3.2) whenever the channel is evaluated and the period has "
                "elapsed. If the 1 m step-size constraint is violated at an update attempt, the "
                "model re-generates channel parameters (new realization).",
                TimeValue(MilliSeconds(0)),
                MakeTimeAccessor(&ThreeGppChannelModel::m_updatePeriod),
                MakeTimeChecker())
            .AddAttribute(
                "LosRayOnly",
                "When enabled, the stochastic cluster coefficients (fading) are suppressed and "
                "only the LOS ray, steering, and antenna field patterns are preserved. This "
                "corresponds to a K-factor of infinity in TR 38.901 eq. (7.5-30). The resulting "
                "LOS channel is deterministic and no longer conforms to the TR 38.901/38.811 "
                "statistical model. This attribute has no effect on NLOS channels.",
                BooleanValue(false),
                MakeBooleanAccessor(&ThreeGppChannelModel::m_losRayOnly),
                MakeBooleanChecker())
            // attributes for the blockage model
            .AddAttribute("Blockage",
                          "Enable blockage model A (sec 7.6.4.1)",
                          BooleanValue(false),
                          MakeBooleanAccessor(&ThreeGppChannelModel::m_blockage),
                          MakeBooleanChecker())
            .AddAttribute("NumNonselfBlocking",
                          "number of non-self-blocking regions",
                          IntegerValue(4),
                          MakeIntegerAccessor(&ThreeGppChannelModel::m_numNonSelfBlocking),
                          MakeIntegerChecker<uint16_t>())
            .AddAttribute("PortraitMode",
                          "true for portrait mode, false for landscape mode",
                          BooleanValue(true),
                          MakeBooleanAccessor(&ThreeGppChannelModel::m_portraitMode),
                          MakeBooleanChecker())
            .AddAttribute("BlockerSpeed",
                          "The speed of moving blockers, the unit is m/s",
                          DoubleValue(1),
                          MakeDoubleAccessor(&ThreeGppChannelModel::m_blockerSpeed),
                          MakeDoubleChecker<double>())
            .AddAttribute("vScatt",
                          "Maximum speed of the vehicle in the layout (see 3GPP TR 37.885 v15.3.0, "
                          "Sec. 6.2.3)."
                          "Used to compute the additional contribution for the Doppler of"
                          "delayed (reflected) paths",
                          DoubleValue(0.0),
                          MakeDoubleAccessor(&ThreeGppChannelModel::m_vScatt),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("LargeBandwidthArrayModeling",
                          "Enable the intra-cluster angular and delay spread modeling of 3GPP TR "
                          "38.901 Sec. 7.6.2.2: per-ray offset angles (7.6-5), delays and powers "
                          "(7.6-6) and a bandwidth/aperture-dependent ray count (7.6-8), each ray "
                          "becoming an individually delayed tap without the sub-cluster mapping "
                          "of Table 7.5-5. Set ChannelBandwidth to the simulation bandwidth. "
                          "Procedure A updates are replaced by a full regeneration, temporally "
                          "consistent only together with the InterUeSpatialConsistency "
                          "attribute of the ChannelConditionModel.",
                          BooleanValue(false),
                          MakeBooleanAccessor(&ThreeGppChannelModel::m_largeBandwidthArrayModeling),
                          MakeBooleanChecker())
            .AddAttribute("ChannelBandwidth",
                          "Simulation bandwidth B in Hz used by the large bandwidth modeling "
                          "of TR 38.901 Sec. 7.6.2.2 (Equation 7.6-8).",
                          DoubleValue(100e6),
                          MakeDoubleAccessor(&ThreeGppChannelModel::m_channelBandwidth),
                          MakeDoubleChecker<double>(0.0))
            .AddAttribute("MaxRaysPerCluster",
                          "Upper limit Mmax on the number of rays per cluster in Equation "
                          "(7.6-8) of TR 38.901, trading accuracy for complexity. Only used "
                          "when LargeBandwidthArrayModeling is enabled.",
                          UintegerValue(20),
                          MakeUintegerAccessor(&ThreeGppChannelModel::m_maxRaysPerCluster),
                          MakeUintegerChecker<uint8_t>(1));
    return tid;
}

void
ThreeGppChannelModel::SetChannelConditionModel(Ptr<ChannelConditionModel> model)
{
    NS_LOG_FUNCTION(this);
    m_channelConditionModel = model;
}

Ptr<ChannelConditionModel>
ThreeGppChannelModel::GetChannelConditionModel() const
{
    NS_LOG_FUNCTION(this);
    return m_channelConditionModel;
}

void
ThreeGppChannelModel::SetFrequency(const double f)
{
    NS_LOG_FUNCTION(this);
    NS_ASSERT_MSG(f >= 500.0e6 && f <= 100.0e9,
                  "Frequency should be between 0.5 and 100 GHz but is " << f);
    m_frequency = f;
}

double
ThreeGppChannelModel::GetFrequency() const
{
    NS_LOG_FUNCTION(this);
    return m_frequency;
}

void
ThreeGppChannelModel::SetScenario(const std::string& scenario)
{
    NS_LOG_FUNCTION(this);
    NS_ASSERT_MSG(scenario == "RMa" || scenario == "UMa" || scenario == "UMi-StreetCanyon" ||
                      scenario == "InH-OfficeOpen" || scenario == "InH-OfficeMixed" ||
                      scenario == "V2V-Urban" || scenario == "V2V-Highway" ||
                      scenario == "NTN-DenseUrban" || scenario == "NTN-Urban" ||
                      scenario == "NTN-Suburban" || scenario == "NTN-Rural",
                  "Unknown scenario, choose between: RMa, UMa, UMi-StreetCanyon, "
                  "InH-OfficeOpen, InH-OfficeMixed, V2V-Urban, V2V-Highway, "
                  "NTN-DenseUrban, NTN-Urban, NTN-Suburban or NTN-Rural");
    m_scenario = scenario;
}

std::string
ThreeGppChannelModel::GetScenario() const
{
    NS_LOG_FUNCTION(this);
    return m_scenario;
}

Ptr<const ThreeGppChannelModel::ParamsTable>
ThreeGppChannelModel::GetThreeGppTable(Ptr<const MobilityModel> aMob,
                                       Ptr<const MobilityModel> bMob,
                                       Ptr<const ChannelCondition> channelCondition) const
{
    NS_LOG_FUNCTION(this);

    // the BS and the UT are identified as in ThreeGppPropagationLossModel
    const auto [bsMob, utMob] = m_channelConditionModel->GetBsAndUt(aMob, bMob);
    const double hUT = utMob->GetPosition().z;
    const double hBS = bsMob->GetPosition().z;

    double distance2D = sqrt(pow(aMob->GetPosition().x - bMob->GetPosition().x, 2) +
                             pow(aMob->GetPosition().y - bMob->GetPosition().y, 2));

    double fcGHz = m_frequency / 1.0e9;
    Ptr<ParamsTable> table3gpp = Create<ParamsTable>();
    // table3gpp includes the following parameters:
    // numOfCluster, raysPerCluster, uLgDS, sigLgDS, uLgASD, sigLgASD,
    // uLgASA, sigLgASA, uLgZSA, sigLgZSA, uLgZSD, sigLgZSD, offsetZOD,
    // cDS, cASD, cASA, cZSA, uK, sigK, rTau, uXpr, sigXpr, shadowingStd

    bool los = channelCondition->IsLos();
    bool o2i = channelCondition->IsO2i();

    // In NLOS case, parameter uK and sigK are not used and they are set to 0
    if (m_scenario == "RMa")
    {
        if (los && !o2i)
        {
            // 3GPP mentioned that 3.91 ns should be used when the Cluster DS (cDS)
            // entry is N/A.
            table3gpp->m_numOfCluster = 11;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -7.49;
            table3gpp->m_sigLgDS = 0.55;
            table3gpp->m_uLgASD = 0.90;
            table3gpp->m_sigLgASD = 0.38;
            table3gpp->m_uLgASA = 1.52;
            table3gpp->m_sigLgASA = 0.24;
            table3gpp->m_uLgZSA = 0.47;
            table3gpp->m_sigLgZSA = 0.40;
            table3gpp->m_uLgZSD =
                std::max(-1.0, -0.17 * (distance2D / 1000.0) - 0.01 * (hUT - 1.5) + 0.22);
            table3gpp->m_sigLgZSD = 0.34;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 3.91e-9;
            table3gpp->m_cASD = 2;
            table3gpp->m_cASA = 3;
            table3gpp->m_cZSA = 3;
            table3gpp->m_uK = 7;
            table3gpp->m_sigK = 4;
            table3gpp->m_rTau = 3.8;
            table3gpp->m_uXpr = 12;
            table3gpp->m_sigXpr = 4;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 50;
            table3gpp->m_blockerDcorDistance = 10;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_RMa_LOS[row][column];
                }
            }
        }
        else if (!los && !o2i)
        {
            table3gpp->m_numOfCluster = 10;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -7.43;
            table3gpp->m_sigLgDS = 0.48;
            table3gpp->m_uLgASD = 0.95;
            table3gpp->m_sigLgASD = 0.45;
            table3gpp->m_uLgASA = 1.52;
            table3gpp->m_sigLgASA = 0.13;
            table3gpp->m_uLgZSA = 0.58;
            table3gpp->m_sigLgZSA = 0.37;
            table3gpp->m_uLgZSD =
                std::max(-1.0, -0.19 * (distance2D / 1000.0) - 0.01 * (hUT - 1.5) + 0.28);
            table3gpp->m_sigLgZSD = 0.30;
            // Table 7.5-9 gives the offset through arctangents, in radians
            table3gpp->m_offsetZOD =
                RadiansToDegrees(atan((35 - 3.5) / distance2D) - atan((35 - 1.5) / distance2D));
            table3gpp->m_cDS = 3.91e-9;
            table3gpp->m_cASD = 2;
            table3gpp->m_cASA = 3;
            table3gpp->m_cZSA = 3;
            table3gpp->m_uK = 0;
            table3gpp->m_sigK = 0;
            table3gpp->m_rTau = 1.7;
            table3gpp->m_uXpr = 7;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 60;
            table3gpp->m_blockerDcorDistance = 10;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_RMa_NLOS[row][column];
                }
            }
        }
        else // o2i
        {
            table3gpp->m_numOfCluster = 10;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -7.47;
            table3gpp->m_sigLgDS = 0.24;
            table3gpp->m_uLgASD = 0.67;
            table3gpp->m_sigLgASD = 0.18;
            table3gpp->m_uLgASA = 1.66;
            table3gpp->m_sigLgASA = 0.21;
            table3gpp->m_uLgZSA = 0.93;
            table3gpp->m_sigLgZSA = 0.22;
            table3gpp->m_uLgZSD =
                std::max(-1.0, -0.19 * (distance2D / 1000.0) - 0.01 * (hUT - 1.5) + 0.28);
            table3gpp->m_sigLgZSD = 0.30;
            // Table 7.5-9 gives the offset through arctangents, in radians
            table3gpp->m_offsetZOD =
                RadiansToDegrees(atan((35 - 3.5) / distance2D) - atan((35 - 1.5) / distance2D));
            table3gpp->m_cDS = 3.91e-9;
            table3gpp->m_cASD = 2;
            table3gpp->m_cASA = 3;
            table3gpp->m_cZSA = 3;
            table3gpp->m_uK = 0;
            table3gpp->m_sigK = 0;
            table3gpp->m_rTau = 1.7;
            table3gpp->m_uXpr = 7;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 15;
            table3gpp->m_blockerDcorDistance = 5;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_RMa_O2I[row][column];
                }
            }
        }
    }
    else if (m_scenario == "UMa")
    {
        // TR 38.901 Table 7.5-6 note 6 and Table 7.5-7 note 4: below 6 GHz, the
        // frequency-dependent LSPs and ZOD offset use fc = 6 GHz. The cluster DS is
        // not an LSP, so it uses the carrier frequency.
        const double fcLspGHz = std::max(fcGHz, 6.0);
        if (los && !o2i)
        {
            table3gpp->m_numOfCluster = 12;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -6.955 - 0.0963 * log10(fcLspGHz);
            table3gpp->m_sigLgDS = 0.66;
            table3gpp->m_uLgASD = 1.06 + 0.1114 * log10(fcLspGHz);
            table3gpp->m_sigLgASD = 0.28;
            table3gpp->m_uLgASA = 1.81;
            table3gpp->m_sigLgASA = 0.20;
            table3gpp->m_uLgZSA = 0.95;
            table3gpp->m_sigLgZSA = 0.16;
            table3gpp->m_uLgZSD =
                std::max(-0.5, -2.1 * distance2D / 1000.0 - 0.01 * (hUT - 1.5) + 0.75);
            table3gpp->m_sigLgZSD = 0.40;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = std::max(0.25, -3.4084 * log10(fcGHz) + 6.5622) * 1e-9;
            table3gpp->m_cASD = 5;
            table3gpp->m_cASA = 11;
            table3gpp->m_cZSA = 7;
            table3gpp->m_uK = 9;
            table3gpp->m_sigK = 3.5;
            table3gpp->m_rTau = 2.5;
            table3gpp->m_uXpr = 8;
            table3gpp->m_sigXpr = 4;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 40;
            table3gpp->m_blockerDcorDistance = 10;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMa_LOS[row][column];
                }
            }
        }
        else
        {
            double uLgZSD = std::max(-0.5, -2.1 * distance2D / 1000.0 - 0.01 * (hUT - 1.5) + 0.9);

            double afc = 0.208 * log10(fcLspGHz) - 0.782;
            double bfc = 25;
            double cfc = -0.13 * log10(fcLspGHz) + 2.03;
            double efc = 7.66 * log10(fcLspGHz) - 5.96;

            double offsetZOD =
                efc -
                std::pow(10, afc * log10(std::max(bfc, distance2D)) + cfc - 0.07 * (hUT - 1.5));

            if (!los && !o2i)
            {
                table3gpp->m_numOfCluster = 20;
                table3gpp->m_raysPerCluster = 20;
                table3gpp->m_uLgDS = -6.28 - 0.204 * log10(fcLspGHz);
                table3gpp->m_sigLgDS = 0.39;
                table3gpp->m_uLgASD = 1.5 - 0.1144 * log10(fcLspGHz);
                table3gpp->m_sigLgASD = 0.28;
                table3gpp->m_uLgASA = 2.08 - 0.27 * log10(fcLspGHz);
                table3gpp->m_sigLgASA = 0.11;
                table3gpp->m_uLgZSA = -0.3236 * log10(fcLspGHz) + 1.512;
                table3gpp->m_sigLgZSA = 0.16;
                table3gpp->m_uLgZSD = uLgZSD;
                table3gpp->m_sigLgZSD = 0.49;
                table3gpp->m_offsetZOD = offsetZOD;
                table3gpp->m_cDS = std::max(0.25, -3.4084 * log10(fcGHz) + 6.5622) * 1e-9;
                table3gpp->m_cASD = 2;
                table3gpp->m_cASA = 15;
                table3gpp->m_cZSA = 7;
                table3gpp->m_uK = 0;
                table3gpp->m_sigK = 0;
                table3gpp->m_rTau = 2.3;
                table3gpp->m_uXpr = 7;
                table3gpp->m_sigXpr = 3;
                table3gpp->m_perClusterShadowingStd = 3;
                table3gpp->m_perClusterRayDcorDistance = 50;
                table3gpp->m_blockerDcorDistance = 10;

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_UMa_NLOS[row][column];
                    }
                }
            }
            else //(o2i)
            {
                table3gpp->m_numOfCluster = 12;
                table3gpp->m_raysPerCluster = 20;
                table3gpp->m_uLgDS = -6.62;
                table3gpp->m_sigLgDS = 0.32;
                table3gpp->m_uLgASD = 1.25;
                table3gpp->m_sigLgASD = 0.42;
                table3gpp->m_uLgASA = 1.76;
                table3gpp->m_sigLgASA = 0.16;
                table3gpp->m_uLgZSA = 1.01;
                table3gpp->m_sigLgZSA = 0.43;
                // Table 7.5-7 note 5: the ZSD parameters of an O2I link are those of
                // the LOS state of its outdoor part.
                table3gpp->m_uLgZSD =
                    los ? std::max(-0.5, -2.1 * distance2D / 1000.0 - 0.01 * (hUT - 1.5) + 0.75)
                        : uLgZSD;
                table3gpp->m_sigLgZSD = los ? 0.40 : 0.49;
                table3gpp->m_offsetZOD = los ? 0 : offsetZOD;
                table3gpp->m_cDS = 11e-9;
                table3gpp->m_cASD = 5;
                table3gpp->m_cASA = 8;
                table3gpp->m_cZSA = 3;
                table3gpp->m_uK = 0;
                table3gpp->m_sigK = 0;
                table3gpp->m_rTau = 2.2;
                table3gpp->m_uXpr = 9;
                table3gpp->m_sigXpr = 5;
                table3gpp->m_perClusterShadowingStd = 4;
                table3gpp->m_perClusterRayDcorDistance = 15;
                table3gpp->m_blockerDcorDistance = 5;

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_UMa_O2I[row][column];
                    }
                }
            }
        }
    }
    else if (m_scenario == "UMi-StreetCanyon")
    {
        // TR 38.901 Table 7.5-6 note 7: below 2 GHz, the frequency-dependent
        // parameters use fc = 2 GHz.
        const double fcLspGHz = std::max(fcGHz, 2.0);
        if (los && !o2i)
        {
            table3gpp->m_numOfCluster = 12;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.24 * log10(1 + fcLspGHz) - 7.14;
            table3gpp->m_sigLgDS = 0.38;
            table3gpp->m_uLgASD = -0.05 * log10(1 + fcLspGHz) + 1.21;
            table3gpp->m_sigLgASD = 0.41;
            table3gpp->m_uLgASA = -0.08 * log10(1 + fcLspGHz) + 1.73;
            table3gpp->m_sigLgASA = 0.014 * log10(1 + fcLspGHz) + 0.28;
            table3gpp->m_uLgZSA = -0.1 * log10(1 + fcLspGHz) + 0.73;
            table3gpp->m_sigLgZSA = -0.04 * log10(1 + fcLspGHz) + 0.34;
            table3gpp->m_uLgZSD =
                std::max(-0.21, -14.8 * distance2D / 1000.0 + 0.01 * std::abs(hUT - hBS) + 0.83);
            table3gpp->m_sigLgZSD = 0.35;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 5e-9;
            table3gpp->m_cASD = 3;
            table3gpp->m_cASA = 17;
            table3gpp->m_cZSA = 7;
            table3gpp->m_uK = 9;
            table3gpp->m_sigK = 5;
            table3gpp->m_rTau = 3;
            table3gpp->m_uXpr = 9;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 12;
            table3gpp->m_blockerDcorDistance = 10;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_LOS[row][column];
                }
            }
        }
        else
        {
            double uLgZSD =
                std::max(-0.5, -3.1 * distance2D / 1000.0 + 0.01 * std::max(hUT - hBS, 0.0) + 0.2);
            double offsetZOD = -1 * std::pow(10, -1.5 * log10(std::max(10.0, distance2D)) + 3.3);
            if (!los && !o2i)
            {
                table3gpp->m_numOfCluster = 19;
                table3gpp->m_raysPerCluster = 20;
                table3gpp->m_uLgDS = -0.24 * log10(1 + fcLspGHz) - 6.83;
                table3gpp->m_sigLgDS = 0.16 * log10(1 + fcLspGHz) + 0.28;
                table3gpp->m_uLgASD = -0.23 * log10(1 + fcLspGHz) + 1.53;
                table3gpp->m_sigLgASD = 0.11 * log10(1 + fcLspGHz) + 0.33;
                table3gpp->m_uLgASA = -0.08 * log10(1 + fcLspGHz) + 1.81;
                table3gpp->m_sigLgASA = 0.05 * log10(1 + fcLspGHz) + 0.3;
                table3gpp->m_uLgZSA = -0.04 * log10(1 + fcLspGHz) + 0.92;
                table3gpp->m_sigLgZSA = -0.07 * log10(1 + fcLspGHz) + 0.41;
                table3gpp->m_uLgZSD = uLgZSD;
                table3gpp->m_sigLgZSD = 0.35;
                table3gpp->m_offsetZOD = offsetZOD;
                table3gpp->m_cDS = 11e-9;
                table3gpp->m_cASD = 10;
                table3gpp->m_cASA = 22;
                table3gpp->m_cZSA = 7;
                table3gpp->m_uK = 0;
                table3gpp->m_sigK = 0;
                table3gpp->m_rTau = 2.1;
                table3gpp->m_uXpr = 8;
                table3gpp->m_sigXpr = 3;
                table3gpp->m_perClusterShadowingStd = 3;
                table3gpp->m_perClusterRayDcorDistance = 15;
                table3gpp->m_blockerDcorDistance = 10;

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_UMi_NLOS[row][column];
                    }
                }
            }
            else //(o2i)
            {
                table3gpp->m_numOfCluster = 12;
                table3gpp->m_raysPerCluster = 20;
                table3gpp->m_uLgDS = -6.62;
                table3gpp->m_sigLgDS = 0.32;
                table3gpp->m_uLgASD = 1.25;
                table3gpp->m_sigLgASD = 0.42;
                table3gpp->m_uLgASA = 1.76;
                table3gpp->m_sigLgASA = 0.16;
                table3gpp->m_uLgZSA = 1.01;
                table3gpp->m_sigLgZSA = 0.43;
                // Table 7.5-8 note 5: the ZSD parameters of an O2I link are those of
                // the LOS state of its outdoor part.
                table3gpp->m_uLgZSD =
                    los ? std::max(-0.21,
                                   -14.8 * distance2D / 1000.0 + 0.01 * std::abs(hUT - hBS) + 0.83)
                        : uLgZSD;
                table3gpp->m_sigLgZSD = 0.35;
                table3gpp->m_offsetZOD = los ? 0 : offsetZOD;
                table3gpp->m_cDS = 11e-9;
                table3gpp->m_cASD = 5;
                table3gpp->m_cASA = 8;
                table3gpp->m_cZSA = 3;
                table3gpp->m_uK = 0;
                table3gpp->m_sigK = 0;
                table3gpp->m_rTau = 2.2;
                table3gpp->m_uXpr = 9;
                table3gpp->m_sigXpr = 5;
                table3gpp->m_perClusterShadowingStd = 4;
                table3gpp->m_perClusterRayDcorDistance = 15;
                table3gpp->m_blockerDcorDistance = 5;

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_UMi_O2I[row][column];
                    }
                }
            }
        }
    }
    else if (m_scenario == "InH-OfficeMixed" || m_scenario == "InH-OfficeOpen")
    {
        // TR 38.901 Table 7.5-6 Part-2 note 6 and Table 7.5-10 note 4: below
        // 6 GHz, the frequency-dependent parameters use fc = 6 GHz.
        const double fcLspGHz = std::max(fcGHz, 6.0);
        NS_ASSERT_MSG(!o2i, "The indoor scenario does out support outdoor to indoor");
        if (los)
        {
            table3gpp->m_numOfCluster = 15;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.01 * log10(1 + fcLspGHz) - 7.692;
            table3gpp->m_sigLgDS = 0.18;
            table3gpp->m_uLgASD = 1.60;
            table3gpp->m_sigLgASD = 0.18;
            table3gpp->m_uLgASA = -0.19 * log10(1 + fcLspGHz) + 1.781;
            table3gpp->m_sigLgASA = 0.12 * log10(1 + fcLspGHz) + 0.119;
            table3gpp->m_uLgZSA = -0.26 * log10(1 + fcLspGHz) + 1.44;
            table3gpp->m_sigLgZSA = -0.04 * log10(1 + fcLspGHz) + 0.264;
            table3gpp->m_uLgZSD = -1.43 * log10(1 + fcLspGHz) + 2.228;
            table3gpp->m_sigLgZSD = 0.13 * log10(1 + fcLspGHz) + 0.30;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 3.91e-9;
            table3gpp->m_cASD = 5;
            table3gpp->m_cASA = 8;
            table3gpp->m_cZSA = 9;
            table3gpp->m_uK = 7;
            table3gpp->m_sigK = 4;
            table3gpp->m_rTau = 3.6;
            table3gpp->m_uXpr = 11;
            table3gpp->m_sigXpr = 4;
            table3gpp->m_perClusterShadowingStd = 6;
            table3gpp->m_perClusterRayDcorDistance = 10;
            table3gpp->m_blockerDcorDistance = 5;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_office_LOS[row][column];
                }
            }
        }
        else
        {
            table3gpp->m_numOfCluster = 19;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.28 * log10(1 + fcLspGHz) - 7.173;
            table3gpp->m_sigLgDS = 0.1 * log10(1 + fcLspGHz) + 0.055;
            table3gpp->m_uLgASD = 1.62;
            table3gpp->m_sigLgASD = 0.25;
            table3gpp->m_uLgASA = -0.11 * log10(1 + fcLspGHz) + 1.863;
            table3gpp->m_sigLgASA = 0.12 * log10(1 + fcLspGHz) + 0.059;
            table3gpp->m_uLgZSA = -0.15 * log10(1 + fcLspGHz) + 1.387;
            table3gpp->m_sigLgZSA = -0.09 * log10(1 + fcLspGHz) + 0.746;
            table3gpp->m_uLgZSD = 1.08;
            table3gpp->m_sigLgZSD = 0.36;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 3.91e-9;
            table3gpp->m_cASD = 5;
            table3gpp->m_cASA = 11;
            table3gpp->m_cZSA = 9;
            table3gpp->m_uK = 0;
            table3gpp->m_sigK = 0;
            table3gpp->m_rTau = 3;
            table3gpp->m_uXpr = 10;
            table3gpp->m_sigXpr = 4;
            table3gpp->m_perClusterShadowingStd = 3;
            table3gpp->m_perClusterRayDcorDistance = 10;
            table3gpp->m_blockerDcorDistance = 5;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_office_NLOS[row][column];
                }
            }
        }
    }
    else if (m_scenario == "V2V-Urban")
    {
        if (channelCondition->IsLos())
        {
            // 3GPP mentioned that 3.91 ns should be used when the Cluster DS (cDS)
            // entry is N/A.
            table3gpp->m_numOfCluster = 12;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.2 * log10(1 + fcGHz) - 7.5;
            table3gpp->m_sigLgDS = 0.1;
            table3gpp->m_uLgASD = -0.1 * log10(1 + fcGHz) + 1.6;
            table3gpp->m_sigLgASD = 0.1;
            table3gpp->m_uLgASA = -0.1 * log10(1 + fcGHz) + 1.6;
            table3gpp->m_sigLgASA = 0.1;
            table3gpp->m_uLgZSA = -0.1 * log10(1 + fcGHz) + 0.73;
            table3gpp->m_sigLgZSA = -0.04 * log10(1 + fcGHz) + 0.34;
            table3gpp->m_uLgZSD = -0.1 * log10(1 + fcGHz) + 0.73;
            table3gpp->m_sigLgZSD = -0.04 * log10(1 + fcGHz) + 0.34;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 5 * 1e-9;
            table3gpp->m_cASD = 17;
            table3gpp->m_cASA = 17;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 3.48;
            table3gpp->m_sigK = 2;
            table3gpp->m_rTau = 3;
            table3gpp->m_uXpr = 9;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_LOS[row][column];
                }
            }
        }
        else if (channelCondition->IsNlos())
        {
            table3gpp->m_numOfCluster = 19;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.3 * log10(1 + fcGHz) - 7;
            table3gpp->m_sigLgDS = 0.28;
            table3gpp->m_uLgASD = -0.08 * log10(1 + fcGHz) + 1.81;
            table3gpp->m_sigLgASD = 0.05 * log10(1 + fcGHz) + 0.3;
            table3gpp->m_uLgASA = -0.08 * log10(1 + fcGHz) + 1.81;
            table3gpp->m_sigLgASA = 0.05 * log10(1 + fcGHz) + 0.3;
            table3gpp->m_uLgZSA = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSA = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_uLgZSD = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSD = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 11 * 1e-9;
            table3gpp->m_cASD = 22;
            table3gpp->m_cASA = 22;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 0;   // N/A
            table3gpp->m_sigK = 0; // N/A
            table3gpp->m_rTau = 2.1;
            table3gpp->m_uXpr = 8;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_NLOS[row][column];
                }
            }
        }
        else if (channelCondition->IsNlosv())
        {
            table3gpp->m_numOfCluster = 19;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.4 * log10(1 + fcGHz) - 7;
            table3gpp->m_sigLgDS = 0.1;
            table3gpp->m_uLgASD = -0.1 * log10(1 + fcGHz) + 1.7;
            table3gpp->m_sigLgASD = 0.1;
            table3gpp->m_uLgASA = -0.1 * log10(1 + fcGHz) + 1.7;
            table3gpp->m_sigLgASA = 0.1;
            table3gpp->m_uLgZSA = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSA = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_uLgZSD = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSD = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 11 * 1e-9;
            table3gpp->m_cASD = 22;
            table3gpp->m_cASA = 22;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 0;
            table3gpp->m_sigK = 4.5;
            table3gpp->m_rTau = 2.1;
            table3gpp->m_uXpr = 8;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_LOS[row][column];
                }
            }
        }
        else
        {
            NS_FATAL_ERROR("Unknown channel condition");
        }
    }
    else if (m_scenario == "V2V-Highway")
    {
        if (channelCondition->IsLos())
        {
            table3gpp->m_numOfCluster = 12;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -8.3;
            table3gpp->m_sigLgDS = 0.2;
            table3gpp->m_uLgASD = 1.4;
            table3gpp->m_sigLgASD = 0.1;
            table3gpp->m_uLgASA = 1.4;
            table3gpp->m_sigLgASA = 0.1;
            table3gpp->m_uLgZSA = -0.1 * log10(1 + fcGHz) + 0.73;
            table3gpp->m_sigLgZSA = -0.04 * log10(1 + fcGHz) + 0.34;
            table3gpp->m_uLgZSD = -0.1 * log10(1 + fcGHz) + 0.73;
            table3gpp->m_sigLgZSD = -0.04 * log10(1 + fcGHz) + 0.34;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 5 * 1e-9;
            table3gpp->m_cASD = 17;
            table3gpp->m_cASA = 17;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 9;
            table3gpp->m_sigK = 3.5;
            table3gpp->m_rTau = 3;
            table3gpp->m_uXpr = 9;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_LOS[row][column];
                }
            }
        }
        else if (channelCondition->IsNlosv())
        {
            table3gpp->m_numOfCluster = 19;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -8.3;
            table3gpp->m_sigLgDS = 0.3;
            table3gpp->m_uLgASD = 1.5;
            table3gpp->m_sigLgASD = 0.1;
            table3gpp->m_uLgASA = 1.5;
            table3gpp->m_sigLgASA = 0.1;
            table3gpp->m_uLgZSA = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSA = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_uLgZSD = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSD = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 11 * 1e-9;
            table3gpp->m_cASD = 22;
            table3gpp->m_cASA = 22;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 0;
            table3gpp->m_sigK = 4.5;
            table3gpp->m_rTau = 2.1;
            table3gpp->m_uXpr = 8.0;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_LOS[row][column];
                }
            }
        }
        else if (channelCondition->IsNlos())
        {
            // TR 37.885 Table 6.2.3-1 has no NLOS column for the Highway scenario
            NS_LOG_WARN(
                "The fast fading parameters of V2V links for the NLOS condition in the Highway "
                "scenario are not defined in TR 37.885, use the ones of the Urban scenario "
                "instead");

            table3gpp->m_numOfCluster = 19;
            table3gpp->m_raysPerCluster = 20;
            table3gpp->m_uLgDS = -0.3 * log10(1 + fcGHz) - 7;
            table3gpp->m_sigLgDS = 0.28;
            table3gpp->m_uLgASD = -0.08 * log10(1 + fcGHz) + 1.81;
            table3gpp->m_sigLgASD = 0.05 * log10(1 + fcGHz) + 0.3;
            table3gpp->m_uLgASA = -0.08 * log10(1 + fcGHz) + 1.81;
            table3gpp->m_sigLgASA = 0.05 * log10(1 + fcGHz) + 0.3;
            table3gpp->m_uLgZSA = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSA = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_uLgZSD = -0.04 * log10(1 + fcGHz) + 0.92;
            table3gpp->m_sigLgZSD = -0.07 * log10(1 + fcGHz) + 0.41;
            table3gpp->m_offsetZOD = 0;
            table3gpp->m_cDS = 11 * 1e-9;
            table3gpp->m_cASD = 22;
            table3gpp->m_cASA = 22;
            table3gpp->m_cZSA = 7;
            table3gpp->m_cZSD = 7;
            table3gpp->m_uK = 0;   // N/A
            table3gpp->m_sigK = 0; // N/A
            table3gpp->m_rTau = 2.1;
            table3gpp->m_uXpr = 8;
            table3gpp->m_sigXpr = 3;
            table3gpp->m_perClusterShadowingStd = 4;

            for (uint8_t row = 0; row < 7; row++)
            {
                for (uint8_t column = 0; column < 7; column++)
                {
                    table3gpp->m_sqrtC[row][column] = sqrtC_UMi_NLOS[row][column];
                }
            }
        }
        else
        {
            NS_FATAL_ERROR("Unknown channel condition");
        }
    }
    else if (m_scenario.substr(0, 3) == "NTN")
    {
        std::string freqBand = fcGHz < 13 ? "S" : "Ka";

        double elevAngle = 0;
        // Whether aMob (the departure side) or bMob (the arrival side) is a satellite,
        // whose angle spreads are set by NOTE 8 of TR 38.811 Table 6.7.2
        bool aIsSatellite = false;
        bool bIsSatellite = false;

        Ptr<MobilityModel> aMobNonConst = ConstCast<MobilityModel>(aMob);
        Ptr<MobilityModel> bMobNonConst = ConstCast<MobilityModel>(bMob);

        if (DynamicCast<GeocentricConstantPositionMobilityModel>(
                ConstCast<MobilityModel>(aMob)) && // Transform to NS_ASSERT
            DynamicCast<GeocentricConstantPositionMobilityModel>(
                ConstCast<MobilityModel>(bMob))) // check if aMob and bMob are of type
        // GeocentricConstantPositionMobilityModel
        {
            Ptr<GeocentricConstantPositionMobilityModel> aNTNMob =
                DynamicCast<GeocentricConstantPositionMobilityModel>(aMobNonConst);
            Ptr<GeocentricConstantPositionMobilityModel> bNTNMob =
                DynamicCast<GeocentricConstantPositionMobilityModel>(bMobNonConst);

            if (aNTNMob->GetGeographicPosition().z <
                bNTNMob->GetGeographicPosition().z) // b is the HAPS/Satellite
            {
                elevAngle = aNTNMob->GetElevationAngle(bNTNMob);
                if (bNTNMob->GetGeographicPosition().z > 50000)
                {
                    bIsSatellite = true;
                }
            }
            else // a is the HAPS/Satellite
            {
                elevAngle = bNTNMob->GetElevationAngle(aNTNMob);
                if (aNTNMob->GetGeographicPosition().z > 50000)
                {
                    aIsSatellite = true;
                }
            }
        }
        else
        {
            NS_FATAL_ERROR("Mobility Models needs to be of type Geocentric for NTN scenarios");
        }

        // Round the elevation angle into a two-digits integer between 10 and 90.
        int elevAngleQuantized = elevAngle < 10 ? 10 : round(elevAngle / 10) * 10;

        if (m_scenario == "NTN-DenseUrban")
        {
            if (channelCondition->IsLos())
            {
                table3gpp->m_uLgDS = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];

                table3gpp->m_uLgASD = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];

                table3gpp->m_uLgASA = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];

                table3gpp->m_uLgZSD = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];

                table3gpp->m_uK = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNDenseUrbanLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_DenseUrban_LOS[row][column];
                    }
                }
            }
            else if (channelCondition->IsNlos())
            {
                table3gpp->m_uLgDS = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_rTau = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNDenseUrbanNLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_DenseUrban_NLOS[row][column];
                    }
                }
            }
        }
        else if (m_scenario == "NTN-Urban")
        {
            if (channelCondition->IsLos())
            {
                table3gpp->m_uLgDS = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNUrbanLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_Urban_LOS[row][column];
                    }
                }
            }
            else if (channelCondition->IsNlos())
            {
                table3gpp->m_uLgDS = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNUrbanNLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                const auto& sqrtC =
                    freqBand == "S" ? sqrtC_NTN_Urban_NLOS_S : sqrtC_NTN_Urban_NLOS_Ka;
                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC.at(elevAngleQuantized)[row][column];
                    }
                }
            }
        }
        else if (m_scenario == "NTN-Suburban")
        {
            if (channelCondition->IsLos())
            {
                table3gpp->m_uLgDS = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNSuburbanLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_Suburban_LOS[row][column];
                    }
                }
            }
            else if (channelCondition->IsNlos())
            {
                table3gpp->m_uLgDS = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNSuburbanNLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_Suburban_NLOS[row][column];
                    }
                }
            }
        }
        else if (m_scenario == "NTN-Rural")
        {
            if (channelCondition->IsLos())
            {
                table3gpp->m_uLgDS = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNRuralLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                for (uint8_t row = 0; row < 7; row++)
                {
                    for (uint8_t column = 0; column < 7; column++)
                    {
                        table3gpp->m_sqrtC[row][column] = sqrtC_NTN_Rural_LOS[row][column];
                    }
                }
            }
            else if (channelCondition->IsNlos())
            {
                table3gpp->m_uLgDS = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uLgDS];
                table3gpp->m_sigLgDS = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigLgDS];
                table3gpp->m_uLgASD = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uLgASD];
                table3gpp->m_sigLgASD = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASD];
                table3gpp->m_uLgASA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uLgASA];
                table3gpp->m_sigLgASA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigLgASA];
                table3gpp->m_uLgZSA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSA];
                table3gpp->m_sigLgZSA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSA];
                table3gpp->m_uLgZSD = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uLgZSD];
                table3gpp->m_sigLgZSD = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigLgZSD];
                table3gpp->m_uK = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uK];
                table3gpp->m_sigK = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigK];
                table3gpp->m_rTau = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[rTau];
                table3gpp->m_uXpr = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[uXpr];
                table3gpp->m_sigXpr = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[sigXpr];
                table3gpp->m_numOfCluster =
                    NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[numOfCluster];
                table3gpp->m_raysPerCluster =
                    NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[raysPerCluster];
                table3gpp->m_cDS = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[cDS] * 1e-9;
                table3gpp->m_cASD = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[cASD];
                table3gpp->m_cASA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[cASA];
                table3gpp->m_cZSA = NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[cZSA];
                table3gpp->m_perClusterShadowingStd =
                    NTNRuralNLOS.at(freqBand).at(elevAngleQuantized)[perClusterShadowingStd];

                if (freqBand == "S")
                {
                    for (uint8_t row = 0; row < 7; row++)
                    {
                        for (uint8_t column = 0; column < 7; column++)
                        {
                            table3gpp->m_sqrtC[row][column] =
                                sqrtC_NTN_Rural_NLOS_S.at(elevAngleQuantized)[row][column];
                        }
                    }
                }
                else if (freqBand == "Ka")
                {
                    for (uint8_t row = 0; row < 7; row++)
                    {
                        for (uint8_t column = 0; column < 7; column++)
                        {
                            table3gpp->m_sqrtC[row][column] =
                                sqrtC_NTN_Rural_NLOS_Ka.at(elevAngleQuantized)[row][column];
                        }
                    }
                }
            }
        }
        // NOTE 8: the departure angle spreads of a satellite are zero, that is
        // lgASD and lgZSD are -inf with zero standard deviations
        if (aIsSatellite || bIsSatellite)
        {
            table3gpp->m_uLgASD = -std::numeric_limits<double>::infinity();
            table3gpp->m_sigLgASD = 0;
            table3gpp->m_uLgZSD = -std::numeric_limits<double>::infinity();
            table3gpp->m_sigLgZSD = 0;
        }
        // The tables are written with the satellite as the departure side, but the
        // lower node id is the departure side of the generation: the LSPs of a
        // satellite with the higher id are drawn as tabulated and then swapped.
        if (bIsSatellite)
        {
            table3gpp->m_swapAngleSpreads = true;
            std::swap(table3gpp->m_cASD, table3gpp->m_cASA);
            table3gpp->m_cZSD = table3gpp->m_cZSA;
            table3gpp->m_cZSA = 0;
        }
    }
    else
    {
        NS_FATAL_ERROR("unknown scenarios");
    }

    return table3gpp;
}

bool
ThreeGppChannelModel::NewChannelParamsNeeded(uint64_t channelParamsKey,
                                             Ptr<const ChannelCondition> condition,
                                             Ptr<const MobilityModel> aMob,
                                             Ptr<const MobilityModel> bMob) const
{
    NS_LOG_FUNCTION(this);

    if (const auto it = m_channelParamsMap.find(channelParamsKey); it == m_channelParamsMap.end())
    {
        NS_LOG_DEBUG("New channel parameters will be created for the first time for this link:"
                     << channelParamsKey);
        return true;
    }
    else
    {
        if (!m_updatePeriod.IsZero())
        {
            const double endpointDisplacement =
                ComputeEndpointDisplacement2d(aMob,
                                              bMob,
                                              it->second->m_lastPositionFirst,
                                              it->second->m_lastPositionSecond);

            if (endpointDisplacement > kMaxConsistencyStepMeters)
            {
                NS_LOG_DEBUG("New channel parameters needed because endpoint displacement > 1 m");
                return true;
            }
        }

        if (!condition->IsEqual(it->second->m_losCondition, it->second->m_o2iCondition))
        {
            NS_LOG_DEBUG("New channel parameters needed because LOS or O2I condition changed");
            return true;
        }

        // The Procedure A update operates on the cluster-level structures, which
        // the large bandwidth modeling replaces by per-ray taps. With
        // InterUeSpatialConsistency enabled the regenerated parameters remain
        // consistent with the previous position.
        if (m_largeBandwidthArrayModeling && ChannelUpdateNeeded(it->second, aMob, bMob))
        {
            NS_LOG_DEBUG("New channel parameters needed because the large bandwidth modeling "
                         "replaces the channel update by a regeneration");
            return true;
        }
    }
    return false;
}

bool
ThreeGppChannelModel::NewChannelMatrixNeeded(const uint64_t channelMatrixKey,
                                             Ptr<const ThreeGppChannelParams> channelParams,
                                             Ptr<const PhasedArrayModel> aAntenna,
                                             Ptr<const PhasedArrayModel> bAntenna) const
{
    NS_LOG_FUNCTION(this);
    if (const auto itMatrix = m_channelMatrixMap.find(channelMatrixKey);
        itMatrix == m_channelMatrixMap.end())
    {
        NS_LOG_DEBUG("Generate a new channel matrix. Matrix not found.");
        // This function call is needed because of the API of PhasedArrayModel/UniformPlannarArray,
        // which assumes that this function is called when the channel is created
        const bool channelNeedsToBeCreated = aAntenna->IsChannelOutOfDate(bAntenna);
        NS_ASSERT_MSG(channelNeedsToBeCreated,
                      "This assert is to ensure that this code stays aligned with "
                      "PhasedArrayModel/UniformPlannarArray "
                      "API, which expects that this function is being called on the initial "
                      "channel matrix creation.");
        return true;
    }
    else
    {
        const Time paramsT = channelParams->m_generatedTime;
        const Time matrixT = itMatrix->second->m_generatedTime;
        const bool paramsNewer = paramsT > matrixT;
        const bool antennaChanged = AntennaSetupChanged(aAntenna, bAntenna, itMatrix->second);

        // channel parameters changed
        if (paramsNewer || antennaChanged)
        {
            NS_LOG_DEBUG("Generate a new channel matrix: paramsNewer="
                         << paramsNewer << " antennaChanged=" << antennaChanged << " paramsT="
                         << paramsT.As(Time::NS) << " matrixT=" << matrixT.As(Time::NS));
            return true;
        }
        return false;
    }
}

bool
ThreeGppChannelModel::ChannelUpdateNeeded(Ptr<const ThreeGppChannelParams> channelParams,
                                          Ptr<const MobilityModel> aMob,
                                          Ptr<const MobilityModel> bMob) const
{
    NS_LOG_FUNCTION(this);
    // Channel updates are disabled
    if (m_updatePeriod.IsZero())
    {
        return false;
    }

    const double endpointDisplacement =
        ComputeEndpointDisplacement2d(aMob,
                                      bMob,
                                      channelParams->m_lastPositionFirst,
                                      channelParams->m_lastPositionSecond);

    // No endpoint displacement -> no channel consistency update needed
    if (endpointDisplacement < kNoDisplacementEpsMeters)
    {
        return false;
    }

    NS_ABORT_MSG_IF(endpointDisplacement > kMaxConsistencyStepMeters,
                    "Endpoint displacement exceeded 1 m; channel parameters should have been "
                    "regenerated before attempting a consistency update.");

    // if the spatial consistency update period has elapsed, update the channel
    if (Simulator::Now() - channelParams->m_generatedTime > m_updatePeriod)
    {
        NS_LOG_DEBUG("Updating channel generated at "
                     << channelParams->m_generatedTime.As(Time::NS));
        return true;
    }
    return false;
}

bool
ThreeGppChannelModel::AntennaSetupChanged(Ptr<const PhasedArrayModel> aAntenna,
                                          Ptr<const PhasedArrayModel> bAntenna,
                                          Ptr<const ChannelMatrix> channelMatrix) const
{
    NS_LOG_FUNCTION(this);
    // This allows changing the number of antenna ports during execution,
    // which is used by nr's initial association.
    const size_t sAntNumElems = aAntenna->GetNumElems();
    const size_t uAntNumElems = bAntenna->GetNumElems();
    const size_t chanNumRows = channelMatrix->m_channel.GetNumRows();
    const size_t chanNumCols = channelMatrix->m_channel.GetNumCols();
    const bool dimsMatchNormal = uAntNumElems == chanNumRows && sAntNumElems == chanNumCols;
    const bool dimsMatchSwapped = uAntNumElems == chanNumCols && sAntNumElems == chanNumRows;
    const bool dimsMismatch = !(dimsMatchNormal || dimsMatchSwapped);
    const bool channelOutOfDate = aAntenna->IsChannelOutOfDate(bAntenna);
    const bool changed = dimsMismatch || channelOutOfDate;

    if (changed)
    {
        NS_LOG_DEBUG("AntennaSetupChanged: dimsMismatch="
                     << dimsMismatch << " channelOutOfDate=" << channelOutOfDate
                     << " uAntNumElems=" << uAntNumElems << " sAntNumElems=" << sAntNumElems
                     << " chanNumRows=" << chanNumRows << " chanNumCols=" << chanNumCols
                     << " aAntennaId=" << aAntenna->GetId() << " bAntennaId=" << bAntenna->GetId());
    }

    return changed;
}

Ptr<const MatrixBasedChannelModel::ChannelMatrix>
ThreeGppChannelModel::GetChannel(Ptr<const MobilityModel> aMob,
                                 Ptr<const MobilityModel> bMob,
                                 Ptr<const PhasedArrayModel> aAntenna,
                                 Ptr<const PhasedArrayModel> bAntenna)
{
    NS_LOG_FUNCTION(this);

    // Compute the channel params key. The key is reciprocal, i.e., key (a, b) = key (b, a)
    const uint64_t channelParamsKey =
        GetKey(aMob->GetObject<Node>()->GetId(), bMob->GetObject<Node>()->GetId());
    // retrieve the channel condition
    const Ptr<const ChannelCondition> condition =
        m_channelConditionModel->GetChannelCondition(aMob, bMob);
    // Enforce canonical ordering when selecting scenario parameters.
    Ptr<const MobilityModel> aMobOrdered = aMob;
    Ptr<const MobilityModel> bMobOrdered = bMob;
    if (aMob->GetObject<Node>()->GetId() > bMob->GetObject<Node>()->GetId())
    {
        std::swap(aMobOrdered, bMobOrdered);
    }
    // get the 3GPP parameters
    const Ptr<const ParamsTable> table3gpp = GetThreeGppTable(aMobOrdered, bMobOrdered, condition);

    if (NewChannelParamsNeeded(channelParamsKey, condition, aMob, bMob))
    {
        NS_LOG_DEBUG(
            "Create new or regenerate the channel parameters because the condition has changed");
        m_channelParamsMap.insert_or_assign(channelParamsKey,
                                            GenerateChannelParameters(condition,
                                                                      table3gpp,
                                                                      aMobOrdered,
                                                                      bMobOrdered,
                                                                      aAntenna,
                                                                      bAntenna));
        ScheduleClearCaches();
    }
    else
    {
        const auto it = m_channelParamsMap.find(channelParamsKey);
        NS_ASSERT(it != m_channelParamsMap.end());
        if (ChannelUpdateNeeded(it->second, aMob, bMob))
        {
            NS_LOG_DEBUG("Update the channel parameters using consistency procedure");
            UpdateChannelParameters(it->second, condition, aMob, bMob);
        }
        else
        {
            NS_LOG_DEBUG("No channel params update. Using already existing channel params.");
        }
    }

    // Compute the channel matrix key. The key is reciprocal, i.e., key (a, b) = key (b, a)
    const uint64_t channelMatrixKey = GetKey(aAntenna->GetId(), bAntenna->GetId());
    // If the channel matrix is not present in the map or if it has to be updated
    if (NewChannelMatrixNeeded(channelMatrixKey,
                               m_channelParamsMap.find(channelParamsKey)->second,
                               aAntenna,
                               bAntenna))
    {
        m_channelMatrixMap.insert_or_assign(
            channelMatrixKey,
            GetNewChannel(m_channelParamsMap.find(channelParamsKey)->second,
                          table3gpp,
                          aMob,
                          bMob,
                          aAntenna,
                          bAntenna));
    }

    NS_ASSERT(m_channelMatrixMap.contains(channelMatrixKey));
    return m_channelMatrixMap.find(channelMatrixKey)->second;
}

Ptr<const MatrixBasedChannelModel::ChannelParams>
ThreeGppChannelModel::GetParams(Ptr<const MobilityModel> aMob, Ptr<const MobilityModel> bMob) const
{
    NS_LOG_FUNCTION(this);

    // Compute the channel key. The key is reciprocal, i.e., key (a, b) = key (b, a)
    const uint64_t channelParamsKey =
        GetKey(aMob->GetObject<Node>()->GetId(), bMob->GetObject<Node>()->GetId());

    if (m_channelParamsMap.contains(channelParamsKey))
    {
        return m_channelParamsMap.find(channelParamsKey)->second;
    }
    NS_LOG_WARN("Channel params map not found. Returning a nullptr.");
    return nullptr;
}

void
ThreeGppChannelModel::GetLspCorrelationDistances(std::array<double, 7>& los,
                                                 std::array<double, 7>& nlos,
                                                 std::array<double, 7>& o2i) const
{
    // TR 38.901 Table 7.5-6 correlation distances in the horizontal plane
    // (meters), in canonical parameter order [SF,K,DS,ASD,ASA,ZSD,ZSA]. The
    // NLOS/O2I columns have no K entry, so theirs is a 0 placeholder.
    // The V2V distances of TR 37.885 Table 6.2.3-1 are those of UMi; NLOSv
    // links take the NLOS ones, as in that table. The TR 38.811 Tables
    // 6.7.2-1a to 6.7.2-8b of the NTN scenarios take the UMa distances, and
    // the RMa ones for NTN-Rural.
    los = {37, 12, 30, 18, 15, 15, 15};
    nlos = {50, 0, 40, 50, 50, 50, 50};
    o2i = {7, 0, 10, 11, 17, 25, 25};
    if (m_scenario == "UMi-StreetCanyon" || m_scenario == "V2V-Urban" ||
        m_scenario == "V2V-Highway")
    {
        los = {10, 15, 7, 8, 8, 12, 12};
        nlos = {13, 0, 10, 10, 9, 10, 10};
        o2i = {7, 0, 10, 11, 17, 25, 25};
    }
    else if (m_scenario == "RMa" || m_scenario == "NTN-Rural")
    {
        los = {37, 40, 50, 25, 35, 15, 15};
        nlos = {120, 0, 36, 30, 40, 50, 50};
        o2i = nlos;
    }
    else if (m_scenario == "InH-OfficeMixed" || m_scenario == "InH-OfficeOpen")
    {
        los = {10, 4, 8, 7, 5, 4, 4};
        nlos = {6, 0, 5, 3, 3, 4, 4};
        o2i = nlos;
    }
}

double
ThreeGppChannelModel::SampleSpatiallyCorrelatedNormal(uint32_t siteNodeId,
                                                      uint8_t condSlot,
                                                      uint32_t region,
                                                      uint32_t varId,
                                                      const Vector& position,
                                                      double corrDist) const
{
    // One independent field per (site, condition slot, spatial region, variate).
    const uint64_t fieldKey = SpatialGaussianField::InRegion(
        (static_cast<uint64_t>(siteNodeId) << 32) | (static_cast<uint64_t>(condSlot) << 29) |
            static_cast<uint64_t>(varId),
        region);

    if (corrDist <= 0.0)
    {
        return kClusterField.Sample(fieldKey, position, corrDist);
    }

    // The window weights depend only on (position, corrDist), which are shared
    // by every variate drawn for one link (and, for the cluster/ray variates,
    // by all of them), so they are cached and reused across the thousands of
    // field draws of one channel generation.
    if (m_fieldWindowPos.x != position.x || m_fieldWindowPos.y != position.y)
    {
        m_fieldWindowPos = position;
        m_fieldWindowCache.clear();
    }
    auto [wIt, wInserted] = m_fieldWindowCache.try_emplace(corrDist);
    if (wInserted)
    {
        wIt->second = SpatialGaussianField::ComputeWindow(position, corrDist);
    }
    return kClusterField.SampleWindow(fieldKey, wIt->second);
}

double
ThreeGppChannelModel::GetClusterCorrelationDistance(
    ChannelCondition::LosConditionValue losCondition,
    bool isO2i) const
{
    // TR 38.901 Table 7.6.3.1-2, correlation distance of the cluster and ray
    // specific random variables in the horizontal plane (meters). Scenarios
    // without a column (V2V, NTN) fall back to the UMa distances.
    double los = 40;
    double nlos = 50;
    double o2i = 15;
    if (m_scenario == "UMi-StreetCanyon")
    {
        los = 12;
        nlos = 15;
        o2i = 15;
    }
    else if (m_scenario == "RMa")
    {
        los = 50;
        nlos = 60;
        o2i = 15;
    }
    else if (m_scenario == "InH-OfficeMixed" || m_scenario == "InH-OfficeOpen")
    {
        los = 10;
        nlos = 10;
        o2i = 10;
    }
    return isO2i ? o2i : (losCondition == ChannelCondition::LOS ? los : nlos);
}

double
ThreeGppChannelModel::ScNormal(uint32_t varId) const
{
    if (!m_scDrawCtx.active)
    {
        return m_normalRv->GetValue();
    }
    return SampleSpatiallyCorrelatedNormal(m_scDrawCtx.siteNodeId,
                                           m_scDrawCtx.condSlot,
                                           m_scDrawCtx.region,
                                           varId,
                                           m_scDrawCtx.termPos,
                                           m_scDrawCtx.corrDist);
}

double
ThreeGppChannelModel::ScUniform01(uint32_t varId) const
{
    if (!m_scDrawCtx.active)
    {
        return m_uniformRv->GetValue(0, 1);
    }
    // Probability-integral transform preserving the spatial correlation of the
    // underlying Gaussian field; clamped so log() and tan() consumers remain
    // finite.
    const double u = 0.5 * std::erfc(-ScNormal(varId) * M_SQRT1_2);
    return std::clamp(u, 1e-12, 1.0 - 1e-12);
}

ThreeGppChannelModel::LargeScaleParameters
ThreeGppChannelModel::GenerateLSPs(Ptr<const ChannelCondition> channelCondition,
                                   Ptr<const ParamsTable> table3gpp,
                                   Ptr<const MobilityModel> siteMob,
                                   Ptr<const MobilityModel> termMob) const
{
    NS_LOG_FUNCTION(this);
    // Every correlation matrix follows the order [SF,K,DS,ASD,ASA,ZSD,ZSA]. The
    // NLOS and O2I columns of TR 38.901 Table 7.5-6, which have no K-factor, have
    // an uncorrelated K entry with zero mean and deviation, so their K-factor is
    // 0 dB whatever its variate, and the other LSPs keep their joint distribution.
    constexpr uint8_t numLsps = 7;
    std::array<double, numLsps> lspIndepRandomVar;
    if (!m_channelConditionModel->IsInterUeSpatialConsistencyEnabled())
    {
        for (auto& var : lspIndepRandomVar)
        {
            var = m_normalRv->GetValue();
        }
    }
    else
    {
        // Inter-UE spatial consistency (TR 38.901 Sec. 7.6.3.1): replace the
        // i.i.d. draws with samples of per-site spatially-correlated Gaussian
        // fields evaluated at the terminal position. The cross-correlation
        // multiply below is untouched.
        std::array<double, 7> corrLos;
        std::array<double, 7> corrNlos;
        std::array<double, 7> corrO2i;
        GetLspCorrelationDistances(corrLos, corrNlos, corrO2i);

        // Condition slot selecting the field set: LOS=0, NLOS=1, O2I=2.
        const bool isO2i = channelCondition->GetO2iCondition() == ChannelCondition::O2I;
        const bool isLos = channelCondition->GetLosCondition() == ChannelCondition::LOS;
        const uint8_t condSlot = isO2i ? 2 : (isLos ? 0 : 1);
        const auto& corrDist = isO2i ? corrO2i : (isLos ? corrLos : corrNlos);
        const uint32_t siteNodeId = siteMob->GetObject<Node>()->GetId();
        const Vector termPos = termMob->GetPosition();
        // UTs on different floors have independent fields (TR 38.901 Sec. 7.5 Step 4)
        const uint32_t region =
            m_channelConditionModel->GetSpatialConsistencyRegion(termMob, channelCondition);
        // The SF variate is the one of the shadow fading applied by
        // ThreeGppPropagationLossModel, which samples the same field with the
        // same Table 7.5-6 correlation distance. As the first row of every
        // m_sqrtC is (1, 0, ..., 0), the other LSPs then hold their Table 7.5-6
        // cross-correlations with the shadow fading actually applied. The SF of
        // the LSP vector is a received power gain, whereas the propagation loss
        // model subtracts its shadowing value from the received power, hence the
        // sign change.
        lspIndepRandomVar[0] =
            -ThreeGppPropagationLossModel::SampleSpatiallyCorrelatedNormal(siteNodeId,
                                                                           condSlot,
                                                                           region,
                                                                           termPos,
                                                                           corrDist[0]);
        for (uint8_t paramId = 1; paramId < numLsps; paramId++)
        {
            // The K-factor belongs to the LOS path, so its variate always comes
            // from the LOS field: the NLOS and O2I columns have no K entry.
            const bool isK = paramId == 1;
            lspIndepRandomVar[paramId] =
                SampleSpatiallyCorrelatedNormal(siteNodeId,
                                                isK ? 0 : condSlot,
                                                region,
                                                paramId,
                                                termPos,
                                                isK ? corrLos[1] : corrDist[paramId]);
        }
    }
    std::array<double, numLsps> lsp{};
    for (uint8_t row = 0; row < numLsps; row++)
    {
        for (uint8_t column = 0; column <= row; column++)
        {
            lsp[row] += table3gpp->m_sqrtC[row][column] * lspIndepRandomVar[column];
        }
    }

    // NOTE the shadowing is applied by the propagation loss model
    LargeScaleParameters lsps;
    lsps.kFactor = lsp[1] * table3gpp->m_sigK + table3gpp->m_uK;
    lsps.DS = pow(10, lsp[2] * table3gpp->m_sigLgDS + table3gpp->m_uLgDS);
    lsps.ASD = pow(10, lsp[3] * table3gpp->m_sigLgASD + table3gpp->m_uLgASD);
    lsps.ASA = pow(10, lsp[4] * table3gpp->m_sigLgASA + table3gpp->m_uLgASA);
    lsps.ZSD = pow(10, lsp[5] * table3gpp->m_sigLgZSD + table3gpp->m_uLgZSD);
    lsps.ZSA = pow(10, lsp[6] * table3gpp->m_sigLgZSA + table3gpp->m_uLgZSA);
    lsps.ASD = std::min(lsps.ASD, 104.0);
    lsps.ASA = std::min(lsps.ASA, 104.0);
    lsps.ZSD = std::min(lsps.ZSD, 52.0);
    lsps.ZSA = std::min(lsps.ZSA, 52.0);
    if (table3gpp->m_swapAngleSpreads)
    {
        std::swap(lsps.ASD, lsps.ASA);
        std::swap(lsps.ZSD, lsps.ZSA);
    }
    NS_LOG_INFO("K-factor=" << lsps.kFactor << ", DS=" << lsps.DS << ", ASD=" << lsps.ASD
                            << ", ASA=" << lsps.ASA << ", ZSD=" << lsps.ZSD
                            << ", ZSA=" << lsps.ZSA);
    return lsps;
}

void
ThreeGppChannelModel::GenerateClusterDelays(const double DS,
                                            Ptr<const ParamsTable> table3gpp,
                                            double* minTau,
                                            DoubleVector* clusterDelays) const
{
    NS_LOG_FUNCTION(this);

    NS_ASSERT_MSG(DS > 0, "Delay spread must be positive");
    NS_ASSERT_MSG(table3gpp->m_numOfCluster > 0, "Number of clusters must be positive");

    // Clear output vector and resize
    clusterDelays->clear();
    clusterDelays->resize(table3gpp->m_numOfCluster);

    for (uint8_t cIndex = 0; cIndex < table3gpp->m_numOfCluster; cIndex++)
    {
        const double tau =
            -1 * table3gpp->m_rTau * DS * log(ScUniform01(ScFieldVarId(0, cIndex, 0))); //(7.5-1)
        if (*minTau > tau)
        {
            *minTau = tau;
        }
        (*clusterDelays)[cIndex] = tau;
    }

    for (uint8_t cIndex = 0; cIndex < table3gpp->m_numOfCluster; cIndex++)
    {
        (*clusterDelays)[cIndex] -= *minTau;
    }
    // perform cluster delay sorting as per (7.5-2)
    std::ranges::sort(*clusterDelays);
}

void
ThreeGppChannelModel::GenerateClusterShadowingTerm(Ptr<const ParamsTable> table3gpp,
                                                   DoubleVector* clusterShadowing) const
{
    NS_LOG_FUNCTION(this);
    clusterShadowing->clear();
    clusterShadowing->resize(table3gpp->m_numOfCluster);

    for (uint8_t cIndex = 0; cIndex < table3gpp->m_numOfCluster; cIndex++)
    {
        (*clusterShadowing)[cIndex] =
            ScNormal(ScFieldVarId(1, cIndex, 0)) * table3gpp->m_perClusterShadowingStd;
    }
}

void
ThreeGppChannelModel::UpdateClusterShadowingTerm(Ptr<const ParamsTable> table3gpp,
                                                 DoubleVector* clusterShadowing,
                                                 const double displacementLength) const
{
    NS_LOG_FUNCTION(this);
    // Normalized auto correlation function 7.4-5
    const double R = exp(-1 * displacementLength / table3gpp->m_perClusterRayDcorDistance);

    for (auto& shadowing : *clusterShadowing)
    {
        // compute a new correlated shadowing
        shadowing = R * shadowing +
                    sqrt(1 - R * R) * m_normalRv->GetValue() * table3gpp->m_perClusterShadowingStd;
    }
}

void
ThreeGppChannelModel::GenerateClusterPowers(const DoubleVector& clusterDelays,
                                            const double DS,
                                            Ptr<const ParamsTable> table3gpp,
                                            const DoubleVector& clusterShadowing,
                                            DoubleVector* clusterPowers) const
{
    NS_LOG_FUNCTION(this);
    // Clear and resize the output vector
    clusterPowers->clear();
    clusterPowers->resize(clusterDelays.size());

    double powerSum = 0;
    for (size_t cIndex = 0; cIndex < clusterDelays.size(); cIndex++)
    {
        const double power =
            exp(-1 * clusterDelays[cIndex] * (table3gpp->m_rTau - 1) / table3gpp->m_rTau / DS) *
            pow(10, -1 * clusterShadowing[cIndex] / 10.0); //(7.5-5)
        powerSum += power;
        (*clusterPowers)[cIndex] = power;
    }

    // Normalize cluster powers with NS_ASSERT for division-by-zero protection

    NS_ASSERT_MSG(powerSum > 0, "Power sum must be greater than zero. Time: " << Simulator::Now());

    for (size_t cIndex = 0; cIndex < clusterPowers->size(); cIndex++)
    {
        (*clusterPowers)[cIndex] = (*clusterPowers)[cIndex] / powerSum; //(7.5-6)
    }

    double totalPower = 0;
    for (size_t cIndex = 0; cIndex < clusterPowers->size(); cIndex++)
    {
        totalPower += (*clusterPowers)[cIndex];
    }

    NS_ASSERT_MSG(std::round(totalPower) == 1, "Total power must be equal to 1");
}

MatrixBasedChannelModel::DoubleVector
ThreeGppChannelModel::RemoveWeakClusters(DoubleVector* clusterPowers,
                                         DoubleVector* clusterDelays,
                                         DoubleVector* clusterShadowing,
                                         const ChannelCondition::LosConditionValue losCondition,
                                         Ptr<const ParamsTable> table3gpp,
                                         const double kFactor,
                                         double* powerMax) const
{
    NS_LOG_FUNCTION(this);
    DoubleVector clusterPowersForAngles;
    // this power is only for equation (7.5-9) and (7.5-14), not
    // for (7.5-22)

    if (losCondition == ChannelCondition::LOS)
    {
        const double kLinear = pow(10, kFactor / 10.0);

        for (uint8_t cIndex = 0; cIndex < table3gpp->m_numOfCluster; cIndex++)
        {
            if (cIndex == 0)
            {
                clusterPowersForAngles.push_back((*clusterPowers)[cIndex] / (1 + kLinear) +
                                                 kLinear / (1 + kLinear)); //(7.5-8)
            }
            else
            {
                clusterPowersForAngles.push_back((*clusterPowers)[cIndex] /
                                                 (1 + kLinear)); //(7.5-8)
            }
            if (*powerMax < clusterPowersForAngles[cIndex])
            {
                *powerMax = clusterPowersForAngles[cIndex];
            }
        }
    }
    else
    {
        for (uint8_t cIndex = 0; cIndex < table3gpp->m_numOfCluster; cIndex++)
        {
            clusterPowersForAngles.push_back((*clusterPowers)[cIndex]); //(7.5-6)
            if (*powerMax < clusterPowersForAngles[cIndex])
            {
                *powerMax = clusterPowersForAngles[cIndex];
            }
        }
    }

    // Remove the clusters more than 25 dB below the strongest one. The powers
    // with the LOS component of (7.5-8) are used only in (7.5-9) and (7.5-14),
    // so the threshold applies to the powers of (7.5-6). The first cluster of a
    // LOS link is always kept, as the LOS ray is added to it (7.5-30) and arrives
    // with its zero delay.
    const double thresh = std::pow(10, -2.5);
    const double maxClusterPower = *std::max_element(clusterPowers->begin(), clusterPowers->end());
    const uint8_t numKeptClusters = losCondition == ChannelCondition::LOS ? 1 : 0;
    for (uint8_t cIndex = table3gpp->m_numOfCluster; cIndex > numKeptClusters; cIndex--)
    {
        if ((*clusterPowers)[cIndex - 1] < thresh * maxClusterPower)
        {
            clusterPowersForAngles.erase(clusterPowersForAngles.begin() + cIndex - 1);
            clusterPowers->erase(clusterPowers->begin() + cIndex - 1);
            clusterDelays->erase(clusterDelays->begin() + cIndex - 1);
            clusterShadowing->erase(clusterShadowing->begin() + cIndex - 1);
        }
    }
    return clusterPowersForAngles;
}

double
ThreeGppChannelModel::LosDelayScaling(double kFactor)
{
    return 0.7705 - 0.0433 * kFactor + 2e-4 * pow(kFactor, 2) + 17e-6 * pow(kFactor, 3); //(7.5-3)
}

void
ThreeGppChannelModel::AdjustClusterDelaysForLosCondition(DoubleVector* clusterDelays,
                                                         const uint16_t reducedClusterNumber,
                                                         const double kFactor) const
{
    NS_LOG_FUNCTION(this);
    const double cTau = LosDelayScaling(kFactor);
    for (uint16_t cIndex = 0; cIndex < reducedClusterNumber; cIndex++)
    {
        (*clusterDelays)[cIndex] = (*clusterDelays)[cIndex] / cTau; //(7.5-4)
    }
}

double
ThreeGppChannelModel::CalculateCphi(const ChannelCondition::LosConditionValue losCondition,
                                    Ptr<const ParamsTable> table3gpp,
                                    const double kFactor)
{
    try
    {
        double cPhi = cNlosTablePhi.at(table3gpp->m_numOfCluster);
        if (losCondition == ChannelCondition::LOS)
        {
            cPhi *= 1.1035 - 0.028 * kFactor - 2e-3 * pow(kFactor, 2) +
                    1e-4 * pow(kFactor, 3); // (7.5-10)
        }
        return cPhi;
    }
    catch (const std::out_of_range&)
    {
        NS_FATAL_ERROR("Invalid cluster number in cNlosTablePhi");
    }
}

double
ThreeGppChannelModel::CalculateCtheta(const ChannelCondition::LosConditionValue losCondition,
                                      Ptr<const ParamsTable> table3gpp,
                                      const double kFactor)
{
    try
    {
        double cTheta = cNlosTableTheta.at(table3gpp->m_numOfCluster);
        if (losCondition == ChannelCondition::LOS)
        {
            cTheta *= 1.3086 + 0.0339 * kFactor - 0.0077 * pow(kFactor, 2) +
                      2e-4 * pow(kFactor, 3); // (7.5-15)
        }
        return cTheta;
    }
    catch (const std::out_of_range&)
    {
        NS_FATAL_ERROR("Invalid cluster number in cNlosTableTheta");
    }
}

void
ThreeGppChannelModel::GenerateClusterXnNLos(const uint16_t clusterNumber,
                                            std::vector<int>* clusterSign) const
{
    NS_LOG_FUNCTION(this);
    clusterSign->clear();
    clusterSign->resize(clusterNumber);

    for (uint16_t cIndex = 0; cIndex < clusterNumber; cIndex++)
    {
        int Xn = 1;
        if (ScUniform01(ScFieldVarId(2, cIndex, 0)) < 0.5)
        {
            Xn = -1;
        }

        (*clusterSign)[cIndex] = Xn;
    }
}

void
ThreeGppChannelModel::GenerateClusterAngles(Ptr<const ThreeGppChannelParams> channelParams,
                                            const DoubleVector& clusterPowerForAngles,
                                            const double powerMax,
                                            const double cPhi,
                                            const double cTheta,
                                            const LargeScaleParameters& lsps,
                                            Ptr<const MobilityModel> aMob,
                                            Ptr<const MobilityModel> bMob,
                                            Ptr<const ParamsTable> table3gpp,
                                            Double2DVector* clusterAngles) const
{
    NS_LOG_FUNCTION(this);
    clusterAngles->clear();
    clusterAngles->resize(4);

    DoubleVector clusterAoa;
    DoubleVector clusterAod;
    DoubleVector clusterZoa;
    DoubleVector clusterZod;

    clusterAoa.resize(channelParams->m_reducedClusterNumber);
    clusterAod.resize(channelParams->m_reducedClusterNumber);
    clusterZoa.resize(channelParams->m_reducedClusterNumber);
    clusterZod.resize(channelParams->m_reducedClusterNumber);

    for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
    {
        const double logCalc = -1 * log(clusterPowerForAngles[cIndex] / powerMax);
        double angle = 2 * sqrt(logCalc) / 1.4 / cPhi; //(7.5-9)
        clusterAoa[cIndex] = lsps.ASA * angle;
        clusterAod[cIndex] = lsps.ASD * angle;
        angle = logCalc / cTheta; //(7.5-14)
        clusterZoa[cIndex] = lsps.ZSA * angle;
        clusterZod[cIndex] = lsps.ZSD * angle;
    }

    const Angles sAngle(bMob->GetPosition(), aMob->GetPosition());
    const Angles uAngle(aMob->GetPosition(), bMob->GetPosition());

    for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
    {
        int Xn = 1;
        if (ScUniform01(ScFieldVarId(3, cIndex, 0)) < 0.5)
        {
            Xn = -1;
        }

        clusterAoa[cIndex] = clusterAoa[cIndex] * Xn +
                             ScNormal(ScFieldVarId(4, cIndex, 0)) * lsps.ASA / 7.0 +
                             RadiansToDegrees(uAngle.GetAzimuth()); //(7.5-11)
        clusterAod[cIndex] = clusterAod[cIndex] * Xn +
                             ScNormal(ScFieldVarId(4, cIndex, 1)) * lsps.ASD / 7.0 +
                             RadiansToDegrees(sAngle.GetAzimuth());
        if (channelParams->m_o2iCondition == ChannelCondition::O2I)
        {
            clusterZoa[cIndex] = clusterZoa[cIndex] * Xn +
                                 ScNormal(ScFieldVarId(4, cIndex, 2)) * lsps.ZSA / 7.0 + 90;
            //(7.5-16)
        }
        else
        {
            clusterZoa[cIndex] = clusterZoa[cIndex] * Xn +
                                 ScNormal(ScFieldVarId(4, cIndex, 2)) * lsps.ZSA / 7.0 +
                                 RadiansToDegrees(uAngle.GetInclination()); //(7.5-16)
        }
        clusterZod[cIndex] =
            clusterZod[cIndex] * Xn + ScNormal(ScFieldVarId(4, cIndex, 3)) * lsps.ZSD / 7.0 +
            RadiansToDegrees(sAngle.GetInclination()) + table3gpp->m_offsetZOD; //(7.5-19)
    }

    if (channelParams->HasLosRay())
    {
        // The 7.5-12 can be rewrite as Theta_n,ZOA = Theta_n,ZOA - (Theta_1,ZOA - Theta_LOS,ZOA) =
        // Theta_n,ZOA - diffZOA, Similar as AOD, ZSA and ZSD.
        const double diffAoa = clusterAoa[0] - RadiansToDegrees(uAngle.GetAzimuth());
        const double diffAod = clusterAod[0] - RadiansToDegrees(sAngle.GetAzimuth());
        const double diffZsa = clusterZoa[0] - RadiansToDegrees(uAngle.GetInclination());
        const double diffZsd = clusterZod[0] - RadiansToDegrees(sAngle.GetInclination());

        for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
        {
            clusterAoa[cIndex] -= diffAoa; //(7.5-12)
            clusterAod[cIndex] -= diffAod;
            clusterZoa[cIndex] -= diffZsa; //(7.5-17)
            clusterZod[cIndex] -= diffZsd;
        }
    }

    const double sizeTemp = clusterZoa.size();
    for (uint8_t ind = 0; ind < 4; ind++)
    {
        DoubleVector angleDegree;
        switch (ind)
        {
        case 0:
            angleDegree = clusterAoa;
            break;
        case 1:
            angleDegree = clusterZoa;
            break;
        case 2:
            angleDegree = clusterAod;
            break;
        case 3:
            angleDegree = clusterZod;
            break;
        default:
            NS_FATAL_ERROR("Programming Error");
        }
        for (uint8_t nIndex = 0; nIndex < sizeTemp; nIndex++)
        {
            while (angleDegree[nIndex] > 360)
            {
                angleDegree[nIndex] -= 360;
            }

            while (angleDegree[nIndex] < 0)
            {
                angleDegree[nIndex] += 360;
            }

            if (ind == 1 || ind == 3)
            {
                if (angleDegree[nIndex] > 180)
                {
                    angleDegree[nIndex] = 360 - angleDegree[nIndex];
                }
            }
        }
        switch (ind)
        {
        case 0:
            clusterAoa = angleDegree;
            break;
        case 1:
            clusterZoa = angleDegree;
            break;
        case 2:
            clusterAod = angleDegree;
            break;
        case 3:
            clusterZod = angleDegree;
            break;
        default:
            NS_FATAL_ERROR("Programming Error");
        }
    }

    (*clusterAngles)[AOA_INDEX] = clusterAoa;
    (*clusterAngles)[AOD_INDEX] = clusterAod;
    (*clusterAngles)[ZOA_INDEX] = clusterZoa;
    (*clusterAngles)[ZOD_INDEX] = clusterZod;
}

void
ThreeGppChannelModel::UpdateClusterDelay(DoubleVector* clusterDelay,
                                         DoubleVector* delayConsistency,
                                         Ptr<const ThreeGppChannelParams> channelParams) const
{
    NS_LOG_FUNCTION(this);

    clusterDelay->clear();
    clusterDelay->resize(channelParams->m_reducedClusterNumber);

    NS_ASSERT(channelParams->m_delayConsistency.empty() == false);
    NS_ASSERT(Simulator::Now() != channelParams->m_generatedTime);

    // update cluster delays based on equation (7.6-9)
    for (size_t cInd = 0; cInd < channelParams->m_reducedClusterNumber; cInd++)
    {
        const double timeSeconds = (Simulator::Now() - channelParams->m_generatedTime).GetSeconds();

        (*delayConsistency)[cInd] -=
            (sin(channelParams->m_angle.at(ZOA_INDEX).at(cInd) * M_PI / 180) *
                 cos(channelParams->m_angle.at(AOA_INDEX).at(cInd) * M_PI / 180) *
                 channelParams->m_rxSpeed.x +
             sin(channelParams->m_angle.at(ZOA_INDEX).at(cInd) * M_PI / 180) *
                 sin(channelParams->m_angle.at(AOA_INDEX).at(cInd) * M_PI / 180) *
                 channelParams->m_rxSpeed.y +
             (sin(channelParams->m_angle.at(ZOD_INDEX).at(cInd) * M_PI / 180) *
                  cos(channelParams->m_angle.at(AOD_INDEX).at(cInd) * M_PI / 180) *
                  channelParams->m_txSpeed.x +
              sin(channelParams->m_angle.at(ZOD_INDEX).at(cInd) * M_PI / 180) *
                  sin(channelParams->m_angle.at(AOD_INDEX).at(cInd) * M_PI / 180) *
                  channelParams->m_txSpeed.y)) /
            3e8 * timeSeconds;
    }

    // normalize the delays by removing the min value (7.6-10a)
    double minTau = std::numeric_limits<double>::max();
    for (size_t cInd = 0; cInd < channelParams->m_reducedClusterNumber; cInd++)
    {
        if (minTau > (*delayConsistency)[cInd])
        {
            minTau = (*delayConsistency)[cInd];
        }
    }

    for (size_t cInd = 0; cInd < channelParams->m_reducedClusterNumber; cInd++)
    {
        // normalize the updated cluster delay (7.6-10a), and then use these cluster delays to
        // generate cluster powers
        (*clusterDelay)[cInd] = (*delayConsistency)[cInd] - minTau;
    }
}

Vector
ThreeGppChannelModel::ApplyVelocityRotation(const double alphaRad,
                                            const double betaRad,
                                            const double gammaRad,
                                            const double etaRad,
                                            const Vector& speed,
                                            const int Xn) const
{
    NS_LOG_FUNCTION(this);
    // only x and y components are used, no need to calculate the z component
    const double sinAlpha = sin(alphaRad);
    const double cosAlpha = cos(alphaRad);
    const double sinBeta = sin(betaRad);
    const double cosBeta = cos(betaRad);
    const double sinGamma = sin(gammaRad);
    const double cosGamma = cos(gammaRad);
    const double sinEta = sin(etaRad);
    const double cosEta = cos(etaRad);

    Vector vRotated;

    vRotated.x = (cosAlpha * cosBeta * cosGamma * cosEta - sinAlpha * sinEta * Xn -
                  cosAlpha * sinBeta * sinGamma * cosEta) *
                     speed.x +
                 (-1 * cosAlpha * cosBeta * cosGamma * sinEta - sinAlpha * cosEta * Xn +
                  cosAlpha * sinBeta * sinGamma * sinEta) *
                     speed.y;

    vRotated.y = (sinAlpha * cosBeta * cosGamma * cosEta + cosAlpha * sinEta * Xn -
                  sinAlpha * sinBeta * sinGamma * cosEta) *
                     speed.x +
                 (-1 * sinAlpha * cosBeta * cosGamma * sinEta + cosAlpha * cosEta * Xn +
                  sinAlpha * sinBeta * sinGamma * sinEta) *
                     speed.y;

    vRotated.z = 0;

    return vRotated;
}

void
ThreeGppChannelModel::UpdateClusterAngles(Ptr<const ThreeGppChannelParams> channelParams,
                                          Double2DVector* clusterAngles,
                                          const DoubleVector& prevClusterDelay) const
{
    NS_LOG_FUNCTION(this);
    // Known limitations with respect to TR 38.901 V18.0.0 Procedure A for moving
    // base stations (only horizontal velocities, sign of the y term of the ZOD
    // update, ECEF frames of NTN nodes), see the spectrum module documentation
    NS_ASSERT(prevClusterDelay.size() == channelParams->m_reducedClusterNumber);
    const DoubleVector prevClusterAoa = channelParams->m_angle[AOA_INDEX];
    const DoubleVector prevClusterZoa = channelParams->m_angle[ZOA_INDEX];
    const DoubleVector prevClusterAod = channelParams->m_angle[AOD_INDEX];
    const DoubleVector prevClusterZod = channelParams->m_angle[ZOD_INDEX];
    const auto rxSpeed = channelParams->m_rxSpeed;
    const auto txSpeed = channelParams->m_txSpeed;
    const bool los = channelParams->HasLosRay();

    for (size_t cInd = 0; cInd < prevClusterDelay.size(); cInd++)
    {
        // compute cluster relative speed
        Vector vPrimeRx;
        Vector vPrimeTx;
        if (los)
        {
            vPrimeRx = rxSpeed - txSpeed; // (7.6-10b)
            vPrimeTx = txSpeed - rxSpeed; // (7.6-10c)
        }
        else
        {
            NS_ASSERT(channelParams->m_clusterXnNlosSign.empty() == false);
            NS_ASSERT(channelParams->m_clusterXnNlosSign.size() ==
                      channelParams->m_reducedClusterNumber);
            const int Xn = channelParams->m_clusterXnNlosSign[cInd];
            double alphaRad = M_PI + DegreesToRadians(prevClusterAod[cInd]);
            const double betaRad = M_PI / 2 - DegreesToRadians(prevClusterZod[cInd]);
            const double gammaRad = M_PI / 2 - DegreesToRadians(prevClusterZoa[cInd]);
            double etaRad = -1 * DegreesToRadians(prevClusterAoa[cInd]);

            Vector rxSpeedPrime =
                ApplyVelocityRotation(alphaRad, betaRad, gammaRad, etaRad, rxSpeed, Xn);

            alphaRad = -1 * DegreesToRadians(prevClusterAod[cInd]);
            etaRad = M_PI + DegreesToRadians(prevClusterAoa[cInd]);

            Vector txSpeedPrime =
                ApplyVelocityRotation(alphaRad, betaRad, gammaRad, etaRad, txSpeed, Xn);
            vPrimeRx = rxSpeedPrime - txSpeed; // (7.6-10b)
            vPrimeTx = txSpeedPrime - rxSpeed; // (7.6-10c)
        }

        using DPV = std::vector<std::pair<double, double>>;
        const auto& cachedAngleSincos = channelParams->m_cachedAngleSincos;
        const DPV& zoaSinCos = cachedAngleSincos[ZOA_INDEX];
        const DPV& zodSinCos = cachedAngleSincos[ZOD_INDEX];
        const DPV& aoaSinCos = cachedAngleSincos[AOA_INDEX];
        const DPV& aodSinCos = cachedAngleSincos[AOD_INDEX];

        const double deltaT =
            Simulator::Now().GetSeconds() - channelParams->m_generatedTime.GetSeconds();

        // update the angles according to equations (7.6-11) - (7.6-14)
        (*clusterAngles)[AOD_INDEX][cInd] =
            prevClusterAod[cInd] +
            RadiansToDegrees(
                (-aodSinCos[cInd].first * vPrimeRx.x + aodSinCos[cInd].second * vPrimeRx.y) /
                (3e8 * prevClusterDelay[cInd] * zodSinCos[cInd].first) * deltaT);

        (*clusterAngles)[ZOD_INDEX][cInd] =
            prevClusterZod[cInd] +
            RadiansToDegrees((zodSinCos[cInd].second * aodSinCos[cInd].second * vPrimeRx.x +
                              zodSinCos[cInd].second * -aodSinCos[cInd].first * vPrimeRx.y) /
                             (3e8 * prevClusterDelay[cInd]) * deltaT);

        (*clusterAngles)[AOA_INDEX][cInd] =
            prevClusterAoa[cInd] +
            RadiansToDegrees(
                (-aoaSinCos[cInd].first * vPrimeTx.x + aoaSinCos[cInd].second * vPrimeTx.y) /
                (3e8 * prevClusterDelay[cInd] * zoaSinCos[cInd].first) * deltaT);

        (*clusterAngles)[ZOA_INDEX][cInd] =
            prevClusterZoa[cInd] +
            RadiansToDegrees((zoaSinCos[cInd].second * aoaSinCos[cInd].second * vPrimeTx.x +
                              zoaSinCos[cInd].second * aoaSinCos[cInd].first * vPrimeTx.y) /
                             (3e8 * prevClusterDelay[cInd]) * deltaT);
    }

    NS_LOG_DEBUG("Cluster angles updated");
}

void
ThreeGppChannelModel::ApplyAttenuationToClusterPowers(
    Double2DVector* nonSelfBlocking,
    DoubleVector* clusterPowers,
    DoubleVector* attenuation_dB,
    Ptr<const ThreeGppChannelParams> channelParams,
    const DoubleVector& clusterAoa,
    const DoubleVector& clusterZoa,
    Ptr<const ParamsTable> table3gpp) const
{
    NS_LOG_FUNCTION(this);

    if (m_blockage)
    {
        CalcAttenuationOfBlockage(nonSelfBlocking,
                                  attenuation_dB,
                                  channelParams,
                                  clusterAoa,
                                  clusterZoa,
                                  table3gpp);
        for (uint16_t cInd = 0; cInd < channelParams->m_reducedClusterNumber; cInd++)
        {
            (*clusterPowers)[cInd] =
                (*clusterPowers)[cInd] / pow(10, (*attenuation_dB)[cInd] / 10.0);
        }
    }
    else
    {
        attenuation_dB->push_back(0);
    }
}

void
ThreeGppChannelModel::ComputeRayAngles(Ptr<const ThreeGppChannelParams> channelParams,
                                       Ptr<const ParamsTable> table3gpp,
                                       Double2DVector* rayAoaRadian,
                                       Double2DVector* rayAodRadian,
                                       Double2DVector* rayZoaRadian,
                                       Double2DVector* rayZodRadian) const
{
    NS_LOG_FUNCTION(this);

    const DoubleVector& clusterAoa = channelParams->m_angle[AOA_INDEX];
    const DoubleVector& clusterAod = channelParams->m_angle[AOD_INDEX];
    const DoubleVector& clusterZoa = channelParams->m_angle[ZOA_INDEX];
    const DoubleVector& clusterZod = channelParams->m_angle[ZOD_INDEX];

    // Resize/initialize containers: [numClusters][raysPerCluster]
    *rayAoaRadian = Double2DVector(channelParams->m_reducedClusterNumber,
                                   DoubleVector(table3gpp->m_raysPerCluster, 0));
    *rayAodRadian = Double2DVector(channelParams->m_reducedClusterNumber,
                                   DoubleVector(table3gpp->m_raysPerCluster, 0));
    *rayZoaRadian = Double2DVector(channelParams->m_reducedClusterNumber,
                                   DoubleVector(table3gpp->m_raysPerCluster, 0));
    *rayZodRadian = Double2DVector(channelParams->m_reducedClusterNumber,
                                   DoubleVector(table3gpp->m_raysPerCluster, 0));

    // TR 38.901 Eq. (7.5-20), unless the scenario tabulates the cluster ZSD
    // (TR 37.885 Table 6.2.3-1)
    const double cZSD =
        table3gpp->m_cZSD > 0 ? table3gpp->m_cZSD : 0.375 * std::pow(10.0, table3gpp->m_uLgZSD);

    // NOTE: offSetAlpha[m] must be available in scope (same as previous implementation)
    for (uint16_t nInd = 0; nInd < channelParams->m_reducedClusterNumber; nInd++)
    {
        for (uint8_t mInd = 0; mInd < table3gpp->m_raysPerCluster; mInd++)
        {
            const double tempAoa =
                clusterAoa[nInd] + table3gpp->m_cASA * offSetAlpha[mInd]; // (7.5-13)
            const double tempZoa =
                clusterZoa[nInd] + table3gpp->m_cZSA * offSetAlpha[mInd]; // (7.5-18)
            std::tie((*rayAoaRadian)[nInd][mInd], (*rayZoaRadian)[nInd][mInd]) =
                WrapAngles(DegreesToRadians(tempAoa), DegreesToRadians(tempZoa));

            const double tempAod =
                clusterAod[nInd] + table3gpp->m_cASD * offSetAlpha[mInd]; // (7.5-13)
            const double tempZod = clusterZod[nInd] + cZSD * offSetAlpha[mInd];
            // (7.5-20)
            std::tie((*rayAodRadian)[nInd][mInd], (*rayZodRadian)[nInd][mInd]) =
                WrapAngles(DegreesToRadians(tempAod), DegreesToRadians(tempZod));
        }
    }
}

void
ThreeGppChannelModel::RandomRaysCoupling(Ptr<const ThreeGppChannelParams> channelParams,
                                         Double2DVector* rayAoaRadian,
                                         Double2DVector* rayAodRadian,
                                         Double2DVector* rayZoaRadian,
                                         Double2DVector* rayZodRadian) const
{
    NS_LOG_FUNCTION(this);
    if (!m_scDrawCtx.active)
    {
        for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
        {
            Shuffle((*rayAodRadian)[cIndex].begin(),
                    (*rayAodRadian)[cIndex].end(),
                    m_uniformRvShuffle);
            Shuffle((*rayAoaRadian)[cIndex].begin(),
                    (*rayAoaRadian)[cIndex].end(),
                    m_uniformRvShuffle);
            Shuffle((*rayZodRadian)[cIndex].begin(),
                    (*rayZodRadian)[cIndex].end(),
                    m_uniformRvShuffle);
            Shuffle((*rayZoaRadian)[cIndex].begin(),
                    (*rayZoaRadian)[cIndex].end(),
                    m_uniformRvShuffle);
        }
        return;
    }

    // Spatially-consistent random coupling: permute the rays of each cluster
    // by sorting per-(cluster, ray) samples of the correlated fields. The
    // resulting permutation is uniformly distributed at any single position,
    // and varies slowly and consistently with the terminal position.
    auto fieldPermute = [this](DoubleVector& rays, uint8_t varClass, uint16_t cIndex) {
        std::vector<std::pair<double, double>> keyed(rays.size());
        for (std::size_t m = 0; m < rays.size(); m++)
        {
            keyed[m] = {ScNormal(ScFieldVarId(varClass, cIndex, m)), rays[m]};
        }
        std::ranges::sort(keyed, {}, &std::pair<double, double>::first);
        for (std::size_t m = 0; m < rays.size(); m++)
        {
            rays[m] = keyed[m].second;
        }
    };
    for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
    {
        fieldPermute((*rayAodRadian)[cIndex], 5, cIndex);
        fieldPermute((*rayAoaRadian)[cIndex], 6, cIndex);
        fieldPermute((*rayZodRadian)[cIndex], 7, cIndex);
        fieldPermute((*rayZoaRadian)[cIndex], 8, cIndex);
    }
}

void
ThreeGppChannelModel::GenerateCrossPolPowerRatiosAndInitialPhases(
    Double2DVector* crossPolarizationPowerRatios,
    Double3DVector* clusterPhase,
    const uint16_t reducedClusterNumber,
    const uint8_t raysPerCluster,
    Ptr<const ParamsTable> table3gpp) const
{
    // a vector containing the cross-polarization power ratios, as defined by 7.5-21
    // store the PHI values for all the possible combination of polarizations
    clusterPhase->clear();
    clusterPhase->resize(reducedClusterNumber);
    crossPolarizationPowerRatios->clear();
    crossPolarizationPowerRatios->resize(reducedClusterNumber);

    for (uint16_t clusterIndex = 0; clusterIndex < reducedClusterNumber; clusterIndex++)
    {
        (*clusterPhase)[clusterIndex].resize(raysPerCluster);
        (*crossPolarizationPowerRatios)[clusterIndex].resize(raysPerCluster);
        for (uint8_t rayIndex = 0; rayIndex < raysPerCluster; rayIndex++)
        {
            (*clusterPhase)[clusterIndex][rayIndex].resize(4);
            // Step 9: kappa = 10^(X/10) with X ~ N(mu_XPR, sigma_XPR^2) drawn in dB,
            // the units of the Table 7.5-6 parameters.
            (*crossPolarizationPowerRatios)[clusterIndex][rayIndex] =
                std::pow(10,
                         (ScNormal(ScFieldVarId(9, clusterIndex, rayIndex)) * table3gpp->m_sigXpr +
                          table3gpp->m_uXpr) /
                             10.0);
            for (uint8_t polIndex = 0; polIndex < 4; polIndex++)
            {
                // stores the PHI values
                (*clusterPhase)[clusterIndex][rayIndex][polIndex] =
                    -M_PI +
                    2 * M_PI * ScUniform01(ScFieldVarId(10 + polIndex, clusterIndex, rayIndex));
            }
        }
    }
}

void
ThreeGppChannelModel::ApplyLargeBandwidthRayModeling(Ptr<ThreeGppChannelParams> channelParams,
                                                     Ptr<const ParamsTable> table3gpp,
                                                     Ptr<const PhasedArrayModel> antennaA,
                                                     Ptr<const PhasedArrayModel> antennaB) const
{
    NS_LOG_FUNCTION(this);
    const uint16_t nClusters = channelParams->m_reducedClusterNumber;
    const double lambda = 3e8 / m_frequency;
    // Intra-cluster zenith spread of departure, Equation (7.6-7).
    const double cZSD =
        table3gpp->m_cZSD > 0 ? table3gpp->m_cZSD : 0.375 * std::pow(10.0, table3gpp->m_uLgZSD);

    // Equation (7.6-8): number of rays per cluster resolvable with the simulated
    // bandwidth (delay resolution) and the array aperture (angle resolution). One
    // parameter realization serves both link directions, so the aperture is the
    // per-dimension maximum over the two ends' arrays ("the maximum antenna
    // aperture", Sec. 7.6.2.1), which is direction-independent and preserves the
    // channel reciprocity.
    constexpr double k = 0.5; // "sparseness" parameter
    double dH = 0.0;          // maximum horizontal aperture of the two arrays in meters
    double dV = 0.0;          // maximum vertical aperture of the two arrays in meters
    for (const auto& antenna : {antennaA, antennaB})
    {
        const auto [h, v] = antenna ? antenna->GetApertures() : std::pair{0.0, 0.0};
        dH = std::max(dH, lambda * h);
        dV = std::max(dV, lambda * v);
    }
    const double mT = std::max(std::ceil(4 * k * table3gpp->m_cDS * m_channelBandwidth), 1.0);
    const double mAod =
        std::max(std::ceil(4 * k * table3gpp->m_cASD * M_PI * dH / (180.0 * lambda)), 1.0);
    const double mZod = std::max(std::ceil(4 * k * cZSD * M_PI * dV / (180.0 * lambda)), 1.0);
    const auto numRays = static_cast<uint8_t>(
        std::min<double>(std::max(mT * mAod * mZod, 20.0), m_maxRaysPerCluster));
    const size_t numTaps = static_cast<size_t>(nClusters) * numRays;

    // Per-(cluster, ray) offset angles (7.6-5), in degrees, and ray-relative delays,
    // drawn from the spatially-correlated fields when the drop-based spatial
    // consistency is enabled (TR 38.901 Sec. 7.6.3.1, large bandwidth extension).
    Double2DVector alphaAoa(nClusters, DoubleVector(numRays));
    Double2DVector alphaAod(nClusters, DoubleVector(numRays));
    Double2DVector alphaZoa(nClusters, DoubleVector(numRays));
    Double2DVector alphaZod(nClusters, DoubleVector(numRays));
    Double2DVector rayDelay(nClusters, DoubleVector(numRays));
    for (uint16_t n = 0; n < nClusters; n++)
    {
        double minDelay = std::numeric_limits<double>::max();
        for (uint8_t m = 0; m < numRays; m++)
        {
            alphaAoa[n][m] = -2 + 4 * ScUniform01(ScFieldVarId(16, n, m));
            alphaAod[n][m] = -2 + 4 * ScUniform01(ScFieldVarId(17, n, m));
            alphaZoa[n][m] = -2 + 4 * ScUniform01(ScFieldVarId(18, n, m));
            alphaZod[n][m] = -2 + 4 * ScUniform01(ScFieldVarId(19, n, m));
            rayDelay[n][m] = 2 * table3gpp->m_cDS * ScUniform01(ScFieldVarId(20, n, m));
            minDelay = std::min(minDelay, rayDelay[n][m]);
        }
        for (uint8_t m = 0; m < numRays; m++)
        {
            rayDelay[n][m] -= minDelay;
        }
    }

    // Unequal ray powers, Equation (7.6-6), normalized so the rays of cluster n
    // sum to the cluster power. With a zero intra-cluster spread, as in some
    // TR 38.811 NTN tables, the rays share the angle or delay of their cluster
    // in that dimension, which then does not weight their powers.
    Double2DVector rayPower(nClusters, DoubleVector(numRays));
    for (uint16_t n = 0; n < nClusters; n++)
    {
        double sum = 0;
        for (uint8_t m = 0; m < numRays; m++)
        {
            rayPower[n][m] = RayPowerWeight(rayDelay[n][m], table3gpp->m_cDS) *
                             RayPowerWeight(M_SQRT2 * std::abs(alphaAoa[n][m]), table3gpp->m_cASA) *
                             RayPowerWeight(M_SQRT2 * std::abs(alphaAod[n][m]), table3gpp->m_cASD) *
                             RayPowerWeight(M_SQRT2 * std::abs(alphaZoa[n][m]), table3gpp->m_cZSA) *
                             RayPowerWeight(M_SQRT2 * std::abs(alphaZod[n][m]), cZSD);
            sum += rayPower[n][m];
        }
        for (uint8_t m = 0; m < numRays; m++)
        {
            rayPower[n][m] *= channelParams->m_clusterPower[n] / sum;
        }
    }

    // Cross-polarization power ratios (Step 9) and initial phases (Step 10) for the
    // recomputed number of rays.
    GenerateCrossPolPowerRatiosAndInitialPhases(&channelParams->m_crossPolarizationPowerRatios,
                                                &channelParams->m_clusterPhase,
                                                nClusters,
                                                numRays,
                                                table3gpp);

    // Under LOS, GetNewChannel combines the LOS ray with the first tap (7.5-30):
    // move the zero-relative-delay ray of the first cluster to ray index 0 so that
    // combination happens at the cluster delay.
    if (channelParams->HasLosRay() && nClusters > 0)
    {
        const auto minIt = std::min_element(rayDelay[0].begin(), rayDelay[0].end());
        const auto m0 = static_cast<size_t>(std::distance(rayDelay[0].begin(), minIt));
        if (m0 != 0)
        {
            std::swap(rayDelay[0][0], rayDelay[0][m0]);
            std::swap(rayPower[0][0], rayPower[0][m0]);
            std::swap(alphaAoa[0][0], alphaAoa[0][m0]);
            std::swap(alphaAod[0][0], alphaAod[0][m0]);
            std::swap(alphaZoa[0][0], alphaZoa[0][m0]);
            std::swap(alphaZod[0][0], alphaZod[0][m0]);
            std::swap(channelParams->m_crossPolarizationPowerRatios[0][0],
                      channelParams->m_crossPolarizationPowerRatios[0][m0]);
            std::swap(channelParams->m_clusterPhase[0][0], channelParams->m_clusterPhase[0][m0]);
        }
    }

    // Expand every per-cluster structure to one single-ray tap per (cluster, ray):
    // Equation (7.6-3) gives each ray its own delay, so the sub-cluster mapping of
    // Table 7.5-5 is replaced by individually delayed rays.
    DoubleVector tapDelay(numTaps);
    DoubleVector tapPower(numTaps);
    DoubleVector tapAlpha(numTaps);
    DoubleVector tapD(numTaps);
    Double2DVector tapAngle(4, DoubleVector(numTaps));
    Double2DVector tapRayAoa(numTaps, DoubleVector(1));
    Double2DVector tapRayAod(numTaps, DoubleVector(1));
    Double2DVector tapRayZoa(numTaps, DoubleVector(1));
    Double2DVector tapRayZod(numTaps, DoubleVector(1));
    Double2DVector tapXpr(numTaps, DoubleVector(1));
    Double3DVector tapPhase(numTaps);
    const bool expandAttenuation = channelParams->m_attenuation_dB.size() == nClusters;
    DoubleVector tapAttenuation(expandAttenuation ? numTaps : 0);
    for (uint16_t n = 0; n < nClusters; n++)
    {
        for (uint8_t m = 0; m < numRays; m++)
        {
            const size_t tap = static_cast<size_t>(n) * numRays + m;
            tapDelay[tap] = channelParams->m_delay[n] + rayDelay[n][m];
            tapPower[tap] = rayPower[n][m];
            // The scatterer-Doppler terms (an ns-3 extension, not a TR 38.901
            // step) are drawn per cluster and replicated to the cluster's rays.
            tapAlpha[tap] = channelParams->m_alpha[n];
            tapD[tap] = channelParams->m_D[n];

            // Ray angles around the cluster means, Equations (7.5-13), (7.5-18) and
            // (7.5-20) with the per-ray offsets of (7.6-5).
            const double tempAoa =
                channelParams->m_angle[AOA_INDEX][n] + table3gpp->m_cASA * alphaAoa[n][m];
            const double tempZoa =
                channelParams->m_angle[ZOA_INDEX][n] + table3gpp->m_cZSA * alphaZoa[n][m];
            const double tempAod =
                channelParams->m_angle[AOD_INDEX][n] + table3gpp->m_cASD * alphaAod[n][m];
            const double tempZod = channelParams->m_angle[ZOD_INDEX][n] + cZSD * alphaZod[n][m];
            const auto [aoaRad, zoaRad] =
                WrapAngles(DegreesToRadians(tempAoa), DegreesToRadians(tempZoa));
            const auto [aodRad, zodRad] =
                WrapAngles(DegreesToRadians(tempAod), DegreesToRadians(tempZod));
            tapRayAoa[tap][0] = aoaRad;
            tapRayZoa[tap][0] = zoaRad;
            tapRayAod[tap][0] = aodRad;
            tapRayZod[tap][0] = zodRad;
            tapAngle[AOA_INDEX][tap] = RadiansToDegrees(aoaRad);
            tapAngle[ZOA_INDEX][tap] = RadiansToDegrees(zoaRad);
            tapAngle[AOD_INDEX][tap] = RadiansToDegrees(aodRad);
            tapAngle[ZOD_INDEX][tap] = RadiansToDegrees(zodRad);

            tapXpr[tap][0] = channelParams->m_crossPolarizationPowerRatios[n][m];
            tapPhase[tap] = {channelParams->m_clusterPhase[n][m]};
            if (expandAttenuation)
            {
                tapAttenuation[tap] = channelParams->m_attenuation_dB[n];
            }
        }
    }

    channelParams->m_delay = std::move(tapDelay);
    channelParams->m_clusterPower = std::move(tapPower);
    channelParams->m_alpha = std::move(tapAlpha);
    channelParams->m_D = std::move(tapD);
    channelParams->m_angle = std::move(tapAngle);
    channelParams->m_rayAoaRadian = std::move(tapRayAoa);
    channelParams->m_rayAodRadian = std::move(tapRayAod);
    channelParams->m_rayZoaRadian = std::move(tapRayZoa);
    channelParams->m_rayZodRadian = std::move(tapRayZod);
    channelParams->m_crossPolarizationPowerRatios = std::move(tapXpr);
    channelParams->m_clusterPhase = std::move(tapPhase);
    if (expandAttenuation)
    {
        channelParams->m_attenuation_dB = std::move(tapAttenuation);
    }
    channelParams->m_reducedClusterNumber = static_cast<uint16_t>(numTaps);
    channelParams->m_numRaysPerCluster = 1;
    channelParams->m_cluster1st = NO_SUBCLUSTERS;
    channelParams->m_cluster2nd = NO_SUBCLUSTERS;
}

void
ThreeGppChannelModel::FindStrongestClusters(Ptr<const ThreeGppChannelParams> channelParams,
                                            Ptr<const ParamsTable> table3gpp,
                                            uint16_t* cluster1st,
                                            uint16_t* cluster2nd,
                                            DoubleVector* clusterDelay,
                                            Double2DVector* angles,
                                            DoubleVector* alpha,
                                            DoubleVector* dTerm,
                                            DoubleVector* clusterPower) const

{
    NS_LOG_FUNCTION(this);
    NS_ABORT_IF(table3gpp == nullptr);
    NS_ABORT_IF(channelParams == nullptr);
    NS_ABORT_IF(cluster1st == nullptr || cluster2nd == nullptr);
    NS_ABORT_IF(clusterDelay == nullptr || angles == nullptr || alpha == nullptr ||
                dTerm == nullptr);
    NS_ABORT_IF(angles->size() != ZOD_INDEX + 1); // expects 4 directions: AOA/AOD/ZOA/ZOD
    NS_ABORT_IF(channelParams->m_reducedClusterNumber == 0);
    NS_ABORT_IF(channelParams->m_clusterPower.size() != channelParams->m_reducedClusterNumber);
    NS_ABORT_IF(alpha->size() != channelParams->m_reducedClusterNumber);
    NS_ABORT_IF(dTerm->size() != channelParams->m_reducedClusterNumber);
    NS_ABORT_IF(clusterDelay->size() != channelParams->m_reducedClusterNumber);

    for (auto dir : {AOA_INDEX, AOD_INDEX, ZOA_INDEX, ZOD_INDEX})
    {
        NS_ABORT_IF((*angles)[dir].size() != channelParams->m_reducedClusterNumber);
    }

    *cluster1st = 0;
    *cluster2nd = 0;

    if (channelParams->m_reducedClusterNumber > 1)
    {
        // Find strongest
        double maxPower = channelParams->m_clusterPower[0];
        for (uint16_t cIndex = 1; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
        {
            if (maxPower < channelParams->m_clusterPower[cIndex])
            {
                maxPower = channelParams->m_clusterPower[cIndex];
                *cluster1st = cIndex;
            }
        }
        // Initialize second-strongest to "some other index"
        *cluster2nd = (*cluster1st == 0) ? 1 : 0;
        maxPower = channelParams->m_clusterPower[*cluster2nd];

        // Find second-strongest (must be != cluster1st)
        for (uint16_t cIndex = 0; cIndex < channelParams->m_reducedClusterNumber; cIndex++)
        {
            if (cIndex != *cluster1st && maxPower < channelParams->m_clusterPower[cIndex])
            {
                maxPower = channelParams->m_clusterPower[cIndex];
                *cluster2nd = cIndex;
            }
        }
    }
    NS_ABORT_IF(channelParams->m_reducedClusterNumber > 1 && *cluster1st == *cluster2nd);
    NS_LOG_INFO("1st strongest cluster:" << +*cluster1st
                                         << ", 2nd strongest cluster:" << +*cluster2nd);

    // store the values for the subclusters
    if (*cluster1st == *cluster2nd)
    {
        clusterDelay->push_back((*clusterDelay)[*cluster1st] + 1.28 * table3gpp->m_cDS);
        clusterDelay->push_back((*clusterDelay)[*cluster1st] + 2.56 * table3gpp->m_cDS);

        for (auto dir : {AOA_INDEX, AOD_INDEX, ZOA_INDEX, ZOD_INDEX})
        {
            auto& v = (*angles)[dir];
            v.push_back(v[*cluster1st]);
            v.push_back(v[*cluster1st]);
        }

        alpha->push_back((*alpha)[*cluster1st]);
        alpha->push_back((*alpha)[*cluster1st]);
        dTerm->push_back((*dTerm)[*cluster1st]);
        dTerm->push_back((*dTerm)[*cluster1st]);
        clusterPower->push_back((*clusterPower)[*cluster1st]);
        clusterPower->push_back((*clusterPower)[*cluster1st]);
    }
    else
    {
        const uint16_t min = std::min(*cluster1st, *cluster2nd);
        const uint16_t max = std::max(*cluster1st, *cluster2nd);

        clusterDelay->push_back((*clusterDelay)[min] + 1.28 * table3gpp->m_cDS);
        clusterDelay->push_back((*clusterDelay)[min] + 2.56 * table3gpp->m_cDS);
        clusterDelay->push_back((*clusterDelay)[max] + 1.28 * table3gpp->m_cDS);
        clusterDelay->push_back((*clusterDelay)[max] + 2.56 * table3gpp->m_cDS);

        for (auto dir : {AOA_INDEX, AOD_INDEX, ZOA_INDEX, ZOD_INDEX})
        {
            auto& v = (*angles)[dir];
            v.push_back(v[min]);
            v.push_back(v[min]);
            v.push_back(v[max]);
            v.push_back(v[max]);
        }

        alpha->push_back((*alpha)[min]);
        alpha->push_back((*alpha)[min]);
        alpha->push_back((*alpha)[max]);
        alpha->push_back((*alpha)[max]);

        dTerm->push_back((*dTerm)[min]);
        dTerm->push_back((*dTerm)[min]);
        dTerm->push_back((*dTerm)[max]);
        dTerm->push_back((*dTerm)[max]);

        clusterPower->push_back((*clusterPower)[min]);
        clusterPower->push_back((*clusterPower)[min]);
        clusterPower->push_back((*clusterPower)[max]);
        clusterPower->push_back((*clusterPower)[max]);
    }

    const std::size_t expectedExtra = (*cluster1st == *cluster2nd) ? 2u : 4u;
    const std::size_t expectedSize =
        static_cast<std::size_t>(channelParams->m_reducedClusterNumber) + expectedExtra;

    NS_ABORT_IF(clusterDelay->size() != expectedSize);
    NS_ABORT_IF(alpha->size() != expectedSize);
    NS_ABORT_IF(dTerm->size() != expectedSize);
    for (auto dir : {AOA_INDEX, AOD_INDEX, ZOA_INDEX, ZOD_INDEX})
    {
        NS_ABORT_IF((*angles)[dir].size() != expectedSize);
    }
}

void
ThreeGppChannelModel::TrimToBaseClusters(
    const uint16_t reducedClusterNumber,
    DoubleVector* delay,
    Double2DVector* angles,
    std::vector<std::vector<std::pair<double, double>>>* cachedAngleSincos,
    DoubleVector* alpha,
    DoubleVector* dTerm,
    DoubleVector* clusterPower) const
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_IF(delay == nullptr || angles == nullptr);
    NS_ABORT_IF(angles->size() != ZOD_INDEX + 1); // expects 4 directions: AOA/ZOA/AOD/ZOD

    const auto totalClusterNumber = delay->size();
    if (reducedClusterNumber == totalClusterNumber)
    {
        NS_LOG_DEBUG("Nothing to trim, the reduced cluster number is equal to the vector of "
                     "per cluster delays");
        return; // already trimmed
    }
    NS_ABORT_IF(totalClusterNumber < reducedClusterNumber);
    const auto extraClusters = totalClusterNumber - reducedClusterNumber;
    NS_ABORT_MSG_IF(!(extraClusters == 2 || extraClusters == 4),
                    "The number of extra clusters to be removed can be either 2 or 4.");
    // Trim delay
    delay->erase(delay->end() - extraClusters, delay->end());

    // Trim angles
    for (auto dir : {AOA_INDEX, ZOA_INDEX, AOD_INDEX, ZOD_INDEX})
    {
        NS_ABORT_IF((*angles)[dir].size() != totalClusterNumber);
        (*angles)[dir].erase((*angles)[dir].end() - extraClusters, (*angles)[dir].end());
    }

    // Trim cached sin/cos angles (used by Doppler)
    if (cachedAngleSincos && !cachedAngleSincos->empty())
    {
        for (auto dir : {AOA_INDEX, ZOA_INDEX, AOD_INDEX, ZOD_INDEX})
        {
            NS_ABORT_IF((*cachedAngleSincos)[dir].size() != totalClusterNumber);
            (*cachedAngleSincos)[dir].erase((*cachedAngleSincos)[dir].end() - extraClusters,
                                            (*cachedAngleSincos)[dir].end());
        }
    }

    // Trim Doppler terms
    if (alpha && !alpha->empty())
    {
        NS_ABORT_IF(alpha->size() != totalClusterNumber);
        alpha->erase(alpha->end() - extraClusters, alpha->end());
    }
    if (dTerm && !dTerm->empty())
    {
        NS_ABORT_IF(dTerm->size() != totalClusterNumber);
        dTerm->erase(dTerm->end() - extraClusters, dTerm->end());
    }

    NS_ABORT_IF(delay->size() != reducedClusterNumber);
    for (auto dir : {AOA_INDEX, ZOA_INDEX, AOD_INDEX, ZOD_INDEX})
    {
        NS_ABORT_IF((*angles)[dir].size() != reducedClusterNumber);
    }

    // Trim cluster powers
    if (clusterPower && !clusterPower->empty())
    {
        NS_ABORT_IF(clusterPower->size() != totalClusterNumber);
        clusterPower->erase(clusterPower->end() - extraClusters, clusterPower->end());
    }
}

void
ThreeGppChannelModel::PrecomputeAnglesSinCos(
    Ptr<const ThreeGppChannelParams> channelParams,
    std::vector<std::vector<std::pair<double, double>>>* cachedAngleSinCos) const
{
    NS_LOG_FUNCTION(this);
    cachedAngleSinCos->resize(channelParams->m_angle.size());
    for (size_t direction = 0; direction < channelParams->m_angle.size(); direction++)
    {
        (*cachedAngleSinCos)[direction].resize(channelParams->m_angle[direction].size());
        for (size_t cluster = 0; cluster < channelParams->m_angle[direction].size(); cluster++)
        {
            (*cachedAngleSinCos)[direction][cluster] = {
                sin(channelParams->m_angle[direction][cluster] * DEG2RAD),
                cos(channelParams->m_angle[direction][cluster] * DEG2RAD)};
        }
    }
}

void
ThreeGppChannelModel::GenerateDopplerTerms(const uint16_t reducedClusterNumber,
                                           DoubleVector* dopplerTermAlpha,
                                           DoubleVector* dopplerTermD) const
{
    NS_ABORT_IF(dopplerTermAlpha == nullptr || dopplerTermD == nullptr);
    dopplerTermAlpha->assign(reducedClusterNumber, 0.0);
    dopplerTermD->assign(reducedClusterNumber, 0.0);

    for (uint16_t cIndex = 1; cIndex < reducedClusterNumber; ++cIndex)
    {
        if (m_scDrawCtx.active)
        {
            (*dopplerTermAlpha)[cIndex] = -1 + 2 * ScUniform01(ScFieldVarId(14, cIndex, 0));
            (*dopplerTermD)[cIndex] =
                m_vScatt * (-1 + 2 * ScUniform01(ScFieldVarId(15, cIndex, 0)));
        }
        else
        {
            (*dopplerTermAlpha)[cIndex] = m_uniformRvDoppler->GetValue(-1, 1);
            (*dopplerTermD)[cIndex] = m_uniformRvDoppler->GetValue(-m_vScatt, m_vScatt);
        }
    }
}

double
ThreeGppChannelModel::ComputeEndpointDisplacement2d(Ptr<const MobilityModel> aMob,
                                                    Ptr<const MobilityModel> bMob,
                                                    const Vector& lastPositionFirst,
                                                    const Vector& lastPositionSecond) const

{
    Ptr<const MobilityModel> firstMob = aMob;
    Ptr<const MobilityModel> secondMob = bMob;
    if (aMob->GetObject<Node>()->GetId() > bMob->GetObject<Node>()->GetId())
    {
        std::swap(firstMob, secondMob);
    }

    const Vector posFirst = firstMob->GetPosition();
    const Vector posSecond = secondMob->GetPosition();

    const double dispFirst =
        std::hypot(posFirst.x - lastPositionFirst.x, posFirst.y - lastPositionFirst.y);
    const double dispSecond =
        std::hypot(posSecond.x - lastPositionSecond.x, posSecond.y - lastPositionSecond.y);

    return std::max(dispFirst, dispSecond);
}

void
ThreeGppChannelModel::UpdateLinkGeometry(Ptr<const MobilityModel> aMob,
                                         Ptr<const MobilityModel> bMob,
                                         double* distance2D,
                                         double* distance3D,
                                         double* endpointDisplacement2D,
                                         double* relativeDisplacement2D,
                                         Vector* lastPositionFirst,
                                         Vector* lastPositionSecond,
                                         Vector2D* lastRelativePosition2D) const
{
    NS_LOG_FUNCTION(this);
    NS_ASSERT(distance2D && distance3D && endpointDisplacement2D && relativeDisplacement2D &&
              lastPositionFirst && lastPositionSecond && lastRelativePosition2D);

    // Canonical ordering by node ID (min ID / max ID)
    Ptr<const MobilityModel> firstMob = aMob;
    Ptr<const MobilityModel> secondMob = bMob;
    if (aMob->GetObject<Node>()->GetId() > bMob->GetObject<Node>()->GetId())
    {
        std::swap(firstMob, secondMob);
    }

    // Obtain the new positions
    const Vector posFirst = firstMob->GetPosition();
    const Vector posSecond = secondMob->GetPosition();

    const double deltaX = posFirst.x - posSecond.x;
    const double deltaY = posFirst.y - posSecond.y;

    // Link 2D distance
    *distance2D = std::hypot(deltaX, deltaY);

    // Link 3D distance
    const double deltaZ = posFirst.z - posSecond.z;
    *distance3D = std::hypot(*distance2D, deltaZ);

    // Relative (geometry) displacement: change in the canonical Tx-Rx position vector
    const Vector2D relNow{deltaX, deltaY};
    *relativeDisplacement2D = (relNow - *lastRelativePosition2D).GetLength();

    // Endpoint displacement: max motion of the two endpoints since the last update
    const double dispFirst =
        std::hypot(posFirst.x - lastPositionFirst->x, posFirst.y - lastPositionFirst->y);
    const double dispSecond =
        std::hypot(posSecond.x - lastPositionSecond->x, posSecond.y - lastPositionSecond->y);
    *endpointDisplacement2D = std::max(dispFirst, dispSecond);

    NS_ASSERT(std::isfinite(*distance2D));
    NS_ASSERT(std::isfinite(*distance3D));
    NS_ASSERT(std::isfinite(*relativeDisplacement2D));
    NS_ASSERT(std::isfinite(*endpointDisplacement2D));
    NS_ASSERT(*distance2D >= 0.0);
    NS_ASSERT(*distance3D >= 0.0);
    NS_ASSERT(*relativeDisplacement2D >= 0.0);
    NS_ASSERT(*endpointDisplacement2D >= 0.0);

    // Store the new positions for next time (canonically ordered endpoints)
    *lastPositionFirst = posFirst;
    *lastPositionSecond = posSecond;
    *lastRelativePosition2D = relNow;
}

Ptr<ThreeGppChannelModel::ThreeGppChannelParams>
ThreeGppChannelModel::GenerateChannelParameters(Ptr<const ChannelCondition> channelCondition,
                                                Ptr<const ParamsTable> table3gpp,
                                                Ptr<const MobilityModel> aMob,
                                                Ptr<const MobilityModel> bMob,
                                                Ptr<const PhasedArrayModel> antennaA,
                                                Ptr<const PhasedArrayModel> antennaB) const
{
    NS_LOG_FUNCTION(this);
    // Enforce canonical ordering (by node id) for deterministic parameter generation.
    Ptr<const MobilityModel> aMobOrdered = aMob;
    Ptr<const MobilityModel> bMobOrdered = bMob;
    const uint32_t idA = aMob->GetObject<Node>()->GetId();
    const uint32_t idB = bMob->GetObject<Node>()->GetId();
    if (idA > idB)
    {
        std::swap(aMobOrdered, bMobOrdered);
    }

    // Create new channel parameters instance
    Ptr<ThreeGppChannelParams> channelParams = Create<ThreeGppChannelParams>();
    // Set basic parameters
    channelParams->m_generatedTime = Simulator::Now();
    channelParams->m_frequency = m_frequency;
    channelParams->m_nodeIds = {aMobOrdered->GetObject<Node>()->GetId(),
                                bMobOrdered->GetObject<Node>()->GetId()};
    channelParams->m_losCondition = channelCondition->GetLosCondition();
    channelParams->m_o2iCondition = channelCondition->GetO2iCondition();
    // Angles are generated with aMob as transmitter (departure) and bMob as receiver (arrival).
    channelParams->m_txSpeed = aMobOrdered->GetVelocity();
    channelParams->m_rxSpeed = bMobOrdered->GetVelocity();
    UpdateLinkGeometry(aMobOrdered,
                       bMobOrdered,
                       &channelParams->m_dis2D,
                       &channelParams->m_dis3D,
                       &channelParams->m_endpointDisplacement2D,
                       &channelParams->m_relativeDisplacement2D,
                       &channelParams->m_lastPositionFirst,
                       &channelParams->m_lastPositionSecond,
                       &channelParams->m_lastRelativePosition2D);
    channelParams->m_losPhaseDistance3D = channelParams->m_dis3D;

    // Step 4: Generate large-scale parameters. LSPs are cross-correlated per the
    // 3GPP table; when InterUeSpatialConsistency is enabled they are additionally
    // spatially correlated between links from the same site (TR 38.901 Sec. 7.6.3.1).
    const auto [siteMob, termMob] =
        m_channelConditionModel->GetSiteAndTerminal(aMobOrdered, bMobOrdered);
    const LargeScaleParameters lsps = GenerateLSPs(channelCondition, table3gpp, siteMob, termMob);

    channelParams->m_DS = lsps.DS;
    channelParams->m_K_factor = lsps.kFactor;

    if (m_channelConditionModel->IsInterUeSpatialConsistencyEnabled())
    {
        // Drop-based spatial consistency (TR 38.901 Sec. 7.6.3.1): route the
        // cluster and ray specific random draws of steps 5-10 (and of the
        // Doppler terms) through per-site spatially-correlated fields sampled
        // at the terminal position, with the correlation distance of Table
        // 7.6.3.1-2, so links from the same site to nearby terminals obtain
        // correlated small-scale channel realizations.
        const bool isO2i = channelCondition->GetO2iCondition() == ChannelCondition::O2I;
        m_scDrawCtx.active = true;
        m_scDrawCtx.siteNodeId = siteMob->GetObject<Node>()->GetId();
        m_scDrawCtx.condSlot =
            isO2i ? 2 : (channelParams->m_losCondition == ChannelCondition::LOS ? 0 : 1);
        m_scDrawCtx.region =
            m_channelConditionModel->GetSpatialConsistencyRegion(termMob, channelCondition);
        m_scDrawCtx.termPos = termMob->GetPosition();
        m_scDrawCtx.corrDist = GetClusterCorrelationDistance(channelParams->m_losCondition, isO2i);
    }

    // Step 5: Generate Delays and normalize them. Save minTau to be used for channel consistency.
    double minTau = 100.0;
    GenerateClusterDelays(lsps.DS, table3gpp, &minTau, &channelParams->m_delay);
    /* since the scaled Los delays are not to be used in cluster power generation,
     * we will generate cluster power first and resume to compute Los cluster delay later.*/

    // Step 6: Generate cluster powers.
    GenerateClusterShadowingTerm(table3gpp, &channelParams->m_clusterShadowing);
    GenerateClusterPowers(channelParams->m_delay,
                          lsps.DS,
                          table3gpp,
                          channelParams->m_clusterShadowing,
                          &channelParams->m_clusterPower);
    const auto rayLosCondition =
        channelParams->HasLosRay() ? ChannelCondition::LOS : ChannelCondition::NLOS;
    double powerMax = 0;
    const DoubleVector clusterPowerForAngles =
        RemoveWeakClusters(&channelParams->m_clusterPower,
                           &channelParams->m_delay,
                           &channelParams->m_clusterShadowing,
                           rayLosCondition,
                           table3gpp,
                           lsps.kFactor,
                           &powerMax);

    channelParams->m_reducedClusterNumber = channelParams->m_clusterPower.size();
    // Resume step 5 to compute the delay for LoS condition.
    if (channelParams->HasLosRay())
    {
        AdjustClusterDelaysForLosCondition(&channelParams->m_delay,
                                           channelParams->m_reducedClusterNumber,
                                           channelParams->m_K_factor);
    }

    // Step 7: Generate arrival and departure angles for both azimuth and elevation.
    const auto cPhi = CalculateCphi(rayLosCondition, table3gpp, lsps.kFactor);
    const auto cTheta = CalculateCtheta(rayLosCondition, table3gpp, lsps.kFactor);

    GenerateClusterAngles(channelParams,
                          clusterPowerForAngles,
                          powerMax,
                          cPhi,
                          cTheta,
                          lsps,
                          aMobOrdered,
                          bMobOrdered,
                          table3gpp,
                          &channelParams->m_angle);

    // if blockage enabled, calculate, apply and store attenuation
    ApplyAttenuationToClusterPowers(&channelParams->m_nonSelfBlocking,
                                    &channelParams->m_clusterPower,
                                    &channelParams->m_attenuation_dB,
                                    channelParams,
                                    channelParams->m_angle[AOA_INDEX],
                                    channelParams->m_angle[ZOA_INDEX],
                                    table3gpp);
    channelParams->m_numRaysPerCluster = table3gpp->m_raysPerCluster;
    if (!m_largeBandwidthArrayModeling)
    {
        // Step 8: Coupling of rays within a cluster for both azimuth and elevation
        // shuffle all the arrays to perform random coupling
        // Step a): update per-ray angles around cluster means (no shuffling)
        ComputeRayAngles(channelParams,
                         table3gpp,
                         &channelParams->m_rayAoaRadian,
                         &channelParams->m_rayAodRadian,
                         &channelParams->m_rayZoaRadian,
                         &channelParams->m_rayZodRadian);

        // Step b): random coupling by shuffling rays within each cluster
        RandomRaysCoupling(channelParams,
                           &channelParams->m_rayAoaRadian,
                           &channelParams->m_rayAodRadian,
                           &channelParams->m_rayZoaRadian,
                           &channelParams->m_rayZodRadian);

        // Step 9: Generate the cross-polarization power ratios
        // Step 10: Draw initial phases
        GenerateCrossPolPowerRatiosAndInitialPhases(&channelParams->m_crossPolarizationPowerRatios,
                                                    &channelParams->m_clusterPhase,
                                                    channelParams->m_reducedClusterNumber,
                                                    table3gpp->m_raysPerCluster,
                                                    table3gpp);
    }

    // Generate Doppler terms
    GenerateDopplerTerms(channelParams->m_reducedClusterNumber,
                         &channelParams->m_alpha,
                         &channelParams->m_D);

    if (m_largeBandwidthArrayModeling)
    {
        // TR 38.901 Sec. 7.6.2.2: replace the fixed per-ray offsets, the equal ray
        // powers and the sub-cluster mapping with per-ray uniform offsets, relative
        // delays and unequal powers, expanding each ray into its own tap. Steps 8-10
        // are performed inside on the recomputed number of rays; the random coupling
        // of rays is not applied, since it would break the association between each
        // ray's offset angles and its power in Equation (7.6-6).
        ApplyLargeBandwidthRayModeling(channelParams, table3gpp, antennaA, antennaB);
    }

    // save delay consistency for the channel updates with the reduced cluster number
    channelParams->m_delayConsistency = channelParams->m_delay;
    for (uint16_t cInd = 0; cInd < channelParams->m_reducedClusterNumber; cInd++)
    {
        // 7.6.3.2, Procedure A, k=0 -> t_0
        if (!channelParams->HasLosRay())
        {
            channelParams->m_delayConsistency[cInd] += minTau;
        }
        // distance between RX antenna and TX antenna at t_0 in [m] divided by the speed of light
        // [m/s]
        channelParams->m_delayConsistency[cInd] += channelParams->m_dis3D / 3e8;
    }

    if (!m_largeBandwidthArrayModeling)
    {
        FindStrongestClusters(channelParams,
                              table3gpp,
                              &channelParams->m_cluster1st,
                              &channelParams->m_cluster2nd,
                              &channelParams->m_delay,
                              &channelParams->m_angle,
                              &channelParams->m_alpha,
                              &channelParams->m_D,
                              &channelParams->m_clusterPower);
    }

    // Precompute angles sincos
    PrecomputeAnglesSinCos(channelParams, &channelParams->m_cachedAngleSincos);

    m_scDrawCtx.active = false;

    return channelParams;
}

void
ThreeGppChannelModel::UpdateChannelParameters(Ptr<ThreeGppChannelParams> channelParams,
                                              Ptr<const ChannelCondition> channelCondition,
                                              Ptr<const MobilityModel> aMob,
                                              Ptr<const MobilityModel> bMob) const
{
    NS_LOG_FUNCTION(this);
    NS_ASSERT_MSG(channelParams != nullptr, "Channel parameters cannot be null");
    NS_ASSERT_MSG(channelCondition != nullptr, "Channel condition cannot be null");
    NS_ASSERT_MSG(aMob != nullptr, "Mobility model A cannot be null");
    NS_ASSERT_MSG(bMob != nullptr, "Mobility model B cannot be null");

    // Ensure a/b ordering matches the direction used when the params were generated.
    // This keeps angle/speed associations consistent across reciprocal calls.
    Ptr<const MobilityModel> aMobOrdered = aMob;
    Ptr<const MobilityModel> bMobOrdered = bMob;
    const auto storedIds = channelParams->m_nodeIds;
    const auto callIds =
        std::make_pair(aMob->GetObject<Node>()->GetId(), bMob->GetObject<Node>()->GetId());
    const auto reversedIds = std::make_pair(callIds.second, callIds.first);
    NS_ASSERT_MSG(storedIds == callIds || storedIds == reversedIds,
                  "Channel params node ids do not match this link");
    if (storedIds != callIds)
    {
        std::swap(aMobOrdered, bMobOrdered);
    }

    TrimToBaseClusters(channelParams->m_reducedClusterNumber,
                       &channelParams->m_delay,
                       &channelParams->m_angle,
                       &channelParams->m_cachedAngleSincos,
                       &channelParams->m_alpha,
                       &channelParams->m_D,
                       &channelParams->m_clusterPower);

    UpdateLinkGeometry(aMobOrdered,
                       bMobOrdered,
                       &channelParams->m_dis2D,
                       &channelParams->m_dis3D,
                       &channelParams->m_endpointDisplacement2D,
                       &channelParams->m_relativeDisplacement2D,
                       &channelParams->m_lastPositionFirst,
                       &channelParams->m_lastPositionSecond,
                       &channelParams->m_lastRelativePosition2D);

    channelParams->m_txSpeed = aMobOrdered->GetVelocity();
    channelParams->m_rxSpeed = bMobOrdered->GetVelocity();
    channelParams->m_losCondition = channelCondition->GetLosCondition();
    channelParams->m_o2iCondition = channelCondition->GetO2iCondition();

    // Update LSPs for new distance
    // Update cluster delay (7.6-9, 7.6-10, 7.6-10aa, 7.6-10a)
    const DoubleVector prevClusterDelay = channelParams->m_delayConsistency;
    UpdateClusterDelay(&channelParams->m_delay, &channelParams->m_delayConsistency, channelParams);

    // Get the 3GPP parameter table
    const Ptr<const ParamsTable> table3gpp =
        GetThreeGppTable(aMobOrdered, bMobOrdered, channelCondition);

    UpdateClusterShadowingTerm(table3gpp,
                               &channelParams->m_clusterShadowing,
                               channelParams->m_relativeDisplacement2D);
    // According to 3GPP 38.901. Procedure A, cluster powers are updated as in Step 6 using the
    // cluster delays from Equation (7.6-10a).

    // The LOS delays carry the scaling of (7.5-4), which the powers are not drawn
    // with (Step 6).
    DoubleVector powerDelays = channelParams->m_delay;
    if (channelParams->HasLosRay())
    {
        const double cTau = LosDelayScaling(channelParams->m_K_factor);
        for (auto& d : powerDelays)
        {
            d *= cTau;
        }
    }
    GenerateClusterPowers(powerDelays,
                          channelParams->m_DS,
                          table3gpp,
                          channelParams->m_clusterShadowing,
                          &channelParams->m_clusterPower);

    // draw random signs from cluster angles +1,-1 and save them to reuse them for the channel
    // update
    if (!channelParams->HasLosRay() && channelParams->m_clusterXnNlosSign.empty())
    {
        GenerateClusterXnNLos(channelParams->m_reducedClusterNumber,
                              &channelParams->m_clusterXnNlosSign);
    }

    // Update cluster departure and arrival angles
    const Double2DVector previousAngles = channelParams->m_angle;
    UpdateClusterAngles(channelParams, &channelParams->m_angle, prevClusterDelay);

    NS_ABORT_IF(channelParams->m_clusterPower.empty());

    // if blockage enabled, calculate, apply and store attenuation
    ApplyAttenuationToClusterPowers(&channelParams->m_nonSelfBlocking,
                                    &channelParams->m_clusterPower,
                                    &channelParams->m_attenuation_dB,
                                    channelParams,
                                    channelParams->m_angle[AOA_INDEX],
                                    channelParams->m_angle[ZOA_INDEX],
                                    table3gpp);

    ShiftRayAnglesToUpdatedClusterMeans(table3gpp,
                                        channelParams,
                                        previousAngles,
                                        &channelParams->m_rayAodRadian,
                                        &channelParams->m_rayAoaRadian,
                                        &channelParams->m_rayZodRadian,
                                        &channelParams->m_rayZoaRadian);

    FindStrongestClusters(channelParams,
                          table3gpp,
                          &channelParams->m_cluster1st,
                          &channelParams->m_cluster2nd,
                          &channelParams->m_delay,
                          &channelParams->m_angle,
                          &channelParams->m_alpha,
                          &channelParams->m_D,
                          &channelParams->m_clusterPower);

    // Precompute angle sin/cos for efficiency
    PrecomputeAnglesSinCos(channelParams, &channelParams->m_cachedAngleSincos);

    channelParams->m_generatedTime = Simulator::Now(); // Update timing information

    NS_LOG_DEBUG("Updated channel parameters for consistency (Procedure A): "
                 << "Clusters: " << channelParams->m_reducedClusterNumber
                 << ", DS: " << channelParams->m_DS << ", K-factor: " << channelParams->m_K_factor);
}

Ptr<MatrixBasedChannelModel::ChannelMatrix>
ThreeGppChannelModel::GetNewChannel(Ptr<const ThreeGppChannelParams> channelParams,
                                    Ptr<const ParamsTable> table3gpp,
                                    Ptr<const MobilityModel> sMob,
                                    Ptr<const MobilityModel> uMob,
                                    Ptr<const PhasedArrayModel> sAntenna,
                                    Ptr<const PhasedArrayModel> uAntenna) const
{
    NS_LOG_FUNCTION(this);

    NS_ASSERT_MSG(m_frequency > 0.0, "Set the operating frequency first!");
    NS_ASSERT_MSG(channelParams != nullptr, "Channel parameters cannot be null");
    NS_ASSERT_MSG(sMob != nullptr && uMob != nullptr, "Mobility models cannot be null");
    NS_ASSERT_MSG(sAntenna != nullptr && uAntenna != nullptr, "Antennas cannot be null");
    const auto callIds =
        std::make_pair(sMob->GetObject<Node>()->GetId(), uMob->GetObject<Node>()->GetId());
    const auto reversedIds = std::make_pair(callIds.second, callIds.first);
    NS_ASSERT_MSG(channelParams->m_nodeIds == callIds || channelParams->m_nodeIds == reversedIds,
                  "Channel params node ids do not match this link");

    // create a channel matrix instance
    Ptr<ChannelMatrix> channelMatrix = Create<ChannelMatrix>();
    channelMatrix->m_generatedTime = Simulator::Now();
    // save in which order is generated this matrix
    channelMatrix->m_nodeIds =
        std::make_pair(sMob->GetObject<Node>()->GetId(), uMob->GetObject<Node>()->GetId());
    // check if channelParams structure is generated in a direction s-to-u or u-to-s
    bool isSameDirection = channelParams->m_nodeIds == channelMatrix->m_nodeIds;
    channelMatrix->m_antennaPair =
        std::make_pair(sAntenna->GetId(),
                       uAntenna->GetId()); // save antenna pair, with the exact order of s and u

    // Bind const references to the per-ray angle tables (swapped for the
    // reverse direction); the coefficient loop below only reads them.
    const Double2DVector& rayAodRadian =
        isSameDirection ? channelParams->m_rayAodRadian : channelParams->m_rayAoaRadian;
    const Double2DVector& rayAoaRadian =
        isSameDirection ? channelParams->m_rayAoaRadian : channelParams->m_rayAodRadian;
    const Double2DVector& rayZodRadian =
        isSameDirection ? channelParams->m_rayZodRadian : channelParams->m_rayZoaRadian;
    const Double2DVector& rayZoaRadian =
        isSameDirection ? channelParams->m_rayZoaRadian : channelParams->m_rayZodRadian;

    // Step 11: Generate channel coefficients for each cluster n and each receiver
    //  and transmitter element pair u,s.
    // where n is cluster index, u and s are receive and transmit antenna element.
    size_t uSize = uAntenna->GetNumElems();
    size_t sSize = sAntenna->GetNumElems();

    // NOTE: Since each of the strongest 2 clusters are divided into 3 sub-clusters,
    // the total cluster will generally be numReducedCLuster + 4.
    // However, it might be that m_cluster1st = m_cluster2nd. In this case the
    // total number of clusters will be numReducedCLuster + 2.
    uint16_t numOverallCluster = channelParams->m_cluster1st != channelParams->m_cluster2nd
                                     ? channelParams->m_reducedClusterNumber + 4
                                     : channelParams->m_reducedClusterNumber + 2;
    if (channelParams->m_cluster1st == NO_SUBCLUSTERS)
    {
        // Large bandwidth modeling (TR 38.901 Sec. 7.6.2.2): every tap is a single
        // individually delayed ray; no sub-clusters are appended.
        numOverallCluster = channelParams->m_reducedClusterNumber;
    }
    Complex3DVector hUsn(uSize, sSize, numOverallCluster); // channel coefficient hUsn (u, s, n);
    NS_ASSERT(channelParams->m_reducedClusterNumber <= channelParams->m_clusterPhase.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <= channelParams->m_clusterPower.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <=
              channelParams->m_crossPolarizationPowerRatios.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <= rayZoaRadian.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <= rayZodRadian.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <= rayAoaRadian.size());
    NS_ASSERT(channelParams->m_reducedClusterNumber <= rayAodRadian.size());
    const uint8_t nRays = channelParams->m_numRaysPerCluster != 0
                              ? channelParams->m_numRaysPerCluster
                              : table3gpp->m_raysPerCluster;
    NS_ASSERT(nRays <= channelParams->m_clusterPhase[0].size());
    NS_ASSERT(nRays <= channelParams->m_crossPolarizationPowerRatios[0].size());
    NS_ASSERT(nRays <= rayZoaRadian[0].size());
    NS_ASSERT(nRays <= rayZodRadian[0].size());
    NS_ASSERT(nRays <= rayAoaRadian[0].size());
    NS_ASSERT(nRays <= rayAodRadian[0].size());

    double distance3D = channelParams->m_losPhaseDistance3D;

    Angles sAngle(uMob->GetPosition(), sMob->GetPosition());
    Angles uAngle(sMob->GetPosition(), uMob->GetPosition());

    // Flatten the per-(cluster, ray) angle sin/cos caches into contiguous
    // std::vector<double> in row-major [cluster][ray] order (index =
    // cluster*nRays + ray), avoiding the per-row allocations of a Double2DVector.
    const uint16_t nClusters = channelParams->m_reducedClusterNumber;
    const size_t nm = static_cast<size_t>(nClusters) * nRays;
    std::vector<double> sinCosA(nm);
    std::vector<double> sinSinA(nm);
    std::vector<double> cosZoA(nm);
    std::vector<double> sinCosD(nm);
    std::vector<double> sinSinD(nm);
    std::vector<double> cosZoD(nm);

    // Hold the per-(polS, polU) precomputed ray matrices in a fixed 2x2 array
    // (at most two polarizations per side) instead of a std::map, so the inner
    // (s, u, n, m) loop indexes directly rather than doing a map lookup per cell.
    const auto numPolS = sAntenna->GetNumPols();
    const auto numPolU = uAntenna->GetNumPols();
    NS_ASSERT_MSG(numPolS <= 2 && numPolU <= 2,
                  "raysPreComp lookup table assumes at most 2 polarizations");
    Complex2DVector raysPreComp[2][2];
    for (uint8_t pS = 0; pS < numPolS; ++pS)
    {
        for (uint8_t pU = 0; pU < numPolU; ++pU)
        {
            raysPreComp[pS][pU] = Complex2DVector(nClusters, nRays);
        }
    }

    // Pre-compute the (n,m) terms that are independent of (u,s,polarization).
    // Polarisation-dependent precomp lives in raysPreComp[pS][pU](n,m).
    for (uint16_t nIndex = 0; nIndex < nClusters; nIndex++)
    {
        for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
        {
            const size_t idx = static_cast<size_t>(nIndex) * nRays + mIndex;
            // Reference (not copy) to avoid a heap allocation per ray.
            const DoubleVector& initialPhase = channelParams->m_clusterPhase[nIndex][mIndex];
            NS_ASSERT(4 <= initialPhase.size());
            const double k = channelParams->m_crossPolarizationPowerRatios[nIndex][mIndex];
            const double sqrtInvK = std::sqrt(1.0 / k);

            // std::polar(1, x) folds the cos+sin call to a single sincos
            // on modern libstdc++/libc++.
            // The phases were drawn for the parameters' direction (7.5-28); built
            // the other way, the receiver is the parameters' transmitter, so the
            // two cross-polarized terms trade places and the matrix is the
            // transpose of the forward one.
            const std::complex<double> ph0 = std::polar(1.0, initialPhase[0]);
            const std::complex<double> ph1 =
                std::polar(1.0, initialPhase[isSameDirection ? 1 : 2]) * sqrtInvK;
            const std::complex<double> ph2 =
                std::polar(1.0, initialPhase[isSameDirection ? 2 : 1]) * sqrtInvK;
            const std::complex<double> ph3 = std::polar(1.0, initialPhase[3]);

            const double rxAoa = rayAoaRadian[nIndex][mIndex];
            const double rxZoa = rayZoaRadian[nIndex][mIndex];
            const double txAod = rayAodRadian[nIndex][mIndex];
            const double txZod = rayZodRadian[nIndex][mIndex];

            for (uint8_t polUa = 0; polUa < numPolU; ++polUa)
            {
                auto [rxPhi, rxTheta] =
                    uAntenna->GetElementFieldPattern(Angles(rxAoa, rxZoa), polUa);
                for (uint8_t polSa = 0; polSa < numPolS; ++polSa)
                {
                    auto [txPhi, txTheta] =
                        sAntenna->GetElementFieldPattern(Angles(txAod, txZod), polSa);
                    raysPreComp[polSa][polUa](nIndex, mIndex) =
                        ph0 * rxTheta * txTheta + ph1 * rxTheta * txPhi + ph2 * rxPhi * txTheta +
                        ph3 * rxPhi * txPhi;
                }
            }

            // Cache the components of the "rxPhaseDiff" and "txPhaseDiff"
            // terms, which depend on the random angles of arrival and
            // departure only, for the steering-phase math further below.
            const double sinZoa = std::sin(rayZoaRadian[nIndex][mIndex]);
            const double sinAoa = std::sin(rayAoaRadian[nIndex][mIndex]);
            const double cosAoa = std::cos(rayAoaRadian[nIndex][mIndex]);
            sinCosA[idx] = sinZoa * cosAoa;
            sinSinA[idx] = sinZoa * sinAoa;
            cosZoA[idx] = std::cos(rayZoaRadian[nIndex][mIndex]);

            const double sinZod = std::sin(rayZodRadian[nIndex][mIndex]);
            const double sinAod = std::sin(rayAodRadian[nIndex][mIndex]);
            const double cosAod = std::cos(rayAodRadian[nIndex][mIndex]);
            sinCosD[idx] = sinZod * cosAod;
            sinSinD[idx] = sinZod * sinAod;
            cosZoD[idx] = std::cos(rayZodRadian[nIndex][mIndex]);
        }
    }

    // Cache element locations and polarizations so the (s, u) coefficient loops
    // below index plain vectors instead of calling the antenna accessors on
    // every iteration.
    std::vector<Vector> uLocs(uSize);
    std::vector<Vector> sLocs(sSize);
    std::vector<uint8_t> uPols(uSize);
    std::vector<uint8_t> sPols(sSize);
    for (size_t i = 0; i < uSize; ++i)
    {
        uLocs[i] = uAntenna->GetElementLocation(i);
        uPols[i] = uAntenna->GetElemPol(i);
    }
    for (size_t i = 0; i < sSize; ++i)
    {
        sLocs[i] = sAntenna->GetElementLocation(i);
        sPols[i] = sAntenna->GetElemPol(i);
    }

    // The rx-side rotation exp(j*rxArg) depends only on (cluster, uIndex, ray),
    // and its product with raysPreComp(n, m) does not depend on sIndex, so both
    // are hoisted out of the sIndex loop: for each (cluster, uIndex) the product
    // is folded into this per-ray scratch for every possible tx polarization,
    // leaving the innermost loop as rays += rxPre[m] * exp(j*txArg).
    // The scratch is split into real/imag halves so that the innermost ray loop
    // is plain double arithmetic: it stays fast in unoptimized (-O0) builds and
    // avoids the NaN-recovery branches of std::complex operator*.
    std::array<std::vector<double>, 2> rxPreRe{std::vector<double>(nRays),
                                               std::vector<double>(nRays)};
    std::array<std::vector<double>, 2> rxPreIm{std::vector<double>(nRays),
                                               std::vector<double>(nRays)};

    // The tx-side rotation exp(j*txArg) depends only on (cluster, sIndex, ray),
    // not on the rx element, so it is precomputed once per cluster into a flat
    // [sIndex * nRays + ray] table, also split into real (cos) and imag (sin)
    // halves, that the (u, s, m) loops below read by index.
    std::vector<double> txRotRe(sSize * nRays);
    std::vector<double> txRotIm(sSize * nRays);

    // Cluster-power normalisation factor: clusterPower changes per
    // cluster but is constant across (u,s,m). Hoist sqrt out of the
    // inner loop.
    std::vector<double> clusterScale(nClusters);
    const double invNRays = 1.0 / static_cast<double>(nRays);
    for (uint16_t n = 0; n < nClusters; ++n)
    {
        clusterScale[n] = std::sqrt(channelParams->m_clusterPower[n] * invNRays);
    }

    // Separable tx-side steering vector. For a uniform planar array the element
    // positions lie on an affine 2D lattice,
    //
    //   sLoc[s] = elemOrigin + row(s) * rowSpacing + col(s) * colSpacing,
    //
    // so the tx steering phase of ray m factors as
    //
    //   txArg(s, m) = 2*pi * d_m . sLoc[s]
    //               = baseArg_m + row(s) * rowArg_m + col(s) * colArg_m,
    //
    // and exp(j*txArg) is the product of three phasors that only require
    // (1 + numRows + numCols) sincos calls per ray instead of one per element.
    // The result is identical to the per-element path up to floating point
    // reassociation. The lattice is derived from the first row/column spacings
    // and verified against every element below; arrays whose elements do not
    // sit on a regular grid simply fall back to the per-element sincos path.
    const size_t sNumCols = sAntenna->GetNumColumns();
    const size_t sNumRows = sAntenna->GetNumRows();
    // Cross-polarized elements are co-located, so several elements may share
    // one grid position.
    const size_t sNumPositions = sNumRows * sNumCols;
    bool useSeparableTxSteering = (sNumPositions > 0) && (sSize % sNumPositions == 0);
    Vector elemOrigin(0, 0, 0);
    Vector rowSpacing(0, 0, 0);
    Vector colSpacing(0, 0, 0);
    std::vector<uint16_t> sRowIdx(sSize, 0); // grid row of tx element s
    std::vector<uint16_t> sColIdx(sSize, 0); // grid column of tx element s
    if (useSeparableTxSteering)
    {
        elemOrigin = sLocs[0];
        if (sNumCols >= 2)
        {
            colSpacing = sLocs[1] - sLocs[0];
        }
        if (sNumRows >= 2 && sSize > sNumCols)
        {
            rowSpacing = sLocs[sNumCols] - sLocs[0];
        }
        const double tolerance = 1e-9 * (1.0 + rowSpacing.GetLength() + colSpacing.GetLength());
        for (size_t s = 0; s < sSize; ++s)
        {
            // Elements are laid out position-major: co-located elements of the
            // second polarization repeat the same row/column walk.
            const size_t position = s % sNumPositions;
            const auto col = static_cast<uint16_t>(position % sNumCols);
            const auto row = static_cast<uint16_t>(position / sNumCols);
            sColIdx[s] = col;
            sRowIdx[s] = row;
            const Vector predicted(elemOrigin.x + row * rowSpacing.x + col * colSpacing.x,
                                   elemOrigin.y + row * rowSpacing.y + col * colSpacing.y,
                                   elemOrigin.z + row * rowSpacing.z + col * colSpacing.z);
            const Vector mismatch = sLocs[s] - predicted;
            if (std::abs(mismatch.x) + std::abs(mismatch.y) + std::abs(mismatch.z) > tolerance)
            {
                useSeparableTxSteering = false;
                break;
            }
        }
    }
    // Per-cluster phasor tables for the separable path, reused across clusters:
    // rowPhasor[r * nRays + m] = exp(j * r * rowArg_m), and similarly for the
    // columns and the per-ray base phasor.
    std::vector<double> rowPhasorRe(useSeparableTxSteering ? sNumRows * nRays : 0);
    std::vector<double> rowPhasorIm(useSeparableTxSteering ? sNumRows * nRays : 0);
    std::vector<double> colPhasorRe(useSeparableTxSteering ? sNumCols * nRays : 0);
    std::vector<double> colPhasorIm(useSeparableTxSteering ? sNumCols * nRays : 0);
    std::vector<double> basePhasorRe(useSeparableTxSteering ? nRays : 0);
    std::vector<double> basePhasorIm(useSeparableTxSteering ? nRays : 0);

    // Fill txRotRe/txRotIm with exp(j*txArg) for every (s, ray) of the cluster
    // whose ray angle caches start at nmBase, using the separable lattice
    // factorization described above.
    auto fillTxRotationSeparable = [&](size_t nmBase) {
        // First build the base, row and column phasor tables:
        // (1 + sNumRows + sNumCols) * nRays sincos calls.
        for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
        {
            const size_t idx = nmBase + mIndex;
            // Unit vector of the ray's departure direction.
            const double dx = sinCosD[idx];
            const double dy = sinSinD[idx];
            const double dz = cosZoD[idx];
            const double baseArg =
                2.0 * M_PI * (dx * elemOrigin.x + dy * elemOrigin.y + dz * elemOrigin.z);
            const double rowArg =
                2.0 * M_PI * (dx * rowSpacing.x + dy * rowSpacing.y + dz * rowSpacing.z);
            const double colArg =
                2.0 * M_PI * (dx * colSpacing.x + dy * colSpacing.y + dz * colSpacing.z);
            basePhasorRe[mIndex] = std::cos(baseArg);
            basePhasorIm[mIndex] = std::sin(baseArg);
            for (size_t r = 0; r < sNumRows; ++r)
            {
                rowPhasorRe[r * nRays + mIndex] = std::cos(r * rowArg);
                rowPhasorIm[r * nRays + mIndex] = std::sin(r * rowArg);
            }
            for (size_t c = 0; c < sNumCols; ++c)
            {
                colPhasorRe[c * nRays + mIndex] = std::cos(c * colArg);
                colPhasorIm[c * nRays + mIndex] = std::sin(c * colArg);
            }
        }
        // Then reconstruct txRot[s][m] = basePhasor * rowPhasor * colPhasor
        // with two complex multiplies per (s, ray) and no further trig.
        for (size_t sIndex = 0; sIndex < sSize; ++sIndex)
        {
            const size_t sBase = sIndex * nRays;
            const size_t rowOffset = static_cast<size_t>(sRowIdx[sIndex]) * nRays;
            const size_t colOffset = static_cast<size_t>(sColIdx[sIndex]) * nRays;
            for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
            {
                // baseRow = basePhasor * rowPhasor
                const double baseRowRe = basePhasorRe[mIndex] * rowPhasorRe[rowOffset + mIndex] -
                                         basePhasorIm[mIndex] * rowPhasorIm[rowOffset + mIndex];
                const double baseRowIm = basePhasorRe[mIndex] * rowPhasorIm[rowOffset + mIndex] +
                                         basePhasorIm[mIndex] * rowPhasorRe[rowOffset + mIndex];
                // txRot = baseRow * colPhasor
                const double colRe = colPhasorRe[colOffset + mIndex];
                const double colIm = colPhasorIm[colOffset + mIndex];
                txRotRe[sBase + mIndex] = baseRowRe * colRe - baseRowIm * colIm;
                txRotIm[sBase + mIndex] = baseRowRe * colIm + baseRowIm * colRe;
            }
        }
    };

    // Reference path for irregular arrays: one sincos per (element, ray).
    auto fillTxRotationPerElement = [&](size_t nmBase) {
        for (size_t sIndex = 0; sIndex < sSize; sIndex++)
        {
            const Vector& sLoc = sLocs[sIndex];
            const size_t sBase = sIndex * nRays;
            for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
            {
                const size_t idx = nmBase + mIndex;
                const double txArg =
                    2.0 * M_PI *
                    (sinCosD[idx] * sLoc.x + sinSinD[idx] * sLoc.y + cosZoD[idx] * sLoc.z);
                txRotRe[sBase + mIndex] = std::cos(txArg);
                txRotIm[sBase + mIndex] = std::sin(txArg);
            }
        }
    };

    // The following for loops computes the channel coefficients.
    // Keeps track of how many sub-clusters have been added up to now.
    uint8_t numSubClustersAdded = 0;
    for (uint16_t nIndex = 0; nIndex < nClusters; nIndex++)
    {
        const bool isStrongest =
            nIndex == channelParams->m_cluster1st || nIndex == channelParams->m_cluster2nd;
        const size_t nmBase = static_cast<size_t>(nIndex) * nRays;
        const double scale = clusterScale[nIndex];

        // Precompute the tx-side rotation exp(j*txArg) for every (s, ray) of
        // this cluster, once (see the txRot / separable-steering notes above).
        if (useSeparableTxSteering)
        {
            fillTxRotationSeparable(nmBase);
        }
        else
        {
            fillTxRotationPerElement(nmBase);
        }

        for (size_t uIndex = 0; uIndex < uSize; uIndex++)
        {
            const Vector& uLoc = uLocs[uIndex];
            const uint8_t polU = uPols[uIndex];

            // Fold the rx-side rotation exp(j*rxArg) of this (cluster, u)
            // into raysPreComp, for each possible tx polarization, so the
            // sIndex loop below saves one complex multiply per (s, ray).
            for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
            {
                const size_t idx = nmBase + mIndex;
                const double rxArg =
                    2.0 * M_PI *
                    (sinCosA[idx] * uLoc.x + sinSinA[idx] * uLoc.y + cosZoA[idx] * uLoc.z);
                const std::complex<double> rxRot = std::polar(1.0, rxArg);
                for (uint8_t pS = 0; pS < numPolS; ++pS)
                {
                    const std::complex<double> pre = raysPreComp[pS][polU](nIndex, mIndex) * rxRot;
                    rxPreRe[pS][mIndex] = pre.real();
                    rxPreIm[pS][mIndex] = pre.imag();
                }
            }

            for (size_t sIndex = 0; sIndex < sSize; sIndex++)
            {
                // All the per-element math has been precomputed: the ray sums
                // below only combine the rx-side scratch (rxPre, includes the
                // field patterns, initial phases and rx steering) with the
                // tx-side steering table (txRot).
                const uint8_t polS = sPols[sIndex];
                const double* preRe = rxPreRe[polS].data();
                const double* preIm = rxPreIm[polS].data();
                const double* txRe = &txRotRe[sIndex * nRays];
                const double* txIm = &txRotIm[sIndex * nRays];

                if (!isStrongest)
                {
                    // Compute the N-2 weakest clusters, assuming 0 slant angle and a
                    // polarization slant angle configured in the array (7.5-22).
                    // NOTE Doppler is computed in CalcBeamformingGain and is
                    // simplified to only account for the center angle of each cluster.
                    double raysRe = 0.0;
                    double raysIm = 0.0;
                    for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
                    {
                        // rays += rxPre[m] * txRot[m], written out on the
                        // split re/im arrays.
                        raysRe += preRe[mIndex] * txRe[mIndex] - preIm[mIndex] * txIm[mIndex];
                        raysIm += preRe[mIndex] * txIm[mIndex] + preIm[mIndex] * txRe[mIndex];
                    }
                    hUsn(uIndex, sIndex, nIndex) =
                        std::complex<double>(raysRe * scale, raysIm * scale);
                }
                else
                {
                    // The two strongest clusters are split into 3 sub-clusters
                    // with a fixed ray-to-subcluster assignment (7.5-28).
                    double sub1Re = 0.0;
                    double sub1Im = 0.0;
                    double sub2Re = 0.0;
                    double sub2Im = 0.0;
                    double sub3Re = 0.0;
                    double sub3Im = 0.0;
                    for (uint8_t mIndex = 0; mIndex < nRays; mIndex++)
                    {
                        // ray = rxPre[m] * txRot[m], as in the branch above.
                        const double rayRe =
                            preRe[mIndex] * txRe[mIndex] - preIm[mIndex] * txIm[mIndex];
                        const double rayIm =
                            preRe[mIndex] * txIm[mIndex] + preIm[mIndex] * txRe[mIndex];

                        // Table 7.5-5 numbers rays 1-20; mIndex is 0-based, so
                        // sub-cluster 2 holds rays 9-12,17,18 (mIndex 8-11,16,17)
                        // and sub-cluster 3 rays 13-16 (mIndex 12-15).
                        switch (mIndex)
                        {
                        case 8:
                        case 9:
                        case 10:
                        case 11:
                        case 16:
                        case 17:
                            sub2Re += rayRe;
                            sub2Im += rayIm;
                            break;
                        case 12:
                        case 13:
                        case 14:
                        case 15:
                            sub3Re += rayRe;
                            sub3Im += rayIm;
                            break;
                        default: // rays 1-8,19,20 (mIndex 0-7,18,19)
                            sub1Re += rayRe;
                            sub1Im += rayIm;
                            break;
                        }
                    }
                    hUsn(uIndex, sIndex, nIndex) =
                        std::complex<double>(sub1Re * scale, sub1Im * scale);
                    hUsn(uIndex, sIndex, nClusters + numSubClustersAdded) =
                        std::complex<double>(sub2Re * scale, sub2Im * scale);
                    hUsn(uIndex, sIndex, nClusters + numSubClustersAdded + 1) =
                        std::complex<double>(sub3Re * scale, sub3Im * scale);
                }
            }
        }
        if (isStrongest)
        {
            numSubClustersAdded += 2;
        }
    }

    if (channelParams->HasLosRay()) //(7.5-29) && (7.5-30)
    {
        // Precompute the per-link LOS constants once, outside the (u, s) loops:
        // the Ricean K-factor weights, the distance phase term, and the field
        // patterns for the single LOS ray direction (uAngle, sAngle), which is
        // shared by all elements of a panel.
        const double lambda = 3.0e8 / m_frequency;
        const std::complex<double> phaseDiffDueToDistance =
            std::polar(1.0, -2.0 * M_PI * distance3D / lambda);

        const double sinUAngleIncl = std::sin(uAngle.GetInclination());
        const double cosUAngleIncl = std::cos(uAngle.GetInclination());
        const double sinUAngleAz = std::sin(uAngle.GetAzimuth());
        const double cosUAngleAz = std::cos(uAngle.GetAzimuth());
        const double sinSAngleIncl = std::sin(sAngle.GetInclination());
        const double cosSAngleIncl = std::cos(sAngle.GetInclination());
        const double sinSAngleAz = std::sin(sAngle.GetAzimuth());
        const double cosSAngleAz = std::cos(sAngle.GetAzimuth());

        // Ricean weighting of (7.5-30): the NLOS coefficients are scaled by
        // sqrt(1/(K+1)) and the LOS ray by sqrt(K/(K+1)). The LOS ray is
        // additionally attenuated if blockage is enabled. With LosRayOnly,
        // the stochastic clusters are absent and the K-factor goes to
        // infinity; the LOS ray carries unit power.
        const double kLinear = std::pow(10.0, channelParams->m_K_factor / 10.0);
        double nlosScale;
        double losScale;
        if (m_losRayOnly)
        {
            nlosScale = 0.0;
            losScale = 1.0;
        }
        else
        {
            nlosScale = std::sqrt(1.0 / (kLinear + 1.0));
            losScale = std::sqrt(kLinear / (1.0 + kLinear));
        }
        // losScale is an amplitude (the sqrt(KR/(KR+1)) factor of (7.5-30)):
        // the blockage attenuation of TR 38.901 Sec. 7.6.4 reduces the ray
        // power, so it enters the amplitude through a square root, as the
        // cluster powers do through sqrt(Pn/M) in (7.5-28).
        losScale /= std::sqrt(std::pow(10.0, channelParams->m_attenuation_dB[0] / 10.0));

        // Field patterns depend only on the angle and the panel
        // polarisation, NOT on the element index. Cache one (Phi,
        // Theta) per polarisation per side.
        std::complex<double> rxFieldPhi[2]{};
        std::complex<double> rxFieldTheta[2]{};
        std::complex<double> txFieldPhi[2]{};
        std::complex<double> txFieldTheta[2]{};
        for (uint8_t p = 0; p < numPolU; ++p)
        {
            std::tie(rxFieldPhi[p], rxFieldTheta[p]) = uAntenna->GetElementFieldPattern(
                Angles(uAngle.GetAzimuth(), uAngle.GetInclination()),
                p);
        }
        for (uint8_t p = 0; p < numPolS; ++p)
        {
            std::tie(txFieldPhi[p], txFieldTheta[p]) = sAntenna->GetElementFieldPattern(
                Angles(sAngle.GetAzimuth(), sAngle.GetInclination()),
                p);
        }

        const size_t totalPages = hUsn.GetNumPages();
        for (size_t uIndex = 0; uIndex < uSize; uIndex++)
        {
            const Vector& uLoc = uLocs[uIndex];
            const uint8_t polU = uPols[uIndex];
            const double rxPhaseDiff =
                2.0 * M_PI *
                (sinUAngleIncl * cosUAngleAz * uLoc.x + sinUAngleIncl * sinUAngleAz * uLoc.y +
                 cosUAngleIncl * uLoc.z);
            const std::complex<double> rxRot = std::polar(1.0, rxPhaseDiff);

            for (size_t sIndex = 0; sIndex < sSize; sIndex++)
            {
                const Vector& sLoc = sLocs[sIndex];
                const uint8_t polS = sPols[sIndex];
                const double txPhaseDiff =
                    2.0 * M_PI *
                    (sinSAngleIncl * cosSAngleAz * sLoc.x + sinSAngleIncl * sinSAngleAz * sLoc.y +
                     cosSAngleIncl * sLoc.z);

                const std::complex<double> ray = (rxFieldTheta[polU] * txFieldTheta[polS] -
                                                  rxFieldPhi[polU] * txFieldPhi[polS]) *
                                                 phaseDiffDueToDistance * rxRot *
                                                 std::polar(1.0, txPhaseDiff);

                // (7.5-30) for tau = tau1: the first cluster is the Ricean
                // combination of its NLOS coefficient and the LOS ray.
                hUsn(uIndex, sIndex, 0) = nlosScale * hUsn(uIndex, sIndex, 0) + losScale * ray;
            }
        }

        // (7.5-30) for tau = tau2...tauN: every remaining cluster is scaled by
        // nlosScale for all element pairs, so scale whole pages in flat passes.
        const size_t elemsPerPage = uSize * sSize;
        for (size_t nIndex = 1; nIndex < totalPages; nIndex++)
        {
            std::complex<double>* page = hUsn.GetPagePtr(nIndex);
            for (size_t i = 0; i < elemsPerPage; ++i)
            {
                page[i] *= nlosScale;
            }
        }
    }

    if (g_log.IsEnabled(ns3::LOG_DEBUG))
    {
        std::ostringstream oss;
        oss << "Husn (sAntenna, uAntenna): " << sAntenna->GetId() << ", " << uAntenna->GetId()
            << " | vals=[";

        bool first = true;
        for (size_t cIndex = 0; cIndex < hUsn.GetNumPages(); ++cIndex)
        {
            for (size_t rowIdx = 0; rowIdx < hUsn.GetNumRows(); ++rowIdx)
            {
                for (size_t colIdx = 0; colIdx < hUsn.GetNumCols(); ++colIdx)
                {
                    if (!first)
                    {
                        oss << ", ";
                    }
                    first = false;
                    oss << hUsn(rowIdx, colIdx, cIndex);
                }
            }
        }
        oss << "]";

        NS_LOG_DEBUG(oss.str());
    }
    NS_LOG_INFO("size of coefficient matrix (rows, columns, clusters) = ("
                << hUsn.GetNumRows() << ", " << hUsn.GetNumCols() << ", " << hUsn.GetNumPages()
                << ")");
    channelMatrix->m_channel = hUsn;
    return channelMatrix;
}

std::pair<double, double>
ThreeGppChannelModel::WrapAngles(double azimuthRad, double inclinationRad)
{
    inclinationRad = WrapTo2Pi(inclinationRad);
    if (inclinationRad > M_PI)
    {
        // TR 38.901 Sec. 7.5 Step 7: a zenith angle in [180, 360] deg is set to
        // 360 deg minus itself, the azimuth being kept.
        inclinationRad = 2 * M_PI - inclinationRad;
    }

    azimuthRad = WrapTo2Pi(azimuthRad);

    NS_ASSERT_MSG(0 <= inclinationRad && inclinationRad <= M_PI,
                  "inclinationRad=" << inclinationRad << " not valid, should be in [0, pi]");
    NS_ASSERT_MSG(0 <= azimuthRad && azimuthRad <= 2 * M_PI,
                  "azimuthRad=" << azimuthRad << " not valid, should be in [0, 2*pi]");

    return std::make_pair(azimuthRad, inclinationRad);
}

void
ThreeGppChannelModel::ShiftRayAnglesToUpdatedClusterMeans(
    Ptr<const ParamsTable> table3gpp,
    Ptr<const ThreeGppChannelParams> channelParams,
    const Double2DVector& prevClusterAngles,
    Double2DVector* rayAodRadian,
    Double2DVector* rayAoaRadian,
    Double2DVector* rayZodRadian,
    Double2DVector* rayZoaRadian) const
{
    NS_LOG_FUNCTION(this << channelParams);

    for (size_t n = 0; n < channelParams->m_reducedClusterNumber; ++n)
    {
        // Per-cluster displacement of the means (updated minus previous, degrees),
        // in radians: the rays move with their cluster.
        const double dAoaRad = DegreesToRadians(channelParams->m_angle[AOA_INDEX][n] -
                                                prevClusterAngles[AOA_INDEX][n]);
        const double dAodRad = DegreesToRadians(channelParams->m_angle[AOD_INDEX][n] -
                                                prevClusterAngles[AOD_INDEX][n]);
        const double dZoaRad = DegreesToRadians(channelParams->m_angle[ZOA_INDEX][n] -
                                                prevClusterAngles[ZOA_INDEX][n]);
        const double dZodRad = DegreesToRadians(channelParams->m_angle[ZOD_INDEX][n] -
                                                prevClusterAngles[ZOD_INDEX][n]);

        // Apply deltas to each ray, preserving coupling and offsets
        for (size_t m = 0; m < table3gpp->m_raysPerCluster; ++m)
        {
            std::tie((*rayAoaRadian)[n][m], (*rayZoaRadian)[n][m]) =
                WrapAngles((*rayAoaRadian)[n][m] + dAoaRad, (*rayZoaRadian)[n][m] + dZoaRad);
            std::tie((*rayAodRadian)[n][m], (*rayZodRadian)[n][m]) =
                WrapAngles((*rayAodRadian)[n][m] + dAodRad, (*rayZodRadian)[n][m] + dZodRad);
        }
    }
}

void
ThreeGppChannelModel::CalcAttenuationOfBlockage(Double2DVector* nonSelfBlocking,
                                                DoubleVector* powerAttenuation,
                                                Ptr<const ThreeGppChannelParams> channelParams,
                                                const DoubleVector& clusterAOA,
                                                const DoubleVector& clusterZOA,
                                                Ptr<const ParamsTable> table3gpp) const
{
    NS_LOG_FUNCTION(this);

    const auto clusterNum = clusterAOA.size();
    // Initial power attenuation for all clusters to be 0 dB
    *powerAttenuation = DoubleVector(clusterNum, 0);

    // step a: the number of non-self-blocking blockers is stored in m_numNonSelfBlocking.

    // step b:Generate the size and location of each blocker
    // generate self blocking (i.e., for blockage from the human body)
    // table 7.6.4.1-1 Self-blocking region parameters.
    //  Defaults: landscape mode
    double phiSb = 40;
    double xSb = 160;
    double thetaSb = 110;
    double ySb = 75;
    if (m_portraitMode)
    {
        phiSb = 260;
        xSb = 120;
        thetaSb = 100;
        ySb = 80;
    }

    // generate or update non-self blocking
    if (nonSelfBlocking->empty()) // generate new blocking regions
    {
        for (uint16_t blockInd = 0; blockInd < m_numNonSelfBlocking; blockInd++)
        {
            // draw value from table 7.6.4.1-2 Blocking region parameters
            DoubleVector table;
            table.push_back(m_normalRv->GetValue()); // phi_k: store the normal RV that will be
            // mapped to uniform (0,360) later.
            if (m_scenario == "InH-OfficeMixed" || m_scenario == "InH-OfficeOpen")
            {
                table.push_back(m_uniformRv->GetValue(15, 45)); // x_k
                table.push_back(90);                            // Theta_k
                table.push_back(m_uniformRv->GetValue(5, 15));  // y_k
                table.push_back(2);                             // r
            }
            else
            {
                table.push_back(m_uniformRv->GetValue(5, 15)); // x_k
                table.push_back(90);                           // Theta_k
                table.push_back(5);                            // y_k
                table.push_back(10);                           // r
            }
            nonSelfBlocking->push_back(table);
        }
    }
    else
    {
        // if deltaX and speed are both 0, the autocorrelation is 1, skip updating
        if (const double deltaX = channelParams->m_endpointDisplacement2D;
            deltaX > 1e-6 || m_blockerSpeed > 1e-6)
        {
            const double corrDis = table3gpp->m_blockerDcorDistance;
            double R;
            if (m_blockerSpeed > 1e-6) // speed is not equal to 0
            {
                const double corrT = corrDis / m_blockerSpeed;
                R = exp(-1 * (deltaX / corrDis +
                              (Now().GetSeconds() - channelParams->m_generatedTime.GetSeconds()) /
                                  corrT));
            }
            else
            {
                R = exp(-1 * (deltaX / corrDis));
            }

            NS_LOG_INFO("Distance change:"
                        << deltaX << " Speed:" << m_blockerSpeed << " Time difference:"
                        << Now().GetSeconds() - channelParams->m_generatedTime.GetSeconds()
                        << " correlation:" << R);

            // In order to generate correlated uniform random variables, we first generate
            // correlated normal random variables and map the normal RV to uniform RV. Notice the
            // correlation will change if the RV is transformed from normal to uniform. To
            // compensate the distortion, the correlation of the normal RV is computed such that the
            // uniform RV would have the desired correlation when transformed from normal RV.

            // The following formula was obtained from MATLAB numerical simulation.

            if (R * R * -0.069 + R * 1.074 - 0.002 <
                1) // transform only when the correlation of normal RV is smaller than 1
            {
                R = R * R * -0.069 + R * 1.074 - 0.002;
            }
            for (uint16_t blockInd = 0; blockInd < m_numNonSelfBlocking; blockInd++)
            {
                // Generate a new correlated normal RV with the following formula
                (*nonSelfBlocking)[blockInd][PHI_INDEX] =
                    R * (*nonSelfBlocking)[blockInd][PHI_INDEX] +
                    sqrt(1 - R * R) * m_normalRv->GetValue();
            }
        }
    }

    // step c: Determine the attenuation of each blocker due to blockers
    for (std::size_t cInd = 0; cInd < clusterNum; cInd++)
    {
        NS_ASSERT_MSG(clusterAOA[cInd] >= 0 && clusterAOA[cInd] <= 360,
                      "the AOA should be the range of [0,360]");
        NS_ASSERT_MSG(clusterZOA[cInd] >= 0 && clusterZOA[cInd] <= 180,
                      "the ZOA should be the range of [0,180]");

        // check self-blocking
        NS_LOG_INFO("AOA=" << clusterAOA[cInd] << " Block Region[" << phiSb - xSb / 2.0 << ","
                           << phiSb + xSb / 2.0 << "]");
        NS_LOG_INFO("ZOA=" << clusterZOA[cInd] << " Block Region[" << thetaSb - ySb / 2.0 << ","
                           << thetaSb + ySb / 2.0 << "]");
        if (std::abs(clusterAOA[cInd] - phiSb) < xSb / 2.0 &&
            std::abs(clusterZOA[cInd] - thetaSb) < ySb / 2.0)
        {
            (*powerAttenuation)[cInd] += 30; // attenuate by 30 dB.
            NS_LOG_INFO("Cluster[" << +cInd
                                   << "] is blocked by self blocking region and reduce 30 dB power,"
                                      "the attenuation is ["
                                   << (*powerAttenuation)[cInd] << " dB]");
        }

        // check non-self-blocking
        for (uint16_t blockInd = 0; blockInd < m_numNonSelfBlocking; blockInd++)
        {
            // The normal RV is transformed to a uniform RV with the desired correlation.
            double phiK = 0.5 * erfc(-1 * (*nonSelfBlocking)[blockInd][PHI_INDEX] / sqrt(2)) * 360;
            while (phiK > 360)
            {
                phiK -= 360;
            }

            while (phiK < 0)
            {
                phiK += 360;
            }

            const double xK = (*nonSelfBlocking)[blockInd][X_INDEX];
            const double thetaK = (*nonSelfBlocking)[blockInd][THETA_INDEX];
            const double yK = (*nonSelfBlocking)[blockInd][Y_INDEX];

            NS_LOG_INFO("AOA=" << clusterAOA[cInd] << " Block Region[" << phiK - xK << ","
                               << phiK + xK << "]");
            NS_LOG_INFO("ZOA=" << clusterZOA[cInd] << " Block Region[" << thetaK - yK << ","
                               << thetaK + yK << "]");

            if (std::abs(clusterAOA[cInd] - phiK) < xK && std::abs(clusterZOA[cInd] - thetaK) < yK)
            {
                const double A1 = clusterAOA[cInd] - (phiK + xK / 2.0);   //(7.6-24)
                const double A2 = clusterAOA[cInd] - (phiK - xK / 2.0);   //(7.6-25)
                const double Z1 = clusterZOA[cInd] - (thetaK + yK / 2.0); //(7.6-26)
                const double Z2 = clusterZOA[cInd] - (thetaK - yK / 2.0); //(7.6-27)
                int signA1;
                int signA2;
                int signZ1;
                int signZ2;
                // draw sign for the above parameters according to table 7.6.4.1-3 Description of
                // signs
                if (xK / 2.0 < clusterAOA[cInd] - phiK && clusterAOA[cInd] - phiK <= xK)
                {
                    signA1 = -1;
                }
                else
                {
                    signA1 = 1;
                }
                if (-1 * xK < clusterAOA[cInd] - phiK && clusterAOA[cInd] - phiK <= -1 * xK / 2.0)
                {
                    signA2 = -1;
                }
                else
                {
                    signA2 = 1;
                }

                if (yK / 2.0 < clusterZOA[cInd] - thetaK && clusterZOA[cInd] - thetaK <= yK)
                {
                    signZ1 = -1;
                }
                else
                {
                    signZ1 = 1;
                }
                if (-1 * yK < clusterZOA[cInd] - thetaK &&
                    clusterZOA[cInd] - thetaK <= -1 * yK / 2.0)
                {
                    signZ2 = -1;
                }
                else
                {
                    signZ2 = 1;
                }
                const double lambda = 3e8 / m_frequency;
                const double fA1 = atan(signA1 * M_PI / 2.0 *
                                        sqrt(M_PI / lambda * (*nonSelfBlocking)[blockInd][R_INDEX] *
                                             (1.0 / cos(DegreesToRadians(A1)) - 1))) /
                                   M_PI; //(7.6-23)
                const double fA2 = atan(signA2 * M_PI / 2.0 *
                                        sqrt(M_PI / lambda * (*nonSelfBlocking)[blockInd][R_INDEX] *
                                             (1.0 / cos(DegreesToRadians(A2)) - 1))) /
                                   M_PI;
                const double fZ1 = atan(signZ1 * M_PI / 2.0 *
                                        sqrt(M_PI / lambda * (*nonSelfBlocking)[blockInd][R_INDEX] *
                                             (1.0 / cos(DegreesToRadians(Z1)) - 1))) /
                                   M_PI;
                const double fZ2 = atan(signZ2 * M_PI / 2.0 *
                                        sqrt(M_PI / lambda * (*nonSelfBlocking)[blockInd][R_INDEX] *
                                             (1.0 / cos(DegreesToRadians(Z2)) - 1))) /
                                   M_PI;
                const double lDb = -20 * log10(1 - (fA1 + fA2) * (fZ1 + fZ2)); //(7.6-22)
                (*powerAttenuation)[cInd] += lDb;
                NS_LOG_INFO("Cluster[" << +cInd << "] is blocked by no-self blocking, the loss is ["
                                       << lDb << "] dB");
            }
        }
    }
}

int64_t
ThreeGppChannelModel::AssignStreams(int64_t stream)
{
    NS_LOG_FUNCTION(this << stream);
    m_normalRv->SetStream(stream);
    m_uniformRv->SetStream(stream + 1);
    m_uniformRvShuffle->SetStream(stream + 2);
    m_uniformRvDoppler->SetStream(stream + 3);
    return 4;
}

} // namespace ns3
