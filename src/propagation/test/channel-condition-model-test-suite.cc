/*
 * Copyright (c) 2019 SIGNET Lab, Department of Information Engineering,
 * University of Padova
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/abort.h"
#include "ns3/boolean.h"
#include "ns3/channel-condition-model.h"
#include "ns3/config.h"
#include "ns3/constant-position-mobility-model.h"
#include "ns3/double.h"
#include "ns3/log.h"
#include "ns3/node-container.h"
#include "ns3/object-factory.h"
#include "ns3/pointer.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/simple-net-device.h"
#include "ns3/simulator.h"
#include "ns3/string.h"
#include "ns3/test.h"
#include "ns3/three-gpp-propagation-loss-model.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ChannelConditionModelsTest");

/**
 * @ingroup propagation-tests
 *
 * Test case for the 3GPP channel condition models. It determines the
 * channel condition multiple times, estimates the LOS probability and
 * compares it with the value given by the formulas in 3GPP TR 38.901,
 * Table Table 7.4.2-1.
 */
class ThreeGppChannelConditionModelTestCase : public TestCase
{
  public:
    /**
     * Constructor
     */
    ThreeGppChannelConditionModelTestCase();

    /**
     * Destructor
     */
    ~ThreeGppChannelConditionModelTestCase() override;

  private:
    /**
     * Builds the simulation scenario and perform the tests
     */
    void DoRun() override;

    /**
     * Evaluates the channel condition between two nodes by calling the method
     * GetChannelCondition on m_condModel. If the channel condition is LOS it
     * increments m_numLos
     * @param a the mobility model of the first node
     * @param b the mobility model of the second node
     */
    void EvaluateChannelCondition(Ptr<MobilityModel> a, Ptr<MobilityModel> b);

    /**
     * Struct containing the parameters for each test
     */
    struct TestVector
    {
        Vector m_positionA; //!< the position of the first node
        Vector m_positionB; //!< the position of the second node
        double m_pLos;      //!< LOS probability
        TypeId m_typeId;    //!< the type ID of the channel condition model to be used
    };

    TestVectors<TestVector> m_testVectors;          //!< array containing all the test vectors
    Ptr<ThreeGppChannelConditionModel> m_condModel; //!< the channel condition model
    uint64_t m_numLos;                              //!< the number of LOS occurrences
    double m_tolerance;                             //!< tolerance
};

ThreeGppChannelConditionModelTestCase::ThreeGppChannelConditionModelTestCase()
    : TestCase("Test case for the child classes of ThreeGppChannelConditionModel"),
      m_testVectors(),
      m_tolerance(2.5e-3)
{
}

ThreeGppChannelConditionModelTestCase::~ThreeGppChannelConditionModelTestCase()
{
}

void
ThreeGppChannelConditionModelTestCase::EvaluateChannelCondition(Ptr<MobilityModel> a,
                                                                Ptr<MobilityModel> b)
{
    Ptr<ChannelCondition> cond = m_condModel->GetChannelCondition(a, b);
    if (cond->GetLosCondition() == ChannelCondition::LosConditionValue::LOS)
    {
        m_numLos++;
    }
}

void
ThreeGppChannelConditionModelTestCase::DoRun()
{
    // create the test vector
    TestVector testVector;

    // tests for the RMa scenario
    testVector.m_positionA = Vector(0, 0, 35.0);
    testVector.m_positionB = Vector(10, 0, 1.5);
    testVector.m_pLos = 1;
    testVector.m_typeId = ThreeGppRmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 35.0);
    testVector.m_positionB = Vector(100, 0, 1.5);
    testVector.m_pLos = exp(-(100.0 - 10.0) / 1000.0);
    testVector.m_typeId = ThreeGppRmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 35.0);
    testVector.m_positionB = Vector(1000, 0, 1.5);
    testVector.m_pLos = exp(-(1000.0 - 10.0) / 1000.0);
    testVector.m_typeId = ThreeGppRmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    // tests for the UMa scenario
    testVector.m_positionA = Vector(0, 0, 25.0);
    testVector.m_positionB = Vector(18, 0, 1.5);
    testVector.m_pLos = 1;
    testVector.m_typeId = ThreeGppUmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 25.0);
    testVector.m_positionB = Vector(50, 0, 1.5);
    testVector.m_pLos = (18.0 / 50.0 + exp(-50.0 / 63.0) * (1.0 - 18.0 / 50.0)) * (1.0 + 0);
    testVector.m_typeId = ThreeGppUmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 25.0);
    testVector.m_positionB = Vector(50, 0, 15);
    testVector.m_pLos =
        (18.0 / 50.0 + exp(-50.0 / 63.0) * (1.0 - 18.0 / 50.0)) *
        (1.0 + pow(2.0 / 10.0, 1.5) * 5.0 / 4.0 * pow(50.0 / 100.0, 3) * exp(-50.0 / 150.0));
    testVector.m_typeId = ThreeGppUmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 25.0);
    testVector.m_positionB = Vector(100, 0, 1.5);
    testVector.m_pLos = (18.0 / 100.0 + exp(-100.0 / 63.0) * (1.0 - 18.0 / 100.0)) * (1.0 + 0);
    testVector.m_typeId = ThreeGppUmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 25.0);
    testVector.m_positionB = Vector(100, 0, 15);
    testVector.m_pLos = (18.0 / 100.0 + exp(-100.0 / 63.0) * (1.0 - 18.0 / 100.0)) *
                        (1.0 + pow(2.0 / 10.0, 1.5) * 5.0 / 4.0 * 1.0 * exp(-100.0 / 150.0));
    testVector.m_typeId = ThreeGppUmaChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    // tests for the UMi-Street Canyon scenario
    testVector.m_positionA = Vector(0, 0, 10.0);
    testVector.m_positionB = Vector(18, 0, 1.5);
    testVector.m_pLos = 1;
    testVector.m_typeId = ThreeGppUmiStreetCanyonChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 10.0);
    testVector.m_positionB = Vector(50, 0, 1.5);
    testVector.m_pLos = (18.0 / 50.0 + exp(-50.0 / 36.0) * (1.0 - 18.0 / 50.0));
    testVector.m_typeId = ThreeGppUmiStreetCanyonChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    m_testVectors.Add(testVector);
    testVector.m_positionA = Vector(0, 0, 10.0);
    testVector.m_positionB = Vector(100, 0, 15);
    testVector.m_pLos = (18.0 / 100.0 + exp(-100.0 / 36.0) * (1.0 - 18.0 / 100.0));
    testVector.m_typeId = ThreeGppUmiStreetCanyonChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    // tests for the Indoor Mixed Office scenario
    testVector.m_positionA = Vector(0, 0, 2.0);
    testVector.m_positionB = Vector(1.2, 0, 1.5);
    testVector.m_pLos = 1;
    testVector.m_typeId = ThreeGppIndoorMixedOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 2.0);
    testVector.m_positionB = Vector(5, 0, 1.5);
    testVector.m_pLos = exp(-(5.0 - 1.2) / 4.7);
    testVector.m_typeId = ThreeGppIndoorMixedOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 2.0);
    testVector.m_positionB = Vector(10, 0, 1.5);
    testVector.m_pLos = exp(-(10.0 - 6.5) / 32.6) * 0.32;
    testVector.m_typeId = ThreeGppIndoorMixedOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    // tests for the Indoor Open Office scenario
    testVector.m_positionA = Vector(0, 0, 3.0);
    testVector.m_positionB = Vector(5, 0, 1.5);
    testVector.m_pLos = 1;
    testVector.m_typeId = ThreeGppIndoorOpenOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 3.0);
    testVector.m_positionB = Vector(30, 0, 1.5);
    testVector.m_pLos = exp(-(30.0 - 5.0) / 70.8);
    testVector.m_typeId = ThreeGppIndoorOpenOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    testVector.m_positionA = Vector(0, 0, 3.0);
    testVector.m_positionB = Vector(100, 0, 1.5);
    testVector.m_pLos = exp(-(100.0 - 49.0) / 211.7) * 0.54;
    testVector.m_typeId = ThreeGppIndoorOpenOfficeChannelConditionModel::GetTypeId();
    m_testVectors.Add(testVector);

    // create the factory for the channel condition models
    ObjectFactory condModelFactory;

    // create the two nodes
    NodeContainer nodes;
    nodes.Create(2);

    // create the mobility models
    Ptr<MobilityModel> a = CreateObject<ConstantPositionMobilityModel>();
    Ptr<MobilityModel> b = CreateObject<ConstantPositionMobilityModel>();

    // aggregate the nodes and the mobility models
    nodes.Get(0)->AggregateObject(a);
    nodes.Get(1)->AggregateObject(b);

    // Get the channel condition multiple times and compute the LOS probability
    uint32_t numberOfReps = 500000;
    for (uint32_t i = 0; i < m_testVectors.GetN(); ++i)
    {
        testVector = m_testVectors.Get(i);

        // set the distance between the two nodes
        a->SetPosition(testVector.m_positionA);
        b->SetPosition(testVector.m_positionB);

        // create the channel condition model
        condModelFactory.SetTypeId(testVector.m_typeId);
        m_condModel = condModelFactory.Create<ThreeGppChannelConditionModel>();
        m_condModel->SetAttribute("UpdatePeriod", TimeValue(MilliSeconds(9)));

        m_numLos = 0;
        for (uint32_t j = 0; j < numberOfReps; j++)
        {
            Simulator::Schedule(MilliSeconds(10 * j),
                                &ThreeGppChannelConditionModelTestCase::EvaluateChannelCondition,
                                this,
                                a,
                                b);
        }

        Simulator::Run();
        Simulator::Destroy();

        double resultPlos = double(m_numLos) / double(numberOfReps);
        NS_LOG_DEBUG(testVector.m_typeId << "  a pos " << testVector.m_positionA << " b pos "
                                         << testVector.m_positionB << " numLos " << m_numLos
                                         << " numberOfReps " << numberOfReps << " resultPlos "
                                         << resultPlos << " ref " << testVector.m_pLos);
        NS_TEST_EXPECT_MSG_EQ_TOL(resultPlos,
                                  testVector.m_pLos,
                                  m_tolerance,
                                  "Got unexpected LOS probability");
    }
}

/**
 * @ingroup propagation-tests
 *
 * Test case for the 2D-in distance of the O2I links of the 3GPP scenarios. The
 * LOS probability of TR 38.901 Table 7.4.2-1 depends on the 2D-out distance, the
 * 2D distance without its 2D-in part, and the building penetration loss on the
 * same 2D-in distance, which is the minimum of two uniform variables, or a
 * single one for UMa and UMi below 6 GHz (Tables 7.4.3-2 and 7.4.3-3). The test
 * checks the mean of the 2D-in distance, the share of LOS links, and the
 * penetration loss, which is deterministic for a given distance below 6 GHz.
 */
class ThreeGppO2iDistanceTestCase : public TestCase
{
  public:
    /// A scenario and the O2I parameters of its links
    struct Scenario
    {
        std::string name;                             ///< scenario in the type names
        double frequency;                             ///< carrier frequency in Hz
        double hBs;                                   ///< BS height in m
        double distance2d;                            ///< 2D distance of the links in m
        double maxDistance2dIn;                       ///< maximum 2D-in distance in m
        bool sub6Ghz;                                 ///< whether Table 7.4.3-3 applies
        std::function<double(double)> losProbability; ///< LOS probability of a 2D-out distance
    };

    /**
     * Constructor.
     * @param scenario The scenario.
     * @param spatialConsistency Whether the inter-UE spatial consistency is enabled.
     */
    ThreeGppO2iDistanceTestCase(const Scenario& scenario, bool spatialConsistency);

  private:
    void DoRun() override;

    const uint32_t m_numLinks{10000}; ///< number of links
    Scenario m_scenario;              ///< the scenario
    bool m_spatialConsistency;        ///< whether the inter-UE spatial consistency is enabled
};

ThreeGppO2iDistanceTestCase::ThreeGppO2iDistanceTestCase(const Scenario& scenario,
                                                         bool spatialConsistency)
    : TestCase("Test the 2D-in distance of the " + scenario.name + " O2I links at " +
               std::to_string(scenario.frequency / 1e9) + " GHz" +
               (spatialConsistency ? " with the inter-UE spatial consistency" : "")),
      m_scenario(scenario),
      m_spatialConsistency(spatialConsistency)
{
}

void
ThreeGppO2iDistanceTestCase::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    ObjectFactory condFactory("ns3::ThreeGpp" + m_scenario.name + "ChannelConditionModel");
    condFactory.Set("O2iThreshold", DoubleValue(1));
    condFactory.Set("InterUeSpatialConsistency", BooleanValue(m_spatialConsistency));
    auto condModel = condFactory.Create<ChannelConditionModel>();
    ObjectFactory lossFactory("ns3::ThreeGpp" + m_scenario.name + "PropagationLossModel");
    lossFactory.Set("Frequency", DoubleValue(m_scenario.frequency));
    lossFactory.Set("ShadowingEnabled", BooleanValue(false));
    lossFactory.Set("ChannelConditionModel", PointerValue(condModel));
    auto lossOn = lossFactory.Create<ThreeGppPropagationLossModel>();
    lossFactory.Set("BuildingPenetrationLossesEnabled", BooleanValue(false));
    auto lossOff = lossFactory.Create<ThreeGppPropagationLossModel>();

    double meanDistance = 0;
    double meanProbability = 0;
    double losShare = 0;
    // far apart, so that the spatially consistent variables of the links are
    // independent
    const double spacing = 10000;
    NodeContainer sites(m_numLinks);
    NodeContainer terminals(m_numLinks);
    for (uint32_t i = 0; i < m_numLinks; i++)
    {
        auto siteMob = CreateObject<ConstantPositionMobilityModel>();
        siteMob->SetPosition(Vector(i * spacing, 0, m_scenario.hBs));
        sites.Get(i)->AggregateObject(siteMob);
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(i * spacing + m_scenario.distance2d, 0, 1.5));
        terminals.Get(i)->AggregateObject(utMob);

        const auto cond = condModel->GetChannelCondition(siteMob, utMob);
        NS_TEST_ASSERT_MSG_EQ(cond->GetO2iDistance2dIn().has_value(), true, "No 2D-in distance");
        const double distance2dIn = cond->GetO2iDistance2dIn().value();
        meanDistance += distance2dIn / m_numLinks;
        meanProbability +=
            m_scenario.losProbability(m_scenario.distance2d - distance2dIn) / m_numLinks;
        losShare += static_cast<double>(cond->IsLos()) / m_numLinks;

        const double penetrationLoss =
            lossOff->CalcRxPower(0, siteMob, utMob) - lossOn->CalcRxPower(0, siteMob, utMob);
        if (m_scenario.sub6Ghz)
        {
            NS_TEST_EXPECT_MSG_EQ_TOL(penetrationLoss,
                                      20 + 0.5 * distance2dIn,
                                      1e-9,
                                      "The penetration loss uses another 2D-in distance");
        }
    }

    // mean and variance of a uniform variable over [0, 1], or of the minimum of two
    const double mean = m_scenario.sub6Ghz ? 1.0 / 2 : 1.0 / 3;
    const double variance = m_scenario.sub6Ghz ? 1.0 / 12 : 1.0 / 18;
    NS_TEST_EXPECT_MSG_EQ_TOL(meanDistance,
                              mean * m_scenario.maxDistance2dIn,
                              4 * m_scenario.maxDistance2dIn * std::sqrt(variance / m_numLinks),
                              "Mean 2D-in distance");
    NS_TEST_EXPECT_MSG_EQ_TOL(losShare,
                              meanProbability,
                              4 * std::sqrt(meanProbability * (1 - meanProbability) / m_numLinks),
                              "Share of LOS links");
    Simulator::Destroy();
}

/**
 * @ingroup propagation-tests
 *
 * Test case for a channel condition model used in several simulations. The node
 * ids are reused after Simulator::Destroy(), so the BS found in a simulation must
 * not be taken as the BS of the following ones. The BS is the lower node, so that
 * it can only be identified by its net device.
 */
class ChannelConditionModelSiteCacheTestCase : public TestCase
{
  public:
    ChannelConditionModelSiteCacheTestCase()
        : TestCase("Test that the BS is identified again after Simulator::Destroy")
    {
    }

  private:
    void DoRun() override;
};

void
ChannelConditionModelSiteCacheTestCase::DoRun()
{
    auto condModel = CreateObject<AlwaysLosChannelConditionModel>();
    condModel->SetAttribute("SiteNetDeviceTypes", StringValue("ns3::SimpleNetDevice"));
    for (const uint32_t bsId : {0, 1, 0})
    {
        NodeContainer nodes(2);
        const uint32_t utId = 1 - bsId;
        // the test is only meaningful if the simulations share the node ids
        NS_TEST_ASSERT_MSG_EQ(nodes.Get(bsId)->GetId(), bsId, "Unexpected BS node id");
        NS_TEST_ASSERT_MSG_EQ(nodes.Get(utId)->GetId(), utId, "Unexpected UT node id");
        auto bsMob = CreateObject<ConstantPositionMobilityModel>();
        bsMob->SetPosition(Vector(0, 0, 10));
        nodes.Get(bsId)->AggregateObject(bsMob);
        nodes.Get(bsId)->AddDevice(CreateObject<SimpleNetDevice>());
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(100, 0, 22.5));
        nodes.Get(utId)->AggregateObject(utMob);

        const auto [bs, ut] = condModel->GetBsAndUt(bsMob, utMob);
        NS_TEST_EXPECT_MSG_EQ(bs, bsMob, "Wrong BS, node " << bsId << " is the BS");
        NS_TEST_EXPECT_MSG_EQ(ut, utMob, "Wrong UT, node " << utId << " is the UT");
        Simulator::Destroy();
    }
}

/**
 * @ingroup propagation-tests
 *
 * Test case for a 3GPP channel condition model used in two simulations. The
 * condition of a link is kept during a simulation, but the node ids are reused
 * after Simulator::Destroy(), so the second simulation must compute new ones. The
 * links are always in LOS in the first one, and almost never in the second one.
 */
class ThreeGppChannelConditionReuseTestCase : public TestCase
{
  public:
    ThreeGppChannelConditionReuseTestCase()
        : TestCase("Test that the channel condition is computed again after Simulator::Destroy")
    {
    }

  private:
    void DoRun() override;

    /**
     * Compute the share of LOS links of a new simulation, and destroy it.
     *
     * @param condModel The channel condition model.
     * @param distance The 2D distance of the links in m.
     * @return The share of LOS links.
     */
    double RunSimulation(Ptr<ChannelConditionModel> condModel, double distance) const;

    const uint32_t m_numLinks{100}; ///< number of links
};

double
ThreeGppChannelConditionReuseTestCase::RunSimulation(Ptr<ChannelConditionModel> condModel,
                                                     double distance) const
{
    NodeContainer bss(1);
    auto bsMob = CreateObject<ConstantPositionMobilityModel>();
    bsMob->SetPosition(Vector(0, 0, 10));
    bss.Get(0)->AggregateObject(bsMob);
    NodeContainer uts(m_numLinks);
    double losShare = 0;
    for (auto it = uts.Begin(); it != uts.End(); ++it)
    {
        auto utMob = CreateObject<ConstantPositionMobilityModel>();
        utMob->SetPosition(Vector(distance, 0, 1.5));
        (*it)->AggregateObject(utMob);
        losShare +=
            static_cast<double>(condModel->GetChannelCondition(bsMob, utMob)->IsLos()) / m_numLinks;
    }
    Simulator::Destroy();
    return losShare;
}

void
ThreeGppChannelConditionReuseTestCase::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    auto condModel = CreateObject<ThreeGppUmiStreetCanyonChannelConditionModel>();
    // TR 38.901 Table 7.4.2-1: LOS probability of 1 up to 18 m, and of 0.4% at 5 km
    NS_TEST_EXPECT_MSG_EQ_TOL(RunSimulation(condModel, 15), 1, 1e-9, "Links not in LOS");
    NS_TEST_EXPECT_MSG_LT(RunSimulation(condModel, 5000),
                          0.1,
                          "The conditions of the first simulation were reused");
}

/**
 * @ingroup propagation-tests
 *
 * Test suite for the channel condition models
 */
class ChannelConditionModelsTestSuite : public TestSuite
{
  public:
    ChannelConditionModelsTestSuite();
};

ChannelConditionModelsTestSuite::ChannelConditionModelsTestSuite()
    : TestSuite("propagation-channel-condition-model", Type::UNIT)
{
    AddTestCase(new ThreeGppChannelConditionModelTestCase, TestCase::Duration::QUICK);
    AddTestCase(new ChannelConditionModelSiteCacheTestCase, TestCase::Duration::QUICK);
    AddTestCase(new ThreeGppChannelConditionReuseTestCase, TestCase::Duration::QUICK);

    // LOS probabilities of TR 38.901 Table 7.4.2-1, for a UT height up to 13 m
    const auto rmaProbability = [](double distance) {
        return distance <= 10 ? 1.0 : std::exp(-(distance - 10) / 1000);
    };
    const auto umaProbability = [](double distance) {
        return distance <= 18 ? 1.0
                              : 18 / distance + std::exp(-distance / 63) * (1 - 18 / distance);
    };
    const auto umiProbability = [](double distance) {
        return distance <= 18 ? 1.0
                              : 18 / distance + std::exp(-distance / 36) * (1 - 18 / distance);
    };
    const std::vector<ThreeGppO2iDistanceTestCase::Scenario> scenarios{
        {"Rma", 3.5e9, 35, 700, 10, false, rmaProbability},
        {"Uma", 3.5e9, 25, 60, 25, true, umaProbability},
        {"Uma", 28e9, 25, 60, 25, false, umaProbability},
        {"UmiStreetCanyon", 3.5e9, 10, 50, 25, true, umiProbability},
        {"UmiStreetCanyon", 28e9, 10, 50, 25, false, umiProbability},
    };
    for (const auto& scenario : scenarios)
    {
        for (const bool spatialConsistency : {false, true})
        {
            AddTestCase(new ThreeGppO2iDistanceTestCase(scenario, spatialConsistency),
                        TestCase::Duration::QUICK);
        }
    }
}

/// Static variable for test initialization
static ChannelConditionModelsTestSuite g_channelConditionModelsTestSuite;
