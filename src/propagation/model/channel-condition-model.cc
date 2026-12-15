/*
 * Copyright (c) 2019 SIGNET Lab, Department of Information Engineering,
 * University of Padova
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "channel-condition-model.h"

#include "spatial-gaussian-field.h"

#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/geocentric-constant-position-mobility-model.h"
#include "ns3/log.h"
#include "ns3/mobility-model.h"
#include "ns3/net-device.h"
#include "ns3/node.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

#include <cmath>
#include <sstream>
#include <vector>

namespace
{

/// LOS/NLOS-state random fields, one per site, see SpatialGaussianField.
const ns3::SpatialGaussianField kLosNlosStateField{ns3::SpatialGaussianField::Salt::LOS_NLOS_STATE};

/**
 * Indoor-state and building-type random fields, see SpatialGaussianField. Both
 * are properties of the terminal location rather than of the link, so they are
 * not keyed on the site: a terminal has the same indoor state and building
 * type towards every site.
 */
const ns3::SpatialGaussianField kO2iStateField{ns3::SpatialGaussianField::Salt::O2I_STATE};

/// Field keys of kO2iStateField.
enum O2iStateFieldKey : uint64_t
{
    INDOOR_STATE = 0,
    BUILDING_TYPE = 1,
};

/// Correlation distance of the building type (low/high loss), TR 38.901 Sec. 7.6.3.3.
constexpr double kBuildingTypeCorrelationDistance = 50.0;

/**
 * Indoor-distance random fields, see SpatialGaussianField. The 2D-in distance is
 * a property of the terminal location rather than of the link, so the fields are
 * not keyed on the site. ThreeGppPropagationLossModel uses another key of the
 * same salt.
 */
const ns3::SpatialGaussianField kO2iDistanceField{ns3::SpatialGaussianField::Salt::O2I_PENETRATION};

/// Field keys of kO2iDistanceField.
enum O2iDistanceFieldKey : uint64_t
{
    DISTANCE_2D_IN_1 = 0, ///< first uniform variable of the 2D-in distance
    DISTANCE_2D_IN_2 = 1, ///< second uniform variable of the 2D-in distance
};

/// Correlation distance of the uniform variables of the 2D-in distance, TR 38.901 Sec. 7.6.3.3.
constexpr double kDistance2dInCorrelationDistance = 25.0;

/// NTN Dense Urban LOS probabilities from table 6.6.1-1 of 3GPP 38.811
const std::map<int, double> DenseUrbanLOSProb{
    {10, {0.282}},
    {20, {0.331}},
    {30, {0.398}},
    {40, {0.468}},
    {50, {0.537}},
    {60, {0.612}},
    {70, {0.738}},
    {80, {0.820}},
    {90, {0.981}},
};

/// NTN Urban LOS probabilities from table 6.6.1-1 of 3GPP 38.811
const std::map<int, double> UrbanLOSProb{
    {10, {0.246}},
    {20, {0.386}},
    {30, {0.493}},
    {40, {0.613}},
    {50, {0.726}},
    {60, {0.805}},
    {70, {0.919}},
    {80, {0.968}},
    {90, {0.992}},
};

/// NTN Suburban LOS probabilities from table 6.6.1-1 of 3GPP 38.811
const std::map<int, double> SuburbanRuralLOSProb{
    {10, {0.782}},
    {20, {0.869}},
    {30, {0.919}},
    {40, {0.929}},
    {50, {0.935}},
    {60, {0.940}},
    {70, {0.949}},
    {80, {0.952}},
    {90, {0.998}},
};

} // namespace

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("ChannelConditionModel");

NS_OBJECT_ENSURE_REGISTERED(ChannelCondition);

TypeId
ChannelCondition::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::ChannelCondition").SetParent<Object>().SetGroupName("Propagation");
    return tid;
}

ChannelCondition::ChannelCondition()
    : m_losCondition(LosConditionValue::LC_ND),
      m_o2iCondition(O2iConditionValue::O2I_ND),
      m_o2iLowHighCondition(O2iLowHighConditionValue::LH_O2I_ND)
{
}

ChannelCondition::ChannelCondition(ChannelCondition::LosConditionValue losCondition,
                                   ChannelCondition::O2iConditionValue o2iCondition,
                                   ChannelCondition::O2iLowHighConditionValue o2iLowHighCondition)
{
    m_losCondition = losCondition;
    m_o2iCondition = o2iCondition;
    m_o2iLowHighCondition = o2iLowHighCondition;
}

ChannelCondition::~ChannelCondition()
{
}

ChannelCondition::LosConditionValue
ChannelCondition::GetLosCondition() const
{
    return m_losCondition;
}

void
ChannelCondition::SetLosCondition(LosConditionValue cond)
{
    m_losCondition = cond;
}

ChannelCondition::O2iConditionValue
ChannelCondition::GetO2iCondition() const
{
    return m_o2iCondition;
}

void
ChannelCondition::SetO2iCondition(O2iConditionValue o2iCondition)
{
    m_o2iCondition = o2iCondition;
}

ChannelCondition::O2iLowHighConditionValue
ChannelCondition::GetO2iLowHighCondition() const
{
    return m_o2iLowHighCondition;
}

void
ChannelCondition::SetO2iLowHighCondition(O2iLowHighConditionValue o2iLowHighCondition)
{
    m_o2iLowHighCondition = o2iLowHighCondition;
}

std::optional<double>
ChannelCondition::GetO2iDistance2dIn() const
{
    return m_o2iDistance2dIn;
}

void
ChannelCondition::SetO2iDistance2dIn(double distance2dIn)
{
    m_o2iDistance2dIn = distance2dIn;
}

bool
ChannelCondition::IsLos() const
{
    return m_losCondition == ChannelCondition::LOS;
}

bool
ChannelCondition::IsNlos() const
{
    return m_losCondition == ChannelCondition::NLOS;
}

bool
ChannelCondition::IsNlosv() const
{
    return m_losCondition == ChannelCondition::NLOSv;
}

bool
ChannelCondition::IsO2i() const
{
    return m_o2iCondition == ChannelCondition::O2I;
}

bool
ChannelCondition::IsO2o() const
{
    return m_o2iCondition == ChannelCondition::O2O;
}

bool
ChannelCondition::IsI2i() const
{
    return m_o2iCondition == ChannelCondition::I2I;
}

bool
ChannelCondition::IsEqual(LosConditionValue losCondition, O2iConditionValue o2iCondition) const
{
    return m_losCondition == losCondition && m_o2iCondition == o2iCondition;
}

std::ostream&
operator<<(std::ostream& os, ChannelCondition::LosConditionValue cond)
{
    if (cond == ChannelCondition::LosConditionValue::LOS)
    {
        os << "LOS";
    }
    else if (cond == ChannelCondition::LosConditionValue::NLOS)
    {
        os << "NLOS";
    }
    else if (cond == ChannelCondition::LosConditionValue::NLOSv)
    {
        os << "NLOSv";
    }

    return os;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ChannelConditionModel);

TypeId
ChannelConditionModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::ChannelConditionModel")
            .SetParent<Object>()
            .SetGroupName("Propagation")
            .AddAttribute(
                "InterUeSpatialConsistency",
                "Enable inter-UE (drop-based) spatial consistency (3GPP TR 38.901 Sec. 7.6.3): "
                "the random variables of the LOS/NLOS state, indoor state and building type of "
                "the 3GPP channel condition models, and those of the propagation loss and "
                "channel models configured with this channel condition model, are drawn from "
                "spatially correlated fields sampled at the terminal position.",
                BooleanValue(false),
                MakeBooleanAccessor(&ChannelConditionModel::m_interUeSpatialConsistency),
                MakeBooleanChecker())
            .AddAttribute("SiteNetDeviceTypes",
                          "Comma-separated TypeId names of the net devices identifying the site "
                          "(base station) endpoint of a link, for the inter-UE spatial "
                          "consistency and for the models that depend on the BS and UT heights. "
                          "Child types are included. Types whose module is not loaded are "
                          "ignored.",
                          StringValue("ns3::LteEnbNetDevice,ns3::NrGnbNetDevice"),
                          MakeStringAccessor(&ChannelConditionModel::m_siteNetDeviceTypes),
                          MakeStringChecker());
    return tid;
}

ChannelConditionModel::ChannelConditionModel()
{
}

ChannelConditionModel::~ChannelConditionModel()
{
    m_clearCachesEvent.Cancel();
}

bool
ChannelConditionModel::IsInterUeSpatialConsistencyEnabled() const
{
    return m_interUeSpatialConsistency;
}

void
ChannelConditionModel::ClearCaches() const
{
    NS_LOG_FUNCTION(this);
    m_isSiteNodeCache.clear();
}

void
ChannelConditionModel::ScheduleClearCaches() const
{
    if (!m_clearCachesScheduled)
    {
        m_clearCachesScheduled = true;
        m_clearCachesEvent =
            Simulator::ScheduleDestroy(&ChannelConditionModel::HandleSimulatorDestroy, this);
    }
}

void
ChannelConditionModel::HandleSimulatorDestroy() const
{
    NS_LOG_FUNCTION(this);
    m_clearCachesScheduled = false;
    ClearCaches();
}

bool
ChannelConditionModel::IsSiteNode(Ptr<const Node> node) const
{
    auto [it, inserted] = m_isSiteNodeCache.try_emplace(node->GetId(), false);
    if (!inserted)
    {
        return it->second;
    }
    ScheduleClearCaches();
    // Looked up by name, so that the site devices of modules this one does
    // not depend on (lte, nr) are recognized when their module is loaded.
    std::vector<TypeId> siteTypes;
    std::istringstream names(m_siteNetDeviceTypes);
    std::string name;
    while (std::getline(names, name, ','))
    {
        TypeId tid;
        if (TypeId::LookupByNameFailSafe(name, &tid))
        {
            siteTypes.push_back(tid);
        }
    }
    for (uint32_t i = 0; i < node->GetNDevices() && !it->second; i++)
    {
        const TypeId deviceType = node->GetDevice(i)->GetInstanceTypeId();
        for (const auto& siteType : siteTypes)
        {
            if (deviceType == siteType || deviceType.IsChildOf(siteType))
            {
                it->second = true;
                break;
            }
        }
    }
    return it->second;
}

std::pair<Ptr<const MobilityModel>, Ptr<const MobilityModel>>
ChannelConditionModel::GetSiteAndTerminal(Ptr<const MobilityModel> a,
                                          Ptr<const MobilityModel> b) const
{
    Ptr<const Node> nodeA = a->GetObject<Node>();
    Ptr<const Node> nodeB = b->GetObject<Node>();
    const bool aIsSite = IsSiteNode(nodeA);
    const bool bIsSite = IsSiteNode(nodeB);
    if (aIsSite == bIsSite ? nodeA->GetId() <= nodeB->GetId() : aIsSite)
    {
        return {a, b};
    }
    return {b, a};
}

std::pair<Ptr<const MobilityModel>, Ptr<const MobilityModel>>
ChannelConditionModel::GetBsAndUt(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const
{
    Ptr<const Node> nodeA = a->GetObject<Node>();
    Ptr<const Node> nodeB = b->GetObject<Node>();
    const bool aIsSite = nodeA && IsSiteNode(nodeA);
    const bool bIsSite = nodeB && IsSiteNode(nodeB);
    if (aIsSite != bIsSite)
    {
        return aIsSite ? std::pair{a, b} : std::pair{b, a};
    }
    NS_LOG_WARN("The link is not between a BS and a UT: the 3GPP "
                << (aIsSite ? "backhaul" : "sidelink")
                << " channel model is not supported. Using the higher node as the BS.");
    return a->GetPosition().z >= b->GetPosition().z ? std::pair{a, b} : std::pair{b, a};
}

uint32_t
ChannelConditionModel::GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                                   Ptr<const ChannelCondition> cond) const
{
    if (cond->GetO2iCondition() != ChannelCondition::O2I)
    {
        return 0;
    }
    // Floor of the UT height model hUT = 3 (nfl - 1) + 1.5 of TR 38.901
    // Table 7.2-1, the ground floor being region 0 as the outdoor UTs
    const double floor = std::round((terminal->GetPosition().z - 1.5) / 3.0);
    return floor > 0 ? static_cast<uint32_t>(floor) : 0;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(AlwaysLosChannelConditionModel);

TypeId
AlwaysLosChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::AlwaysLosChannelConditionModel")
                            .SetParent<ChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<AlwaysLosChannelConditionModel>();
    return tid;
}

AlwaysLosChannelConditionModel::AlwaysLosChannelConditionModel()
{
}

AlwaysLosChannelConditionModel::~AlwaysLosChannelConditionModel()
{
}

Ptr<ChannelCondition>
AlwaysLosChannelConditionModel::GetChannelCondition(Ptr<const MobilityModel> /* a */,
                                                    Ptr<const MobilityModel> /* b */) const
{
    Ptr<ChannelCondition> c = CreateObject<ChannelCondition>(ChannelCondition::LOS);

    return c;
}

int64_t
AlwaysLosChannelConditionModel::AssignStreams(int64_t stream)
{
    return 0;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(NeverLosChannelConditionModel);

TypeId
NeverLosChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NeverLosChannelConditionModel")
                            .SetParent<ChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<NeverLosChannelConditionModel>();
    return tid;
}

NeverLosChannelConditionModel::NeverLosChannelConditionModel()
{
}

NeverLosChannelConditionModel::~NeverLosChannelConditionModel()
{
}

Ptr<ChannelCondition>
NeverLosChannelConditionModel::GetChannelCondition(Ptr<const MobilityModel> /* a */,
                                                   Ptr<const MobilityModel> /* b */) const
{
    Ptr<ChannelCondition> c = CreateObject<ChannelCondition>(ChannelCondition::NLOS);

    return c;
}

int64_t
NeverLosChannelConditionModel::AssignStreams(int64_t stream)
{
    return 0;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(NeverLosVehicleChannelConditionModel);

TypeId
NeverLosVehicleChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::NeverLosVehicleChannelConditionModel")
                            .SetParent<ChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<NeverLosVehicleChannelConditionModel>();
    return tid;
}

NeverLosVehicleChannelConditionModel::NeverLosVehicleChannelConditionModel()
{
}

NeverLosVehicleChannelConditionModel::~NeverLosVehicleChannelConditionModel()
{
}

Ptr<ChannelCondition>
NeverLosVehicleChannelConditionModel::GetChannelCondition(Ptr<const MobilityModel> /* a */,
                                                          Ptr<const MobilityModel> /* b */) const
{
    Ptr<ChannelCondition> c = CreateObject<ChannelCondition>(ChannelCondition::NLOSv);

    return c;
}

int64_t
NeverLosVehicleChannelConditionModel::AssignStreams(int64_t /* stream */)
{
    return 0;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppChannelConditionModel);

TypeId
ThreeGppChannelConditionModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::ThreeGppChannelConditionModel")
            .SetParent<ChannelConditionModel>()
            .SetGroupName("Propagation")
            .AddAttribute(
                "UpdatePeriod",
                "Specifies the time period after which the channel "
                "condition is recomputed. If set to 0, the channel condition is never updated.",
                TimeValue(MilliSeconds(0)),
                MakeTimeAccessor(&ThreeGppChannelConditionModel::m_updatePeriod),
                MakeTimeChecker())
            .AddAttribute("O2iThreshold",
                          "Specifies what will be the ratio of O2I channel "
                          "conditions. Default value is 0 that corresponds to 0 O2I losses.",
                          DoubleValue(0.0),
                          MakeDoubleAccessor(&ThreeGppChannelConditionModel::m_o2iThreshold),
                          MakeDoubleChecker<double>(0, 1))
            .AddAttribute("O2iLowLossThreshold",
                          "Specifies what will be the ratio of O2I "
                          "low - high penetration losses. Default value is 1.0 meaning that"
                          "all losses will be low",
                          DoubleValue(1.0),
                          MakeDoubleAccessor(&ThreeGppChannelConditionModel::m_o2iLowLossThreshold),
                          MakeDoubleChecker<double>(0, 1))
            .AddAttribute("LinkO2iConditionToAntennaHeight",
                          "Specifies whether the O2I condition will "
                          "be determined based on the UE height, i.e. if the UE height is 1.5 then "
                          "it is O2O, "
                          "otherwise it is O2I.",
                          BooleanValue(false),
                          MakeBooleanAccessor(
                              &ThreeGppChannelConditionModel::m_linkO2iConditionToAntennaHeight),
                          MakeBooleanChecker());
    return tid;
}

ThreeGppChannelConditionModel::ThreeGppChannelConditionModel()
    : ChannelConditionModel()
{
    m_uniformVar = CreateObject<UniformRandomVariable>();
    m_uniformVar->SetAttribute("Min", DoubleValue(0));
    m_uniformVar->SetAttribute("Max", DoubleValue(1));

    m_uniformVarO2i = CreateObject<UniformRandomVariable>();
    m_uniformO2iLowHighLossVar = CreateObject<UniformRandomVariable>();
}

ThreeGppChannelConditionModel::~ThreeGppChannelConditionModel()
{
}

void
ThreeGppChannelConditionModel::DoDispose()
{
    m_channelConditionMap.clear();
    m_updatePeriod = Seconds(0);
}

void
ThreeGppChannelConditionModel::ClearCaches() const
{
    ChannelConditionModel::ClearCaches();
    m_channelConditionMap.clear();
}

Ptr<ChannelCondition>
ThreeGppChannelConditionModel::GetChannelCondition(Ptr<const MobilityModel> a,
                                                   Ptr<const MobilityModel> b) const
{
    Ptr<ChannelCondition> cond;

    // get the key for this channel
    uint32_t key = GetKey(a, b);

    bool notFound = false; // indicates if the channel condition is not present in the map
    bool update = false;   // indicates if the channel condition has to be updated

    // look for the channel condition in m_channelConditionMap
    auto mapItem = m_channelConditionMap.find(key);
    if (mapItem != m_channelConditionMap.end())
    {
        NS_LOG_DEBUG("found the channel condition in the map");
        cond = mapItem->second.m_condition;

        // check if it has to be updated
        if (!m_updatePeriod.IsZero() &&
            Simulator::Now() - mapItem->second.m_generatedTime > m_updatePeriod)
        {
            NS_LOG_DEBUG("it has to be updated");
            update = true;
        }
    }
    else
    {
        NS_LOG_DEBUG("channel condition not found");
        notFound = true;
    }

    // if the channel condition was not found or if it has to be updated
    // generate a new channel condition
    if (notFound || update)
    {
        // the 2D-in distance of an O2I link is kept across the updates of its condition
        cond = ComputeChannelCondition(a, b, update ? cond->GetO2iDistance2dIn() : std::nullopt);
        // store the channel condition in m_channelConditionMap, used as cache
        Item mapItem;
        mapItem.m_condition = cond;
        mapItem.m_generatedTime = Simulator::Now();
        m_channelConditionMap[key] = mapItem;
        ScheduleClearCaches();
    }

    return cond;
}

double
ThreeGppChannelConditionModel::GetLosNlosStateCorrelationDistance() const
{
    // TR 38.901 Table 7.6.3.1-2, LOS/NLOS-state correlation distance of UMa.
    // Also used as fallback by scenarios without a table entry: the NTN models
    // (TR 38.811 defers to the TR 38.901 spatial-consistency framework without
    // its own distances) and the probabilistic V2V models (TR 37.885 Table
    // 6.2.3-1 defines V2V-specific spatial-consistency distances that a
    // subclass override could adopt).
    return 50.0;
}

double
ThreeGppChannelConditionModel::GetIndoorStateCorrelationDistance() const
{
    // TR 38.901 Table 7.6.3.1-2, indoor/outdoor-state correlation distance of
    // RMa, UMi and UMa (N/A for InH, where every terminal is indoor).
    return 50.0;
}

ChannelCondition::O2iConditionValue
ThreeGppChannelConditionModel::ComputeO2i(Ptr<const MobilityModel> a,
                                          Ptr<const MobilityModel> b) const
{
    double o2iProb;
    if (IsInterUeSpatialConsistencyEnabled())
    {
        // Spatially consistent indoor state (TR 38.901 Sec. 7.6.3.3), with
        // the same procedure as the LOS/NLOS state.
        const Vector termPos = GetSiteAndTerminal(a, b).second->GetPosition();
        o2iProb = kO2iStateField.SampleUniform(INDOOR_STATE,
                                               termPos,
                                               GetIndoorStateCorrelationDistance());
    }
    else
    {
        o2iProb = m_uniformVarO2i->GetValue(0, 1);
    }

    if (m_linkO2iConditionToAntennaHeight)
    {
        if (std::min(a->GetPosition().z, b->GetPosition().z) == 1.5)
        {
            return ChannelCondition::O2iConditionValue::O2O;
        }
        else
        {
            return ChannelCondition::O2iConditionValue::O2I;
        }
    }
    else
    {
        if (o2iProb < m_o2iThreshold)
        {
            NS_LOG_INFO("Return O2i condition ....");
            return ChannelCondition::O2iConditionValue::O2I;
        }
        else
        {
            NS_LOG_INFO("Return O2o condition ....");
            return ChannelCondition::O2iConditionValue::O2O;
        }
    }
}

Ptr<ChannelCondition>
ThreeGppChannelConditionModel::ComputeChannelCondition(Ptr<const MobilityModel> a,
                                                       Ptr<const MobilityModel> b,
                                                       std::optional<double> distance2dIn) const
{
    NS_LOG_FUNCTION(this << a << b);
    Ptr<ChannelCondition> cond = CreateObject<ChannelCondition>();

    cond->SetO2iCondition(ComputeO2i(a, b));

    if (cond->GetO2iCondition() == ChannelCondition::O2iConditionValue::O2I)
    {
        // Since we have O2I penetration losses, we should choose based on the
        // threshold if it will be low or high penetration losses
        // (see TR38.901 Table 7.4.3)
        // With spatial consistency the building type is drawn from a field
        // sampled at the terminal position (TR 38.901 Sec. 7.6.3.3).
        const double o2iLowHighLossProb =
            IsInterUeSpatialConsistencyEnabled()
                ? kO2iStateField.SampleUniform(BUILDING_TYPE,
                                               GetSiteAndTerminal(a, b).second->GetPosition(),
                                               kBuildingTypeCorrelationDistance)
                : m_uniformO2iLowHighLossVar->GetValue(0, 1);
        ChannelCondition::O2iLowHighConditionValue lowHighLossCondition;

        if (o2iLowHighLossProb < m_o2iLowLossThreshold)
        {
            lowHighLossCondition = ChannelCondition::O2iLowHighConditionValue::LOW;
        }
        else
        {
            lowHighLossCondition = ChannelCondition::O2iLowHighConditionValue::HIGH;
        }
        cond->SetO2iLowHighCondition(lowHighLossCondition);

        if (GetO2iDistance2dInMax() > 0)
        {
            // a spatially consistent distance follows the terminal position
            if (!distance2dIn.has_value() || IsInterUeSpatialConsistencyEnabled())
            {
                distance2dIn = ComputeO2iDistance2dIn(a, b);
            }
            cond->SetO2iDistance2dIn(distance2dIn.value());
        }
    }

    // compute the LOS probability, which depends on the outdoor part of the distance
    const auto o2iDistance2dIn = cond->GetO2iDistance2dIn();
    double pLos = o2iDistance2dIn ? ComputePlosO2i(a, b, *o2iDistance2dIn) : ComputePlos(a, b);
    double pNlos = o2iDistance2dIn ? 1 - pLos : ComputePnlos(a, b);

    // draw a random value
    double pRef;
    if (IsInterUeSpatialConsistencyEnabled())
    {
        // Drop-based spatially consistent LOS/NLOS state (TR 38.901 Sec.
        // 7.6.3.3): nearby terminals compare a consistent variate, sampled
        // from the field of the site at the terminal position, against the
        // LOS probability.
        const auto [site, terminal] = GetSiteAndTerminal(a, b);
        pRef = kLosNlosStateField.SampleUniform(site->GetObject<Node>()->GetId(),
                                                terminal->GetPosition(),
                                                GetLosNlosStateCorrelationDistance());
    }
    else
    {
        pRef = m_uniformVar->GetValue();
    }

    NS_LOG_DEBUG("pRef " << pRef << " pLos " << pLos << " pNlos " << pNlos);

    // get the channel condition
    if (pRef <= pLos)
    {
        // LOS
        cond->SetLosCondition(ChannelCondition::LosConditionValue::LOS);
    }
    else if (pRef <= pLos + pNlos)
    {
        // NLOS
        cond->SetLosCondition(ChannelCondition::LosConditionValue::NLOS);
    }
    else
    {
        // NLOSv (added to support vehicular scenarios)
        cond->SetLosCondition(ChannelCondition::LosConditionValue::NLOSv);
    }

    return cond;
}

double
ThreeGppChannelConditionModel::SampleO2iDistance2dIn(const Vector& position,
                                                     double maxDistance,
                                                     bool minOfTwo)
{
    double u = kO2iDistanceField.SampleUniform(DISTANCE_2D_IN_1,
                                               position,
                                               kDistance2dInCorrelationDistance);
    if (minOfTwo)
    {
        u = std::min(u,
                     kO2iDistanceField.SampleUniform(DISTANCE_2D_IN_2,
                                                     position,
                                                     kDistance2dInCorrelationDistance));
    }
    return u * maxDistance;
}

void
ThreeGppChannelConditionModel::SetO2iSub6GhzDistance2dIn(bool sub6Ghz)
{
    NS_LOG_FUNCTION(this << sub6Ghz);
    m_o2iSub6GhzDistance2dIn = sub6Ghz;
}

double
ThreeGppChannelConditionModel::GetO2iDistance2dInMax() const
{
    return 0;
}

double
ThreeGppChannelConditionModel::ComputeO2iDistance2dIn(Ptr<const MobilityModel> a,
                                                      Ptr<const MobilityModel> b) const
{
    const double maxDistance = GetO2iDistance2dInMax();
    if (IsInterUeSpatialConsistencyEnabled())
    {
        return SampleO2iDistance2dIn(GetSiteAndTerminal(a, b).second->GetPosition(),
                                     maxDistance,
                                     !m_o2iSub6GhzDistance2dIn);
    }
    const double distance = m_uniformO2iLowHighLossVar->GetValue(0, maxDistance);
    return m_o2iSub6GhzDistance2dIn
               ? distance
               : std::min(distance, m_uniformO2iLowHighLossVar->GetValue(0, maxDistance));
}

double
ThreeGppChannelConditionModel::ComputePlosO2i(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b,
                                              double distance2dIn [[maybe_unused]]) const
{
    return ComputePlos(a, b);
}

double
ThreeGppChannelConditionModel::ComputePnlos(Ptr<const MobilityModel> a,
                                            Ptr<const MobilityModel> b) const
{
    NS_LOG_FUNCTION(this << a << b);
    // by default returns 1 - PLOS
    return (1 - ComputePlos(a, b));
}

int64_t
ThreeGppChannelConditionModel::AssignStreams(int64_t stream)
{
    m_uniformVar->SetStream(stream);
    m_uniformVarO2i->SetStream(stream + 1);
    m_uniformO2iLowHighLossVar->SetStream(stream + 2);

    return 3;
}

double
ThreeGppChannelConditionModel::Calculate2dDistance(const Vector& a, const Vector& b)
{
    double x = a.x - b.x;
    double y = a.y - b.y;
    double distance2D = sqrt(x * x + y * y);

    return distance2D;
}

uint32_t
ThreeGppChannelConditionModel::GetKey(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b)
{
    // use the nodes ids to obtain a unique key for the channel between a and b
    // sort the nodes ids so that the key is reciprocal
    uint32_t x1 = std::min(a->GetObject<Node>()->GetId(), b->GetObject<Node>()->GetId());
    uint32_t x2 = std::max(a->GetObject<Node>()->GetId(), b->GetObject<Node>()->GetId());

    // use the cantor function to obtain the key
    uint32_t key = (((x1 + x2) * (x1 + x2 + 1)) / 2) + x2;

    return key;
}

std::tuple<double, double>
ThreeGppChannelConditionModel::GetQuantizedElevationAngle(Ptr<const MobilityModel> a,
                                                          Ptr<const MobilityModel> b)
{
    Ptr<MobilityModel> aMobNonConst = ConstCast<MobilityModel>(a);
    Ptr<MobilityModel> bMobNonConst = ConstCast<MobilityModel>(b);

    // check if aMob and bMob are of type GeocentricConstantPositionMobilityModel
    auto aNTNMob = DynamicCast<GeocentricConstantPositionMobilityModel>(aMobNonConst);
    auto bNTNMob = DynamicCast<GeocentricConstantPositionMobilityModel>(bMobNonConst);
    NS_ASSERT_MSG(aNTNMob && bNTNMob,
                  "Mobility Models need to be of type Geocentric for NTN scenarios");

    double elevAngle = aNTNMob->GetElevationAngle(bNTNMob);
    // Coincident positions yield an undefined (NaN) elevation angle; treat it as
    // below the table domain so that the raw NaN reaches the callers, which
    // handle it as out of the model domain
    if (!std::isfinite(elevAngle))
    {
        return std::make_tuple(elevAngle, 10);
    }
    // Round the elevation angle into a two-digits integer between 10 and 90, as specified in
    // Sec. 6.6.1, 3GPP TR 38.811 v15.4.0
    int elevAngleQuantized = (elevAngle < 10) ? 10 : round(elevAngle / 10) * 10;
    NS_ASSERT_MSG((elevAngleQuantized >= 10) && (elevAngleQuantized <= 90),
                  "Invalid elevation angle!");

    return std::make_tuple(elevAngle, elevAngleQuantized);
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppRmaChannelConditionModel);

TypeId
ThreeGppRmaChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppRmaChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppRmaChannelConditionModel>();
    return tid;
}

ThreeGppRmaChannelConditionModel::ThreeGppRmaChannelConditionModel()
    : ThreeGppChannelConditionModel()
{
}

ThreeGppRmaChannelConditionModel::~ThreeGppRmaChannelConditionModel()
{
}

double
ThreeGppRmaChannelConditionModel::GetLosNlosStateCorrelationDistance() const
{
    return 60.0; // TR 38.901 Table 7.6.3.1-2
}

double
ThreeGppRmaChannelConditionModel::GetO2iDistance2dInMax() const
{
    return 10; // TR 38.901 Sec. 7.4.3.1
}

double
ThreeGppRmaChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const
{
    NS_LOG_FUNCTION(this << a << b);
    return ComputePlosO2i(a, b, 0);
}

double
ThreeGppRmaChannelConditionModel::ComputePlosO2i(Ptr<const MobilityModel> a,
                                                 Ptr<const MobilityModel> b,
                                                 double distance2dIn) const
{
    // compute the 2D distance between a and b, without its indoor part
    double distance2D =
        std::max(Calculate2dDistance(a->GetPosition(), b->GetPosition()) - distance2dIn, 0.0);

    // NOTE: no indication is given about the heights of the BS and the UT used
    // to derive the LOS probability

    // compute the LOS probability (see 3GPP TR 38.901, Sec. 7.4.2)
    double pLos = 0.0;
    if (distance2D <= 10.0)
    {
        pLos = 1.0;
    }
    else
    {
        pLos = exp(-(distance2D - 10.0) / 1000.0);
    }

    return pLos;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppUmaChannelConditionModel);

TypeId
ThreeGppUmaChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppUmaChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppUmaChannelConditionModel>();
    return tid;
}

ThreeGppUmaChannelConditionModel::ThreeGppUmaChannelConditionModel()
    : ThreeGppChannelConditionModel()
{
}

ThreeGppUmaChannelConditionModel::~ThreeGppUmaChannelConditionModel()
{
}

double
ThreeGppUmaChannelConditionModel::GetO2iDistance2dInMax() const
{
    return 25; // TR 38.901 Sec. 7.4.3.1
}

double
ThreeGppUmaChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const
{
    NS_LOG_FUNCTION(this << a << b);
    return ComputePlosO2i(a, b, 0);
}

double
ThreeGppUmaChannelConditionModel::ComputePlosO2i(Ptr<const MobilityModel> a,
                                                 Ptr<const MobilityModel> b,
                                                 double distance2dIn) const
{
    // compute the 2D distance between a and b, without its indoor part
    double distance2D =
        std::max(Calculate2dDistance(a->GetPosition(), b->GetPosition()) - distance2dIn, 0.0);

    const auto [bsMob, utMob] = GetBsAndUt(a, b);

    // retrieve h_UT, it should be smaller than 23 m
    double h_UT = utMob->GetPosition().z;
    if (h_UT > 23.0)
    {
        NS_LOG_WARN(
            "The height of the UT should be smaller than 23 m (see TR 38.901, Table 7.4.2-1)");
    }

    // retrieve h_BS, it should be equal to 25 m
    double h_BS = bsMob->GetPosition().z;
    if (h_BS != 25.0)
    {
        NS_LOG_WARN("The LOS probability was derived assuming BS antenna heights of 25 m (see TR "
                    "38.901, Table 7.4.2-1)");
    }

    // compute the LOS probability (see 3GPP TR 38.901, Sec. 7.4.2)
    double pLos = 0.0;
    if (distance2D <= 18.0)
    {
        pLos = 1.0;
    }
    else
    {
        // compute C'(h_UT)
        double c = 0.0;
        if (h_UT <= 13.0)
        {
            c = 0;
        }
        else
        {
            c = pow((h_UT - 13.0) / 10.0, 1.5);
        }

        pLos = (18.0 / distance2D + exp(-distance2D / 63.0) * (1.0 - 18.0 / distance2D)) *
               (1.0 + c * 5.0 / 4.0 * pow(distance2D / 100.0, 3.0) * exp(-distance2D / 150.0));
    }

    return pLos;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppUmiStreetCanyonChannelConditionModel);

TypeId
ThreeGppUmiStreetCanyonChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppUmiStreetCanyonChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppUmiStreetCanyonChannelConditionModel>();
    return tid;
}

ThreeGppUmiStreetCanyonChannelConditionModel::ThreeGppUmiStreetCanyonChannelConditionModel()
    : ThreeGppChannelConditionModel()
{
}

ThreeGppUmiStreetCanyonChannelConditionModel::~ThreeGppUmiStreetCanyonChannelConditionModel()
{
}

double
ThreeGppUmiStreetCanyonChannelConditionModel::GetO2iDistance2dInMax() const
{
    return 25; // TR 38.901 Sec. 7.4.3.1
}

double
ThreeGppUmiStreetCanyonChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                          Ptr<const MobilityModel> b) const
{
    NS_LOG_FUNCTION(this << a << b);
    return ComputePlosO2i(a, b, 0);
}

double
ThreeGppUmiStreetCanyonChannelConditionModel::ComputePlosO2i(Ptr<const MobilityModel> a,
                                                             Ptr<const MobilityModel> b,
                                                             double distance2dIn) const
{
    // compute the 2D distance between a and b, without its indoor part
    double distance2D =
        std::max(Calculate2dDistance(a->GetPosition(), b->GetPosition()) - distance2dIn, 0.0);

    // NOTE: no indication is given about the UT height used to derive the
    // LOS probability

    // h_BS should be equal to 10 m. We check if at least one of the two
    // nodes has height equal to 10 m
    if (a->GetPosition().z != 10.0 && b->GetPosition().z != 10.0)
    {
        NS_LOG_WARN("The LOS probability was derived assuming BS antenna heights of 10 m (see TR "
                    "38.901, Table 7.4.2-1)");
    }

    // compute the LOS probability (see 3GPP TR 38.901, Sec. 7.4.2)
    double pLos = 0.0;
    if (distance2D <= 18.0)
    {
        pLos = 1.0;
    }
    else
    {
        pLos = 18.0 / distance2D + exp(-distance2D / 36.0) * (1.0 - 18.0 / distance2D);
    }

    return pLos;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppIndoorMixedOfficeChannelConditionModel);

TypeId
ThreeGppIndoorMixedOfficeChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppIndoorMixedOfficeChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppIndoorMixedOfficeChannelConditionModel>();
    return tid;
}

ThreeGppIndoorMixedOfficeChannelConditionModel::ThreeGppIndoorMixedOfficeChannelConditionModel()
    : ThreeGppChannelConditionModel()
{
}

ThreeGppIndoorMixedOfficeChannelConditionModel::~ThreeGppIndoorMixedOfficeChannelConditionModel()
{
}

double
ThreeGppIndoorMixedOfficeChannelConditionModel::GetLosNlosStateCorrelationDistance() const
{
    return 10.0; // TR 38.901 Table 7.6.3.1-2
}

double
ThreeGppIndoorMixedOfficeChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                            Ptr<const MobilityModel> b) const
{
    // compute the 2D distance between a and b
    double distance2D = Calculate2dDistance(a->GetPosition(), b->GetPosition());

    // NOTE: no indication is given about the UT height used to derive the
    // LOS probability

    // retrieve h_BS, it should be equal to 3 m
    double h_BS = std::max(a->GetPosition().z, b->GetPosition().z);
    if (h_BS != 3.0)
    {
        NS_LOG_WARN("The LOS probability was derived assuming BS antenna heights of 3 m (see TR "
                    "38.901, Table 7.4.2-1)");
    }

    // compute the LOS probability (see 3GPP TR 38.901, Sec. 7.4.2)
    double pLos = 0.0;
    if (distance2D <= 1.2)
    {
        pLos = 1.0;
    }
    else if (distance2D > 1.2 && distance2D < 6.5)
    {
        pLos = exp(-(distance2D - 1.2) / 4.7);
    }
    else
    {
        pLos = exp(-(distance2D - 6.5) / 32.6) * 0.32;
    }

    return pLos;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppIndoorOpenOfficeChannelConditionModel);

TypeId
ThreeGppIndoorOpenOfficeChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppIndoorOpenOfficeChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppIndoorOpenOfficeChannelConditionModel>();
    return tid;
}

ThreeGppIndoorOpenOfficeChannelConditionModel::ThreeGppIndoorOpenOfficeChannelConditionModel()
    : ThreeGppChannelConditionModel()
{
}

ThreeGppIndoorOpenOfficeChannelConditionModel::~ThreeGppIndoorOpenOfficeChannelConditionModel()
{
}

double
ThreeGppIndoorOpenOfficeChannelConditionModel::GetLosNlosStateCorrelationDistance() const
{
    return 10.0; // TR 38.901 Table 7.6.3.1-2
}

double
ThreeGppIndoorOpenOfficeChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                           Ptr<const MobilityModel> b) const
{
    // compute the 2D distance between a and b
    double distance2D = Calculate2dDistance(a->GetPosition(), b->GetPosition());

    // NOTE: no indication is given about the UT height used to derive the
    // LOS probability

    // retrieve h_BS, it should be equal to 3 m
    double h_BS = std::max(a->GetPosition().z, b->GetPosition().z);
    if (h_BS != 3.0)
    {
        NS_LOG_WARN("The LOS probability was derived assuming BS antenna heights of 3 m (see TR "
                    "38.901, Table 7.4.2-1)");
    }

    // compute the LOS probability (see 3GPP TR 38.901, Sec. 7.4.2)
    double pLos = 0.0;
    if (distance2D <= 5.0)
    {
        pLos = 1.0;
    }
    else if (distance2D > 5.0 && distance2D <= 49.0)
    {
        pLos = exp(-(distance2D - 5.0) / 70.8);
    }
    else
    {
        pLos = exp(-(distance2D - 49.0) / 211.7) * 0.54;
    }

    return pLos;
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppNTNDenseUrbanChannelConditionModel);

TypeId
ThreeGppNTNDenseUrbanChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppNTNDenseUrbanChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppNTNDenseUrbanChannelConditionModel>();
    return tid;
}

double
ThreeGppNTNDenseUrbanChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                        Ptr<const MobilityModel> b) const
{
    // Compute the LOS probability (see 3GPP TR 38.811, Table 6.6.1-1).
    // The elevation angle is first quantized to one of the reference angles.
    auto [elevAngle, quantizedElevAngle] = GetQuantizedElevationAngle(a, b);
    return DenseUrbanLOSProb.at(quantizedElevAngle);
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppNTNUrbanChannelConditionModel);

TypeId
ThreeGppNTNUrbanChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppNTNUrbanChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppNTNUrbanChannelConditionModel>();
    return tid;
}

double
ThreeGppNTNUrbanChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                   Ptr<const MobilityModel> b) const
{
    // Compute the LOS probability (see 3GPP TR 38.811, Table 6.6.1-1).
    // The elevation angle is first quantized to one of the reference angles.
    auto [elevAngle, quantizedElevAngle] = GetQuantizedElevationAngle(a, b);
    return UrbanLOSProb.at(quantizedElevAngle);
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppNTNSuburbanChannelConditionModel);

TypeId
ThreeGppNTNSuburbanChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppNTNSuburbanChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppNTNSuburbanChannelConditionModel>();
    return tid;
}

double
ThreeGppNTNSuburbanChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                      Ptr<const MobilityModel> b) const
{
    // Compute the LOS probability (see 3GPP TR 38.811, Table 6.6.1-1).
    // The elevation angle is first quantized to one of the reference angles.
    auto [elevAngle, quantizedElevAngle] = GetQuantizedElevationAngle(a, b);
    return SuburbanRuralLOSProb.at(quantizedElevAngle);
}

// ------------------------------------------------------------------------- //

NS_OBJECT_ENSURE_REGISTERED(ThreeGppNTNRuralChannelConditionModel);

TypeId
ThreeGppNTNRuralChannelConditionModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::ThreeGppNTNRuralChannelConditionModel")
                            .SetParent<ThreeGppChannelConditionModel>()
                            .SetGroupName("Propagation")
                            .AddConstructor<ThreeGppNTNRuralChannelConditionModel>();
    return tid;
}

double
ThreeGppNTNRuralChannelConditionModel::ComputePlos(Ptr<const MobilityModel> a,
                                                   Ptr<const MobilityModel> b) const
{
    // Compute the LOS probability (see 3GPP TR 38.811, Table 6.6.1-1).
    // The elevation angle is first quantized to one of the reference angles.
    auto [elevAngle, quantizedElevAngle] = GetQuantizedElevationAngle(a, b);
    return SuburbanRuralLOSProb.at(quantizedElevAngle);
}

uint32_t
ThreeGppIndoorMixedOfficeChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

uint32_t
ThreeGppIndoorOpenOfficeChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

uint32_t
ThreeGppNTNDenseUrbanChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

uint32_t
ThreeGppNTNUrbanChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

uint32_t
ThreeGppNTNSuburbanChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

uint32_t
ThreeGppNTNRuralChannelConditionModel::GetSpatialConsistencyRegion(
    Ptr<const MobilityModel> /* terminal */,
    Ptr<const ChannelCondition> /* cond */) const
{
    return 0;
}

} // namespace ns3
