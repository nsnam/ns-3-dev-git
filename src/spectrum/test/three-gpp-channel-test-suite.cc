/*
 * Copyright (c) 2019 SIGNET Lab, Department of Information Engineering,
 * Copyright (c) 2026, Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/abort.h"
#include "ns3/angles.h"
#include "ns3/boolean.h"
#include "ns3/channel-condition-model.h"
#include "ns3/config.h"
#include "ns3/constant-position-mobility-model.h"
#include "ns3/constant-velocity-mobility-model.h"
#include "ns3/double.h"
#include "ns3/geocentric-constant-position-mobility-model.h"
#include "ns3/ism-spectrum-value-helper.h"
#include "ns3/isotropic-antenna-model.h"
#include "ns3/log.h"
#include "ns3/node-container.h"
#include "ns3/pointer.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/simple-net-device.h"
#include "ns3/simulator.h"
#include "ns3/spectrum-signal-parameters.h"
#include "ns3/string.h"
#include "ns3/test.h"
#include "ns3/three-gpp-antenna-model.h"
#include "ns3/three-gpp-channel-model.h"
#include "ns3/three-gpp-propagation-loss-model.h"
#include "ns3/three-gpp-spectrum-propagation-loss-model.h"
#include "ns3/uinteger.h"
#include "ns3/uniform-planar-array.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include <limits>
#include <numeric>
#include <string>
#include <tuple>
#include <valarray>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ThreeGppChannelTestSuite");

/**
 * Create a uniform planar array of isotropic antenna elements.
 *
 * @param rows Number of rows.
 * @param columns Number of columns.
 * @return The array.
 */
static Ptr<UniformPlanarArray>
CreateIsotropicArray(uint32_t rows, uint32_t columns)
{
    return CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(columns),
        "NumRows",
        UintegerValue(rows),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()));
}

/**
 * Create a 3GPP propagation loss model at 3.5 GHz.
 *
 * @tparam T Type of the propagation loss model.
 * @param conditionModel Channel condition model of the propagation loss model.
 * @param shadowing Whether the shadow fading is enabled.
 * @return The propagation loss model.
 */
template <typename T>
static Ptr<T>
CreateLossModel(Ptr<ChannelConditionModel> conditionModel, bool shadowing)
{
    auto lossModel = CreateObject<T>();
    lossModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    lossModel->SetAttribute("ShadowingEnabled", BooleanValue(shadowing));
    lossModel->SetAttribute("ChannelConditionModel", PointerValue(conditionModel));
    return lossModel;
}

/**
 * Compute the sample covariance of two sample vectors, without the Bessel correction.
 *
 * @param x The first samples.
 * @param y The second samples, as many as the first ones.
 * @return The covariance.
 */
static double
Covariance(const std::vector<double>& x, const std::vector<double>& y)
{
    const double mx = std::accumulate(x.begin(), x.end(), 0.0) / x.size();
    const double my = std::accumulate(y.begin(), y.end(), 0.0) / y.size();
    return std::transform_reduce(x.begin(),
                                 x.end(),
                                 y.begin(),
                                 0.0,
                                 std::plus<>(),
                                 [mx, my](double a, double b) { return (a - mx) * (b - my); }) /
           x.size();
}

/**
 * Compute the Pearson correlation of two sample vectors.
 *
 * @param x The first samples.
 * @param y The second samples, as many as the first ones.
 * @return The sample correlation.
 */
static double
Correlation(const std::vector<double>& x, const std::vector<double>& y)
{
    return Covariance(x, y) / std::sqrt(Covariance(x, x) * Covariance(y, y));
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the ThreeGppChannelModel class.
 * 1) check if the channel matrix has the correct dimensions
 * 2) check if the channel matrix is correctly normalized
 */
class ThreeGppChannelMatrixComputationTest : public TestCase
{
  public:
    /**
     *Constructor
     * @param txAntennaElements the number of rows and columns of the antenna array of the
     * transmitter
     * @param rxAntennaElements the number of rows and columns of the antenna array of
     * @param txPorts the number of vertical and horizontal ports of the antenna array
     * of the transmitter
     * @param rxPorts the number of vertical and horizontal ports of the antenna
     * array of the receiver
     * @param largeBandwidth enable the large bandwidth modeling of TR 38.901 Sec. 7.6.2.2,
     * checking that each ray becomes an individually delayed tap and that the channel
     * normalization is preserved
     */
    ThreeGppChannelMatrixComputationTest(uint32_t txAntennaElements = 2,
                                         uint32_t rxAntennaElements = 2,
                                         uint32_t txPorts = 1,
                                         uint32_t rxPorts = 1,
                                         bool largeBandwidth = false);

    /**
     * Destructor
     */
    ~ThreeGppChannelMatrixComputationTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * Compute the Frobenius norm of the channel matrix and stores it in m_normVector
     * @param channelModel the ThreeGppChannelModel object used to generate the channel matrix
     * @param txMob the mobility model of the first node
     * @param rxMob the mobility model of the second node
     * @param txAntenna the antenna object associated to the first node
     * @param rxAntenna the antenna object associated to the second node
     */
    void DoComputeNorm(Ptr<ThreeGppChannelModel> channelModel,
                       Ptr<MobilityModel> txMob,
                       Ptr<MobilityModel> rxMob,
                       Ptr<PhasedArrayModel> txAntenna,
                       Ptr<PhasedArrayModel> rxAntenna);

    std::vector<double> m_normVector; //!< each element is the norm of a channel realization
    uint32_t m_txAntennaElements{4};  //!< number of rows and columns of tx antenna array
    uint32_t m_rxAntennaElements{4};  //!< number of rows and columns of rx antenna array
    uint32_t m_txPorts{1};        //!< number of horizontal and vertical ports of tx antenna array
    uint32_t m_rxPorts{1};        //!< number of horizontal and vertical ports of rx antenna array
    bool m_largeBandwidth{false}; //!< enable the TR 38.901 Sec. 7.6.2.2 modeling
};

ThreeGppChannelMatrixComputationTest::ThreeGppChannelMatrixComputationTest(
    uint32_t txAntennaElements,
    uint32_t rxAntennaElements,
    uint32_t txPorts,
    uint32_t rxPorts,
    bool largeBandwidth)
    : TestCase("Check the dimensions and the norm of the channel matrix")
{
    m_txAntennaElements = txAntennaElements;
    m_rxAntennaElements = rxAntennaElements;
    m_txPorts = txPorts;
    m_rxPorts = rxPorts;
    m_largeBandwidth = largeBandwidth;
}

ThreeGppChannelMatrixComputationTest::~ThreeGppChannelMatrixComputationTest()
{
}

void
ThreeGppChannelMatrixComputationTest::DoComputeNorm(Ptr<ThreeGppChannelModel> channelModel,
                                                    Ptr<MobilityModel> txMob,
                                                    Ptr<MobilityModel> rxMob,
                                                    Ptr<PhasedArrayModel> txAntenna,
                                                    Ptr<PhasedArrayModel> rxAntenna)
{
    uint64_t txAntennaElements = txAntenna->GetNumElems();
    uint64_t rxAntennaElements = rxAntenna->GetNumElems();

    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    double channelNorm = 0;
    uint16_t numTotalClusters = channelMatrix->m_channel.GetNumPages();
    for (uint16_t cIndex = 0; cIndex < numTotalClusters; cIndex++)
    {
        double clusterNorm = 0;
        for (uint64_t sIndex = 0; sIndex < txAntennaElements; sIndex++)
        {
            for (uint64_t uIndex = 0; uIndex < rxAntennaElements; uIndex++)
            {
                clusterNorm +=
                    std::pow(std::abs(channelMatrix->m_channel(uIndex, sIndex, cIndex)), 2);
            }
        }
        channelNorm += clusterNorm;
    }
    m_normVector.push_back(channelNorm);
}

void
ThreeGppChannelMatrixComputationTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    // Build the scenario for the test
    uint32_t updatePeriodMs = 100; // update period in ms

    // create the channel condition model
    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<AlwaysLosChannelConditionModel>();

    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(60.0e9));
    channelModel->SetAttribute("Scenario", StringValue("RMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(updatePeriodMs)));
    if (m_largeBandwidth)
    {
        channelModel->SetAttribute("LargeBandwidthArrayModeling", BooleanValue(true));
        channelModel->SetAttribute("ChannelBandwidth", DoubleValue(400e6));
    }
    channelModel->AssignStreams(1);

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<ConstantVelocityMobilityModel> rxMob = CreateObject<ConstantVelocityMobilityModel>();
    rxMob->SetPosition(Vector(30.0, 0.0, 10.0));
    rxMob->SetVelocity(Vector(50, 0, 0));

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_txAntennaElements),
        "NumRows",
        UintegerValue(m_txAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_txPorts),
        "NumHorizontalPorts",
        UintegerValue(m_txPorts));

    Ptr<PhasedArrayModel> rxAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_rxAntennaElements),
        "NumRows",
        UintegerValue(m_rxAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_rxPorts),
        "NumHorizontalPorts",
        UintegerValue(m_rxPorts));
    // generate the channel matrix
    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    // check the channel matrix dimensions, expected H[cluster][rx][tx]
    NS_TEST_ASSERT_MSG_EQ(
        channelMatrix->m_channel.GetNumCols(),
        m_txAntennaElements * m_txAntennaElements,
        "The third dimension of H should be equal to the number of tx antenna elements");
    NS_TEST_ASSERT_MSG_EQ(
        channelMatrix->m_channel.GetNumRows(),
        m_rxAntennaElements * m_rxAntennaElements,
        "The second dimension of H should be equal to the number of rx antenna elements");

    if (m_largeBandwidth)
    {
        // Under TR 38.901 Sec. 7.6.2.2 each of the at-least-20 rays of every cluster is
        // expanded into its own individually delayed tap, so the number of taps is far
        // larger than the standard per-cluster (plus sub-cluster) count.
        NS_TEST_ASSERT_MSG_GT_OR_EQ(channelMatrix->m_channel.GetNumPages(),
                                    40,
                                    "With the large bandwidth modeling every cluster should be "
                                    "expanded into at least 20 single-ray taps");
    }

    // test if the channel matrix is correctly generated
    uint16_t numIt = 2000;
    for (uint16_t i = 0; i < numIt; i++)
    {
        Simulator::Schedule(MilliSeconds(updatePeriodMs * i + i),
                            &ThreeGppChannelMatrixComputationTest::DoComputeNorm,
                            this,
                            channelModel,
                            txMob,
                            rxMob,
                            txAntenna,
                            rxAntenna);
    }

    Simulator::Run();

    // compute the sample mean
    double sampleMean = 0;
    for (auto i : m_normVector)
    {
        sampleMean += i;
    }
    sampleMean /= numIt;

    // compute the sample standard deviation
    double sampleStd = 0;
    for (auto i : m_normVector)
    {
        const double diff = i - sampleMean;
        sampleStd += diff * diff;
    }
    sampleStd = std::sqrt(sampleStd / (numIt - 1));

    NS_TEST_ASSERT_MSG_NE(sampleStd,
                          0,
                          "The STD should be different from zero. Channel matrix not updated");

    if (sampleStd != 0)
    {
        // perform the one sample t-test with a significance level of 0.05 to test
        // the hypothesis "E [|H|^2] = M*N, where |H| indicates the Frobenius norm of
        // H, M is the number of transmit antenna elements, and N is the number of
        // the receive antenna elements"
        double t = (sampleMean - m_txAntennaElements * m_txAntennaElements * m_rxAntennaElements *
                                     m_rxAntennaElements) /
                   (sampleStd / std::sqrt(numIt));

        // The suite runs this test for several arrays and update periods, so
        // each uses a significance level of 0.01 to keep the family-wise false
        // alarm rate low: we reject the null hypothesis if |t| is greater than
        // the two-sided critical value of a t-distribution with df = numIt-1.

        NS_TEST_ASSERT_MSG_EQ_TOL(
            std::abs(t),
            0,
            2.58,
            "We reject the hypothesis E[|H|^2] = M*N with a significance level of 0.01");
    }

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the ThreeGppChannelModel class.
 * It checks if the channel realizations are correctly updated during the
 * simulation.
 */
class ThreeGppChannelMatrixUpdateTest : public TestCase
{
  public:
    /**
     *Constructor
     * @param txAntennaElements the number of rows and columns of the antenna array of the
     * transmitter
     * @param rxAntennaElements the number of rows and columns of the antenna array of
     * @param txPorts the number of vertical and horizontal ports of the antenna array
     * of the transmitter
     * @param rxPorts the number of vertical and horizontal ports of the antenna
     * array of the receiver
     */
    ThreeGppChannelMatrixUpdateTest(uint32_t txAntennaElements = 2,
                                    uint32_t rxAntennaElements = 4,
                                    uint32_t txPorts = 1,
                                    uint32_t rxPorts = 1);

    /**
     * Destructor
     */
    ~ThreeGppChannelMatrixUpdateTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * This method first slightly moves the user and then calculates the channel matrix.
     * This function is used for channel matrix computation at different time instants
     * and to check if whether the channel matrix is updated following the updatePeriod
     * configuration.
     * @param channelModel the ThreeGppChannelModel object used to generate the channel matrix
     * @param txMob the mobility model of the first node
     * @param rxMob the mobility model of the second node
     * @param txAntenna the antenna object associated to the first node
     * @param rxAntenna the antenna object associated to the second node
     * @param update whether if the channel matrix should be updated or not
     */
    void MoveRxAndComputerSnr(Ptr<ThreeGppChannelModel> channelModel,
                              Ptr<MobilityModel> txMob,
                              Ptr<MobilityModel> rxMob,
                              Ptr<PhasedArrayModel> txAntenna,
                              Ptr<PhasedArrayModel> rxAntenna,
                              bool update);

    Ptr<const ThreeGppChannelModel::ChannelMatrix>
        m_currentChannel;      //!< used by DoGetChannel to store the current channel matrix
    bool m_initialized{false}; //!< tracks whether previous matrix snapshot is set
    ComplexMatrixArray m_previousChannelMatrix; //!< snapshot of previous channel matrix
    uint32_t m_txAntennaElements{4};            //!< number of rows and columns of tx antenna array
    uint32_t m_rxAntennaElements{4};            //!< number of rows and columns of rx antenna array
    uint32_t m_txPorts{1}; //!< number of horizontal and vertical ports of tx antenna array
    uint32_t m_rxPorts{1}; //!< number of horizontal and vertical ports of rx antenna array
};

ThreeGppChannelMatrixUpdateTest::ThreeGppChannelMatrixUpdateTest(uint32_t txAntennaElements,
                                                                 uint32_t rxAntennaElements,
                                                                 uint32_t txPorts,
                                                                 uint32_t rxPorts)
    : TestCase("Check if the channel realizations are correctly updated during the simulation")
{
    m_txAntennaElements = txAntennaElements;
    m_rxAntennaElements = rxAntennaElements;
    m_txPorts = txPorts;
    m_rxPorts = rxPorts;
}

ThreeGppChannelMatrixUpdateTest::~ThreeGppChannelMatrixUpdateTest()
{
}

void
ThreeGppChannelMatrixUpdateTest::MoveRxAndComputerSnr(Ptr<ThreeGppChannelModel> channelModel,
                                                      Ptr<MobilityModel> txMob,
                                                      Ptr<MobilityModel> rxMob,
                                                      Ptr<PhasedArrayModel> txAntenna,
                                                      Ptr<PhasedArrayModel> rxAntenna,
                                                      bool update)
{
    // 3GPP channel update is activated only if the UE displacement is at least 1e-6, hence we
    // add this minor movement to allow triggering of the channel update per the configured channel
    // update period
    rxMob->SetPosition(Vector(rxMob->GetPosition().x + 0.01,
                              rxMob->GetPosition().y + 0.01,
                              rxMob->GetPosition().z));

    // retrieve the channel matrix
    Ptr<const ThreeGppChannelModel::ChannelMatrix> newChannelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    // For in-place updates, the ChannelMatrix pointer may remain the same.
    // Deep-compare the matrix values with a small tolerance.
    if (!m_initialized)
    {
        m_previousChannelMatrix = newChannelMatrix->m_channel; // deep copy
        m_currentChannel = newChannelMatrix;
        m_initialized = true;
        return;
    }

    // Use absolute tolerance on complex values (magnitude comparison)
    std::complex<double> tol(1e-12, 0.0);
    bool equal = m_previousChannelMatrix.IsAlmostEqual(newChannelMatrix->m_channel, tol);
    bool changed = !equal;

    NS_TEST_ASSERT_MSG_EQ(
        changed,
        update,
        Simulator::Now().GetMilliSeconds()
            << " The channel matrix is not updated respecting the updatePeriod configuration");

    // Update the previous snapshot if an update was expected and occurred
    if (changed)
    {
        m_previousChannelMatrix = newChannelMatrix->m_channel;
        m_currentChannel = newChannelMatrix;
    }
}

void
ThreeGppChannelMatrixUpdateTest::DoRun()
{
    m_initialized = false;
    m_previousChannelMatrix = ComplexMatrixArray();
    m_currentChannel = nullptr;

    // Build the scenario for the test
    uint32_t updatePeriodMs = 100; // update period in ms

    // create the channel condition model
    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<AlwaysLosChannelConditionModel>();

    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(60.0e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(updatePeriodMs)));

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
    rxMob->SetPosition(Vector(100.0, 0.0, 1.6));

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_txAntennaElements),
        "NumRows",
        UintegerValue(m_txAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_txPorts),
        "NumHorizontalPorts",
        UintegerValue(m_txPorts));

    Ptr<PhasedArrayModel> rxAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_rxAntennaElements),
        "NumRows",
        UintegerValue(m_rxAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_rxPorts),
        "NumHorizontalPorts",
        UintegerValue(m_rxPorts));

    // check if the channel matrix is correctly updated

    // compute the channel matrix for the first time
    uint32_t firstTimeMs =
        1; // time instant at which the channel matrix is generated for the first time
    Simulator::Schedule(MilliSeconds(firstTimeMs),
                        &ThreeGppChannelMatrixUpdateTest::MoveRxAndComputerSnr,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        true);

    // call GetChannel before the update period is exceeded, the channel matrix
    // should not be updated
    Simulator::Schedule(MilliSeconds(firstTimeMs + updatePeriodMs / 2),
                        &ThreeGppChannelMatrixUpdateTest::MoveRxAndComputerSnr,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        false);

    // call GetChannel when the update period is exceeded, the channel matrix
    // should be recomputed
    Simulator::Schedule(MilliSeconds(firstTimeMs + updatePeriodMs + 1),
                        &ThreeGppChannelMatrixUpdateTest::MoveRxAndComputerSnr,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        true);

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for channel consistency Procedure A (according to 3GPP 38.901 Section 7.6.3.)
 *
 * This test verifies that the consistent channel updates produce smoother changes in the channel
 * matrix than generating a completely new channel. The test checks both channel condition LOS and
 * NLOS. This is very important because, according to the Procedure A, the per-cluster variables
 * updates are performed differently for LOS and NLOS. For example, there are different formulas for
 * different channel conditions for cluster delay update (eq. 7.6-9) and cluster departure/arrival
 * angles (eq. 7.6-10b and 7.6-10c). The test allows configuring different speeds and frequencies.
 * Based on these parameters is calculated the channel coherence time and the channel update period
 * is set based on this value.
 *
 * The test verifies that the evolution of the general metric like the Frobenius channel norm, and
 * per-cluster variables such as cluster delay, cluster power, and cluster angles (AOA and ZOA) is
 * smoother with channel updates than with the new channel realizations. For the cluster metrics is
 * selected the third cluster as defined in Table 7.8.5 for the calibration of the channel
 * consistency.
 *
 * The test checks that the channel consistent updates according 3GPP 38.901 Procedure A result in a
 * channel that evolves more smoothly than generating a completely new channel. Variations are at
 * least 5 times lower than these of new channel realizations.
 *
 * To be able to get the results not only for the updated channel but also for the new channel
 * realizations, we create new nodes that are tracking the update positions of the original node for
 * which the channel updates are being generated. New nodes are forcing new channel realizations.
 */
class ThreeGppChannelConsistencyTest : public TestCase
{
  public:
    /**
     *Constructor
     */
    ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue losCondition,
                                   double speedKmh,
                                   double freqHz);

    /**
     * Destructor
     */
    ~ThreeGppChannelConsistencyTest() override;

    /**
     * ChannelConsistencyMetrics structure contains the metrics that are needed to test the channel
     * consistency.
     */
    struct ChannelConsistencyMetrics
    {
        //! the channel norm value
        double channelNorm;
        //! the third cluster power in dB
        double thirdClusterPower_dB;
        //! the third cluster delay
        double thirdClusterDelay;
        //! the third cluster AOA
        double thirdClusterAoa;
        //! the third cluster ZOA
        double thirdClusterZoa;

        /**
         * Operator + for easier calculations of the other metrics (e.g., mean values).
         * @param other the other object of ChannelConsistencyMetrics
         * @return the sum of the metrics
         */
        ChannelConsistencyMetrics operator+(const ChannelConsistencyMetrics& other) const
        {
            return ChannelConsistencyMetrics{channelNorm + other.channelNorm,
                                             thirdClusterPower_dB + other.thirdClusterPower_dB,
                                             thirdClusterDelay + other.thirdClusterDelay,
                                             thirdClusterAoa + other.thirdClusterAoa,
                                             thirdClusterZoa + other.thirdClusterZoa};
        }

        /**
         * Operator += for easier calculations of the other metrics (e.g., mean)
         * @param other the other object of the  channel consistency metrics
         * @return the sum of the metrics
         */
        ChannelConsistencyMetrics operator+=(const ChannelConsistencyMetrics& other)
        {
            this->channelNorm = this->channelNorm + other.channelNorm;
            this->thirdClusterPower_dB = this->thirdClusterPower_dB + other.thirdClusterPower_dB;
            this->thirdClusterDelay = this->thirdClusterDelay + other.thirdClusterDelay;
            this->thirdClusterAoa = this->thirdClusterAoa + other.thirdClusterAoa;
            this->thirdClusterZoa = this->thirdClusterZoa + other.thirdClusterZoa;
            return *this;
        }

        /**
         * Operator / used for easier calculations of the statistics, and test conditions.
         * @param iterations The value with which will be divided each metric.
         * @return the new object with the metrics that are divided by the given value.
         */
        ChannelConsistencyMetrics operator/(double iterations) const
        {
            ChannelConsistencyMetrics result;
            result.channelNorm = this->channelNorm / iterations;
            result.thirdClusterPower_dB = this->thirdClusterPower_dB / iterations;
            result.thirdClusterDelay = this->thirdClusterDelay / iterations;
            result.thirdClusterAoa = this->thirdClusterAoa / iterations;
            result.thirdClusterZoa = this->thirdClusterZoa / iterations;
            return result;
        }

        /**
         * Operator /= used for easier calculations of the statistics, and test conditions.
         * @param iterations The value with which will be divided each metric.
         * @return the new object with the metrics that are divided by the given value.s
         */
        ChannelConsistencyMetrics operator/=(double iterations)
        {
            *this = *this / iterations;
            return *this;
        }

        /**
         *Used for easier calculations of the statistics, and test conditions.
         *@return the new object with the absolute values of all the metrics
         */
        ChannelConsistencyMetrics abs() const
        {
            return ChannelConsistencyMetrics{std::abs(channelNorm),
                                             std::abs(thirdClusterPower_dB),
                                             std::abs(thirdClusterDelay),
                                             std::abs(thirdClusterAoa),
                                             std::abs(thirdClusterZoa)};
        }

        /**
         * Used for checking the channel consistency test condition.
         * @param other the values of the object containing the set of consistency metric
         * @return true if the metrics of this object have lower values than these of the other
         * object
         */
        bool operator<(const ChannelConsistencyMetrics& other) const
        {
            return (this->channelNorm < other.channelNorm) &&
                   (this->thirdClusterPower_dB < other.thirdClusterPower_dB) &&
                   (this->thirdClusterDelay < other.thirdClusterDelay) &&
                   (this->thirdClusterAoa < other.thirdClusterAoa) &&
                   (this->thirdClusterZoa < other.thirdClusterZoa);
        }
    };

    /**
     * Used for the calculation of the delta of all the metrics between 2 channel consistency metric
     * objects. Returns a new object containing these delta values for each of the metrics.
     * @param metrics1 The first channel consistency metrics object.
     * @param metrics2 The second channel consistency metrics object.
     * @return The channel consistency object containing the deltas of each of the metrics between
     * the first and the second object.
     */
    ChannelConsistencyMetrics ComputeDeltas(ChannelConsistencyMetrics metrics1,
                                            ChannelConsistencyMetrics metrics2)
    {
        ChannelConsistencyMetrics deltas;
        deltas.channelNorm = metrics1.channelNorm - metrics2.channelNorm;
        deltas.thirdClusterPower_dB = metrics1.thirdClusterPower_dB - metrics2.thirdClusterPower_dB;
        deltas.thirdClusterDelay = metrics1.thirdClusterDelay - metrics2.thirdClusterDelay;
        deltas.thirdClusterAoa = metrics1.thirdClusterAoa - metrics2.thirdClusterAoa;
        deltas.thirdClusterZoa = metrics1.thirdClusterZoa - metrics2.thirdClusterZoa;
        return deltas;
    }

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * Compute the channel consistency metrics to evaluate the varying rate of general channel
     * metrics like:
     *    - Frobenius norm of the channel matrix and stores it in m_normVector, and per-cluster
     * metrics like:
     *    - Cluster power (of the third cluster as per Table 7.8.5 from 38.901 for the calibration
     * of the channel consistency)
     *    - Cluster delay (of the third cluster as per Table 7.8.5 from 38.901 for the calibration
     * of the channel consistency)
     *    - Cluster AOA and ZOA (of the third cluster as per Table 7.8.5 from 38.901 for the
     * calibration of the channel consistency)
     *
     * @param channelModel the ThreeGppChannelModel object used to generate the channel matrix
     * @param txMob the mobility model of the first node
     * @param rxMob the mobility model of the second node
     * @param txAntenna the antenna object associated to the first node
     * @param rxAntenna the antenna object associated to the second node
     * @param metricsVectorToBeUsed the metrics vector to be used as the output of the function
     * @param distancesVectorToBeUsed the metrics distances vector to be used as the output of the
     * function
     */
    void DoComputeConsistencyMetrics(
        Ptr<ThreeGppChannelModel> channelModel,
        Ptr<MobilityModel> txMob,
        Ptr<MobilityModel> rxMob,
        Ptr<PhasedArrayModel> txAntenna,
        Ptr<PhasedArrayModel> rxAntenna,
        std::vector<ChannelConsistencyMetrics>* metricsVectorToBeUsed,
        std::vector<ChannelConsistencyMetrics>* distancesVectorToBeUsed);

    //! consistency metrics for the channel updates
    std::vector<ChannelConsistencyMetrics> m_consistencyMetricsChannelUpdates;
    //! consistency metrics for the new channel realizations
    std::vector<ChannelConsistencyMetrics> m_consistencyMetricsNewChannelRealizations;
    //! consistency metric deltas for the channel updates
    std::vector<ChannelConsistencyMetrics> m_consistencyMetricsDeltasChannelUpdates;
    //! consistency metric deltas for the new channel realizations
    std::vector<ChannelConsistencyMetrics> m_consistencyMetricsDeltasNewChannelRealizations;

    uint32_t m_txAntennaElements{4}; //!< number of rows and columns of tx antenna array
    uint32_t m_rxAntennaElements{4}; //!< number of rows and columns of rx antenna array
    //! The type of channel condition to be set; can be LOS or NLOS
    ChannelCondition::LosConditionValue m_losCondition{ChannelCondition::LOS};
    //! The speed of the user to be used in the test case
    double m_speedKmh{30.0};
    //! The carrier frequency to be used in the test case
    double m_freqHz{4.0e9};
};

/**
 * ThreeGppChannelConsistency constructor
 * @param losCondition the LOS condition to be used in the test setup
 * @param speedKmh the speed of the user to be used in the test setup
 * @param freqHz the central carrier frequency to be used in the test setup
 */
ThreeGppChannelConsistencyTest::ThreeGppChannelConsistencyTest(
    ChannelCondition::LosConditionValue losCondition,
    double speedKmh,
    double freqHz)
    : TestCase(std::string("Check the channel consistency feature for losCondition ") +
               ((losCondition == ChannelCondition::LOS) ? "LOS" : "NLOS") +
               ", speed=" + std::to_string(speedKmh) +
               " kmph, and freq=" + std::to_string(freqHz / 1e9) + " GHz.")
{
    m_losCondition = losCondition;
    m_speedKmh = speedKmh;
    m_freqHz = freqHz;
}

ThreeGppChannelConsistencyTest::~ThreeGppChannelConsistencyTest()
{
}

void
ThreeGppChannelConsistencyTest::DoComputeConsistencyMetrics(
    Ptr<ThreeGppChannelModel> channelModel,
    Ptr<MobilityModel> txMob,
    Ptr<MobilityModel> rxMob,
    Ptr<PhasedArrayModel> txAntenna,
    Ptr<PhasedArrayModel> rxAntenna,
    std::vector<ChannelConsistencyMetrics>* metricsVectorToBeUsed,
    std::vector<ChannelConsistencyMetrics>* distancesVectorToBeUsed)
{
    uint64_t txAntennaElements = txAntenna->GetNumElems();
    uint64_t rxAntennaElements = rxAntenna->GetNumElems();

    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    double channelNorm = 0;
    uint16_t numTotalClusters = channelMatrix->m_channel.GetNumPages();
    for (uint16_t cIndex = 0; cIndex < numTotalClusters; cIndex++)
    {
        double clusterNorm = 0;
        for (uint64_t sIndex = 0; sIndex < txAntennaElements; sIndex++)
        {
            for (uint64_t uIndex = 0; uIndex < rxAntennaElements; uIndex++)
            {
                clusterNorm +=
                    std::pow(std::abs(channelMatrix->m_channel(uIndex, sIndex, cIndex)), 2);
            }
        }
        channelNorm += clusterNorm;
    }

    Ptr<const MatrixBasedChannelModel::ChannelParams> baseParams =
        channelModel->GetParams(txMob, rxMob);
    Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> channelParams =
        DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(baseParams);

    double thirdClusterPower_dB = std::numeric_limits<double>::quiet_NaN();
    // delay of the third cluster
    double thirdClusterDelay = std::numeric_limits<double>::quiet_NaN();
    // AOA of the third cluster
    double thirdClusterAoa = std::numeric_limits<double>::quiet_NaN();
    // ZOA of the third cluster
    double thirdClusterZoa = std::numeric_limits<double>::quiet_NaN();

    if (channelParams->m_clusterPower.size() > 2)
    {
        uint8_t thirdClusterIndex = 2; // the index of the third cluster
        thirdClusterPower_dB = 10 * log10(channelParams->m_clusterPower.at(thirdClusterIndex));
        // delay of the third cluster
        thirdClusterDelay = channelParams->m_delay.at(thirdClusterIndex);
        // AOA of the third cluster
        thirdClusterAoa = channelParams->m_angle.at(0).at(thirdClusterIndex);
        // ZOA of the third cluster
        thirdClusterZoa = channelParams->m_angle.at(1).at(thirdClusterIndex);
    }

    metricsVectorToBeUsed->push_back(
        {channelNorm, thirdClusterPower_dB, thirdClusterDelay, thirdClusterAoa, thirdClusterZoa});

    if (metricsVectorToBeUsed->size() > 1)
    {
        ChannelConsistencyMetrics deltas =
            ComputeDeltas(metricsVectorToBeUsed->at(metricsVectorToBeUsed->size() - 2),
                          metricsVectorToBeUsed->at(metricsVectorToBeUsed->size() - 1));
        // we calculate the absolute value of the difference between the last two norms
        distancesVectorToBeUsed->push_back(deltas);
    }
}

void
ThreeGppChannelConsistencyTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    double speedMps = m_speedKmh * 1000 / 3600;
    // calculate doppler spread
    double fDoppler = (speedMps * m_freqHz) / 3e8;
    // calculate channel coherence time
    Time cTime = Seconds(1 / fDoppler);
    // set update period
    const Time& updatePeriod = cTime;

    uint16_t iterations = 100;
    m_consistencyMetricsChannelUpdates.reserve(iterations);
    m_consistencyMetricsNewChannelRealizations.reserve(iterations);
    m_consistencyMetricsDeltasChannelUpdates.reserve(iterations - 1);
    m_consistencyMetricsDeltasNewChannelRealizations.reserve(iterations - 1);

    // create the channel condition model
    Ptr<ChannelConditionModel> channelConditionModel;

    if (m_losCondition == ChannelCondition::LOS)
    {
        channelConditionModel = CreateObject<AlwaysLosChannelConditionModel>();
    }
    else
    {
        channelConditionModel = CreateObject<NeverLosChannelConditionModel>();
    }

    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(m_freqHz));
    channelModel->SetAttribute("Scenario", StringValue("RMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->SetAttribute("UpdatePeriod", TimeValue(updatePeriod));
    channelModel->AssignStreams(1);

    // create the tx and rx nodes
    NodeContainer nodeTx;
    NodeContainer nodeRx;
    NodeContainer nodesRxOther;
    // we compare the channel update between the TX1 and RX1, and the independent channel
    // generations between the same TX and 100 different RX that are at the time instant of the
    // channel generation at the same position as the RX1
    nodeTx.Create(1);
    nodeRx.Create(1);
    nodesRxOther.Create(100);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<ConstantVelocityMobilityModel> rxMob = CreateObject<ConstantVelocityMobilityModel>();
    rxMob->SetPosition(Vector(30.0, 0.0, 1.0));
    rxMob->SetVelocity(Vector(speedMps, 0, 0));

    // associate the nodes and the mobility models
    nodeTx.Get(0)->AggregateObject(txMob);
    nodeRx.Get(0)->AggregateObject(rxMob);

    std::vector<Ptr<ConstantVelocityMobilityModel>> rxMobCopies{100};
    rxMobCopies.reserve(100);

    for (uint32_t i = 0; i < 100; i++)
    {
        Ptr<ConstantVelocityMobilityModel> rxMobCopy =
            CreateObject<ConstantVelocityMobilityModel>();
        rxMobCopy->SetPosition(Vector(30.0, 0.0, 1.0));
        rxMobCopy->SetVelocity(Vector(speedMps, 0, 0));
        nodesRxOther.Get(i)->AggregateObject(rxMobCopy);
        rxMobCopies[i] = rxMobCopy;
    }

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_txAntennaElements),
        "NumRows",
        UintegerValue(m_txAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "BearingAngle",
        DoubleValue(0));

    Ptr<PhasedArrayModel> rxAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_rxAntennaElements),
        "NumRows",
        UintegerValue(m_rxAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "BearingAngle",
        DoubleValue(M_PI));

    // test if the channel matrix is correctly updated
    for (uint16_t i = 0; i < iterations; i++)
    {
        Simulator::Schedule(updatePeriod * i + NanoSeconds(1),
                            &ThreeGppChannelConsistencyTest::DoComputeConsistencyMetrics,
                            this,
                            channelModel,
                            txMob,
                            rxMob,
                            txAntenna,
                            rxAntenna,
                            &m_consistencyMetricsChannelUpdates,
                            &m_consistencyMetricsDeltasChannelUpdates);

        Simulator::Schedule(updatePeriod * i + NanoSeconds(1),
                            &ThreeGppChannelConsistencyTest::DoComputeConsistencyMetrics,
                            this,
                            channelModel,
                            txMob,
                            rxMobCopies[i],
                            txAntenna,
                            rxAntenna,
                            &m_consistencyMetricsNewChannelRealizations,
                            &m_consistencyMetricsDeltasNewChannelRealizations);
    }

    Simulator::Run();

    // compute the sample mean of the channel updates
    ChannelConsistencyMetrics metricMeanChannelUpdates =
        m_consistencyMetricsDeltasChannelUpdates.at(0).abs();
    ChannelConsistencyMetrics metricMeanNewChannelRealizations =
        m_consistencyMetricsDeltasNewChannelRealizations.at(0).abs();

    for (auto i : m_consistencyMetricsDeltasChannelUpdates)
    {
        metricMeanChannelUpdates += i.abs();
    }
    metricMeanChannelUpdates /= m_consistencyMetricsDeltasChannelUpdates.size();

    for (auto i : m_consistencyMetricsDeltasNewChannelRealizations)
    {
        metricMeanNewChannelRealizations += i.abs();
    }
    metricMeanNewChannelRealizations /= m_consistencyMetricsDeltasNewChannelRealizations.size();

    NS_TEST_ASSERT_MSG_EQ(metricMeanChannelUpdates < metricMeanNewChannelRealizations / 5,
                          true,
                          "Check that the average distances between the consistency metrics of "
                          "the consecutive channel updates "
                          " are lower than of the consecutive new channel generations.");
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the ThreeGppChannelModel class.
 * It checks if the channel realizations are correctly
 * updated after a change in the number of antenna elements.
 */
class ThreeGppAntennaSetupChangedTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppAntennaSetupChangedTest();

    /**
     * Destructor
     */
    ~ThreeGppAntennaSetupChangedTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * This method is used to schedule the channel matrix computation at different
     * time instants and to check if it correctly updated
     * @param channelModel the ThreeGppChannelModel object used to generate the channel matrix
     * @param txMob the mobility model of the first node
     * @param rxMob the mobility model of the second node
     * @param txAntenna the antenna object associated to the first node
     * @param rxAntenna the antenna object associated to the second node
     * @param update whether if the channel matrix should be updated or not
     */
    void DoGetChannel(Ptr<ThreeGppChannelModel> channelModel,
                      Ptr<MobilityModel> txMob,
                      Ptr<MobilityModel> rxMob,
                      Ptr<PhasedArrayModel> txAntenna,
                      Ptr<PhasedArrayModel> rxAntenna,
                      bool update);

    Ptr<const ThreeGppChannelModel::ChannelMatrix>
        m_currentChannel;            //!< used by DoGetChannel to store the current channel matrix
    uint32_t m_txAntennaElements{4}; //!< number of rows and columns of tx antenna array
    uint32_t m_rxAntennaElements{4}; //!< number of rows and columns of rx antenna array
    uint32_t m_txPorts{1}; //!< number of horizontal and vertical ports of tx antenna array
    uint32_t m_rxPorts{1}; //!< number of horizontal and vertical ports of rx antenna array
};

ThreeGppAntennaSetupChangedTest::ThreeGppAntennaSetupChangedTest()
    : TestCase("Check if the channel realizations are correctly updated after antenna port changes "
               "during the simulation")
{
}

ThreeGppAntennaSetupChangedTest::~ThreeGppAntennaSetupChangedTest()
{
}

void
ThreeGppAntennaSetupChangedTest::DoGetChannel(Ptr<ThreeGppChannelModel> channelModel,
                                              Ptr<MobilityModel> txMob,
                                              Ptr<MobilityModel> rxMob,
                                              Ptr<PhasedArrayModel> txAntenna,
                                              Ptr<PhasedArrayModel> rxAntenna,
                                              bool update)
{
    // retrieve the channel matrix
    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    if (m_currentChannel)
    {
        // compare the old and the new channel matrices
        NS_TEST_ASSERT_MSG_EQ((m_currentChannel->m_channel != channelMatrix->m_channel),
                              update,
                              Simulator::Now().GetMilliSeconds()
                                  << " The channel matrix is not correctly updated");
    }
    m_currentChannel = channelMatrix;
}

void
ThreeGppAntennaSetupChangedTest::DoRun()
{
    // Build the scenario for the test
    uint32_t updatePeriodMs = 100; // update period in ms

    // create the channel condition model
    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<AlwaysLosChannelConditionModel>();

    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(60.0e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(updatePeriodMs)));

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
    rxMob->SetPosition(Vector(100.0, 0.0, 1.6));

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_txAntennaElements),
        "NumRows",
        UintegerValue(m_txAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_txPorts),
        "NumHorizontalPorts",
        UintegerValue(m_txPorts));

    Ptr<PhasedArrayModel> rxAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_rxAntennaElements),
        "NumRows",
        UintegerValue(m_rxAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_rxPorts),
        "NumHorizontalPorts",
        UintegerValue(m_rxPorts));

    // check if the channel matrix is correctly updated

    // compute the channel matrix for the first time
    Simulator::Schedule(MilliSeconds(1),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        true);

    // call GetChannel before the update period is exceeded, the channel matrix
    // should not be updated
    Simulator::Schedule(MilliSeconds(2),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        false);

    // after changing the number of antenna ports, the channel matrix
    // should be recomputed
    Simulator::Schedule(MilliSeconds(3),
                        [&txAntenna]() { txAntenna->SetNumRows(txAntenna->GetNumRows() + 1); });
    Simulator::Schedule(MilliSeconds(4),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        true);

    // after recomputing it once, the channel matrix should be cached
    Simulator::Schedule(MilliSeconds(5),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        false);

    // after recomputing it once, the channel matrix should be cached
    Simulator::Schedule(MilliSeconds(6),
                        [&rxAntenna]() { rxAntenna->SetNumRows(rxAntenna->GetNumRows() + 1); });
    Simulator::Schedule(MilliSeconds(7),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        true);

    // after recomputing it once, the channel matrix should be cached
    Simulator::Schedule(MilliSeconds(8),
                        &ThreeGppAntennaSetupChangedTest::DoGetChannel,
                        this,
                        channelModel,
                        txMob,
                        rxMob,
                        txAntenna,
                        rxAntenna,
                        false);

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 * @brief A structure that holds the parameters for the function
 * CheckLongTermUpdate. In this way the problem with the limited
 * number of parameters of method Schedule is avoided.
 */
struct CheckLongTermUpdateParams
{
    Ptr<ThreeGppSpectrumPropagationLossModel>
        lossModel; //!< the ThreeGppSpectrumPropagationLossModel object used to compute the rx PSD
    Ptr<SpectrumSignalParameters> txParams; //!< the params of the tx signal
    Ptr<MobilityModel> txMob;               //!< the mobility model of the tx device
    Ptr<MobilityModel> rxMob;               //!< the mobility model of the rx device
    Ptr<SpectrumValue> rxPsdOld;            //!< the previously received PSD
    Ptr<const ComplexMatrixArray>
        rxSpectrumChannelMatrix;     //!< the spectrum channel matrix of the received signal
    Ptr<PhasedArrayModel> txAntenna; //!< the antenna array of the tx device
    Ptr<PhasedArrayModel> rxAntenna; //!< the antenna array of the rx device
};

/**
 * @ingroup spectrum-tests
 *
 * Test case for the large bandwidth and large antenna array modeling of
 * TR 38.901 Sec. 7.6.2.2. The same link is generated with and without the
 * modeling from identical RNG streams, so the cluster-level steps (delays,
 * powers, mean angles) coincide, and the expanded per-ray taps are checked
 * against them:
 * 1) the number of rays per cluster follows Equation (7.6-8), including the
 *    lower bound of 20 and the MaxRaysPerCluster cap;
 * 2) every cluster is expanded into one single-ray tap per ray, with no
 *    sub-cluster mapping;
 * 3) the ray delays are within [0, 2 cDS] of the cluster delay and the
 *    earliest ray sits at the cluster delay;
 * 4) the ray angle offsets are within +-2 intra-cluster spreads of the
 *    cluster mean angles, Equation (7.6-5);
 * 5) the ray powers follow Equation (7.6-6) and sum to the cluster power.
 */
class ThreeGppLargeBandwidthModelingTest : public TestCase
{
  public:
    /// Configuration of one test case.
    struct Config
    {
        std::string scenario{"RMa"};    //!< 3GPP scenario
        uint32_t columns{1};            //!< columns of the multi-element array
        uint32_t rows{1};               //!< rows of the multi-element array
        double downtiltDeg{0.0};        //!< downtilt of the multi-element array in degrees
        uint32_t expectedRaysBw{20};    //!< ray count of the bandwidth term of (7.6-8) to yield
        uint8_t maxRaysPerCluster{255}; //!< the MaxRaysPerCluster attribute
        /**
         * Place the multi-element array at the rx end (the higher node id) instead
         * of the tx end; the ray count must not change, since (7.6-8) uses the
         * maximum aperture over both ends.
         */
        bool largeArrayAtRx{false};
    };

    /**
     * Constructor
     * @param config the test case configuration
     */
    ThreeGppLargeBandwidthModelingTest(const Config& config);

  private:
    void DoRun() override;

    /**
     * Difference between two angles in degrees, wrapped to [-180, 180).
     * @param a the first angle
     * @param b the second angle
     * @return a - b wrapped
     */
    static double AngleDiff(double a, double b);

    Config m_config; //!< test case configuration
};

ThreeGppLargeBandwidthModelingTest::ThreeGppLargeBandwidthModelingTest(const Config& config)
    : TestCase("Check the large bandwidth modeling of TR 38.901 Sec. 7.6.2.2, " + config.scenario +
               ", array " + std::to_string(config.columns) + "x" + std::to_string(config.rows) +
               ", downtilt " + std::to_string(static_cast<int>(config.downtiltDeg)) +
               " deg, expectedRaysBw=" + std::to_string(config.expectedRaysBw) +
               ", maxRaysPerCluster=" + std::to_string(config.maxRaysPerCluster) +
               (config.largeArrayAtRx ? ", array at rx" : "")),
      m_config(config)
{
}

double
ThreeGppLargeBandwidthModelingTest::AngleDiff(double a, double b)
{
    return std::fmod(a - b + 540.0, 360.0) - 180.0;
}

void
ThreeGppLargeBandwidthModelingTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // NLOS keeps the cluster delays unscaled and the LOS ray out of the first tap.
    NodeContainer nodes;
    nodes.Create(2);
    Ptr<MobilityModel> aMob = CreateObject<ConstantPositionMobilityModel>();
    aMob->SetPosition(Vector(0.0, 0.0, m_config.scenario == "RMa" ? 35.0 : 25.0));
    nodes.Get(0)->AggregateObject(aMob);
    Ptr<MobilityModel> bMob = CreateObject<ConstantPositionMobilityModel>();
    bMob->SetPosition(Vector(80.0, 30.0, 1.5));
    nodes.Get(1)->AggregateObject(bMob);

    auto makeAntenna = [this](bool multiElement) {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(multiElement ? m_config.columns : 1),
            "NumRows",
            UintegerValue(multiElement ? m_config.rows : 1),
            "DowntiltAngle",
            DoubleValue(multiElement ? DegreesToRadians(m_config.downtiltDeg) : 0.0),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };
    // PhasedArrayModel tracks per-pair channel state, so each channel model
    // gets its own antenna pair of the same geometry.
    Ptr<PhasedArrayModel> aAntennaPlain = makeAntenna(!m_config.largeArrayAtRx);
    Ptr<PhasedArrayModel> bAntennaPlain = makeAntenna(m_config.largeArrayAtRx);
    Ptr<PhasedArrayModel> aAntenna = makeAntenna(!m_config.largeArrayAtRx);
    Ptr<PhasedArrayModel> bAntenna = makeAntenna(m_config.largeArrayAtRx);

    Ptr<ChannelConditionModel> condModel = CreateObject<NeverLosChannelConditionModel>();
    auto makeModel = [&](bool largeBandwidth, double bandwidth) {
        Ptr<ThreeGppChannelModel> model = CreateObject<ThreeGppChannelModel>();
        model->SetAttribute("Frequency", DoubleValue(3.5e9));
        model->SetAttribute("Scenario", StringValue(m_config.scenario));
        model->SetAttribute("ChannelConditionModel", PointerValue(condModel));
        model->SetAttribute("LargeBandwidthArrayModeling", BooleanValue(largeBandwidth));
        model->SetAttribute("ChannelBandwidth", DoubleValue(bandwidth));
        model->SetAttribute("MaxRaysPerCluster", UintegerValue(m_config.maxRaysPerCluster));
        model->AssignStreams(100);
        return model;
    };

    // The cluster-level steps 5-7 draw from the same streams before the two
    // models diverge, so the plain model provides the cluster delays, powers
    // and mean angles the expanded taps must be checked against.
    Ptr<ThreeGppChannelModel> plainModel = makeModel(false, 0.0);
    plainModel->GetChannel(aMob, bMob, aAntennaPlain, bAntennaPlain);
    const auto plain = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
        plainModel->GetParams(aMob, bMob));
    NS_TEST_ASSERT_MSG_NE(plain, nullptr, "Channel params not found for the plain link");
    const auto table =
        plainModel->GetThreeGppTable(aMob, bMob, condModel->GetChannelCondition(aMob, bMob));
    const double cDS = table->m_cDS;
    const double cASA = table->m_cASA;
    const double cASD = table->m_cASD;
    const double cZSA = table->m_cZSA;
    const double cZSD = 0.375 * std::pow(10.0, table->m_uLgZSD); // (7.6-7)
    const uint16_t nClusters = plain->m_reducedClusterNumber;

    // Bandwidth chosen so the delay-resolution term of (7.6-8), ceil(2 cDS B),
    // equals expectedRaysBw (2 cDS B is set just below the integer to avoid
    // rounding to the next one).
    const double bandwidth = (m_config.expectedRaysBw - 0.2) / (2.0 * cDS);
    const double mT = std::ceil(2.0 * cDS * bandwidth);
    NS_TEST_ASSERT_MSG_EQ(mT, m_config.expectedRaysBw, "Bandwidth term of (7.6-8)");
    // Angle-resolution terms of (7.6-8) for half-wavelength spaced elements: the
    // apertures are the panel extents, (columns - 1) / 2 and (rows - 1) / 2
    // wavelengths, whatever the downtilt of the panel.
    const double dHOverLambda = 0.5 * (m_config.columns - 1);
    const double dVOverLambda = 0.5 * (m_config.rows - 1);
    const double mAod = std::max(std::ceil(2.0 * cASD * M_PI * dHOverLambda / 180.0), 1.0);
    const double mZod = std::max(std::ceil(2.0 * cZSD * M_PI * dVOverLambda / 180.0), 1.0);
    const uint32_t expectedRays =
        std::min<uint32_t>(std::max<uint32_t>(mT * mAod * mZod, 20), m_config.maxRaysPerCluster);

    Ptr<ThreeGppChannelModel> lbModel = makeModel(true, bandwidth);
    const auto channelMatrix = lbModel->GetChannel(aMob, bMob, aAntenna, bAntenna);
    const auto lb = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
        lbModel->GetParams(aMob, bMob));
    NS_TEST_ASSERT_MSG_NE(lb, nullptr, "Channel params not found for the large bandwidth link");

    // 1) and 2): one single-ray tap per (cluster, ray), no sub-clusters.
    const uint32_t numTaps = expectedRays * nClusters;
    NS_TEST_ASSERT_MSG_EQ(+lb->m_numRaysPerCluster, 1, "Each tap should hold a single ray");
    NS_TEST_ASSERT_MSG_EQ(+lb->m_reducedClusterNumber, numTaps, "Number of taps, (7.6-8)");
    NS_TEST_ASSERT_MSG_EQ(lb->m_delay.size(), numTaps, "Number of tap delays");
    NS_TEST_ASSERT_MSG_EQ(lb->m_clusterPower.size(), numTaps, "Number of tap powers");
    NS_TEST_ASSERT_MSG_EQ(lb->m_rayAoaRadian.size(), numTaps, "Number of tap ray angles");
    NS_TEST_ASSERT_MSG_EQ(channelMatrix->m_channel.GetNumPages(),
                          numTaps,
                          "The channel matrix should have one page per tap, no sub-clusters");
    if (lb->m_delay.size() != numTaps || lb->m_clusterPower.size() != numTaps ||
        lb->m_rayAoaRadian.size() != numTaps || lb->m_angle[0].size() != numTaps)
    {
        // The per-tap checks below index the taps by the expected count.
        return;
    }

    for (uint16_t n = 0; n < nClusters; n++)
    {
        const double clusterDelay = plain->m_delay[n];
        const double clusterPower = plain->m_clusterPower[n];
        double minRayDelay = std::numeric_limits<double>::max();
        double maxRayDelay = 0.0;
        double powerSum = 0.0;
        // Ray powers of (7.6-6) relative to the first ray of the cluster.
        double refPower = 0.0;
        double refLaw = 0.0;
        for (uint32_t m = 0; m < expectedRays; m++)
        {
            const uint32_t tap = n * expectedRays + m;
            const double rayDelay = lb->m_delay[tap] - clusterDelay;
            minRayDelay = std::min(minRayDelay, rayDelay);
            maxRayDelay = std::max(maxRayDelay, rayDelay);
            powerSum += lb->m_clusterPower[tap];

            // 4): offsets of (7.6-5) recovered from the tap angles, in units of
            // the intra-cluster spreads, must lie in [-2, 2].
            const double alphaAoa = AngleDiff(lb->m_angle[ThreeGppChannelModel::AOA_INDEX][tap],
                                              plain->m_angle[ThreeGppChannelModel::AOA_INDEX][n]) /
                                    cASA;
            const double alphaAod = AngleDiff(lb->m_angle[ThreeGppChannelModel::AOD_INDEX][tap],
                                              plain->m_angle[ThreeGppChannelModel::AOD_INDEX][n]) /
                                    cASD;
            const double alphaZoa = AngleDiff(lb->m_angle[ThreeGppChannelModel::ZOA_INDEX][tap],
                                              plain->m_angle[ThreeGppChannelModel::ZOA_INDEX][n]) /
                                    cZSA;
            const double alphaZod = AngleDiff(lb->m_angle[ThreeGppChannelModel::ZOD_INDEX][tap],
                                              plain->m_angle[ThreeGppChannelModel::ZOD_INDEX][n]) /
                                    cZSD;
            for (double alpha : {alphaAoa, alphaAod, alphaZoa, alphaZod})
            {
                NS_TEST_ASSERT_MSG_LT_OR_EQ(std::abs(alpha),
                                            2.0 + 1e-9,
                                            "Ray angle offset of (7.6-5) out of range, cluster "
                                                << +n << " ray " << m);
            }
            NS_TEST_ASSERT_MSG_EQ_TOL(
                lb->m_rayAoaRadian[tap][0],
                DegreesToRadians(lb->m_angle[ThreeGppChannelModel::AOA_INDEX][tap]),
                1e-9,
                "Tap ray AOA should match the tap angle");

            // 5): Equation (7.6-6).
            const double law = std::exp(-rayDelay / cDS) *
                               std::exp(-M_SQRT2 * std::abs(alphaAoa) / cASA) *
                               std::exp(-M_SQRT2 * std::abs(alphaAod) / cASD) *
                               std::exp(-M_SQRT2 * std::abs(alphaZoa) / cZSA) *
                               std::exp(-M_SQRT2 * std::abs(alphaZod) / cZSD);
            if (m == 0)
            {
                refPower = lb->m_clusterPower[tap];
                refLaw = law;
                continue;
            }
            NS_TEST_ASSERT_MSG_EQ_TOL(lb->m_clusterPower[tap] / refPower,
                                      law / refLaw,
                                      1e-6 * law / refLaw,
                                      "Ray power ratio of (7.6-6), cluster " << +n << " ray " << m);
        }
        // 3): ray delays relative to the cluster delay.
        NS_TEST_ASSERT_MSG_EQ_TOL(minRayDelay,
                                  0.0,
                                  1e-15,
                                  "The earliest ray of cluster "
                                      << +n << " should sit at the cluster delay");
        NS_TEST_ASSERT_MSG_LT_OR_EQ(maxRayDelay,
                                    2.0 * cDS,
                                    "Ray delays of cluster " << +n << " exceed 2 cDS");
        NS_TEST_ASSERT_MSG_GT(maxRayDelay, 0.0, "Rays of cluster " << +n << " are not spread");
        // 5): the ray powers sum to the cluster power.
        NS_TEST_ASSERT_MSG_EQ_TOL(powerSum,
                                  clusterPower,
                                  1e-9 * clusterPower,
                                  "Ray powers of cluster " << +n << " should sum to its power");
    }
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the cross-polarization power ratios of TR 38.901 Step 9: the
 * ratios of the generated rays, in dB, must follow the normal distribution
 * with the mean and standard deviation of Table 7.5-6, which are given in dB.
 */
class ThreeGppXprDistributionTest : public TestCase
{
  public:
    ThreeGppXprDistributionTest();

  private:
    void DoRun() override;
};

ThreeGppXprDistributionTest::ThreeGppXprDistributionTest()
    : TestCase("Check the dB distribution of the 3GPP cross-polarization power ratios")
{
}

void
ThreeGppXprDistributionTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<ChannelConditionModel> condModel = CreateObject<NeverLosChannelConditionModel>();
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));

    NodeContainer nodes;
    nodes.Create(2);
    Ptr<MobilityModel> aMob = CreateObject<ConstantPositionMobilityModel>();
    aMob->SetPosition(Vector(0.0, 0.0, 25.0));
    nodes.Get(0)->AggregateObject(aMob);
    Ptr<MobilityModel> bMob = CreateObject<ConstantPositionMobilityModel>();
    bMob->SetPosition(Vector(70.0, 20.0, 1.5));
    nodes.Get(1)->AggregateObject(bMob);

    auto makeAntenna = []() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(1),
            "NumRows",
            UintegerValue(1),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };
    Ptr<PhasedArrayModel> aAntenna = makeAntenna();
    Ptr<PhasedArrayModel> bAntenna = makeAntenna();

    channelModel->GetChannel(aMob, bMob, aAntenna, bAntenna);
    const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
        channelModel->GetParams(aMob, bMob));
    NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
    const auto table =
        channelModel->GetThreeGppTable(aMob, bMob, condModel->GetChannelCondition(aMob, bMob));

    // Sample moments of the ratios in dB over all rays of all clusters.
    double sum = 0.0;
    double sum2 = 0.0;
    uint32_t count = 0;
    for (const auto& clusterXpr : params->m_crossPolarizationPowerRatios)
    {
        for (double xpr : clusterXpr)
        {
            const double xprDb = 10.0 * std::log10(xpr);
            sum += xprDb;
            sum2 += xprDb * xprDb;
            count++;
        }
    }
    NS_TEST_ASSERT_MSG_GT_OR_EQ(count, 200, "Too few rays to estimate the XPR distribution");
    const double mean = sum / count;
    const double std = std::sqrt(sum2 / count - mean * mean);
    // The standard errors of the mean and standard deviation estimates are
    // sigma / sqrt(n) and sigma / sqrt(2 n); the tolerances are about four
    // standard errors for the smallest Table 7.5-6 sigma.
    NS_TEST_ASSERT_MSG_EQ_TOL(mean,
                              table->m_uXpr,
                              4.0 * table->m_sigXpr / std::sqrt(count),
                              "XPR mean in dB should match the Table 7.5-6 mean");
    NS_TEST_ASSERT_MSG_EQ_TOL(std,
                              table->m_sigXpr,
                              4.0 * table->m_sigXpr / std::sqrt(2.0 * count),
                              "XPR standard deviation in dB should match Table 7.5-6");
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the ThreeGppSpectrumPropagationLossModelTest class.
 * 1) checks if the long term components for the direct and the reverse link
 *    are the same
 * 2) checks if the long term component is updated when changing the beamforming
 *    vectors
 * 3) checks if the long term is updated when changing the channel matrix
 */
class ThreeGppSpectrumPropagationLossModelTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param txAntennaElements the number of rows and columns of the antenna array of the
     * transmitter
     * @param rxAntennaElements the number of rows and columns of the antenna array of
     * the receiver
     * @param txPorts the number of vertical and horizontal ports of the antenna array
     * of the transmitter
     * @param rxPorts the number of vertical and horizontal ports of the antenna
     * array of the receiver
     */
    ThreeGppSpectrumPropagationLossModelTest(uint32_t txAntennaElements = 4,
                                             uint32_t rxAntennaElements = 4,
                                             uint32_t txPorts = 1,
                                             uint32_t rxPorts = 1);
    /**
     * Destructor
     */
    ~ThreeGppSpectrumPropagationLossModelTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * Perform beamforming from this node towards the other node
     * @param thisMob the mobility model of this device
     * @param thisAntenna the antenna object associated to thisDevice
     * @param otherMob the mobility model of the other device
     * @param otherAntenna the antenna array object of to otherDevice
     */
    void DoBeamforming(Ptr<MobilityModel> thisMob,
                       Ptr<PhasedArrayModel> thisAntenna,
                       Ptr<MobilityModel> otherMob,
                       Ptr<PhasedArrayModel> otherAntenna);

    /**
     *  Test of the long-term component is correctly updated when the positions and beamforming
     * change
     * @param params a structure that contains the set of parameters needed by
     * CheckUpdateAfterChangingPositionsAndBeamforming in order to perform calculations
     */
    void CheckUpdateAfterChangingPositionsAndBeamforming(const CheckLongTermUpdateParams& params);

    /**
     * Test of the long-term component is correctly updated when the update period expires.
     * This function slightly moves the position of the tx node to allow the update to be performed.
     * @param params a structure that contains the set of parameters needed by CheckLongTermUpdate
     * in order to perform calculations
     */
    void CheckLongTermUpdate(CheckLongTermUpdateParams& params);

    uint32_t m_txAntennaElements{4}; //!< number of rows and columns of tx antenna array
    uint32_t m_rxAntennaElements{4}; //!< number of rows and columns of rx antenna array
    uint32_t m_txPorts{1}; //!< number of horizontal and vertical ports of tx antenna array
    uint32_t m_rxPorts{1}; //!< number of horizontal and vertical ports of rx antenna array
    //! used as the input for the long-term update check after the update period expires
    Ptr<SpectrumSignalParameters> m_rxParamsOld;
};

ThreeGppSpectrumPropagationLossModelTest::ThreeGppSpectrumPropagationLossModelTest(
    uint32_t txAntennaElements,
    uint32_t rxAntennaElements,
    uint32_t txPorts,
    uint32_t rxPorts)
    : TestCase("Test case for the ThreeGppSpectrumPropagationLossModel class")
{
    m_txAntennaElements = txAntennaElements;
    m_rxAntennaElements = rxAntennaElements;
    m_txPorts = txPorts;
    m_rxPorts = rxPorts;
}

ThreeGppSpectrumPropagationLossModelTest::~ThreeGppSpectrumPropagationLossModelTest()
{
}

void
ThreeGppSpectrumPropagationLossModelTest::DoBeamforming(Ptr<MobilityModel> thisMob,
                                                        Ptr<PhasedArrayModel> thisAntenna,
                                                        Ptr<MobilityModel> otherMob,
                                                        Ptr<PhasedArrayModel> otherAntenna)
{
    Vector aPos = thisMob->GetPosition();
    Vector bPos = otherMob->GetPosition();

    // compute the azimuth and the elevation angles
    Angles completeAngle(bPos, aPos);

    PhasedArrayModel::ComplexVector antennaWeights =
        thisAntenna->GetBeamformingVector(completeAngle);
    thisAntenna->SetBeamformingVector(antennaWeights);
}

void
ThreeGppSpectrumPropagationLossModelTest::CheckUpdateAfterChangingPositionsAndBeamforming(
    const CheckLongTermUpdateParams& params)
{
    // Reciprocity check: evaluate reverse direction after changing positions/beamforming.
    auto rxPsdNewParams =
        params.lossModel->DoCalcRxPowerSpectralDensity(params.txParams,
                                                       params.rxMob,
                                                       params.txMob,
                                                       params.rxAntenna,
                                                       params.txAntenna,
                                                       params.rxAntenna->GetBeamformingVector(),
                                                       params.txAntenna->GetBeamformingVector());

    NS_TEST_ASSERT_MSG_EQ((*params.rxPsdOld == *rxPsdNewParams->psd),
                          false,
                          "Changing the positions and BF vectors the rx PSD does not change");

    NS_TEST_ASSERT_MSG_EQ(
        (*params.rxSpectrumChannelMatrix == *rxPsdNewParams->spectrumChannelMatrix),
        false,
        "Changing the BF should change de frequency domain channel matrix");

    m_rxParamsOld = rxPsdNewParams;
}

void
ThreeGppSpectrumPropagationLossModelTest::CheckLongTermUpdate(CheckLongTermUpdateParams& params)
{
    // we need to slightly move the node to allow the channel to be updated upon the update period,
    // but less than 1 meter, which would trigger new channel generation
    params.txMob->SetPosition(Vector(params.txMob->GetPosition().x + 0.1,
                                     params.txMob->GetPosition().y,
                                     params.txMob->GetPosition().z));

    auto rxPsdNewParams =
        params.lossModel->DoCalcRxPowerSpectralDensity(params.txParams,
                                                       params.txMob,
                                                       params.rxMob,
                                                       params.txAntenna,
                                                       params.rxAntenna,
                                                       params.txAntenna->GetBeamformingVector(),
                                                       params.rxAntenna->GetBeamformingVector());
    NS_TEST_ASSERT_MSG_EQ((*m_rxParamsOld->psd == *rxPsdNewParams->psd),
                          false,
                          "The long term is not updated when the channel matrix is recomputed");
}

void
ThreeGppSpectrumPropagationLossModelTest::DoRun()
{
    // Build the scenario for the test
    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod", TimeValue(MilliSeconds(100)));

    // create the ChannelConditionModel object to be used to retrieve the
    // channel condition
    Ptr<ChannelConditionModel> condModel = CreateObject<AlwaysLosChannelConditionModel>();

    // create the ThreeGppSpectrumPropagationLossModel object, set frequency,
    // scenario and channel condition model to be used
    Ptr<ThreeGppSpectrumPropagationLossModel> lossModel =
        CreateObject<ThreeGppSpectrumPropagationLossModel>();
    lossModel->SetChannelModelAttribute("Frequency", DoubleValue(2.4e9));
    lossModel->SetChannelModelAttribute("Scenario", StringValue("UMa"));
    lossModel->SetChannelModelAttribute(
        "ChannelConditionModel",
        PointerValue(condModel)); // create the ThreeGppChannelModel object used to generate the
                                  // channel matrix

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
    rxMob->SetPosition(
        Vector(15.0, 0.0, 10.0)); // in this position the channel condition is always LOS

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_txAntennaElements),
        "NumRows",
        UintegerValue(m_txAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_txPorts),
        "NumHorizontalPorts",
        UintegerValue(m_txPorts));

    Ptr<PhasedArrayModel> rxAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(m_rxAntennaElements),
        "NumRows",
        UintegerValue(m_rxAntennaElements),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(m_rxPorts),
        "NumHorizontalPorts",
        UintegerValue(m_rxPorts));

    // set the beamforming vectors
    DoBeamforming(txMob, txAntenna, rxMob, rxAntenna);
    DoBeamforming(rxMob, rxAntenna, txMob, txAntenna);

    // create the tx psd
    SpectrumValue5MhzFactory sf;
    double txPower = 0.1; // Watts
    uint32_t channelNumber = 1;
    Ptr<SpectrumValue> txPsd = sf.CreateTxPowerSpectralDensity(txPower, channelNumber);
    Ptr<SpectrumSignalParameters> txParams = Create<SpectrumSignalParameters>();
    txParams->psd = txPsd->Copy();

    // compute the rx psd
    auto rxParamsOld = lossModel->DoCalcRxPowerSpectralDensity(txParams,
                                                               txMob,
                                                               rxMob,
                                                               txAntenna,
                                                               rxAntenna,
                                                               txAntenna->GetBeamformingVector(),
                                                               rxAntenna->GetBeamformingVector());

    // 1) check reciprocity: rx PSD is equal for both the direct and the reverse channel
    auto rxParamsNew = lossModel->DoCalcRxPowerSpectralDensity(txParams,
                                                               rxMob,
                                                               txMob,
                                                               rxAntenna,
                                                               txAntenna,
                                                               rxAntenna->GetBeamformingVector(),
                                                               txAntenna->GetBeamformingVector());
    if ((rxParamsOld->spectrumChannelMatrix->GetNumCols() ==
         rxParamsNew->spectrumChannelMatrix->GetNumCols()) &&
        (rxParamsOld->spectrumChannelMatrix->GetNumRows() ==
         rxParamsNew->spectrumChannelMatrix->GetNumRows()) &&
        (rxParamsOld->spectrumChannelMatrix->GetNumCols() == 1) &&
        (rxParamsOld->spectrumChannelMatrix->GetNumRows() == 1))
    {
        // this is only really true in case of SISO (1x1 non-polarized port array)
        const auto& oldValues = rxParamsOld->psd->GetValues();
        const auto& newValues = rxParamsNew->psd->GetValues();

        NS_TEST_ASSERT_MSG_EQ(oldValues.size(),
                              newValues.size(),
                              "The long term for the direct and the reverse channel are different");
        for (size_t i = 0; i < oldValues.size(); i++)
        {
            NS_TEST_ASSERT_MSG_EQ_TOL(
                oldValues.at(i),
                newValues.at(i),
                1e-9,
                "The long term for the direct and the reverse channel are different");
        }
    }

    // 2) check if the long term is updated when changing the BF vector
    // change the position of the rx device and recompute the beamforming vectors
    rxMob->SetPosition(Vector(10.0, 5.0, 10.0));
    PhasedArrayModel::ComplexVector txBfVector = txAntenna->GetBeamformingVector();
    txBfVector[0] = std::complex<double>(0.0, 0.0);
    txAntenna->SetBeamformingVector(txBfVector);
    CheckLongTermUpdateParams paramsPositionUpdate{lossModel,
                                                   txParams,
                                                   rxMob,
                                                   txMob,
                                                   rxParamsOld->psd,
                                                   rxParamsOld->spectrumChannelMatrix,
                                                   rxAntenna,
                                                   txAntenna};
    Simulator::Schedule(
        MilliSeconds(50),
        &ThreeGppSpectrumPropagationLossModelTest::CheckUpdateAfterChangingPositionsAndBeamforming,
        this,
        paramsPositionUpdate);

    // 3) check if the long term is updated when the channel matrix is recomputed
    CheckLongTermUpdateParams params{lossModel,
                                     txParams,
                                     txMob,
                                     rxMob,
                                     rxParamsOld->psd,
                                     rxParamsOld->spectrumChannelMatrix,
                                     txAntenna,
                                     rxAntenna};
    Simulator::Schedule(MilliSeconds(151),
                        &ThreeGppSpectrumPropagationLossModelTest::CheckLongTermUpdate,
                        this,
                        params);

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case that test the correct use of the multi-port antennas in spectrum.
 * The test does the following:
 * 1) Generates a time domain channel matrix of a fixed size
 * (num gNB elements = 32 (4x8), num UE elements = 16 (4x4), num Clusters).
 * This matrix is called channelMatrixM0.
 * 2) Divides gNB antenna and UE antenna into ports using a fixed element to port
 * mapping (gNB: 1 vertical port, 4 horizontal ports, UE: 1 vertical port,
 * 2 horizontal ports). Using the channelMatrixM0, it generates port to port
 * long term channel matrix using the both gNB and UE having beams directed towards the other.
 * The resulting long term matrix dimensions are gNBports = 4, UE ports = 2, num Clusters.
 * This channel matrix is called matrixA.
 * 3) Constructs a single port to single port long term channel matrix
 * using the initial time domain channel matrix (channelMatrixM0) and beams
 * from gNB and UE towards each other. Single port mapping means gNB: 1 vertical port,
 * 1 horizontal port, UE: 1 vertical port, 1 horizontal port.
 * Matrix dimensions are: gNBports = 1, UE ports = 1, num Clusters. This long
 * term channel matrix is called matrixB.
 * 4) Creates a single port to single port long term channel matrix between
 * two virtual gNB and UE antenna by using matrixA and beam facing each other.
 * Matrix dimension of the resulting matrix are gNBports = 1, UE ports = 1, num Clusters.
 * This long term channel matrix is called matrixC.
 * 5) Checks that matrixB and matrixC are identical.
 */
class ThreeGppCalcLongTermMultiPortTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppCalcLongTermMultiPortTest();

    /**
     * Destructor
     */
    ~ThreeGppCalcLongTermMultiPortTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;
};

ThreeGppCalcLongTermMultiPortTest::ThreeGppCalcLongTermMultiPortTest()
    : TestCase("Check long term channel matrix generation when multiple ports at TX and RX are "
               "being used.")
{
}

ThreeGppCalcLongTermMultiPortTest::~ThreeGppCalcLongTermMultiPortTest()
{
}

void
ThreeGppCalcLongTermMultiPortTest::DoRun()
{
    // create the channel condition model
    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<AlwaysLosChannelConditionModel>();

    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(2.0e9));
    channelModel->SetAttribute("Scenario", StringValue("RMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 10.0));
    Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
    rxMob->SetPosition(Vector(10.0, 0.0, 10.0));

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna1 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(8),
        "NumRows",
        UintegerValue(4),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(4));

    Ptr<PhasedArrayModel> rxAntenna1 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(4),
        "NumRows",
        UintegerValue(4),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(2));

    // compute the azimuth and the elevation angles
    Angles completeAngleTxRx(rxMob->GetPosition(), txMob->GetPosition());
    Angles completeAngleRxTx(txMob->GetPosition(), rxMob->GetPosition());

    txAntenna1->SetBeamformingVector(txAntenna1->GetBeamformingVector(completeAngleTxRx));
    rxAntenna1->SetBeamformingVector(rxAntenna1->GetBeamformingVector(completeAngleRxTx));

    // generate the channel matrix
    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrixM0 =
        channelModel->GetChannel(txMob, rxMob, txAntenna1, rxAntenna1);

    // create ThreeGppSpectrumPropagationLossModel instance so that we
    // can call CalcLongTerm
    Ptr<const ThreeGppSpectrumPropagationLossModel> threeGppSplm =
        CreateObject<ThreeGppSpectrumPropagationLossModel>();

    Ptr<const MatrixBasedChannelModel::Complex3DVector> matrixA =
        threeGppSplm->CalcLongTerm(channelMatrixM0,
                                   txAntenna1,
                                   rxAntenna1,
                                   txAntenna1->GetBeamformingVector(),
                                   rxAntenna1->GetBeamformingVector());

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna2 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(8),
        "NumRows",
        UintegerValue(4),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(1));

    Ptr<PhasedArrayModel> rxAntenna2 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(4),
        "NumRows",
        UintegerValue(4),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(1));

    txAntenna2->SetBeamformingVector(txAntenna2->GetBeamformingVector(completeAngleTxRx));
    rxAntenna2->SetBeamformingVector(rxAntenna2->GetBeamformingVector(completeAngleRxTx));

    Ptr<const MatrixBasedChannelModel::Complex3DVector> matrixB =
        threeGppSplm->CalcLongTerm(channelMatrixM0,
                                   txAntenna2,
                                   rxAntenna2,
                                   txAntenna2->GetBeamformingVector(),
                                   rxAntenna2->GetBeamformingVector());

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna3 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(4),
        "NumRows",
        UintegerValue(1),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(1),
        "AntennaHorizontalSpacing",
        DoubleValue(1));

    Ptr<PhasedArrayModel> rxAntenna3 = CreateObjectWithAttributes<UniformPlanarArray>(
        "NumColumns",
        UintegerValue(2),
        "NumRows",
        UintegerValue(1),
        "AntennaElement",
        PointerValue(CreateObject<IsotropicAntennaModel>()),
        "NumVerticalPorts",
        UintegerValue(1),
        "NumHorizontalPorts",
        UintegerValue(1),
        "AntennaHorizontalSpacing",
        DoubleValue(1));

    Ptr<ThreeGppChannelModel::ChannelMatrix> channelMatrixMA =
        Create<ThreeGppChannelModel::ChannelMatrix>();
    channelMatrixMA->m_channel = *matrixA;

    txAntenna3->SetBeamformingVector(txAntenna3->GetBeamformingVector(completeAngleTxRx));
    rxAntenna3->SetBeamformingVector(rxAntenna3->GetBeamformingVector(completeAngleRxTx));

    Ptr<const MatrixBasedChannelModel::Complex3DVector> matrixC =
        threeGppSplm->CalcLongTerm(channelMatrixMA,
                                   txAntenna3,
                                   rxAntenna3,
                                   txAntenna3->GetBeamformingVector(),
                                   rxAntenna3->GetBeamformingVector());

    NS_TEST_ASSERT_MSG_EQ(matrixB->IsAlmostEqual(*matrixC, 1e-6),
                          true,
                          "Matrix B and Matrix C should be equal.");

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * Structure that contains some of the main configuration parameters of the antenna
 * array that are used in the ThreeGppMimoPolarizationTest
 */
struct MimoPolarizationAntennaParams
{
    uint32_t m_rows = 1;        //!< the number of rows of antenna array
    uint32_t m_cols = 2;        //!< the number of columns of antenna array
    uint32_t m_vPorts = 1;      //!< the number of vertical ports of antenna array
    uint32_t m_hPorts = 2;      //!< the number of horizontal ports of antenna array
    bool m_isotropic = false;   //!< defines whether the antenna elements are isotropic
    double m_polSlantAngle = 0; //!< polarization angle of the antenna array
    double m_bearingAngle = 0;  //!< bearing angle of the antenna array

    /**
     * Constructor
     * Currently only configurable through constructor are polSlantAngle and bearingAngle.
     * @param isotropic whether the antenna elements are isotropic, or 3GPP
     * @param polSlantAngle the polarization slant angle
     * @param bearingAngle the bearing angle
     */
    MimoPolarizationAntennaParams(bool isotropic, double polSlantAngle = 0, double bearingAngle = 0)
        : m_isotropic(isotropic),
          m_polSlantAngle(polSlantAngle),
          m_bearingAngle(bearingAngle)
    {
    }
};

/**
 * @ingroup spectrum-tests
 * This test tests that the channel matrix is correctly generated when dual-polarized
 * antennas are being used at TX and RX. In the conditions in which the channel between
 * the TX and Rx device is LOS channel, and the beams of the transmitter and the
 * receiver are pointing one towards the other, then in the presence of multiple ports
 * at the TX and RX, and the antenna array at the TX and RX are dual polarized,
 * the channel matrix should exhibit the strong symmetry between the two polarizations.
 * E.g. if we have 1x2 antenna elements and two polarizations at both TX and RX,
 * and the 1x2 ports at the TX and RX, then the channel matrix will have the
 * structure as:
 *
 *                ch00 ch01 |ch02 ch03
 *   Hvv  Hvh     ch10 ch11 |ch12 ch13
 *             =  --------------------
 *   Hhv  Hhh     ch20 ch21 |ch22 ch23
 *                ch30 ch31 |ch32 ch33
 *
 * We test different cases of the polarization slant angles of the TX and RX,
 * e.g., 0, 30, 45, 90.
 * In each of these setups we check if the channel matrix in its strongest
 * cluster experiences strong symmetry, and if the values appear in pairs.
 * We also test additional cases in which we change the bearing angle and
 * the height of the TX. In these cases we also observe strong symmetry, with
 * the difference that in these cases we can observe different values in the
 * pairs. We can still observe strong impact of the dual polarization on the
 * channel matrix.
 */
class ThreeGppMimoPolarizationTest : public TestCase
{
  public:
    /**
     * Constructor that receives MIMO polarization parameters of TX and RX
     * devices
     * @param testCaseName the test case name
     * @param txLoc the position of the transmitter
     * @param txAntennaParams the antenna parameters of the transmitter
     * @param rxLoc the position of the receiver
     * @param rxAntennaParams the antenna parameters of the receiver
     * @param testChannel the test matrix that represent the strongest cluster
     * @param tolerance the tolerance to be used when testing
     */
    ThreeGppMimoPolarizationTest(std::string testCaseName,
                                 Vector txLoc,
                                 const MimoPolarizationAntennaParams& txAntennaParams,
                                 Vector rxLoc,
                                 const MimoPolarizationAntennaParams& rxAntennaParams,
                                 std::valarray<std::complex<double>> testChannel,
                                 double tolerance);

    /**
     * Destructor
     */
    ~ThreeGppMimoPolarizationTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * @brief Function that can be used to configure the antenna using the set of
     * parameters.
     *
     * @param params The parameters to be set to the antenna
     * @return A pointer to the antenna that is created and configured by using input params
     */
    Ptr<PhasedArrayModel> CreateAndConfigureAntenna(const MimoPolarizationAntennaParams& params);

    Vector m_txLoc;                           //!< Position of the TX device
    MimoPolarizationAntennaParams m_txParams; //!< Parameters used to configure the TX antenna array
    Vector m_rxLoc;                           //!< Position of the RX device
    MimoPolarizationAntennaParams m_rxParams; //!< Parameters used to configure the RX antenna array
    std::valarray<std::complex<double>>
        m_testChannel;  //!< The test value for the matrix representing the strongest cluster
    double m_tolerance; //!< The tolerance to be used when comparing the channel matrix with the
                        //!< test matrix
};

ThreeGppMimoPolarizationTest::ThreeGppMimoPolarizationTest(
    std::string testCaseName,
    Vector txLoc,
    const MimoPolarizationAntennaParams& txParams,
    Vector rxLoc,
    const MimoPolarizationAntennaParams& rxParams,
    std::valarray<std::complex<double>> testChannel,
    double tolerance)
    : TestCase("Test MIMO using dual polarization." + testCaseName),
      m_txLoc(txLoc),
      m_txParams(txParams),
      m_rxLoc(rxLoc),
      m_rxParams(rxParams),
      m_testChannel(testChannel),
      m_tolerance(tolerance)
{
}

ThreeGppMimoPolarizationTest::~ThreeGppMimoPolarizationTest()
{
}

Ptr<PhasedArrayModel>
ThreeGppMimoPolarizationTest::CreateAndConfigureAntenna(const MimoPolarizationAntennaParams& params)
{
    NS_LOG_FUNCTION(this);
    Ptr<AntennaModel> antenna;
    if (params.m_isotropic)
    {
        antenna = CreateObject<IsotropicAntennaModel>();
    }
    else
    {
        antenna = CreateObject<ThreeGppAntennaModel>();
    }
    // create the tx and rx antennas and set their dimensions
    return CreateObjectWithAttributes<UniformPlanarArray>("NumColumns",
                                                          UintegerValue(params.m_cols),
                                                          "NumRows",
                                                          UintegerValue(params.m_rows),
                                                          "AntennaElement",
                                                          PointerValue(antenna),
                                                          "NumVerticalPorts",
                                                          UintegerValue(params.m_vPorts),
                                                          "NumHorizontalPorts",
                                                          UintegerValue(params.m_hPorts),
                                                          "BearingAngle",
                                                          DoubleValue(params.m_bearingAngle),
                                                          "PolSlantAngle",
                                                          DoubleValue(params.m_polSlantAngle),
                                                          "IsDualPolarized",
                                                          BooleanValue(true));
}

void
ThreeGppMimoPolarizationTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    // create the ThreeGppChannelModel object used to generate the channel matrix
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(60e9));
    channelModel->SetAttribute("Scenario", StringValue("RMa"));
    channelModel->SetAttribute("ChannelConditionModel",
                               PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));

    int64_t randomStream = 1;
    randomStream += channelModel->AssignStreams(randomStream);

    // create the tx and rx nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the tx and rx mobility models and set their positions
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(m_txLoc);
    Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
    rxMob->SetPosition(m_rxLoc);

    // associate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(txMob);
    nodes.Get(1)->AggregateObject(rxMob);

    // create the tx and rx antennas and set their dimensions
    Ptr<PhasedArrayModel> txAntenna = CreateAndConfigureAntenna(m_txParams);
    Ptr<PhasedArrayModel> rxAntenna = CreateAndConfigureAntenna(m_rxParams);

    // configure direct beamforming vectors to point to each other
    txAntenna->SetBeamformingVector(
        txAntenna->GetBeamformingVector(Angles(rxMob->GetPosition(), txMob->GetPosition())));
    rxAntenna->SetBeamformingVector(
        rxAntenna->GetBeamformingVector(Angles(txMob->GetPosition(), rxMob->GetPosition())));

    // generate the time domain channel matrix
    Ptr<const ThreeGppChannelModel::ChannelMatrix> channelMatrix =
        channelModel->GetChannel(txMob, rxMob, txAntenna, rxAntenna);

    // test whether the channel matrix for the first cluster experiences strong
    // symmetry that is caused by existence of dual polarized ports at the
    // transmitter and the receiver
    const std::complex<double>* strongestClusterPtr = channelMatrix->m_channel.GetPagePtr(0);
    size_t matrixSize =
        channelMatrix->m_channel.GetNumRows() * channelMatrix->m_channel.GetNumCols();

    MatrixBasedChannelModel::Complex2DVector strongestCluster(
        channelMatrix->m_channel.GetNumRows(),
        channelMatrix->m_channel.GetNumCols(),
        std::valarray<std::complex<double>>(strongestClusterPtr, matrixSize));

    MatrixBasedChannelModel::Complex2DVector testChannel(channelMatrix->m_channel.GetNumRows(),
                                                         channelMatrix->m_channel.GetNumCols(),
                                                         m_testChannel);

    NS_LOG_INFO("Channel matrix:" << strongestCluster);
    NS_LOG_INFO("Test channel matrix: " << testChannel);

    NS_TEST_ASSERT_MSG_EQ(
        strongestCluster.IsAlmostEqual(testChannel, m_tolerance),
        true,
        "The strongest cluster and the test channel matrix should be almost equal");

    Simulator::Run();
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the inter-UE (drop-based) spatially consistent LSP generation
 * of ThreeGppChannelModel (3GPP TR 38.901, Sec. 7.6.3.1), enabled through the
 * InterUeSpatialConsistency attribute of the channel condition model. The site
 * is created after the UEs, so it is only identified by its net device type,
 * see the SiteNetDeviceTypes attribute of ChannelConditionModel.
 *
 * One site serves pairs of UEs placed 1 m apart, with different pairs placed
 * hundreds of meters apart (far beyond the Table 7.5-6 correlation
 * distances). With the attribute enabled, the two UEs of a pair sample almost
 * the same point of the spatially-correlated LSP fields and must obtain
 * nearly identical delay spreads, while distant UEs must keep decorrelated
 * draws. With the attribute disabled, nearby UEs draw i.i.d. LSPs and their
 * delay-spread difference is statistically as large as that of distant UEs.
 */
class ThreeGppInterUeSpatialConsistencyTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppInterUeSpatialConsistencyTest();

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * Generate the channel from a single site to pairs of closely spaced UEs
     * scattered over the deployment and measure the delay-spread differences.
     *
     * @param interUeSpatialConsistency Value for the InterUeSpatialConsistency attribute.
     * @param meanNearDelta Output mean |delta log10(DS)| over the 1 m-spaced UE pairs.
     * @param meanFarDelta Output mean |delta log10(DS)| across distant UEs.
     */
    void ComputeLgDsDeltas(bool interUeSpatialConsistency,
                           double* meanNearDelta,
                           double* meanFarDelta);
};

ThreeGppInterUeSpatialConsistencyTest::ThreeGppInterUeSpatialConsistencyTest()
    : TestCase("Check inter-UE spatially consistent LSP generation")
{
}

void
ThreeGppInterUeSpatialConsistencyTest::ComputeLgDsDeltas(bool interUeSpatialConsistency,
                                                         double* meanNearDelta,
                                                         double* meanFarDelta)
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<AlwaysLosChannelConditionModel>();
    channelConditionModel->SetAttribute("InterUeSpatialConsistency",
                                        BooleanValue(interUeSpatialConsistency));
    channelConditionModel->SetAttribute("SiteNetDeviceTypes", StringValue("ns3::SimpleNetDevice"));

    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->AssignStreams(1);

    // The UEs take node ids 0 to 2 * nPairs - 1 and the site the last one.
    constexpr uint32_t nPairs = 16;
    NodeContainer nodes;
    nodes.Create(1 + 2 * nPairs);
    Ptr<Node> siteNode = nodes.Get(2 * nPairs);
    Ptr<SimpleNetDevice> siteDev = CreateObject<SimpleNetDevice>();
    siteNode->AddDevice(siteDev);
    siteDev->SetNode(siteNode);

    auto makeAntenna = []() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(1),
            "NumRows",
            UintegerValue(1),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };

    Ptr<MobilityModel> siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0.0, 0.0, 25.0));
    siteNode->AggregateObject(siteMob);
    Ptr<PhasedArrayModel> siteAntenna = makeAntenna();

    std::vector<double> lgDsA(nPairs);
    std::vector<double> lgDsB(nPairs);
    for (uint32_t p = 0; p < nPairs; p++)
    {
        // Pair centers on a 4x4 grid with 500 m spacing; the two UEs of a
        // pair are 1 m apart along x.
        const Vector center(200.0 + 500.0 * (p % 4), 200.0 + 500.0 * (p / 4), 1.5);
        for (uint32_t m = 0; m < 2; m++)
        {
            Ptr<MobilityModel> ueMob = CreateObject<ConstantPositionMobilityModel>();
            ueMob->SetPosition(Vector(center.x + m, center.y, center.z));
            nodes.Get(2 * p + m)->AggregateObject(ueMob);
            channelModel->GetChannel(siteMob, ueMob, siteAntenna, makeAntenna());
            const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
                channelModel->GetParams(siteMob, ueMob));
            NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
            (m == 0 ? lgDsA : lgDsB)[p] = std::log10(params->m_DS);
        }
    }

    *meanNearDelta = 0;
    *meanFarDelta = 0;
    for (uint32_t p = 0; p < nPairs; p++)
    {
        *meanNearDelta += std::abs(lgDsA[p] - lgDsB[p]);
        *meanFarDelta += std::abs(lgDsA[p] - lgDsA[(p + 1) % nPairs]);
    }
    *meanNearDelta /= nPairs;
    *meanFarDelta /= nPairs;

    Simulator::Destroy();
}

void
ThreeGppInterUeSpatialConsistencyTest::DoRun()
{
    double meanNearDeltaOn;
    double meanFarDeltaOn;
    ComputeLgDsDeltas(true, &meanNearDeltaOn, &meanFarDeltaOn);

    double meanNearDeltaOff;
    double meanFarDeltaOff;
    ComputeLgDsDeltas(false, &meanNearDeltaOff, &meanFarDeltaOff);

    // UMa-LOS DS correlation distance is 30 m: at 1 m spacing the field
    // correlation is close to 1, at 500 m it is negligible.
    NS_TEST_ASSERT_MSG_LT(meanNearDeltaOn,
                          0.2 * meanFarDeltaOn,
                          "With InterUeSpatialConsistency, nearby UEs should obtain nearly "
                          "identical delay spreads while distant UEs decorrelate");
    NS_TEST_ASSERT_MSG_GT(meanFarDeltaOn,
                          0.0,
                          "Distant UEs should not obtain identical delay spreads");
    NS_TEST_ASSERT_MSG_GT(meanNearDeltaOff,
                          0.3 * meanFarDeltaOff,
                          "Without InterUeSpatialConsistency, nearby UEs should draw "
                          "independent delay spreads");
}

/**
 * @ingroup spectrum-tests
 *
 * Test that, with the InterUeSpatialConsistency attribute of the channel
 * condition model enabled, the large scale parameters and the shadow fading of
 * indoor UTs are correlated on the same floor and independent across floors, as
 * required by Step 4 of TR 38.901 Sec. 7.5 and Table 7.6.3.4-2.
 *
 * One UMa site serves groups of three indoor UTs, with the groups far beyond the
 * Table 7.5-6 correlation distances: a reference UT on the first floor, a UT
 * 1 m away on the same floor, and a UT at the same horizontal position on the
 * second floor. The correlation of lg(DS) and of the shadow fading over the
 * groups must be high for the first pair and close to 0 for the second pair.
 */
class ThreeGppFloorSpatialConsistencyTest : public TestCase
{
  public:
    ThreeGppFloorSpatialConsistencyTest()
        : TestCase("Check the spatial consistency of indoor UTs on the same and different floors")
    {
    }

  private:
    void DoRun() override;
};

void
ThreeGppFloorSpatialConsistencyTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    auto conditionModel = CreateObject<ThreeGppUmaChannelConditionModel>();
    conditionModel->SetAttribute("O2iThreshold", DoubleValue(1.0)); // all UTs indoor
    conditionModel->SetAttribute("InterUeSpatialConsistency", BooleanValue(true));
    conditionModel->SetAttribute("SiteNetDeviceTypes", StringValue("ns3::SimpleNetDevice"));

    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(conditionModel));
    channelModel->AssignStreams(1);

    // The shadow fading is the difference of the received powers with and
    // without it
    auto lossModel = CreateLossModel<ThreeGppUmaPropagationLossModel>(conditionModel, true);
    auto lossModelNoShadowing =
        CreateLossModel<ThreeGppUmaPropagationLossModel>(conditionModel, false);
    lossModel->SetAttribute("BuildingPenetrationLossesEnabled", BooleanValue(false));
    lossModelNoShadowing->SetAttribute("BuildingPenetrationLossesEnabled", BooleanValue(false));

    constexpr uint32_t numGroups = 200;
    NodeContainer nodes(1 + 3 * numGroups);
    Ptr<Node> siteNode = nodes.Get(0);
    auto siteDev = CreateObject<SimpleNetDevice>();
    siteNode->AddDevice(siteDev);
    siteDev->SetNode(siteNode);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 25));
    siteNode->AggregateObject(siteMob);

    Ptr<PhasedArrayModel> siteAntenna = CreateIsotropicArray(1, 1);

    // lg(DS) and shadow fading of the reference, same floor and upper floor UTs
    std::array<std::vector<double>, 3> lgDs;
    std::array<std::vector<double>, 3> sf;
    for (uint32_t g = 0; g < numGroups; g++)
    {
        // Groups on a grid with 200 m spacing, beyond the UMa O2I correlation
        // distances (at most 25 m)
        const Vector ref(100.0 + 200.0 * (g % 20), 100.0 + 200.0 * (g / 20), 4.5);
        const std::array<Vector, 3> positions{ref,
                                              Vector(ref.x + 1, ref.y, ref.z),
                                              Vector(ref.x, ref.y, ref.z + 3)};
        for (uint32_t k = 0; k < 3; k++)
        {
            auto ueMob = CreateObject<ConstantPositionMobilityModel>();
            ueMob->SetPosition(positions[k]);
            nodes.Get(1 + 3 * g + k)->AggregateObject(ueMob);
            channelModel->GetChannel(siteMob, ueMob, siteAntenna, CreateIsotropicArray(1, 1));
            const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
                channelModel->GetParams(siteMob, ueMob));
            NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
            lgDs[k].push_back(std::log10(params->m_DS));
            sf[k].push_back(lossModel->CalcRxPower(0, siteMob, ueMob) -
                            lossModelNoShadowing->CalcRxPower(0, siteMob, ueMob));
        }
    }

    const double dsSameFloor = Correlation(lgDs[0], lgDs[1]);
    const double dsOtherFloor = Correlation(lgDs[0], lgDs[2]);
    const double sfSameFloor = Correlation(sf[0], sf[1]);
    const double sfOtherFloor = Correlation(sf[0], sf[2]);
    NS_LOG_INFO("lg(DS) correlation: same floor " << dsSameFloor << ", other floor "
                                                  << dsOtherFloor);
    NS_LOG_INFO("SF correlation: same floor " << sfSameFloor << ", other floor " << sfOtherFloor);

    // With the UMa O2I correlation distances of Table 7.5-6 (10 m for DS and
    // 7 m for SF), UTs 1 m apart are strongly correlated; the exact value
    // follows the autocorrelation of SpatialGaussianField, which is smooth at the
    // origin. With 200 groups, the standard error of a sample correlation is at
    // most about 0.07.
    NS_TEST_EXPECT_MSG_GT(dsSameFloor, 0.8, "lg(DS) of UTs 1 m apart on the same floor");
    NS_TEST_EXPECT_MSG_GT(sfSameFloor, 0.8, "SF of UTs 1 m apart on the same floor");
    NS_TEST_EXPECT_MSG_EQ_TOL(dsOtherFloor, 0, 0.25, "lg(DS) of UTs on different floors");
    NS_TEST_EXPECT_MSG_EQ_TOL(sfOtherFloor, 0, 0.25, "SF of UTs on different floors");
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test that, with the InterUeSpatialConsistency attribute of the channel
 * condition model enabled, the delay spread drawn by ThreeGppChannelModel is
 * correlated with the shadow fading applied by ThreeGppPropagationLossModel as
 * in TR 38.901 Table 7.5-6, where the shadow fading is a received power gain.
 *
 * One UMi site serves UEs on a grid whose spacing is far beyond the Table 7.5-6
 * correlation distances, so the links are independent samples, and the Pearson
 * correlation of the shadow fading gain (in dB) and lg(DS) over the NLOS links
 * must match the DS vs SF entry of Table 7.5-6.
 */
class ThreeGppShadowFadingLspCorrelationTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppShadowFadingLspCorrelationTest();

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;
};

ThreeGppShadowFadingLspCorrelationTest::ThreeGppShadowFadingLspCorrelationTest()
    : TestCase("Check the correlation of the shadow fading and the delay spread")
{
}

void
ThreeGppShadowFadingLspCorrelationTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    auto conditionModel = CreateObject<NeverLosChannelConditionModel>();
    conditionModel->SetAttribute("InterUeSpatialConsistency", BooleanValue(true));
    conditionModel->SetAttribute("SiteNetDeviceTypes", StringValue("ns3::SimpleNetDevice"));

    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("Scenario", StringValue("UMi-StreetCanyon"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(conditionModel));
    channelModel->AssignStreams(1);

    // The shadow fading is the difference of the received powers with and
    // without it
    auto lossModel =
        CreateLossModel<ThreeGppUmiStreetCanyonPropagationLossModel>(conditionModel, true);
    auto lossModelNoShadowing =
        CreateLossModel<ThreeGppUmiStreetCanyonPropagationLossModel>(conditionModel, false);

    constexpr uint32_t gridSide = 30;
    NodeContainer nodes(1 + gridSide * gridSide);
    Ptr<Node> siteNode = nodes.Get(0);
    auto siteDev = CreateObject<SimpleNetDevice>();
    siteNode->AddDevice(siteDev);
    siteDev->SetNode(siteNode);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 10));
    siteNode->AggregateObject(siteMob);

    Ptr<PhasedArrayModel> siteAntenna = CreateIsotropicArray(1, 1);

    // Grid with 100 m spacing, while the UMi NLOS correlation distances are
    // at most 13 m
    std::vector<double> sfGainDb;
    std::vector<double> lgDs;
    for (uint32_t i = 0; i < gridSide * gridSide; i++)
    {
        auto ueMob = CreateObject<ConstantPositionMobilityModel>();
        ueMob->SetPosition(
            Vector(50.0 + 100.0 * (i % gridSide), 50.0 + 100.0 * (i / gridSide), 1.5));
        nodes.Get(1 + i)->AggregateObject(ueMob);

        sfGainDb.push_back(lossModel->CalcRxPower(0, siteMob, ueMob) -
                           lossModelNoShadowing->CalcRxPower(0, siteMob, ueMob));
        channelModel->GetChannel(siteMob, ueMob, siteAntenna, CreateIsotropicArray(1, 1));
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(siteMob, ueMob));
        NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
        lgDs.push_back(std::log10(params->m_DS));
    }

    // With 900 links, the standard error of the sample correlation is about
    // (1 - 0.7^2) / 30 = 0.017
    NS_TEST_EXPECT_MSG_EQ_TOL(Correlation(sfGainDb, lgDs),
                              -0.7,
                              0.1,
                              "The DS vs SF correlation of UMi NLOS links differs from TR 38.901 "
                              "Table 7.5-6");
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case that the total channel power is independent of the order in which
 * the two endpoints are passed to ThreeGppChannelModel::GetChannel, when a
 * DIRECTIONAL antenna element is used (channel reciprocity of the Frobenius
 * norm).
 *
 * Channel parameters are generated once per node pair, in canonical node-id
 * order. GetNewChannel then builds a per-query matrix and, when the query order
 * differs from the generation order (a "reversed-direction" link), it must swap
 * the stored departure/arrival ray angles. This is a regression guard for a bug
 * where the element field pattern (TR 38.901 7.5-22 F_tx/F_rx) was evaluated
 * with the raw, un-swapped angles while the array phase geometry used the
 * swapped angles. With a directional element that mispairing applies the
 * back-null gain to the NLOS clusters and collapses the channel power by ~30 dB
 * on reversed-direction links. Isotropic elements are direction-independent and
 * therefore immune, so the other tests in this suite (all isotropic) cannot
 * detect it.
 */
class ThreeGppReversedDirectionFieldPatternTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppReversedDirectionFieldPatternTest();

    /**
     * Destructor
     */
    ~ThreeGppReversedDirectionFieldPatternTest() override;

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;

    /**
     * Compute the squared Frobenius norm (total power) of a channel matrix,
     * summed over all clusters and all tx/rx element pairs.
     * @param m the channel matrix
     * @return the squared Frobenius norm
     */
    static double FrobeniusNormSq(Ptr<const ThreeGppChannelModel::ChannelMatrix> m);
};

ThreeGppReversedDirectionFieldPatternTest::ThreeGppReversedDirectionFieldPatternTest()
    : TestCase("Directional-element channel power is reciprocal w.r.t. GetChannel endpoint order")
{
}

ThreeGppReversedDirectionFieldPatternTest::~ThreeGppReversedDirectionFieldPatternTest()
{
}

double
ThreeGppReversedDirectionFieldPatternTest::FrobeniusNormSq(
    Ptr<const ThreeGppChannelModel::ChannelMatrix> m)
{
    double normSq = 0;
    const uint16_t numClusters = m->m_channel.GetNumPages();
    const uint64_t numRows = m->m_channel.GetNumRows();
    const uint64_t numCols = m->m_channel.GetNumCols();
    for (uint16_t c = 0; c < numClusters; c++)
    {
        for (uint64_t u = 0; u < numRows; u++)
        {
            for (uint64_t s = 0; s < numCols; s++)
            {
                normSq += std::pow(std::abs(m->m_channel(u, s, c)), 2);
            }
        }
    }
    return normSq;
}

void
ThreeGppReversedDirectionFieldPatternTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // Always-NLOS so the directional element field pattern (not a dominant LOS
    // ray) drives the result; this is where the reversed-direction bug shows.
    Ptr<ChannelConditionModel> channelConditionModel =
        CreateObject<NeverLosChannelConditionModel>();

    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(28.0e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    channelModel->AssignStreams(1);

    // Node 0 is the gNB (lower id => canonical "first" endpoint), node 1 the UE.
    NodeContainer nodes;
    nodes.Create(2);
    Ptr<MobilityModel> gnbMob = CreateObject<ConstantPositionMobilityModel>();
    gnbMob->SetPosition(Vector(0.0, 0.0, 25.0));
    Ptr<MobilityModel> ueMob = CreateObject<ConstantPositionMobilityModel>();
    ueMob->SetPosition(Vector(60.0, 0.0, 1.5));
    nodes.Get(0)->AggregateObject(gnbMob);
    nodes.Get(1)->AggregateObject(ueMob);

    // gNB: 8x8 array with a DIRECTIONAL 3GPP element (front-to-back ~30 dB).
    // UE: 2x4 isotropic. Two independent antenna objects per side are created so
    // that the forward and reversed queries use distinct channel-matrix cache
    // keys (the key GetKey(antA,antB) is reciprocal) and therefore both invoke
    // GetNewChannel, one with isSameDirection == true and one with == false.
    auto makeGnbAntenna = [&]() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumRows",
            UintegerValue(8),
            "NumColumns",
            UintegerValue(8),
            "AntennaElement",
            PointerValue(CreateObject<ThreeGppAntennaModel>()));
    };
    auto makeUeAntenna = [&]() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumRows",
            UintegerValue(2),
            "NumColumns",
            UintegerValue(4),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };

    Ptr<PhasedArrayModel> gnbAntFwd = makeGnbAntenna();
    Ptr<PhasedArrayModel> ueAntFwd = makeUeAntenna();
    Ptr<PhasedArrayModel> gnbAntRev = makeGnbAntenna();
    Ptr<PhasedArrayModel> ueAntRev = makeUeAntenna();

    // Forward query: endpoints in canonical (gNB=0, UE=1) order
    // => isSameDirection == true.
    Ptr<const ThreeGppChannelModel::ChannelMatrix> chanFwd =
        channelModel->GetChannel(gnbMob, ueMob, gnbAntFwd, ueAntFwd);
    // Reversed query: endpoints in (UE=1, gNB=0) order, reusing the same cached
    // channel parameters but a different antenna pair => isSameDirection == false.
    Ptr<const ThreeGppChannelModel::ChannelMatrix> chanRev =
        channelModel->GetChannel(ueMob, gnbMob, ueAntRev, gnbAntRev);

    const double normFwd = FrobeniusNormSq(chanFwd);
    const double normRev = FrobeniusNormSq(chanRev);

    NS_TEST_ASSERT_MSG_GT(normFwd, 0.0, "Forward channel power must be non-zero");
    NS_TEST_ASSERT_MSG_GT(normRev, 0.0, "Reversed channel power must be non-zero");

    // The two queries describe the same physical channel, so by reciprocity the
    // total power is identical regardless of endpoint order. The pre-fix bug
    // collapses the reversed direction by ~30 dB; require the two to agree to
    // within 1 dB.
    const double ratioDb = 10.0 * std::log10(normFwd / normRev);
    NS_TEST_ASSERT_MSG_EQ_TOL(
        ratioDb,
        0.0,
        1.0,
        "Channel power must be independent of GetChannel endpoint order with "
        "a directional element (reversed-direction field-pattern regression)");

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the received PSD of a signal without precoding matrix from a transmitter
 * with several antenna ports. The transmit power is split evenly across the ports without a
 * common phase, so the received PSD must be the mean over the transmit ports of the PSD
 * received when all the power is sent from that port alone. A co-phased sum of the ports
 * would instead form a fixed beam, with nulls that depend on the port layout of the array.
 */
class ThreeGppUnprecodedMultiPortPsdTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppUnprecodedMultiPortPsdTest();

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;
};

ThreeGppUnprecodedMultiPortPsdTest::ThreeGppUnprecodedMultiPortPsdTest()
    : TestCase("Check that the PSD without precoding splits the power evenly across the ports")
{
}

void
ThreeGppUnprecodedMultiPortPsdTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    auto lossModel = CreateObject<ThreeGppSpectrumPropagationLossModel>();
    lossModel->SetChannelModelAttribute("Frequency", DoubleValue(3.5e9));
    lossModel->SetChannelModelAttribute("Scenario", StringValue("UMa"));
    lossModel->SetChannelModelAttribute(
        "ChannelConditionModel",
        PointerValue(CreateObject<NeverLosChannelConditionModel>()));

    SpectrumValue5MhzFactory sf;
    auto txParams = Create<SpectrumSignalParameters>();
    txParams->psd = sf.CreateTxPowerSpectralDensity(0.1, 1);
    const uint32_t numRb = txParams->psd->GetValuesN();

    NodeContainer nodes(2);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 25));
    auto ueMob = CreateObject<ConstantPositionMobilityModel>();
    nodes.Get(0)->AggregateObject(siteMob);
    nodes.Get(1)->AggregateObject(ueMob);
    auto makeAntenna = [](uint32_t columns, uint32_t horizontalPorts) {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(columns),
            "NumRows",
            UintegerValue(2),
            "NumHorizontalPorts",
            UintegerValue(horizontalPorts),
            "IsDualPolarized",
            BooleanValue(true),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };
    // 4 horizontal ports of 2x2 elements, dual-polarized: 8 transmit ports
    Ptr<PhasedArrayModel> siteAnt = makeAntenna(8, 4);
    Ptr<PhasedArrayModel> ueAnt = makeAntenna(1, 1);
    const size_t numTxPorts = siteAnt->GetNumPorts();
    NS_TEST_ASSERT_MSG_EQ(numTxPorts, 8, "Unexpected number of transmit ports");

    for (const auto& uePos : std::vector<Vector>{{100, 60, 1.5}, {60, -80, 1.5}, {-30, 90, 1.5}})
    {
        ueMob->SetPosition(uePos);
        siteAnt->SetBeamformingVector(
            siteAnt->GetBeamformingVector(Angles(ueMob->GetPosition(), siteMob->GetPosition())));
        ueAnt->SetBeamformingVector(
            ueAnt->GetBeamformingVector(Angles(siteMob->GetPosition(), ueMob->GetPosition())));
        auto psdWith = [&](Ptr<const ComplexMatrixArray> precoding) {
            auto params = txParams->Copy();
            params->precodingMatrix = precoding;
            return lossModel
                ->DoCalcRxPowerSpectralDensity(params,
                                               siteMob,
                                               ueMob,
                                               siteAnt,
                                               ueAnt,
                                               siteAnt->GetBeamformingVector(),
                                               ueAnt->GetBeamformingVector())
                ->psd;
        };

        auto unprecoded = psdWith(nullptr);
        std::vector<double> meanOverPorts(numRb, 0.0);
        for (size_t port = 0; port < numTxPorts; ++port)
        {
            auto onePort = Create<ComplexMatrixArray>(numTxPorts, 1, numRb);
            for (uint32_t rb = 0; rb < numRb; ++rb)
            {
                onePort->Elem(port, 0, rb) = 1.0;
            }
            auto psd = psdWith(onePort);
            for (uint32_t rb = 0; rb < numRb; ++rb)
            {
                meanOverPorts[rb] += (*psd)[rb] / numTxPorts;
            }
        }
        for (uint32_t rb = 0; rb < numRb; ++rb)
        {
            NS_TEST_EXPECT_MSG_EQ_TOL((*unprecoded)[rb],
                                      meanOverPorts[rb],
                                      1e-9 * meanOverPorts[rb],
                                      "Unprecoded PSD differs from the mean over the ports, UE at "
                                          << uePos << ", RB " << rb);
        }
    }
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for the channel reciprocity of the ThreeGppChannelModel class, as assumed for
 * instance by TDD systems. Checks that:
 * 1) querying the channel in the reverse direction reuses the same stored realization
 *    (transposed by the consumers through ChannelMatrix::IsReverse) instead of generating a
 *    direction-dependent one, and that IsReverse reports the direction correctly;
 * 2) an identically seeded model instance queried only in the reverse direction generates the
 *    transposed channel matrix, with the same number of taps. With the large bandwidth
 *    modeling of TR 38.901 Sec. 7.6.2.2 and antenna arrays of different apertures at the two
 *    ends, this verifies in particular that the number of rays per cluster of Equation
 *    (7.6-8) derives from the maximum aperture over the two arrays and not from the query
 *    direction, which would otherwise break reciprocity.
 *
 * With single-polarized arrays the reverse matrix is checked element by element against the
 * transpose of the forward one. With dual-polarized arrays the coefficients are not element
 * wise reciprocal, since TR 38.901 draws the two cross-polar initial phases of Step 10
 * independently; the realization is still shared between the directions, and the test checks
 * that the total transferred power (the Frobenius norm of the matrix) of the reverse
 * generation matches the forward one exactly, per realization.
 */
class ThreeGppChannelReciprocityTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param largeBandwidth enable the large bandwidth modeling of TR 38.901 Sec. 7.6.2.2
     * @param dualPolarized use dual-polarized arrays at both ends
     */
    ThreeGppChannelReciprocityTest(bool largeBandwidth, bool dualPolarized = false);

  private:
    void DoRun() override;

    /**
     * Create a ThreeGppChannelModel with the test configuration.
     * @param channelConditionModel the channel condition model
     * @return the channel model
     */
    Ptr<ThreeGppChannelModel> CreateChannelModel(
        Ptr<ChannelConditionModel> channelConditionModel) const;

    bool m_largeBandwidth; //!< enable the TR 38.901 Sec. 7.6.2.2 modeling
    bool m_dualPolarized;  //!< use dual-polarized arrays
};

ThreeGppChannelReciprocityTest::ThreeGppChannelReciprocityTest(bool largeBandwidth,
                                                               bool dualPolarized)
    : TestCase("Check the channel matrix reciprocity between the two link directions"),
      m_largeBandwidth(largeBandwidth),
      m_dualPolarized(dualPolarized)
{
}

Ptr<ThreeGppChannelModel>
ThreeGppChannelReciprocityTest::CreateChannelModel(
    Ptr<ChannelConditionModel> channelConditionModel) const
{
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(30.0e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(channelConditionModel));
    if (m_largeBandwidth)
    {
        channelModel->SetAttribute("LargeBandwidthArrayModeling", BooleanValue(true));
        channelModel->SetAttribute("ChannelBandwidth", DoubleValue(400e6));
    }
    channelModel->AssignStreams(1);
    return channelModel;
}

void
ThreeGppChannelReciprocityTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    NodeContainer nodes;
    nodes.Create(2);

    Ptr<MobilityModel> aMob = CreateObject<ConstantPositionMobilityModel>();
    aMob->SetPosition(Vector(0.0, 0.0, 25.0));
    Ptr<MobilityModel> bMob = CreateObject<ConstantPositionMobilityModel>();
    bMob->SetPosition(Vector(50.0, 0.0, 1.5));
    nodes.Get(0)->AggregateObject(aMob);
    nodes.Get(1)->AggregateObject(bMob);

    // Arrays with different apertures at the two ends, so a direction-dependent
    // aperture term in Equation (7.6-8) would yield different tap counts. Each
    // channel model gets its own pair, since a PhasedArrayModel pair tracks
    // whether its channel matrix is up to date and a channel model expects a
    // not-yet-generated pair on the first query.
    auto createAntennas = [this]() {
        Ptr<PhasedArrayModel> aAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(4),
            "NumRows",
            UintegerValue(4),
            "IsDualPolarized",
            BooleanValue(m_dualPolarized),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
        Ptr<PhasedArrayModel> bAntenna = CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(2),
            "NumRows",
            UintegerValue(2),
            "IsDualPolarized",
            BooleanValue(m_dualPolarized),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
        return std::make_pair(aAntenna, bAntenna);
    };
    auto [aAntenna, bAntenna] = createAntennas();

    Ptr<ChannelConditionModel> conditionModel = CreateObject<AlwaysLosChannelConditionModel>();

    // 1) One model queried in both directions: the reverse query must reuse the same
    // stored realization, flagged as reversed.
    Ptr<ThreeGppChannelModel> channelModel = CreateChannelModel(conditionModel);
    Ptr<const ThreeGppChannelModel::ChannelMatrix> hAb =
        channelModel->GetChannel(aMob, bMob, aAntenna, bAntenna);
    Ptr<const ThreeGppChannelModel::ChannelMatrix> hBa =
        channelModel->GetChannel(bMob, aMob, bAntenna, aAntenna);
    NS_TEST_ASSERT_MSG_EQ(hAb,
                          hBa,
                          "The reverse-direction query should reuse the same channel realization");
    NS_TEST_ASSERT_MSG_EQ(hAb->IsReverse(aAntenna->GetId(), bAntenna->GetId()),
                          false,
                          "The realization was generated in the a-to-b direction");
    NS_TEST_ASSERT_MSG_EQ(hAb->IsReverse(bAntenna->GetId(), aAntenna->GetId()),
                          true,
                          "The b-to-a query must be flagged as reversed");

    // 2) An identically seeded model queried only in the reverse direction must generate
    // the transposed matrix with the same tap structure.
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    Ptr<ChannelConditionModel> conditionModelRev = CreateObject<AlwaysLosChannelConditionModel>();
    Ptr<ThreeGppChannelModel> channelModelRev = CreateChannelModel(conditionModelRev);
    auto [aAntennaRev, bAntennaRev] = createAntennas();
    Ptr<const ThreeGppChannelModel::ChannelMatrix> hRev =
        channelModelRev->GetChannel(bMob, aMob, bAntennaRev, aAntennaRev);

    NS_TEST_ASSERT_MSG_EQ(hRev->m_channel.GetNumPages(),
                          hAb->m_channel.GetNumPages(),
                          "The number of taps should not depend on the link direction");
    NS_TEST_ASSERT_MSG_EQ(hRev->m_channel.GetNumRows(),
                          hAb->m_channel.GetNumCols(),
                          "The reverse matrix rows should equal the forward matrix columns");
    NS_TEST_ASSERT_MSG_EQ(hRev->m_channel.GetNumCols(),
                          hAb->m_channel.GetNumRows(),
                          "The reverse matrix columns should equal the forward matrix rows");

    double forwardNorm = 0;
    double reverseNorm = 0;
    double maxElementDiff = 0;
    for (size_t page = 0; page < hAb->m_channel.GetNumPages(); page++)
    {
        for (size_t row = 0; row < hAb->m_channel.GetNumRows(); row++)
        {
            for (size_t col = 0; col < hAb->m_channel.GetNumCols(); col++)
            {
                const std::complex<double> fwd = hAb->m_channel(row, col, page);
                const std::complex<double> rev = hRev->m_channel(col, row, page);
                forwardNorm += std::norm(fwd);
                reverseNorm += std::norm(rev);
                maxElementDiff = std::max(maxElementDiff, std::abs(fwd - rev));
            }
        }
    }

    if (!m_dualPolarized)
    {
        NS_TEST_ASSERT_MSG_LT(maxElementDiff,
                              1e-6,
                              "The reverse-direction channel matrix should be the transpose of "
                              "the forward one");
    }
    else
    {
        // The coefficients are not element-wise reciprocal (independent cross-polar initial
        // phases), but the total transferred power of the shared realization is.
        NS_TEST_ASSERT_MSG_EQ_TOL(reverseNorm / forwardNorm,
                                  1.0,
                                  1e-9,
                                  "The total power of the reverse-direction channel matrix "
                                  "should match the forward one");
    }

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the carrier frequency of the cluster delay spread (cDS) of the UMa links.
 * The frequency-dependent LSPs are evaluated at 6 GHz for lower carrier
 * frequencies (TR 38.901 Table 7.5-6, note 6), but the cDS is not an LSP, so it
 * depends on the carrier frequency. The cDS is checked in the parameter table
 * and in the delays of the sub-clusters of the two strongest clusters of the
 * generated channels (Equation 7.5-26).
 */
class ThreeGppUmaClusterDelaySpreadTest : public TestCase
{
  public:
    ThreeGppUmaClusterDelaySpreadTest()
        : TestCase("Check the cluster delay spread of UMa links below 6 GHz")
    {
    }

  private:
    void DoRun() override;
};

void
ThreeGppUmaClusterDelaySpreadTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    NodeContainer nodes(2);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 25));
    nodes.Get(0)->AggregateObject(siteMob);
    auto utMob = CreateObject<ConstantPositionMobilityModel>();
    utMob->SetPosition(Vector(200, 0, 1.5));
    nodes.Get(1)->AggregateObject(utMob);

    for (const double fcGhz : {0.7, 2.0, 3.5, 6.0, 28.0})
    {
        const double expectedCds = std::max(0.25, 6.5622 - 3.4084 * std::log10(fcGhz)) * 1e-9;
        const double logLspFc = std::log10(std::max(fcGhz, 6.0));
        for (const bool los : {true, false})
        {
            Ptr<ChannelConditionModel> condModel;
            if (los)
            {
                condModel = CreateObject<AlwaysLosChannelConditionModel>();
            }
            else
            {
                condModel = CreateObject<NeverLosChannelConditionModel>();
            }
            auto channelModel = CreateObject<ThreeGppChannelModel>();
            channelModel->SetAttribute("Scenario", StringValue("UMa"));
            channelModel->SetAttribute("Frequency", DoubleValue(fcGhz * 1e9));
            channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));

            const auto table =
                channelModel->GetThreeGppTable(siteMob,
                                               utMob,
                                               condModel->GetChannelCondition(siteMob, utMob));
            NS_TEST_EXPECT_MSG_EQ_TOL(table->m_cDS,
                                      expectedCds,
                                      1e-15,
                                      "Cluster DS at " << fcGhz << " GHz, LOS " << los);
            NS_TEST_EXPECT_MSG_EQ_TOL(table->m_uLgDS,
                                      los ? -6.955 - 0.0963 * logLspFc : -6.28 - 0.204 * logLspFc,
                                      1e-9,
                                      "Mean lgDS at " << fcGhz << " GHz, LOS " << los);

            ObjectFactory antennaFactory("ns3::UniformPlanarArray");
            antennaFactory.Set("NumColumns", UintegerValue(1));
            antennaFactory.Set("NumRows", UintegerValue(1));
            channelModel->GetChannel(siteMob,
                                     utMob,
                                     antennaFactory.Create<PhasedArrayModel>(),
                                     antennaFactory.Create<PhasedArrayModel>());
            const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
                channelModel->GetParams(siteMob, utMob));
            // the sub-clusters of the two strongest clusters, in the order of the
            // cluster indices, are appended to the clusters
            const size_t numClusters = params->m_reducedClusterNumber;
            NS_TEST_ASSERT_MSG_EQ(params->m_delay.size(), numClusters + 4, "Number of delays");
            const auto [first, second] = std::minmax(params->m_cluster1st, params->m_cluster2nd);
            const std::vector<std::pair<uint16_t, double>> subClusters{{first, 1.28},
                                                                       {first, 2.56},
                                                                       {second, 1.28},
                                                                       {second, 2.56}};
            auto delay = params->m_delay.cbegin() + numClusters;
            for (const auto& [cluster, factor] : subClusters)
            {
                NS_TEST_EXPECT_MSG_EQ_TOL(*delay - params->m_delay[cluster],
                                          factor * expectedCds,
                                          1e-15,
                                          "Sub-cluster delay at " << fcGhz << " GHz, LOS " << los);
                delay++;
            }
        }
    }

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the removal of the weak clusters of TR 38.901 Sec. 7.5 Step 6. The
 * clusters more than 25 dB below the strongest one are removed, except for the
 * first cluster of the links with a LOS ray: the LOS ray is added to it, so it
 * must arrive with the zero delay of that cluster.
 */
class ThreeGppWeakClusterRemovalTest : public TestCase
{
  public:
    ThreeGppWeakClusterRemovalTest()
        : TestCase("Check that the first cluster of a LOS link is kept")
    {
    }

  private:
    void DoRun() override;

    /// Channel model exposing the removal of the weak clusters
    class ProbeModel : public ThreeGppChannelModel
    {
      public:
        using ThreeGppChannelModel::RemoveWeakClusters;
    };

    const uint32_t m_numLinks{2000}; ///< number of Indoor-Office LOS links
};

void
ThreeGppWeakClusterRemovalTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // The first and the third clusters are 30 dB below the second one
    using DoubleVector = MatrixBasedChannelModel::DoubleVector;
    const DoubleVector powers{0.001, 1, 0.001, 0.1};
    const DoubleVector delays{0, 10e-9, 20e-9, 30e-9};
    const DoubleVector shadowing{1, 2, 3, 4};
    const double kFactor = 0;
    auto table = Create<ThreeGppChannelModel::ParamsTable>();
    table->m_numOfCluster = powers.size();
    auto probe = CreateObject<ProbeModel>();
    for (const auto condition : {ChannelCondition::LOS, ChannelCondition::NLOS})
    {
        const bool los = condition == ChannelCondition::LOS;
        auto clusterPowers = powers;
        auto clusterDelays = delays;
        auto clusterShadowing = shadowing;
        double powerMax = 0;
        const auto powersForAngles = probe->RemoveWeakClusters(&clusterPowers,
                                                               &clusterDelays,
                                                               &clusterShadowing,
                                                               condition,
                                                               table,
                                                               kFactor,
                                                               &powerMax);
        const auto expectedDelays = los ? DoubleVector{delays[0], delays[1], delays[3]}
                                        : DoubleVector{delays[1], delays[3]};
        const auto expectedPowers = los ? DoubleVector{powers[0], powers[1], powers[3]}
                                        : DoubleVector{powers[1], powers[3]};
        const auto expectedShadowing = los ? DoubleVector{shadowing[0], shadowing[1], shadowing[3]}
                                           : DoubleVector{shadowing[1], shadowing[3]};
        NS_TEST_EXPECT_MSG_EQ((clusterDelays == expectedDelays), true, condition << " delays");
        NS_TEST_EXPECT_MSG_EQ((clusterShadowing == expectedShadowing),
                              true,
                              condition << " shadowing");
        NS_TEST_EXPECT_MSG_EQ((clusterPowers == expectedPowers), true, condition << " powers");
        NS_TEST_EXPECT_MSG_EQ(powersForAngles.size(),
                              expectedPowers.size(),
                              condition << " powers for the angles");
    }

    // The per cluster shadowing of the Indoor-Office LOS links has the largest
    // deviation (6 dB), so the first cluster of some of them is weak
    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Scenario", StringValue("InH-OfficeOpen"));
    channelModel->SetAttribute("Frequency", DoubleValue(6e9));
    channelModel->SetAttribute("ChannelConditionModel",
                               PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    channelModel->AssignStreams(1);
    ObjectFactory antennaFactory("ns3::UniformPlanarArray");
    antennaFactory.Set("NumColumns", UintegerValue(1));
    antennaFactory.Set("NumRows", UintegerValue(1));
    auto siteAntenna = antennaFactory.Create<PhasedArrayModel>();
    auto utAntenna = antennaFactory.Create<PhasedArrayModel>();
    NodeContainer site(1);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 3));
    site.Get(0)->AggregateObject(siteMob);
    NodeContainer uts(m_numLinks);
    uint32_t numWeak = 0;
    for (auto it = uts.Begin(); it != uts.End(); ++it)
    {
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(20, 0, 1));
        (*it)->AggregateObject(utMob);
        channelModel->GetChannel(siteMob, utMob, siteAntenna, utAntenna);
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(siteMob, utMob));
        NS_TEST_EXPECT_MSG_EQ(params->m_delay[0], 0, "The LOS ray has an excess delay");
        const auto& power = params->m_clusterPower;
        numWeak += power[0] < std::pow(10, -2.5) * *std::max_element(power.begin(), power.end());
    }
    NS_TEST_EXPECT_MSG_GT(numWeak, 0, "No link with a weak first cluster");

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the cluster powers of a channel update (TR 38.901 Sec. 7.6.3.2, Procedure
 * A) after the removal of weak clusters. The update recomputes the power of the
 * remaining clusters with their own shadowing, so the powers must barely change
 * when the terminal moves by a negligible distance.
 */
class ThreeGppClusterShadowingUpdateTest : public TestCase
{
  public:
    /**
     * Constructor.
     * @param scenario the ThreeGppChannelModel scenario
     * @param los whether the links are in LOS
     */
    ThreeGppClusterShadowingUpdateTest(const std::string& scenario, bool los);

  private:
    void DoRun() override;

    std::string m_scenario;            ///< the ThreeGppChannelModel scenario
    bool m_los;                        ///< whether the links are in LOS
    const uint32_t m_numLinks{300};    ///< number of links
    const double m_distance2d{20};     ///< 2D distance of the links in m
    const double m_displacement{1e-5}; ///< displacement of the terminals in m
    const double m_toleranceDb{0.1};   ///< tolerance of the cluster powers in dB
};

ThreeGppClusterShadowingUpdateTest::ThreeGppClusterShadowingUpdateTest(const std::string& scenario,
                                                                       bool los)
    : TestCase("Check the cluster powers of a channel update, " + scenario +
               (los ? " LOS" : " NLOS")),
      m_scenario(scenario),
      m_los(los)
{
}

void
ThreeGppClusterShadowingUpdateTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<ChannelConditionModel> condModel;
    if (m_los)
    {
        condModel = CreateObject<AlwaysLosChannelConditionModel>();
    }
    else
    {
        condModel = CreateObject<NeverLosChannelConditionModel>();
    }
    const Time updatePeriod = MilliSeconds(1);
    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Scenario", StringValue(m_scenario));
    channelModel->SetAttribute("Frequency", DoubleValue(6e9));
    channelModel->SetAttribute("UpdatePeriod", TimeValue(updatePeriod));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));
    channelModel->AssignStreams(1);
    ObjectFactory antennaFactory("ns3::UniformPlanarArray");
    antennaFactory.Set("NumColumns", UintegerValue(1));
    antennaFactory.Set("NumRows", UintegerValue(1));
    auto siteAntenna = antennaFactory.Create<PhasedArrayModel>();
    auto utAntenna = antennaFactory.Create<PhasedArrayModel>();

    NodeContainer site(1);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, m_scenario == "UMa" ? 25 : 3));
    site.Get(0)->AggregateObject(siteMob);
    NodeContainer uts(m_numLinks);
    std::vector<MatrixBasedChannelModel::DoubleVector> initialPowers;
    uint32_t numRemoved = 0;
    for (auto it = uts.Begin(); it != uts.End(); ++it)
    {
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(m_distance2d, 0, 1.5));
        (*it)->AggregateObject(utMob);
        channelModel->GetChannel(siteMob, utMob, siteAntenna, utAntenna);
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(siteMob, utMob));
        initialPowers.push_back(params->m_clusterPower);
        const auto table =
            channelModel->GetThreeGppTable(siteMob,
                                           utMob,
                                           condModel->GetChannelCondition(siteMob, utMob));
        numRemoved += params->m_reducedClusterNumber < table->m_numOfCluster;
    }
    NS_TEST_EXPECT_MSG_GT(numRemoved, 0, "No link with removed clusters");

    Simulator::Stop(2 * updatePeriod);
    Simulator::Run();
    auto initialPower = initialPowers.cbegin();
    for (auto it = uts.Begin(); it != uts.End(); ++it, ++initialPower)
    {
        auto utMob = (*it)->GetObject<MobilityModel>();
        utMob->SetPosition(Vector(m_distance2d + m_displacement, 0, 1.5));
        channelModel->GetChannel(siteMob, utMob, siteAntenna, utAntenna);
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(siteMob, utMob));
        NS_TEST_ASSERT_MSG_EQ(params->m_generatedTime, Simulator::Now(), "Channel not updated");
        // relative to the strongest cluster, as the update normalizes the powers
        // without the ones of the removed clusters
        const auto strongest =
            std::distance(initialPower->cbegin(),
                          std::max_element(initialPower->cbegin(), initialPower->cend()));
        for (size_t n = 0; n < params->m_reducedClusterNumber; n++)
        {
            const double before = (*initialPower)[n] / (*initialPower)[strongest];
            const double after = params->m_clusterPower[n] / params->m_clusterPower[strongest];
            NS_TEST_EXPECT_MSG_EQ_TOL(10 * std::log10(after / before),
                                      0,
                                      m_toleranceDb,
                                      "Power of cluster " << n << " changed");
        }
    }

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test a channel model used in two simulations. The channel of a link is kept
 * during a simulation, but the node ids are reused after Simulator::Destroy(), so
 * the second simulation must generate new ones.
 */
class ThreeGppChannelModelReuseTest : public TestCase
{
  public:
    ThreeGppChannelModelReuseTest()
        : TestCase("Check that the channels are generated again after Simulator::Destroy")
    {
    }

  private:
    void DoRun() override;

    /**
     * Generate the channels of a new simulation, and destroy it.
     *
     * @param channelModel The channel model.
     * @return The delay spread of each link.
     */
    std::vector<double> RunSimulation(Ptr<ThreeGppChannelModel> channelModel);

    const uint32_t m_numLinks{20}; ///< number of links
};

std::vector<double>
ThreeGppChannelModelReuseTest::RunSimulation(Ptr<ThreeGppChannelModel> channelModel)
{
    ObjectFactory antennaFactory("ns3::UniformPlanarArray");
    antennaFactory.Set("NumColumns", UintegerValue(1));
    antennaFactory.Set("NumRows", UintegerValue(1));
    auto siteAntenna = antennaFactory.Create<PhasedArrayModel>();
    auto utAntenna = antennaFactory.Create<PhasedArrayModel>();
    NodeContainer site(1);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, 25));
    site.Get(0)->AggregateObject(siteMob);
    NodeContainer uts(m_numLinks);
    std::vector<double> delaySpreads;
    for (auto it = uts.Begin(); it != uts.End(); ++it)
    {
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(200, 0, 1.5));
        (*it)->AggregateObject(utMob);
        channelModel->GetChannel(siteMob, utMob, siteAntenna, utAntenna);
        const auto params = channelModel->GetParams(siteMob, utMob);
        delaySpreads.push_back(
            DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(params)->m_DS);
        channelModel->GetChannel(siteMob, utMob, siteAntenna, utAntenna);
        NS_TEST_EXPECT_MSG_EQ(channelModel->GetParams(siteMob, utMob),
                              params,
                              "The channel is not kept");
    }
    Simulator::Destroy();
    return delaySpreads;
}

void
ThreeGppChannelModelReuseTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("ChannelConditionModel",
                               PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    const auto first = RunSimulation(channelModel);
    const auto second = RunSimulation(channelModel);
    // the delay spread of every link is a new continuous random value
    auto it = second.cbegin();
    for (const double delaySpread : first)
    {
        NS_TEST_EXPECT_MSG_NE(delaySpread, *it, "A channel of the first simulation was reused");
        it++;
    }
}

/**
 * @ingroup spectrum-tests
 *
 * Test case that the fixed ray-to-subcluster mapping of the two strongest
 * clusters follows Table 7.5-5 of 3GPP TR 38.901: sub-cluster 2 holds rays
 * 9-12, 17, 18 and sub-cluster 3 rays 13-16 (1-based ray numbers).
 *
 * With single-element isotropic arrays at both ends, every per-ray channel
 * coefficient of (7.5-22) collapses to sqrt(Pn/M) * exp(j Phi_theta_theta),
 * with the initial phase taken from the channel parameters: each sub-cluster
 * entry of the channel matrix can be recomputed by hand from the generated
 * parameters and compared against the matrix produced by the model.
 */
class ThreeGppSubClusterMappingTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppSubClusterMappingTest();

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;
};

ThreeGppSubClusterMappingTest::ThreeGppSubClusterMappingTest()
    : TestCase("Check the Table 7.5-5 ray-to-subcluster mapping against manually computed values")
{
}

void
ThreeGppSubClusterMappingTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // NLOS keeps the LOS ray out of the first tap, so every matrix entry is a
    // pure sum of ray phasors.
    Ptr<ChannelConditionModel> condModel = CreateObject<NeverLosChannelConditionModel>();
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));

    NodeContainer nodes;
    nodes.Create(2);
    Ptr<MobilityModel> aMob = CreateObject<ConstantPositionMobilityModel>();
    aMob->SetPosition(Vector(0.0, 0.0, 25.0));
    nodes.Get(0)->AggregateObject(aMob);
    Ptr<MobilityModel> bMob = CreateObject<ConstantPositionMobilityModel>();
    bMob->SetPosition(Vector(70.0, 20.0, 1.5));
    nodes.Get(1)->AggregateObject(bMob);

    auto makeAntenna = []() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(1),
            "NumRows",
            UintegerValue(1),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };
    Ptr<PhasedArrayModel> aAntenna = makeAntenna();
    Ptr<PhasedArrayModel> bAntenna = makeAntenna();
    // The manual computation below drops the element steering phases, which
    // requires the single element of both arrays to sit at the origin.
    NS_TEST_ASSERT_MSG_EQ(aAntenna->GetElementLocation(0).GetLength(),
                          0.0,
                          "The single array element is expected at the origin");

    auto channelMatrix = channelModel->GetChannel(aMob, bMob, aAntenna, bAntenna);
    const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
        channelModel->GetParams(aMob, bMob));
    NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");

    const uint16_t nClusters = params->m_reducedClusterNumber;
    const uint8_t nRays = 20; // UMa, Table 7.5-6
    // 1-based Table 7.5-5 ray numbers of the three sub-clusters, as 0-based
    // ray indices.
    const std::vector<std::vector<uint8_t>> subClusterRays = {
        {0, 1, 2, 3, 4, 5, 6, 7, 18, 19},
        {8, 9, 10, 11, 16, 17},
        {12, 13, 14, 15},
    };

    // The sub-cluster pages are appended in cluster-index order.
    std::vector<uint16_t> strongestClusters;
    for (uint16_t n = 0; n < nClusters; n++)
    {
        if (n == params->m_cluster1st || n == params->m_cluster2nd)
        {
            strongestClusters.push_back(n);
        }
    }
    NS_TEST_ASSERT_MSG_GT(strongestClusters.size(), 0, "No strongest cluster found");

    uint16_t subClusterPage = nClusters;
    for (const auto n : strongestClusters)
    {
        const double scale = std::sqrt(params->m_clusterPower[n] / nRays);
        for (uint8_t sc = 0; sc < 3; sc++)
        {
            std::complex<double> expected(0.0, 0.0);
            for (const auto m : subClusterRays[sc])
            {
                expected += std::polar(1.0, params->m_clusterPhase[n][m][0]);
            }
            expected *= scale;
            // Sub-cluster 1 replaces the cluster page; 2 and 3 are appended.
            const uint16_t page = (sc == 0) ? n : subClusterPage + sc - 1;
            const std::complex<double> actual = channelMatrix->m_channel(0, 0, page);
            NS_TEST_ASSERT_MSG_EQ_TOL(actual.real(),
                                      expected.real(),
                                      1e-9 + 1e-6 * std::abs(expected),
                                      "Sub-cluster " << +sc + 1 << " of cluster " << +n
                                                     << " does not match the Table 7.5-5 mapping");
            NS_TEST_ASSERT_MSG_EQ_TOL(actual.imag(),
                                      expected.imag(),
                                      1e-9 + 1e-6 * std::abs(expected),
                                      "Sub-cluster " << +sc + 1 << " of cluster " << +n
                                                     << " does not match the Table 7.5-5 mapping");
        }
        subClusterPage += 2;
    }

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case that the blockage attenuation of the LOS ray scales the amplitude
 * by 10^(-A/20) for an attenuation of A dB.
 *
 * With LosRayOnly enabled and single-element isotropic arrays, the only
 * channel matrix entry is the LOS ray of (7.5-29), whose magnitude is exactly
 * the blockage amplitude attenuation: it can be compared against the value
 * manually computed from the per-cluster attenuation stored in the channel
 * parameters.
 */
class ThreeGppLosBlockageAttenuationTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppLosBlockageAttenuationTest();

  private:
    /**
     * Build the test scenario
     */
    void DoRun() override;
};

ThreeGppLosBlockageAttenuationTest::ThreeGppLosBlockageAttenuationTest()
    : TestCase("Check the LOS ray blockage attenuation against manually computed values")
{
}

void
ThreeGppLosBlockageAttenuationTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    Ptr<ChannelConditionModel> condModel = CreateObject<AlwaysLosChannelConditionModel>();
    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(30e9));
    channelModel->SetAttribute("Scenario", StringValue("UMa"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));
    channelModel->SetAttribute("LosRayOnly", BooleanValue(true));
    channelModel->SetAttribute("Blockage", BooleanValue(true));

    auto makeAntenna = []() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(1),
            "NumRows",
            UintegerValue(1),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };

    constexpr uint32_t numUes = 20;
    NodeContainer nodes;
    nodes.Create(1 + numUes);
    Ptr<MobilityModel> siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0.0, 0.0, 25.0));
    nodes.Get(0)->AggregateObject(siteMob);
    Ptr<PhasedArrayModel> siteAntenna = makeAntenna();

    uint32_t numAttenuatedLinks = 0;
    for (uint32_t u = 0; u < numUes; u++)
    {
        Ptr<MobilityModel> ueMob = CreateObject<ConstantPositionMobilityModel>();
        ueMob->SetPosition(Vector(20.0 + 10.0 * (u % 5), 15.0 + 25.0 * (u / 5), 1.5));
        nodes.Get(1 + u)->AggregateObject(ueMob);

        auto channelMatrix = channelModel->GetChannel(siteMob, ueMob, siteAntenna, makeAntenna());
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(siteMob, ueMob));
        NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");

        const double attenuationDb = params->m_attenuation_dB[0];
        numAttenuatedLinks += attenuationDb > 0.5;
        const double expected = std::pow(10.0, -attenuationDb / 20.0);
        NS_TEST_ASSERT_MSG_EQ_TOL(std::abs(channelMatrix->m_channel(0, 0, 0)),
                                  expected,
                                  1e-9 + 1e-6 * expected,
                                  "The LOS ray amplitude should be attenuated by 10^(-A/20) for "
                                  "a blockage attenuation of A dB");
    }
    // The check above is trivially satisfied by unblocked links: require that
    // the deployment actually produced blocked ones.
    NS_TEST_ASSERT_MSG_GT(numAttenuatedLinks,
                          0,
                          "No link was attenuated by the blockage model; the test needs at least "
                          "one to exercise the LOS attenuation scaling");

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test case for ThreeGppChannelModel::WrapAngles: an inclination outside
 * [0, pi] must be reflected into it (2 pi - theta) with the azimuth kept, as in
 * TR 38.901 Sec. 7.5 Step 7, so a ray just past the nadir stays near the nadir
 * and a negative inclination stays near the zenith.
 */
class ThreeGppChannelWrapAnglesTest : public TestCase
{
  public:
    ThreeGppChannelWrapAnglesTest();

  private:
    void DoRun() override;
};

ThreeGppChannelWrapAnglesTest::ThreeGppChannelWrapAnglesTest()
    : TestCase("Check the wrapping of azimuth and inclination angles")
{
}

void
ThreeGppChannelWrapAnglesTest::DoRun()
{
    const double tol = 1e-9;
    // In range: unchanged.
    auto [az, incl] = ThreeGppChannelModel::WrapAngles(0.3, 1.0);
    NS_TEST_ASSERT_MSG_EQ_TOL(az, 0.3, tol, "azimuth changed inside the range");
    NS_TEST_ASSERT_MSG_EQ_TOL(incl, 1.0, tol, "inclination changed inside the range");
    // Just past the nadir: stays just above the nadir, at the same azimuth.
    std::tie(az, incl) = ThreeGppChannelModel::WrapAngles(0.3, M_PI + 0.2);
    NS_TEST_ASSERT_MSG_EQ_TOL(incl, M_PI - 0.2, tol, "inclination past the nadir");
    NS_TEST_ASSERT_MSG_EQ_TOL(az, 0.3, tol, "azimuth past the nadir");
    // Just above the zenith (negative inclination): stays near the zenith.
    std::tie(az, incl) = ThreeGppChannelModel::WrapAngles(0.3, -0.2);
    NS_TEST_ASSERT_MSG_EQ_TOL(incl, 0.2, tol, "negative inclination");
    NS_TEST_ASSERT_MSG_EQ_TOL(az, 0.3, tol, "azimuth of a negative inclination");
    // Azimuth wraps into [0, 2 pi).
    std::tie(az, incl) = ThreeGppChannelModel::WrapAngles(-0.3, 1.0);
    NS_TEST_ASSERT_MSG_EQ_TOL(az, 2 * M_PI - 0.3, tol, "negative azimuth");
}

/**
 * @ingroup spectrum-tests
 *
 * Test that the RMa ZOD offset of TR 38.901 Table 7.5-9, given through
 * arctangents, is converted from radians to degrees, as required by
 * Equation 7.5-19, for the NLOS and O2I links.
 */
class ThreeGppRmaZodOffsetTest : public TestCase
{
  public:
    ThreeGppRmaZodOffsetTest()
        : TestCase("Check the unit of the RMa ZOD offset")
    {
    }

  private:
    void DoRun() override
    {
        auto channelModel = CreateObject<ThreeGppChannelModel>();
        channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
        channelModel->SetAttribute("Scenario", StringValue("RMa"));
        channelModel->SetAttribute("ChannelConditionModel",
                                   PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));

        NodeContainer nodes(2);
        auto siteMob = CreateObject<ConstantPositionMobilityModel>();
        siteMob->SetPosition(Vector(0, 0, 35));
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(500, 0, 1.5));
        nodes.Get(0)->AggregateObject(siteMob);
        nodes.Get(1)->AggregateObject(utMob);

        const double expectedDeg = (std::atan((35 - 3.5) / 500.0) - std::atan((35 - 1.5) / 500.0)) *
                                   180 / M_PI; // about -0.23 degrees
        for (auto o2i : {ChannelCondition::O2O, ChannelCondition::O2I})
        {
            auto cond = CreateObject<ChannelCondition>(ChannelCondition::NLOS, o2i);
            NS_TEST_EXPECT_MSG_EQ_TOL(
                channelModel->GetThreeGppTable(siteMob, utMob, cond)->m_offsetZOD,
                expectedDeg,
                1e-9,
                "The RMa ZOD offset should be in degrees");
        }
        Simulator::Destroy();
    }
};

/**
 * @ingroup spectrum-tests
 *
 * Test the mean ZSD of the UMi links of TR 38.901 Table 7.5-8, which depends on
 * the heights of the BS and the UT, with the UT below, at and above the height of
 * the BS, and with either end as the first one of the link. The BS is the end
 * with a site net device, at any height.
 */
class ThreeGppUmiZsdHeightTest : public TestCase
{
  public:
    ThreeGppUmiZsdHeightTest()
        : TestCase("Check the mean ZSD of UMi links with the UT above the BS")
    {
    }

  private:
    void DoRun() override;

    /**
     * Check the mean ZSD of the links of a BS.
     *
     * @param hBs The BS height in m.
     */
    void CheckLinks(double hBs);

    Ptr<ThreeGppChannelModel> m_channelModel; ///< the channel model
    const double m_distance2d{100};           ///< 2D distance of the link in m
};

void
ThreeGppUmiZsdHeightTest::CheckLinks(double hBs)
{
    NodeContainer nodes(2);
    auto siteMob = CreateObject<ConstantPositionMobilityModel>();
    siteMob->SetPosition(Vector(0, 0, hBs));
    nodes.Get(0)->AggregateObject(siteMob);
    nodes.Get(0)->AddDevice(CreateObject<SimpleNetDevice>());
    auto utMob = CreateObject<ConstantPositionMobilityModel>();
    nodes.Get(1)->AggregateObject(utMob);
    for (const double hUt : {1.5, 7.5, 10.0, 13.5, 22.5})
    {
        utMob->SetPosition(Vector(m_distance2d, 0, hUt));
        const double expectedLos =
            std::max(-0.21, -14.8 * m_distance2d / 1000 + 0.01 * std::abs(hUt - hBs) + 0.83);
        const double expectedNlos =
            std::max(-0.5, -3.1 * m_distance2d / 1000 + 0.01 * std::max(hUt - hBs, 0.0) + 0.2);
        // Note 5: the O2I links use the parameters of their outdoor LOS state
        for (const auto o2i : {ChannelCondition::O2O, ChannelCondition::O2I})
        {
            for (const auto& [los, expected] : {std::pair{ChannelCondition::LOS, expectedLos},
                                                std::pair{ChannelCondition::NLOS, expectedNlos}})
            {
                auto cond = CreateObject<ChannelCondition>(los, o2i);
                NS_TEST_EXPECT_MSG_EQ_TOL(
                    m_channelModel->GetThreeGppTable(siteMob, utMob, cond)->m_uLgZSD,
                    expected,
                    1e-9,
                    "Mean lgZSD, BS first, " << los << ", BS at " << hBs << " m, UT at " << hUt
                                             << " m");
                NS_TEST_EXPECT_MSG_EQ_TOL(
                    m_channelModel->GetThreeGppTable(utMob, siteMob, cond)->m_uLgZSD,
                    expected,
                    1e-9,
                    "Mean lgZSD, UT first, " << los << ", BS at " << hBs << " m, UT at " << hUt
                                             << " m");
            }
        }
    }
}

void
ThreeGppUmiZsdHeightTest::DoRun()
{
    auto conditionModel = CreateObject<AlwaysLosChannelConditionModel>();
    conditionModel->SetAttribute("SiteNetDeviceTypes", StringValue("ns3::SimpleNetDevice"));
    m_channelModel = CreateObject<ThreeGppChannelModel>();
    m_channelModel->SetAttribute("Frequency", DoubleValue(3.5e9));
    m_channelModel->SetAttribute("Scenario", StringValue("UMi-StreetCanyon"));
    m_channelModel->SetAttribute("ChannelConditionModel", PointerValue(conditionModel));

    for (const double hBs : {6.0, 9.9, 10.0, 12.0, 15.0})
    {
        CheckLinks(hBs);
    }

    m_channelModel = nullptr;
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the fast fading parameters of the V2V Highway links in NLOS. TR 37.885
 * Table 6.2.3-1 does not define them, so they must be the ones of the NLOS
 * column of the Urban scenario.
 */
class ThreeGppV2vHighwayNlosTableTest : public TestCase
{
  public:
    ThreeGppV2vHighwayNlosTableTest()
        : TestCase("Check the parameters of the V2V Highway NLOS links")
    {
    }

  private:
    void DoRun() override;
};

void
ThreeGppV2vHighwayNlosTableTest::DoRun()
{
    const double fcGhz = 5.9;
    auto channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(fcGhz * 1e9));
    channelModel->SetAttribute("ChannelConditionModel",
                               PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    auto aMob = CreateObject<ConstantPositionMobilityModel>();
    aMob->SetPosition(Vector(0, 0, 1.6));
    auto bMob = CreateObject<ConstantPositionMobilityModel>();
    bMob->SetPosition(Vector(100, 0, 1.6));
    auto cond = CreateObject<ChannelCondition>(ChannelCondition::NLOS, ChannelCondition::O2O);
    channelModel->SetAttribute("Scenario", StringValue("V2V-Highway"));
    const auto table = channelModel->GetThreeGppTable(aMob, bMob, cond);
    channelModel->SetAttribute("Scenario", StringValue("V2V-Urban"));
    const auto urbanTable = channelModel->GetThreeGppTable(aMob, bMob, cond);

    // TR 37.885 Table 6.2.3-1, Urban NLOS
    const double logFc = std::log10(1 + fcGhz);
    const std::vector<std::tuple<std::string, double, double>> parameters{
        {"lgDS mean", table->m_uLgDS, -0.3 * logFc - 7},
        {"lgDS std", table->m_sigLgDS, 0.28},
        {"lgASD mean", table->m_uLgASD, -0.08 * logFc + 1.81},
        {"lgASD std", table->m_sigLgASD, 0.05 * logFc + 0.3},
        {"lgASA mean", table->m_uLgASA, -0.08 * logFc + 1.81},
        {"lgASA std", table->m_sigLgASA, 0.05 * logFc + 0.3},
        {"lgZSA mean", table->m_uLgZSA, -0.04 * logFc + 0.92},
        {"lgZSA std", table->m_sigLgZSA, -0.07 * logFc + 0.41},
        {"lgZSD mean", table->m_uLgZSD, -0.04 * logFc + 0.92},
        {"lgZSD std", table->m_sigLgZSD, -0.07 * logFc + 0.41},
        {"delay scaling", table->m_rTau, 2.1},
        {"XPR mean", table->m_uXpr, 8},
        {"XPR std", table->m_sigXpr, 3},
        {"clusters", table->m_numOfCluster, 19},
        {"rays per cluster", table->m_raysPerCluster, 20},
        {"cluster DS in ns", table->m_cDS * 1e9, 11},
        {"cluster ASD", table->m_cASD, 22},
        {"cluster ASA", table->m_cASA, 22},
        {"cluster ZSA", table->m_cZSA, 7},
        {"cluster ZSD", table->m_cZSD, 7},
        {"cluster shadowing std", table->m_perClusterShadowingStd, 4},
    };
    for (const auto& [name, value, expected] : parameters)
    {
        NS_TEST_EXPECT_MSG_EQ_TOL(value, expected, 1e-9, "V2V Highway NLOS " << name);
    }
    for (size_t row = 0; row < std::size(table->m_sqrtC); row++)
    {
        for (size_t column = 0; column < std::size(table->m_sqrtC[row]); column++)
        {
            NS_TEST_EXPECT_MSG_EQ(table->m_sqrtC[row][column],
                                  urbanTable->m_sqrtC[row][column],
                                  "V2V Highway NLOS cross-correlations");
        }
    }
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the K-factor of indoor LOS links. The LOS and O2I states are drawn
 * independently, so an indoor link can be LOS. Scenarios without an O2I column
 * in TR 38.901 Table 7.5-6, such as V2V-Urban, load the LOS column for it, so
 * the K-factor of such a link must be drawn.
 */
class ThreeGppIndoorLosLspOrderingTest : public TestCase
{
  public:
    ThreeGppIndoorLosLspOrderingTest()
        : TestCase("Check the K-factor of indoor LOS links without an O2I column")
    {
    }

  private:
    void DoRun() override;
};

void
ThreeGppIndoorLosLspOrderingTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // Every link is O2I, and LOS below the 18 m breakpoint of the UMa LOS probability.
    Ptr<ChannelConditionModel> condModel = CreateObject<ThreeGppUmaChannelConditionModel>();
    condModel->SetAttribute("O2iThreshold", DoubleValue(1.0));

    Ptr<ThreeGppChannelModel> channelModel = CreateObject<ThreeGppChannelModel>();
    channelModel->SetAttribute("Frequency", DoubleValue(5.9e9));
    channelModel->SetAttribute("Scenario", StringValue("V2V-Urban"));
    channelModel->SetAttribute("ChannelConditionModel", PointerValue(condModel));

    auto makeAntenna = []() {
        return CreateObjectWithAttributes<UniformPlanarArray>(
            "NumColumns",
            UintegerValue(1),
            "NumRows",
            UintegerValue(1),
            "AntennaElement",
            PointerValue(CreateObject<IsotropicAntennaModel>()));
    };

    constexpr uint32_t nUes = 8;
    NodeContainer nodes;
    nodes.Create(1 + nUes);
    Ptr<MobilityModel> txMob = CreateObject<ConstantPositionMobilityModel>();
    txMob->SetPosition(Vector(0.0, 0.0, 1.5));
    nodes.Get(0)->AggregateObject(txMob);
    Ptr<PhasedArrayModel> txAntenna = makeAntenna();

    bool anyKFactor = false;
    for (uint32_t i = 0; i < nUes; i++)
    {
        Ptr<MobilityModel> rxMob = CreateObject<ConstantPositionMobilityModel>();
        rxMob->SetPosition(Vector(5.0 + i, 2.0, 1.5));
        nodes.Get(1 + i)->AggregateObject(rxMob);
        channelModel->GetChannel(txMob, rxMob, txAntenna, makeAntenna());
        const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channelModel->GetParams(txMob, rxMob));
        NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
        NS_TEST_ASSERT_MSG_EQ(params->m_losCondition,
                              ChannelCondition::LOS,
                              "The link should be LOS");
        NS_TEST_ASSERT_MSG_EQ(params->m_o2iCondition,
                              ChannelCondition::O2I,
                              "The link should be O2I");
        anyKFactor |= params->m_K_factor != 0.0;
    }
    NS_TEST_ASSERT_MSG_EQ(anyKFactor,
                          true,
                          "The K-factor of indoor LOS links must be drawn from the LOS column");

    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * Test the LOS ray of NLOSv links. The channel of an NLOSv link follows the
 * procedure of LOS links (TR 37.885 Sec. 6.2.3), so the first cluster is
 * rotated to the LOS direction (TR 38.901 Equations 7.5-12 and 7.5-17).
 */
class ThreeGppNlosvLosRayTest : public TestCase
{
  public:
    ThreeGppNlosvLosRayTest()
        : TestCase("Check the LOS ray of NLOSv links")
    {
    }

  private:
    void DoRun() override
    {
        RngSeedManager::SetSeed(1);
        RngSeedManager::SetRun(1);

        auto channelModel = CreateObject<ThreeGppChannelModel>();
        channelModel->SetAttribute("Frequency", DoubleValue(5.9e9));
        channelModel->SetAttribute("Scenario", StringValue("V2V-Highway"));
        channelModel->SetAttribute(
            "ChannelConditionModel",
            PointerValue(CreateObject<NeverLosVehicleChannelConditionModel>()));

        constexpr uint32_t nLinks = 4;
        NodeContainer nodes(1 + nLinks);
        auto txMob = CreateObject<ConstantPositionMobilityModel>();
        txMob->SetPosition(Vector(0.0, 0.0, 1.5));
        nodes.Get(0)->AggregateObject(txMob);
        for (uint32_t i = 0; i < nLinks; i++)
        {
            auto rxMob = CreateObject<ConstantPositionMobilityModel>();
            rxMob->SetPosition(Vector(20.0 + 10 * i, 0.0, 1.5));
            nodes.Get(1 + i)->AggregateObject(rxMob);
            channelModel->GetChannel(txMob,
                                     rxMob,
                                     CreateIsotropicArray(1, 1),
                                     CreateIsotropicArray(1, 1));
            const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
                channelModel->GetParams(txMob, rxMob));
            NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");
            NS_TEST_ASSERT_MSG_EQ(params->m_losCondition,
                                  ChannelCondition::NLOSv,
                                  "The link should be NLOSv");
            NS_TEST_EXPECT_MSG_NE(params->m_K_factor, 0.0, "The K-factor should be drawn");
            // the transmitter looks along +x (0 degrees), the receiver along -x
            const double aod = params->m_angle[MatrixBasedChannelModel::AOD_INDEX][0];
            const double aoa = params->m_angle[MatrixBasedChannelModel::AOA_INDEX][0];
            NS_TEST_EXPECT_MSG_EQ_TOL(std::cos(DegreesToRadians(aod)),
                                      1.0,
                                      1e-9,
                                      "The first cluster should depart along the LOS");
            NS_TEST_EXPECT_MSG_EQ_TOL(std::cos(DegreesToRadians(aoa)),
                                      -1.0,
                                      1e-9,
                                      "The first cluster should arrive along the LOS");
        }
        Simulator::Destroy();
    }
};

/**
 * @ingroup spectrum-tests
 *
 * A Procedure A update (TR 38.901 Sec. 7.6.3.2) moves the rays of a cluster
 * with the cluster: every ray keeps its offset from its own cluster mean, on the
 * arrival and on the departure side.
 */
class ThreeGppRayShiftTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param los whether the link is LOS
     */
    explicit ThreeGppRayShiftTest(bool los);

  private:
    void DoRun() override;

    /// Offsets of the rays from their cluster mean, in degrees, of the AOA, ZOA, AOD and ZOD
    using Offsets = std::array<std::vector<std::vector<double>>, 4>;

    /**
     * Compute the offset of every ray from its cluster mean.
     *
     * @param p The channel parameters.
     * @return The offsets, in degrees, per direction, cluster and ray.
     */
    static Offsets GetRayOffsets(Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> p);

    /**
     * Check whether a ray arrives or departs within 2 degrees of a pole, where
     * its azimuth is ill-defined.
     *
     * @param p The channel parameters.
     * @param n The cluster index.
     * @param m The ray index.
     * @return True if the ZOA or ZOD of the ray is within 2 degrees of a pole.
     */
    static bool IsNearPole(Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> p,
                           size_t n,
                           size_t m);

    bool m_los; ///< whether the link is LOS
};

ThreeGppRayShiftTest::ThreeGppRayShiftTest(bool los)
    : TestCase(std::string("A channel update keeps every ray on its cluster, ") +
               (los ? "LOS" : "NLOS")),
      m_los(los)
{
}

ThreeGppRayShiftTest::Offsets
ThreeGppRayShiftTest::GetRayOffsets(Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> p)
{
    Offsets out;
    const std::array<const MatrixBasedChannelModel::Double2DVector*, 4> rays{&p->m_rayAoaRadian,
                                                                             &p->m_rayZoaRadian,
                                                                             &p->m_rayAodRadian,
                                                                             &p->m_rayZodRadian};
    const std::array<uint8_t, 4> dir{MatrixBasedChannelModel::AOA_INDEX,
                                     MatrixBasedChannelModel::ZOA_INDEX,
                                     MatrixBasedChannelModel::AOD_INDEX,
                                     MatrixBasedChannelModel::ZOD_INDEX};
    for (size_t k = 0; k < rays.size(); ++k)
    {
        for (size_t n = 0; n < p->m_reducedClusterNumber; ++n)
        {
            std::vector<double> row;
            for (double r : (*rays[k])[n])
            {
                row.push_back(std::remainder(RadiansToDegrees(r) - p->m_angle[dir[k]][n], 360.0));
            }
            out[k].push_back(row);
        }
    }
    return out;
}

bool
ThreeGppRayShiftTest::IsNearPole(Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> p,
                                 size_t n,
                                 size_t m)
{
    constexpr double poleMarginDeg = 2.0;
    const std::array<double, 2> zenithDeg{RadiansToDegrees(p->m_rayZoaRadian[n][m]),
                                          RadiansToDegrees(p->m_rayZodRadian[n][m])};
    return std::any_of(zenithDeg.begin(), zenithDeg.end(), [](double deg) {
        return deg < poleMarginDeg || deg > 180.0 - poleMarginDeg;
    });
}

void
ThreeGppRayShiftTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    auto channel = CreateObject<ThreeGppChannelModel>();
    channel->SetAttribute("Frequency", DoubleValue(4e9));
    channel->SetAttribute("Scenario", StringValue("UMa"));
    channel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(10)));
    if (m_los)
    {
        channel->SetAttribute("ChannelConditionModel",
                              PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    }
    else
    {
        channel->SetAttribute("ChannelConditionModel",
                              PointerValue(CreateObject<NeverLosChannelConditionModel>()));
    }
    channel->AssignStreams(1);

    auto site = CreateObject<ConstantPositionMobilityModel>();
    site->SetPosition(Vector(0.0, 0.0, 25.0));
    CreateObject<Node>()->AggregateObject(site);
    // The update moves the clusters with the terminal velocity (7.6-10, 7.6-11).
    auto term = CreateObject<ConstantVelocityMobilityModel>();
    term->SetPosition(Vector(80.0, 40.0, 1.5));
    term->SetVelocity(Vector(24.0, 18.0, 0.0));
    CreateObject<Node>()->AggregateObject(term);
    auto siteAnt = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                  UintegerValue(2),
                                                                  "NumColumns",
                                                                  UintegerValue(2));
    auto termAnt = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                  UintegerValue(1),
                                                                  "NumColumns",
                                                                  UintegerValue(2));

    // Offset of every ray from its cluster mean, in degrees, per direction. The
    // terminal covers 0.33 m before the update: an update (Procedure A), not a
    // new realization.
    Offsets before;
    MatrixBasedChannelModel::Double2DVector anglesBefore;
    Ptr<const ThreeGppChannelModel::ThreeGppChannelParams> after;
    Simulator::Schedule(MilliSeconds(1), [&]() {
        channel->GetChannel(site, term, siteAnt, termAnt);
        auto p = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channel->GetParams(site, term));
        before = GetRayOffsets(p);
        anglesBefore = p->m_angle;
    });
    Simulator::Schedule(MilliSeconds(12), [&]() {
        channel->GetChannel(site, term, siteAnt, termAnt);
        after = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channel->GetParams(site, term));
    });
    Simulator::Stop(MilliSeconds(20));
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_ASSERT_MSG_NE(after, nullptr, "no channel parameters after the update");
    const Offsets now = GetRayOffsets(after);
    NS_TEST_ASSERT_MSG_EQ(now[0].size(), before[0].size(), "the update changed the clusters");
    uint32_t checked = 0;
    uint32_t moved = 0;
    double worst = 0.0;
    for (size_t k = 0; k < 4; ++k)
    {
        for (size_t n = 0; n < now[k].size(); ++n)
        {
            for (size_t m = 0; m < now[k][n].size(); ++m)
            {
                if (IsNearPole(after, n, m))
                {
                    continue;
                }
                ++checked;
                const double d = std::abs(std::remainder(now[k][n][m] - before[k][n][m], 360.0));
                worst = std::max(worst, d);
                moved += d > 1e-6;
            }
        }
    }
    NS_TEST_ASSERT_MSG_GT(checked, 0, "no ray to check");
    double clusterMove = 0.0;
    for (size_t k = 0; k < anglesBefore.size(); ++k)
    {
        for (size_t n = 0; n < after->m_reducedClusterNumber; ++n)
        {
            clusterMove =
                std::max(clusterMove, std::abs(after->m_angle[k][n] - anglesBefore[k][n]));
        }
    }
    NS_TEST_ASSERT_MSG_GT(clusterMove, 0.0, "the update did not move the clusters");
    NS_TEST_EXPECT_MSG_EQ(moved,
                          0,
                          "rays left their cluster mean in the update (largest offset change "
                              << worst << " deg)");
}

/**
 * @ingroup spectrum-tests
 *
 * A channel matrix built from either end of a link is the transpose of the
 * one built from the other, also between dual-polarized arrays. The cross-
 * polarized phases of a ray (7.5-28) belong to the direction the parameters
 * were drawn in, so built the other way they trade places. They did not, so
 * an update triggered by the terminal's transmission redrew the cross-
 * polarized part of the channel.
 */
class ThreeGppDualPolarizedReciprocityTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param los whether the link is LOS
     */
    explicit ThreeGppDualPolarizedReciprocityTest(bool los);

  private:
    void DoRun() override;
    bool m_los; ///< whether the link is LOS

    /// Exposes the matrix generation of the model.
    class Replay : public ThreeGppChannelModel
    {
      public:
        /// @copydoc ns3::ThreeGppChannelModel::GetNewChannel
        using ThreeGppChannelModel::GetNewChannel;
        /// @copydoc ns3::ThreeGppChannelModel::GetThreeGppTable
        using ThreeGppChannelModel::GetThreeGppTable;
    };
};

ThreeGppDualPolarizedReciprocityTest::ThreeGppDualPolarizedReciprocityTest(bool los)
    : TestCase(std::string("A dual-polarized channel built from either end is the transpose, ") +
               (los ? "LOS" : "NLOS")),
      m_los(los)
{
}

void
ThreeGppDualPolarizedReciprocityTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    auto channel = CreateObject<Replay>();
    channel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channel->SetAttribute("Scenario", StringValue("UMa"));
    Ptr<ChannelConditionModel> conditions;
    if (m_los)
    {
        conditions = CreateObject<AlwaysLosChannelConditionModel>();
    }
    else
    {
        conditions = CreateObject<NeverLosChannelConditionModel>();
    }
    channel->SetAttribute("ChannelConditionModel", PointerValue(conditions));
    channel->AssignStreams(1);

    auto site = CreateObject<ConstantPositionMobilityModel>();
    site->SetPosition(Vector(0.0, 0.0, 25.0));
    CreateObject<Node>()->AggregateObject(site);
    auto term = CreateObject<ConstantPositionMobilityModel>();
    term->SetPosition(Vector(80.0, 40.0, 1.5));
    CreateObject<Node>()->AggregateObject(term);
    auto siteArray = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                    UintegerValue(4),
                                                                    "NumColumns",
                                                                    UintegerValue(4),
                                                                    "IsDualPolarized",
                                                                    BooleanValue(true),
                                                                    "NumHorizontalPorts",
                                                                    UintegerValue(4));
    auto termArray = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                    UintegerValue(1),
                                                                    "NumColumns",
                                                                    UintegerValue(2),
                                                                    "IsDualPolarized",
                                                                    BooleanValue(true),
                                                                    "NumHorizontalPorts",
                                                                    UintegerValue(2));

    auto forward = channel->GetChannel(site, term, siteArray, termArray);
    auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
        channel->GetParams(site, term));
    NS_TEST_ASSERT_MSG_NE(params, nullptr, "no channel parameters");
    auto table = channel->GetThreeGppTable(site, term, conditions->GetChannelCondition(site, term));
    auto reverse = channel->GetNewChannel(params, table, term, site, termArray, siteArray);

    const auto& f = forward->m_channel;
    const auto& r = reverse->m_channel;
    NS_TEST_ASSERT_MSG_EQ(r.GetNumRows(), f.GetNumCols(), "the reverse matrix has another shape");
    NS_TEST_ASSERT_MSG_EQ(r.GetNumCols(), f.GetNumRows(), "the reverse matrix has another shape");
    NS_TEST_ASSERT_MSG_EQ(r.GetNumPages(), f.GetNumPages(), "the reverse matrix has another shape");
    double error = 0.0;
    double power = 0.0;
    for (size_t c = 0; c < f.GetNumPages(); ++c)
    {
        for (size_t i = 0; i < f.GetNumRows(); ++i)
        {
            for (size_t j = 0; j < f.GetNumCols(); ++j)
            {
                error += std::norm(f(i, j, c) - r(j, i, c));
                power += std::norm(f(i, j, c));
            }
        }
    }
    NS_TEST_ASSERT_MSG_GT(power, 0.0, "the channel carries no power");
    NS_TEST_EXPECT_MSG_LT(error / power,
                          1e-20,
                          "the reverse matrix is not the transpose of the forward one");
}

/**
 * @ingroup spectrum-tests
 *
 * In LOS the first cluster points along the LOS direction (TR 38.901 Step 7)
 * and its delay is the LOS distance, so the Procedure A angle updates
 * (7.6-11)-(7.6-14) must move it as the geometric LOS direction moves. The
 * test walks LOS terminals 16.7 m past a site with 10 ms updates and compares
 * the four angles of the first cluster with the geometry of the final
 * positions.
 */
class ThreeGppProcedureALosTrackingTest : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppProcedureALosTrackingTest();

  private:
    void DoRun() override;
};

ThreeGppProcedureALosTrackingTest::ThreeGppProcedureALosTrackingTest()
    : TestCase("Check that Procedure A moves the LOS cluster with the LOS direction")
{
}

void
ThreeGppProcedureALosTrackingTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    auto channel = CreateObject<ThreeGppChannelModel>();
    channel->SetAttribute("Frequency", DoubleValue(3.5e9));
    channel->SetAttribute("Scenario", StringValue("UMa"));
    channel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(10)));
    channel->SetAttribute("ChannelConditionModel",
                          PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    channel->AssignStreams(1);

    auto site = CreateObject<ConstantPositionMobilityModel>();
    site->SetPosition(Vector(0.0, 0.0, 25.0));
    auto siteNode = CreateObject<Node>();
    siteNode->AggregateObject(site);
    auto siteAnt = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                  UintegerValue(2),
                                                                  "NumColumns",
                                                                  UintegerValue(2));

    // Terminals at 30 km/h in different directions, 60 m to 130 m from the site
    const uint32_t numLinks = 20;
    std::vector<Ptr<MobilityModel>> terms;
    std::vector<Ptr<UniformPlanarArray>> termAnts;
    for (uint32_t u = 0; u < numLinks; ++u)
    {
        const double a = 2.0 * M_PI * u / numLinks;
        const double r = 60.0 + 3.5 * u;
        auto moving = CreateObject<ConstantVelocityMobilityModel>();
        moving->SetPosition(Vector(r * std::cos(a), r * std::sin(a), 1.5));
        moving->SetVelocity(Vector(8.33 * std::cos(2.3 * u), 8.33 * std::sin(2.3 * u), 0.0));
        CreateObject<Node>()->AggregateObject(moving);
        terms.emplace_back(moving);
        termAnts.push_back(CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                                          UintegerValue(1),
                                                                          "NumColumns",
                                                                          UintegerValue(1)));
    }

    for (uint32_t step = 0; step <= 200; ++step)
    {
        Simulator::Schedule(MilliSeconds(10 * step), [&]() {
            for (uint32_t l = 0; l < numLinks; ++l)
            {
                channel->GetChannel(site, terms[l], siteAnt, termAnts[l]);
            }
        });
    }
    Simulator::Stop(MilliSeconds(2001));
    Simulator::Run();

    double worst = 0.0;
    double moved = 0.0;
    for (uint32_t l = 0; l < numLinks; ++l)
    {
        auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
            channel->GetParams(site, terms[l]));
        NS_TEST_ASSERT_MSG_EQ(params->m_nodeIds.first,
                              siteNode->GetId(),
                              "the site is the transmitter of the drawn link");
        NS_TEST_ASSERT_MSG_EQ((params->m_generatedTime > Seconds(0)),
                              true,
                              "the link was updated, not drawn at the end");
        const Vector d = terms[l]->GetPosition() - site->GetPosition();
        const double d2d = std::hypot(d.x, d.y);
        const double aod = RadiansToDegrees(std::atan2(d.y, d.x));
        const double zod = RadiansToDegrees(std::atan2(d2d, d.z));
        const double aoa = RadiansToDegrees(std::atan2(-d.y, -d.x));
        const double zoa = 180.0 - zod;
        auto azDiff = [](double a, double b) {
            const double x = std::fmod(a - b + 540.0, 360.0) - 180.0;
            return std::abs(x);
        };
        worst = std::max({worst,
                          azDiff(params->m_angle[MatrixBasedChannelModel::AOD_INDEX][0], aod),
                          std::abs(params->m_angle[MatrixBasedChannelModel::ZOD_INDEX][0] - zod),
                          azDiff(params->m_angle[MatrixBasedChannelModel::AOA_INDEX][0], aoa),
                          std::abs(params->m_angle[MatrixBasedChannelModel::ZOA_INDEX][0] - zoa)});
        const Vector d0 = d - terms[l]->GetVelocity() * 2.0;
        moved =
            std::max(moved,
                     std::abs(zod - RadiansToDegrees(std::atan2(std::hypot(d0.x, d0.y), d0.z))));
    }
    NS_TEST_ASSERT_MSG_GT(moved, 1.0, "the terminals move far enough for the check to matter");
    NS_TEST_ASSERT_MSG_LT(worst,
                          0.1,
                          "the LOS cluster ends " << worst
                                                  << " deg from the geometric LOS direction");
    Simulator::Destroy();
}

/**
 * @ingroup spectrum-tests
 *
 * A Procedure A update (TR 38.901 Sec. 7.6.3.2) evolves the received spectrum
 * as the motion since the previous update does, without a jump of its own.
 * The Doppler term already rotates every cluster by the phase of that motion,
 * so neither the updated cluster delays nor the updated LOS distance may turn
 * it again: the delays phase the sub-bands by their offset from the carrier,
 * and the LOS ray keeps the distance it was drawn at. The cluster powers of a
 * LOS link are drawn from the delays before their LOS scaling (7.5-4), at the
 * draw and at every update. Turning the LOS ray at the carrier frequency would
 * make each update a jump worth the Doppler rotation of the whole period, and
 * the scaled delays would move the LOS cluster powers at the first update.
 */
class ThreeGppUpdateContinuityTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param los whether the links are LOS
     */
    explicit ThreeGppUpdateContinuityTest(bool los);

  private:
    void DoRun() override;

    /**
     * Create a uniform planar array with a beamforming vector of equal weights.
     *
     * @param rows Number of rows.
     * @param columns Number of columns.
     * @return The array.
     */
    static Ptr<UniformPlanarArray> CreateUniformlyWeightedArray(uint32_t rows, uint32_t columns);

    bool m_los; ///< whether the links are LOS
};

Ptr<UniformPlanarArray>
ThreeGppUpdateContinuityTest::CreateUniformlyWeightedArray(uint32_t rows, uint32_t columns)
{
    auto ant = CreateObjectWithAttributes<UniformPlanarArray>("NumRows",
                                                              UintegerValue(rows),
                                                              "NumColumns",
                                                              UintegerValue(columns));
    const auto numElems = ant->GetNumElems();
    ant->SetBeamformingVector(PhasedArrayModel::ComplexVector(
        std::valarray<std::complex<double>>(1.0 / std::sqrt(static_cast<double>(numElems)),
                                            numElems)));
    return ant;
}

ThreeGppUpdateContinuityTest::ThreeGppUpdateContinuityTest(bool los)
    : TestCase(std::string("A channel update evolves the spectrum without a jump, ") +
               (los ? "LOS" : "NLOS")),
      m_los(los)
{
}

void
ThreeGppUpdateContinuityTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    auto channel = CreateObject<ThreeGppChannelModel>();
    auto spectrumLoss = CreateObject<ThreeGppSpectrumPropagationLossModel>();
    spectrumLoss->SetChannelModel(channel);
    spectrumLoss->SetChannelModelAttribute("Frequency", DoubleValue(3.5e9));
    spectrumLoss->SetChannelModelAttribute("Scenario", StringValue("UMa"));
    spectrumLoss->SetChannelModelAttribute("UpdatePeriod", TimeValue(MilliSeconds(10)));
    if (m_los)
    {
        spectrumLoss->SetChannelModelAttribute(
            "ChannelConditionModel",
            PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
    }
    else
    {
        spectrumLoss->SetChannelModelAttribute(
            "ChannelConditionModel",
            PointerValue(CreateObject<NeverLosChannelConditionModel>()));
    }
    channel->AssignStreams(1);

    auto site = CreateObject<ConstantPositionMobilityModel>();
    site->SetPosition(Vector(0.0, 0.0, 25.0));
    CreateObject<Node>()->AggregateObject(site);
    auto siteAnt = CreateUniformlyWeightedArray(4, 4);

    // Terminals walking at 3 km/h in different directions.
    const uint32_t numLinks = 40;
    std::vector<Ptr<MobilityModel>> terms;
    std::vector<Ptr<UniformPlanarArray>> termAnts;
    for (uint32_t u = 0; u < numLinks; ++u)
    {
        const double a = 2.0 * M_PI * u / numLinks;
        const double r = 50.0 + 4.0 * u;
        auto walking = CreateObject<ConstantVelocityMobilityModel>();
        walking->SetPosition(Vector(r * std::cos(a), r * std::sin(a), 1.5));
        walking->SetVelocity(Vector(0.8333 * std::cos(1.7 * u), 0.8333 * std::sin(1.7 * u), 0.0));
        CreateObject<Node>()->AggregateObject(walking);
        terms.emplace_back(walking);
        termAnts.push_back(CreateUniformlyWeightedArray(1, 2));
    }

    Bands bands;
    for (uint32_t rb = 0; rb < 51; ++rb)
    {
        BandInfo bi;
        bi.fl = 3.5e9 - 9.18e6 + rb * 360e3;
        bi.fc = bi.fl + 180e3;
        bi.fh = bi.fl + 360e3;
        bands.push_back(bi);
    }
    auto spectrumModel = Create<SpectrumModel>(bands);

    // Per link and per 1 ms step: the normalized change of the received PSD,
    // and whether the parameters were updated within the step.
    std::vector<std::vector<double>> last(numLinks);
    std::vector<Time> lastGenerated(numLinks);
    std::vector<uint32_t> updates(numLinks, 0);
    double updateStep = 0.0;
    uint32_t numUpdateSteps = 0;
    double plainStep = 0.0;
    uint32_t numPlainSteps = 0;
    for (uint32_t ms = 1; ms <= 60; ++ms)
    {
        Simulator::Schedule(MilliSeconds(ms), [&]() {
            for (uint32_t l = 0; l < numLinks; ++l)
            {
                auto params = Create<SpectrumSignalParameters>();
                params->psd = Create<SpectrumValue>(spectrumModel);
                (*params->psd) = 1.0;
                auto rx =
                    spectrumLoss->CalcRxPowerSpectralDensity(params,
                                                             site,
                                                             terms[l],
                                                             siteAnt,
                                                             termAnts[l],
                                                             siteAnt->GetBeamformingVector(),
                                                             termAnts[l]->GetBeamformingVector());
                std::vector<double> psd(rx->psd->ConstValuesBegin(), rx->psd->ConstValuesEnd());
                const Time generated = channel->GetParams(site, terms[l])->m_generatedTime;
                if (!last[l].empty())
                {
                    double num = 0.0;
                    double den = 0.0;
                    for (size_t rb = 0; rb < psd.size(); ++rb)
                    {
                        num += (psd[rb] - last[l][rb]) * (psd[rb] - last[l][rb]);
                        den += psd[rb] * psd[rb] + last[l][rb] * last[l][rb];
                    }
                    if (generated != lastGenerated[l])
                    {
                        updateStep += num / den;
                        ++numUpdateSteps;
                        ++updates[l];
                    }
                    else
                    {
                        plainStep += num / den;
                        ++numPlainSteps;
                    }
                }
                last[l] = std::move(psd);
                lastGenerated[l] = generated;
            }
        });
    }
    Simulator::Stop(MilliSeconds(70));
    Simulator::Run();
    Simulator::Destroy();

    NS_TEST_ASSERT_MSG_GT(numUpdateSteps, 3 * numLinks, "the channel was not updated");
    NS_TEST_ASSERT_MSG_GT(numPlainSteps, 0u, "no step without an update");
    updateStep /= numUpdateSteps;
    plainStep /= numPlainSteps;
    // An update step spans one 1 ms step of motion, as a plain step does; the
    // cluster drift and the shadowing walk add little at 3 km/h.
    NS_TEST_EXPECT_MSG_LT(updateStep,
                          4.0 * plainStep,
                          "a channel update jumps by "
                              << updateStep / plainStep
                              << " times the change of a step without one");
}

namespace
{

/**
 * @brief Place a ground terminal and an NTN platform seen at a given elevation.
 * @param elevationDeg the elevation angle of the platform seen from the terminal, in degrees
 * @param altitude the altitude of the platform, in meters
 * @return the mobility models of the terminal and of the platform
 */
std::pair<Ptr<GeocentricConstantPositionMobilityModel>,
          Ptr<GeocentricConstantPositionMobilityModel>>
MakeNtnLink(double elevationDeg, double altitude)
{
    // central angle between the terminal and the sub-platform point on a
    // spherical Earth; the elevation of the geodetic model differs slightly,
    // which does not change the 10 degree reference angle it is rounded to
    const double re = 6371e3;
    const double el = elevationDeg * M_PI / 180;
    const double psi = std::acos(re / (re + altitude) * std::cos(el)) - el;
    auto ut = CreateObject<GeocentricConstantPositionMobilityModel>();
    ut->SetGeographicPosition(Vector(45, 10, 0));
    auto platform = CreateObject<GeocentricConstantPositionMobilityModel>();
    platform->SetGeographicPosition(Vector(45 + psi * 180 / M_PI, 10, altitude));
    return {ut, platform};
}

} // namespace

/**
 * @ingroup spectrum-tests
 *
 * Test the S band NLOS parameters of the NTN Urban and Suburban scenarios,
 * which must be the ones of TR 38.811 Tables 6.7.2-4a and 6.7.2-6a (typed from
 * the TR), and not those of the Ka band tables 6.7.2-4b and 6.7.2-6b, with the
 * cross-correlations of the S band table, and the cluster ASA of the Urban LOS
 * Ka band table 6.7.2-3b at 10 degrees.
 */
class ThreeGppNtnSBandNlosTableTest : public TestCase
{
  public:
    ThreeGppNtnSBandNlosTableTest()
        : TestCase("Check the S band NLOS tables of the NTN Urban and Suburban scenarios")
    {
    }

  private:
    void DoRun() override
    {
        // a HAPS, so that the departure spreads are the ones of the tables
        auto [ut, haps] = MakeNtnLink(50, 20e3);
        NodeContainer nodes(2);
        nodes.Get(0)->AggregateObject(ut);
        nodes.Get(1)->AggregateObject(haps);
        auto cond = CreateObject<ChannelCondition>(ChannelCondition::NLOS, ChannelCondition::O2O);

        auto channelModel = CreateObject<ThreeGppChannelModel>();
        channelModel->SetAttribute("Frequency", DoubleValue(2e9));
        channelModel->SetAttribute("ChannelConditionModel",
                                   PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));

        channelModel->SetAttribute("Scenario", StringValue("NTN-Urban"));
        auto urban = channelModel->GetThreeGppTable(ut, haps, cond);
        // Table 6.7.2-4a, 50 degrees
        NS_TEST_EXPECT_MSG_EQ_TOL(urban->m_uLgDS, -7.99, 1e-6, "Urban NLOS S lgDS mean");
        NS_TEST_EXPECT_MSG_EQ_TOL(urban->m_sigLgZSA, 1.07, 1e-6, "Urban NLOS S lgZSA std");
        NS_TEST_EXPECT_MSG_EQ_TOL(urban->m_cDS, 3.9e-9, 1e-15, "Urban NLOS S cluster DS");
        NS_TEST_EXPECT_MSG_EQ_TOL(urban->m_cASA, 21.53, 1e-5, "Urban NLOS S cluster ASA");
        // ZSD vs ASD 0.62 (0.54 in the Ka band table), in the [SF, K, DS, ASD,
        // ASA, ZSD, ZSA] order of the square root matrix
        double zsdAsd = 0;
        for (uint8_t k = 0; k < 7; k++)
        {
            zsdAsd += urban->m_sqrtC[5][k] * urban->m_sqrtC[3][k];
        }
        NS_TEST_EXPECT_MSG_EQ_TOL(zsdAsd, 0.62, 1e-4, "Urban NLOS S ZSD-ASD correlation");

        channelModel->SetAttribute("Scenario", StringValue("NTN-Suburban"));
        auto suburban = channelModel->GetThreeGppTable(ut, haps, cond);
        // Table 6.7.2-6a, 50 degrees
        NS_TEST_EXPECT_MSG_EQ_TOL(suburban->m_uLgDS, -8.64, 1e-6, "Suburban NLOS S lgDS mean");
        NS_TEST_EXPECT_MSG_EQ_TOL(suburban->m_uLgZSA, -1.8, 1e-6, "Suburban NLOS S lgZSA mean");
        NS_TEST_EXPECT_MSG_EQ_TOL(suburban->m_rTau, 2.71, 1e-6, "Suburban NLOS S delay scaling");
        NS_TEST_EXPECT_MSG_EQ_TOL(suburban->m_uXpr, 9.6, 1e-5, "Suburban NLOS S XPR mean");

        // Table 6.7.2-3b, 10 degrees: a cluster ASA of 11.78 degrees
        auto [ut10, haps10] = MakeNtnLink(10, 20e3);
        NodeContainer nodes10(2);
        nodes10.Get(0)->AggregateObject(ut10);
        nodes10.Get(1)->AggregateObject(haps10);
        channelModel->SetAttribute("Frequency", DoubleValue(20e9));
        channelModel->SetAttribute("Scenario", StringValue("NTN-Urban"));
        auto urbanLos = channelModel->GetThreeGppTable(
            ut10,
            haps10,
            CreateObject<ChannelCondition>(ChannelCondition::LOS, ChannelCondition::O2O));
        NS_TEST_EXPECT_MSG_EQ_TOL(urbanLos->m_cASA, 11.78, 1e-5, "Urban LOS Ka cluster ASA");
        Simulator::Destroy();
    }
};

/**
 * @ingroup spectrum-tests
 *
 * Test the departure angle spreads of a satellite link, which TR 38.811
 * NOTE 8 of Tables 6.7.2-1a to 6.7.2-8b sets to zero (lgASD and lgZSD are
 * -inf with zero standard deviations), and that the channel of such a link is
 * finite.
 */
class ThreeGppNtnSatelliteDepartureSpreadTest : public TestCase
{
  public:
    ThreeGppNtnSatelliteDepartureSpreadTest()
        : TestCase("Check the zero departure angle spreads of a satellite link")
    {
    }

  private:
    void DoRun() override
    {
        // a LEO satellite at 600 km
        auto [ut, sat] = MakeNtnLink(50, 600e3);
        NodeContainer nodes(2);
        nodes.Get(0)->AggregateObject(ut);
        nodes.Get(1)->AggregateObject(sat);

        auto channelModel = CreateObject<ThreeGppChannelModel>();
        channelModel->SetAttribute("Frequency", DoubleValue(2e9));
        channelModel->SetAttribute("Scenario", StringValue("NTN-DenseUrban"));
        channelModel->SetAttribute("ChannelConditionModel",
                                   PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
        auto table = channelModel->GetThreeGppTable(
            ut,
            sat,
            CreateObject<ChannelCondition>(ChannelCondition::LOS, ChannelCondition::O2O));
        // the spreads 10^(mu + sigma x) of any realization x
        for (double x : {-3.0, 0.0, 3.0})
        {
            NS_TEST_EXPECT_MSG_EQ(std::pow(10, table->m_uLgASD + table->m_sigLgASD * x),
                                  0,
                                  "The ASD of a satellite should be zero");
            NS_TEST_EXPECT_MSG_EQ(std::pow(10, table->m_uLgZSD + table->m_sigLgZSD * x),
                                  0,
                                  "The ZSD of a satellite should be zero");
        }

        auto channel = channelModel->GetChannel(sat,
                                                ut,
                                                CreateIsotropicArray(2, 2),
                                                CreateIsotropicArray(2, 2));
        const auto& h = channel->m_channel;
        for (size_t p = 0; p < h.GetNumPages(); p++)
        {
            for (size_t r = 0; r < h.GetNumRows(); r++)
            {
                for (size_t c = 0; c < h.GetNumCols(); c++)
                {
                    NS_TEST_ASSERT_MSG_EQ(std::isfinite(std::abs(h(r, c, p))),
                                          true,
                                          "Non-finite channel coefficient of a satellite link");
                }
            }
        }
        Simulator::Destroy();
    }
};

/**
 * @ingroup spectrum-tests
 *
 * Test the large bandwidth ray powers of TR 38.901 Equation 7.6-6 with an
 * intra-cluster spread of zero, as the cluster ASD of the NTN Dense Urban and
 * Suburban tables of TR 38.811 and the departure spreads of a satellite: the
 * rays then share the angle or delay of their cluster in that dimension, which
 * must not weight their powers (instead of dividing by zero), so that the
 * channel is finite.
 */
class ThreeGppLargeBandwidthZeroSpreadTest : public TestCase
{
  public:
    ThreeGppLargeBandwidthZeroSpreadTest()
        : TestCase("Check the large bandwidth ray powers with zero intra-cluster spreads")
    {
    }

  private:
    void DoRun() override
    {
        // a HAPS (cluster ASD 0) and a LEO satellite (also no departure spreads)
        for (double altitude : {20e3, 600e3})
        {
            auto [ut, platform] = MakeNtnLink(50, altitude);
            NodeContainer nodes(2);
            nodes.Get(0)->AggregateObject(ut);
            nodes.Get(1)->AggregateObject(platform);

            auto channelModel = CreateObject<ThreeGppChannelModel>();
            channelModel->SetAttribute("Frequency", DoubleValue(20e9));
            channelModel->SetAttribute("Scenario", StringValue("NTN-DenseUrban"));
            channelModel->SetAttribute("LargeBandwidthArrayModeling", BooleanValue(true));
            channelModel->SetAttribute("ChannelBandwidth", DoubleValue(400e6));
            channelModel->SetAttribute(
                "ChannelConditionModel",
                PointerValue(CreateObject<AlwaysLosChannelConditionModel>()));
            auto channel = channelModel->GetChannel(platform,
                                                    ut,
                                                    CreateIsotropicArray(8, 8),
                                                    CreateIsotropicArray(8, 8));
            const auto& h = channel->m_channel;
            double power = 0;
            for (size_t p = 0; p < h.GetNumPages(); p++)
            {
                for (size_t r = 0; r < h.GetNumRows(); r++)
                {
                    for (size_t c = 0; c < h.GetNumCols(); c++)
                    {
                        NS_TEST_ASSERT_MSG_EQ(std::isfinite(std::abs(h(r, c, p))),
                                              true,
                                              "Non-finite channel coefficient, platform at "
                                                  << altitude / 1e3 << " km");
                        power += std::norm(h(r, c, p));
                    }
                }
            }
            NS_TEST_EXPECT_MSG_GT(power,
                                  0,
                                  "Channel without power, platform at " << altitude / 1e3 << " km");
        }
        Simulator::Destroy();
    }
};

/**
 * @ingroup spectrum-tests
 *
 * Test that the zero angle spreads of TR 38.811 NOTE 8 are those of the
 * satellite whatever the order in which the nodes are created: parameters are
 * generated with the lower node id as the departure side, so the satellite may
 * be on either side, and the clusters must have a single angle at the
 * satellite and spread angles at the terminal.
 */
class ThreeGppNtnSatelliteSpreadSideTest : public TestCase
{
  public:
    /**
     * Constructor
     * @param satelliteFirst whether the satellite node is created before the terminal
     */
    ThreeGppNtnSatelliteSpreadSideTest(bool satelliteFirst)
        : TestCase(std::string("Check the zero angle spreads at the satellite, created ") +
                   (satelliteFirst ? "first" : "last")),
          m_satelliteFirst(satelliteFirst)
    {
    }

  private:
    /**
     * Get the spread of angles, as the largest distance of their unit vectors
     * from the one of the first angle
     * @param angles the angles in degrees
     * @return the spread
     */
    static double Spread(const std::vector<double>& angles)
    {
        double spread = 0;
        for (double a : angles)
        {
            spread = std::max(
                spread,
                std::hypot(std::cos(DegreesToRadians(a)) - std::cos(DegreesToRadians(angles[0])),
                           std::sin(DegreesToRadians(a)) - std::sin(DegreesToRadians(angles[0]))));
        }
        return spread;
    }

    void DoRun() override
    {
        auto [ut, sat] = MakeNtnLink(50, 600e3);
        NodeContainer nodes(2);
        nodes.Get(m_satelliteFirst ? 1 : 0)->AggregateObject(ut);
        nodes.Get(m_satelliteFirst ? 0 : 1)->AggregateObject(sat);

        // the terminal spreads have a large standard deviation (lgASA of 0.28 +- 1.44
        // in Table 6.7.2-6a), so a single draw can be close to zero
        double utSpread = 0;
        for (uint32_t run = 1; run <= 8; run++)
        {
            RngSeedManager::SetSeed(1);
            RngSeedManager::SetRun(run);
            auto channelModel = CreateObject<ThreeGppChannelModel>();
            channelModel->SetAttribute("Frequency", DoubleValue(2e9));
            channelModel->SetAttribute("Scenario", StringValue("NTN-Suburban"));
            channelModel->SetAttribute("ChannelConditionModel",
                                       PointerValue(CreateObject<NeverLosChannelConditionModel>()));
            channelModel->GetChannel(sat,
                                     ut,
                                     CreateIsotropicArray(1, 1),
                                     CreateIsotropicArray(1, 1));
            const auto params = DynamicCast<const ThreeGppChannelModel::ThreeGppChannelParams>(
                channelModel->GetParams(sat, ut));
            NS_TEST_ASSERT_MSG_NE(params, nullptr, "Channel params not found for generated link");

            // the departure side is the node with the lower id
            using M = MatrixBasedChannelModel;
            const auto& satAz = params->m_angle[m_satelliteFirst ? M::AOD_INDEX : M::AOA_INDEX];
            const auto& satZen = params->m_angle[m_satelliteFirst ? M::ZOD_INDEX : M::ZOA_INDEX];
            const auto& utAz = params->m_angle[m_satelliteFirst ? M::AOA_INDEX : M::AOD_INDEX];
            NS_TEST_EXPECT_MSG_EQ_TOL(Spread(satAz), 0, 1e-9, "Azimuth spread at the satellite");
            NS_TEST_EXPECT_MSG_EQ_TOL(Spread(satZen), 0, 1e-9, "Zenith spread at the satellite");
            utSpread = std::max(utSpread, Spread(utAz));
        }
        NS_TEST_EXPECT_MSG_GT(utSpread, 0.1, "Azimuth spread at the terminal");
        Simulator::Destroy();
    }

    bool m_satelliteFirst; ///< whether the satellite node is created before the terminal
};

/**
 * @ingroup spectrum-tests
 *
 * Test the LSP correlation distances of the NTN scenarios, used by the inter-UE
 * spatial consistency: TR 38.811 Tables 6.7.2-1a to 6.7.2-8b take the UMa
 * distances of TR 38.901 Table 7.5-6 for the Dense Urban, Urban and Suburban
 * scenarios, and the RMa ones for the Rural scenario, whose NLOS SF distance
 * of 120 m is also the one of ThreeGppNTNRuralPropagationLossModel.
 */
class ThreeGppNtnLspCorrelationDistanceTest : public TestCase
{
  public:
    ThreeGppNtnLspCorrelationDistanceTest()
        : TestCase("Check the LSP correlation distances of the NTN scenarios")
    {
    }

  private:
    /**
     * Channel model exposing its LSP correlation distances.
     */
    class Probe : public ThreeGppChannelModel
    {
      public:
        using ThreeGppChannelModel::GetLspCorrelationDistances;
    };

    void DoRun() override
    {
        // [SF, K, DS, ASD, ASA, ZSD, ZSA], typed from TR 38.811
        const std::array<double, 7> urbanLos{37, 12, 30, 18, 15, 15, 15};
        const std::array<double, 7> urbanNlos{50, 0, 40, 50, 50, 50, 50};
        const std::array<double, 7> ruralLos{37, 40, 50, 25, 35, 15, 15};
        const std::array<double, 7> ruralNlos{120, 0, 36, 30, 40, 50, 50};
        for (const std::string scenario :
             {"NTN-DenseUrban", "NTN-Urban", "NTN-Suburban", "NTN-Rural"})
        {
            auto probe = CreateObject<Probe>();
            probe->SetAttribute("Scenario", StringValue(scenario));
            std::array<double, 7> los;
            std::array<double, 7> nlos;
            std::array<double, 7> o2i;
            probe->GetLspCorrelationDistances(los, nlos, o2i);
            const bool rural = scenario == "NTN-Rural";
            for (uint8_t i = 0; i < 7; i++)
            {
                NS_TEST_EXPECT_MSG_EQ(los[i],
                                      (rural ? ruralLos : urbanLos)[i],
                                      scenario << " LOS correlation distance " << +i);
                if (i != 1)
                {
                    NS_TEST_EXPECT_MSG_EQ(nlos[i],
                                          (rural ? ruralNlos : urbanNlos)[i],
                                          scenario << " NLOS correlation distance " << +i);
                }
            }
        }
    }
};

/**
 * @ingroup spectrum-tests
 *
 * Test suite for the ThreeGppChannelModel class
 */
class ThreeGppChannelTestSuite : public TestSuite
{
  public:
    /**
     * Constructor
     */
    ThreeGppChannelTestSuite();
};

ThreeGppChannelTestSuite::ThreeGppChannelTestSuite()
    : TestSuite("three-gpp-channel", Type::UNIT)
{
    AddTestCase(new ThreeGppChannelWrapAnglesTest(), TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::LOS, 30, 4e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::NLOS, 30, 4e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::LOS, 30, 30e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::NLOS, 30, 30e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::LOS, 10, 30e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::NLOS, 10, 30e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::LOS, 10, 4e9),
        TestCase::Duration::QUICK);
    AddTestCase(
        new ThreeGppChannelConsistencyTest(ChannelCondition::LosConditionValue::NLOS, 10, 4e9),
        TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppRayShiftTest(true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppRayShiftTest(false), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppDualPolarizedReciprocityTest(true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppDualPolarizedReciprocityTest(false), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppProcedureALosTrackingTest, TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppUpdateContinuityTest(true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppUpdateContinuityTest(false), TestCase::Duration::QUICK);

    AddTestCase(new ThreeGppChannelMatrixComputationTest(2, 2, 1, 1), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(2, 2, 1, 1, true),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(4, 2, 2, 2, true),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelReciprocityTest(false), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelReciprocityTest(true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelReciprocityTest(false, true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelReciprocityTest(true, true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(4, 2, 1, 1), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(2, 2, 2, 2), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(4, 4, 2, 2), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixComputationTest(4, 2, 2, 1), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixUpdateTest(2, 4, 1, 1), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixUpdateTest(2, 2, 1, 1), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixUpdateTest(2, 4, 2, 2), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelMatrixUpdateTest(2, 2, 2, 2), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppAntennaSetupChangedTest(), TestCase::Duration::QUICK);
    using LbConfig = ThreeGppLargeBandwidthModelingTest::Config;
    // Single-element arrays: the bandwidth term alone sets the ray count.
    AddTestCase(new ThreeGppLargeBandwidthModelingTest(LbConfig{.expectedRaysBw = 24}),
                TestCase::Duration::QUICK);
    // Below the lower bound of 20 rays of (7.6-8).
    AddTestCase(new ThreeGppLargeBandwidthModelingTest(LbConfig{.expectedRaysBw = 8}),
                TestCase::Duration::QUICK);
    // MaxRaysPerCluster caps the count below the lower bound.
    AddTestCase(new ThreeGppLargeBandwidthModelingTest(
                    LbConfig{.expectedRaysBw = 24, .maxRaysPerCluster = 10}),
                TestCase::Duration::QUICK);
    // A 64-element row triples the count through the horizontal aperture term.
    AddTestCase(
        new ThreeGppLargeBandwidthModelingTest(LbConfig{.columns = 64, .expectedRaysBw = 8}),
        TestCase::Duration::QUICK);
    // A 64-element column tilted by 60 degrees keeps a zero horizontal aperture in
    // the panel frame, so the count stays at the lower bound (a global-frame
    // horizontal extent would triple the bandwidth term instead).
    AddTestCase(new ThreeGppLargeBandwidthModelingTest(
                    LbConfig{.rows = 64, .downtiltDeg = 60.0, .expectedRaysBw = 12}),
                TestCase::Duration::QUICK);
    // UMa NLOS has 20 clusters: the 400 taps of the lower bound exceed 8-bit
    // cluster indexing.
    AddTestCase(
        new ThreeGppLargeBandwidthModelingTest(LbConfig{.scenario = "UMa", .expectedRaysBw = 8}),
        TestCase::Duration::QUICK);
    // The aperture term uses the maximum over both ends, so the same array at the
    // rx end gives the same count.
    AddTestCase(new ThreeGppLargeBandwidthModelingTest(
                    LbConfig{.columns = 64, .expectedRaysBw = 8, .largeArrayAtRx = true}),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppInterUeSpatialConsistencyTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppShadowFadingLspCorrelationTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppFloorSpatialConsistencyTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppIndoorLosLspOrderingTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNlosvLosRayTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppRmaZodOffsetTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNtnSBandNlosTableTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNtnSatelliteDepartureSpreadTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppLargeBandwidthZeroSpreadTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNtnSatelliteSpreadSideTest(false), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNtnSatelliteSpreadSideTest(true), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppNtnLspCorrelationDistanceTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppUmiZsdHeightTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppV2vHighwayNlosTableTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppSubClusterMappingTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppLosBlockageAttenuationTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppWeakClusterRemovalTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelModelReuseTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppClusterShadowingUpdateTest("InH-OfficeOpen", true),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppClusterShadowingUpdateTest("InH-OfficeOpen", false),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppClusterShadowingUpdateTest("UMa", false), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppXprDistributionTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppUmaClusterDelaySpreadTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppSpectrumPropagationLossModelTest(4, 4, 1, 1),
                TestCase::Duration::QUICK);

    AddTestCase(new ThreeGppSpectrumPropagationLossModelTest(4, 4, 2, 2),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppSpectrumPropagationLossModelTest(4, 2, 2, 2),
                TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppSpectrumPropagationLossModelTest(4, 2, 2, 1),
                TestCase::Duration::QUICK);

    AddTestCase(new ThreeGppCalcLongTermMultiPortTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppReversedDirectionFieldPatternTest(), TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppUnprecodedMultiPortPsdTest(), TestCase::Duration::QUICK);

    /**
     *  The TX and RX antennas are configured face-to-face.
     *  When polarization slant angles are 0 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *   (5.9,0) (5.9,0) (0,0)     (0,0)
     *   (5.9,0) (5.9,0) (0,0)     (0,0)
     *   (0,0)   (0,0)   (-5.8,)   (-5.8,0)
     *   (0,0)   (0,0)   (-5.8,0)  (-5.8,0)
     */

    std::valarray<std::complex<double>> testChannel1 =
        {5.9, 5.9, 0, 0, 5.9, 5.9, 0, 0, 0, 0, -5.8, -5.8, 0, 0, -5.8, -5.8};
    AddTestCase(new ThreeGppMimoPolarizationTest("Face-to-face. 0 and 0 pol. slant angles.",
                                                 Vector{0, 0, 3},
                                                 MimoPolarizationAntennaParams(false, 0, 0),
                                                 Vector{9, 0, 3},
                                                 MimoPolarizationAntennaParams(false, 0, M_PI),
                                                 testChannel1,
                                                 0.9),
                TestCase::Duration::QUICK);

    /**
     *  The TX and RX antennas are configured face-to-face.
     *  When polarization slant angles are 30 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *   (5,0)   (5,0)   (3,0)   (3,0)
     *   (5,0)   (5,0)   (3,0)   (3,0)
     *   (3,0)   (3,0)   (-5,0)  (-5,0)
     *   (3,0)   (3,0)   (-5,0)  (-5,0)
     */

    AddTestCase(
        new ThreeGppMimoPolarizationTest("Face-to-face. 30 and 0 pol. slant angles.",
                                         Vector{0, 0, 3},
                                         MimoPolarizationAntennaParams(false, M_PI / 6, 0),
                                         Vector{6, 0, 3},
                                         MimoPolarizationAntennaParams(false, 0, M_PI),
                                         {5, 5, 3, 3, 5, 5, 3, 3, 3, 3, -5, -5, 3, 3, -5, -5},
                                         0.8),
        TestCase::Duration::QUICK);

    /**
     *  The TX and RX antennas are configured face-to-face.
     *  When polarization slant angles are 45 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *  (4,0)  (4,0)  (4,0)  (4,0)
     *  (4,0)  (4,0)  (4,0)  (4,0)
     *  (4,0)  (4,0)  (4,0)  (4,0)
     *  (4,0)  (4,0)  (4,0)  (4,0)
     */

    AddTestCase(
        new ThreeGppMimoPolarizationTest("Face-to-face. 45 and 0 pol. slant angles.",
                                         Vector{0, 0, 3},
                                         MimoPolarizationAntennaParams(false, M_PI / 4, 0),
                                         Vector{6, 0, 3},
                                         MimoPolarizationAntennaParams(false, 0, M_PI),
                                         {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, -4, -4, 4, 4, -4, -4},
                                         0.7),
        TestCase::Duration::QUICK);

    /**
     *  The TX and RX antennas are configured face-to-face.
     *  When polarization slant angles are 45 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *  (0,0)  (0,0)  (5.9,0)  (5.9,0)
     *  (0,0)  (0,0)  (5.9,0)  (5.9,0)
     *  (5.8,0)  (5.8,0)  (0,0)  (0,0)
     *  (5.8,0)  (5.8,0)  (0,0)  (0,0)
     */

    AddTestCase(new ThreeGppMimoPolarizationTest(
                    "Face-to-face. 90 and 0 pol. slant angles.",
                    Vector{0, 0, 3},
                    MimoPolarizationAntennaParams(false, M_PI / 2, 0),
                    Vector{6, 0, 3},
                    MimoPolarizationAntennaParams(false, 0, M_PI),
                    {0, 0, 5.8, 5.8, 0, 0, 5.8, 5.8, 5.9, 5.9, 0, 0, 5.9, 5.9, 0, 0},
                    0.9),
                TestCase::Duration::QUICK);

    /**
     *  The TX and RX antennas are face to face. We test the configuration of
     *  the bearing angle along with the configuration of the different position
     *  of the RX antenna, and the bearing angles.
     *  When polarization slant angles are 0 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *   (5.9,0) (5.9,0) (0,0)     (0,0)
     *   (5.9,0) (5.9,0) (0,0)     (0,0)
     *   (0,0)   (0,0)   (-5.8,)   (-5.8,0)
     *   (0,0)   (0,0)   (-5.8,0)  (-5.8,0)
     *  Notice that we expect almost the same matrix as in the first case in
     *  which
     */

    AddTestCase(
        new ThreeGppMimoPolarizationTest("Face-to-face. Different positions. Different bearing "
                                         "angles. 0 and 0 pol. slant angles.",
                                         Vector{0, 0, 3},
                                         MimoPolarizationAntennaParams(false, 0, M_PI / 4),
                                         Vector{6.363961031, 6.363961031, 3},
                                         MimoPolarizationAntennaParams(false, 0, -(M_PI / 4) * 3),
                                         testChannel1,
                                         0.9),
        TestCase::Duration::QUICK);

    /**
     *  The TX and RX antenna have different height.
     *  Bearing angle is configured to point one toward the other.
     *  When polarization slant angles are 0 and 0 at TX and RX,
     *  we expect the strongest cluster to be similar to the following matrix:
     *   (2.7,-4.7)  (2.7,-4.7)   (0,0)     (0,0)
     *   (2.7,-4.7)  (2.7,-4.7)   (0,0)     (0,0)
     *   (0,0)   (0,0)    (-2.6,4.4)    (-2.6,4.4)
     *   (0,0)   (0,0)    (-2.6,4.4)    (-2.6,4.4)
     */
    AddTestCase(new ThreeGppMimoPolarizationTest(
                    "Not face-to-face. Different heights. 0 and 0 pol. slant angles.",
                    Vector{0, 0, 10},
                    MimoPolarizationAntennaParams(false, 0, 0),
                    Vector{30, 0, 3},
                    MimoPolarizationAntennaParams(false, 0, M_PI),
                    {{2.7, -4.7},
                     {2.7, -4.7},
                     0,
                     0,
                     {2.7, -4.7},
                     {2.7, -4.7},
                     0,
                     0,
                     0,
                     0,
                     {-2.6, 4.4},
                     {-2.6, 4.4},
                     0,
                     0,
                     {-2.6, 4.4},
                     {-2.6, 4.4}},
                    0.5),
                TestCase::Duration::QUICK);
}

/// Static variable for test initialization
static ThreeGppChannelTestSuite myTestSuite;
