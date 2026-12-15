/*
 * Copyright (c) 2019 SIGNET Lab, Department of Information Engineering,
 * University of Padova
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef CHANNEL_CONDITION_MODEL_H
#define CHANNEL_CONDITION_MODEL_H

#include "ns3/event-id.h"
#include "ns3/nstime.h"
#include "ns3/object.h"
#include "ns3/random-variable-stream.h"
#include "ns3/vector.h"

#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace ns3
{

class MobilityModel;
class Node;

/**
 * @ingroup propagation
 *
 * @brief Carries information about the LOS/NLOS channel state
 *
 * Additional information about the channel condition can be aggregated to instances of
 * this class.
 */
class ChannelCondition : public Object
{
  public:
    /**
     * Possible values for Line-of-Sight condition.
     */
    enum LosConditionValue
    {
        LOS,   //!< Line of Sight
        NLOS,  //!< Non Line of Sight
        NLOSv, //!< Non Line of Sight due to a vehicle
        LC_ND  //!< Los condition not defined
    };

    /**
     * Possible values for Outdoor to Indoor condition.
     */
    enum O2iConditionValue
    {
        O2O,   //!< Outdoor to Outdoor
        O2I,   //!< Outdoor to Indoor
        I2I,   //!< Indoor to Indoor
        O2I_ND //!< Outdoor to Indoor condition not defined
    };

    /**
     * Possible values for Low-High Penetration Loss condition.
     */
    enum O2iLowHighConditionValue
    {
        LOW,      //!< Low Penetration Losses
        HIGH,     //!< High Penetration Losses
        LH_O2I_ND //!< Low-High Penetration Losses not defined
    };

    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ChannelCondition class
     */
    ChannelCondition();

    /**
     * Constructor for the ChannelCondition class
     * @param losCondition the LOS condition value
     * @param o2iCondition the O2I condition value (by default is set to O2O)
     * @param o2iLowHighCondition the O2I Low-High Building Penetration loss condition value (by
     * default is set to LOW)
     */
    ChannelCondition(LosConditionValue losCondition,
                     O2iConditionValue o2iCondition = O2O,
                     O2iLowHighConditionValue o2iLowHighCondition = LOW);

    /**
     * Destructor for the ChannelCondition class
     */
    ~ChannelCondition() override;

    /**
     * Get the LosConditionValue containing the information about the LOS/NLOS
     * state of the channel
     *
     * @return the LosConditionValue
     */
    LosConditionValue GetLosCondition() const;

    /**
     * Set the LosConditionValue with the information about the LOS/NLOS
     * state of the channel
     *
     * @param losCondition the LosConditionValue
     */
    void SetLosCondition(LosConditionValue losCondition);

    /**
     * Get the O2iConditionValue containing the information about the O2I
     * state of the channel
     *
     * @return the O2iConditionValue
     */
    O2iConditionValue GetO2iCondition() const;

    /**
     * Set the O2iConditionValue containing the information about the O2I
     * state of the channel
     *
     * @param o2iCondition the O2iConditionValue
     */
    void SetO2iCondition(O2iConditionValue o2iCondition);

    /**
     * Get the O2iLowHighConditionValue containing the information about the O2I
     * building penetration losses (low or high)
     *
     * @return the O2iLowHighConditionValue
     */
    O2iLowHighConditionValue GetO2iLowHighCondition() const;

    /**
     * Set the O2iLowHighConditionValue containing the information about the O2I
     * building penetration losses (low or high)
     *
     * @param o2iLowHighCondition the O2iLowHighConditionValue
     */
    void SetO2iLowHighCondition(O2iLowHighConditionValue o2iLowHighCondition);

    /**
     * Get the 2D-in distance of an O2I link, i.e., the indoor part of its 2D
     * distance (TR 38.901 Figure 7.4.1-2).
     *
     * @return the 2D-in distance in meters, if the channel condition model has
     *         determined it
     */
    std::optional<double> GetO2iDistance2dIn() const;

    /**
     * Set the 2D-in distance of an O2I link, so that the O2I building
     * penetration loss uses the one that determined the LOS state.
     *
     * @param distance2dIn the 2D-in distance in meters
     */
    void SetO2iDistance2dIn(double distance2dIn);

    /**
     * Return true if the channel condition is LOS
     *
     * @return true if the channel condition is LOS
     */
    bool IsLos() const;

    /**
     * Return true if the channel condition is NLOS
     *
     * It does not consider the case in which the LOS path is obstructed by a
     * vehicle. This case is represented as a separate channel condition (NLOSv),
     * use the method IsNlosv instead.
     *
     * @return true if the channel condition is NLOS
     */
    bool IsNlos() const;

    /**
     * Return true if the channel condition is NLOSv
     *
     * @return true if the channel condition is NLOSv
     */
    bool IsNlosv() const;

    /**
     * Return true if the channel is outdoor-to-indoor
     *
     * @return true if the channel is outdoor-to-indoor
     */
    bool IsO2i() const;

    /**
     * Return true if the channel is outdoor-to-outdoor
     *
     * @return true if the channel is outdoor-to-outdoor
     */
    bool IsO2o() const;

    /**
     * Return true if the channel is indoor-to-indoor
     *
     * @return true if the channel is indoor-to-indoor
     */
    bool IsI2i() const;

    /**
     * Return true if this instance is equivalent to the one passed as argument
     *
     * @param losCondition the LOS condition of the other channel condition instance
     * @param o2iCondition the 02I condition of the other channel condition instance
     * @return true if the channel LOS and O2i conditions of the instance are equivalent to those
     * passed as arguments
     */
    bool IsEqual(LosConditionValue losCondition, O2iConditionValue o2iCondition) const;

  private:
    LosConditionValue
        m_losCondition; //!< contains the information about the LOS state of the channel
    O2iConditionValue
        m_o2iCondition; //!< contains the information about the O2I state of the channel
    O2iLowHighConditionValue m_o2iLowHighCondition; //!< contains the information about the O2I
                                                    //!< low-high building penetration losses
    std::optional<double> m_o2iDistance2dIn;        //!< the 2D-in distance of an O2I link in meters

    /**
     * Prints a LosConditionValue to output
     * @param os the output stream
     * @param cond the LosConditionValue
     *
     * @return a reference to the output stream
     */
    friend std::ostream& operator<<(std::ostream& os, LosConditionValue cond);
};

/**
 * @ingroup propagation
 *
 * @brief Models the channel condition
 *
 * Computes the condition of the channel between the transmitter and the
 * receiver
 */
class ChannelConditionModel : public Object
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ChannelConditionModel class
     */
    ChannelConditionModel();

    /**
     * Destructor for the ChannelConditionModel class
     */
    ~ChannelConditionModel() override;

    // Delete copy constructor and assignment operator to avoid misuse
    ChannelConditionModel(const ChannelConditionModel&) = delete;
    ChannelConditionModel& operator=(const ChannelConditionModel&) = delete;

    /**
     * Computes the condition of the channel between a and b
     *
     * @param a mobility model
     * @param b mobility model
     * @return the condition of the channel between a and b
     */
    virtual Ptr<ChannelCondition> GetChannelCondition(Ptr<const MobilityModel> a,
                                                      Ptr<const MobilityModel> b) const = 0;

    /**
     * If this  model uses objects of type RandomVariableStream,
     * set the stream numbers to the integers starting with the offset
     * 'stream'. Return the number of streams (possibly zero) that
     * have been assigned.
     *
     * @param stream the offset used to set the stream numbers
     * @return the number of stream indices assigned by this model
     */
    virtual int64_t AssignStreams(int64_t stream) = 0;

    /**
     * @brief Check whether inter-UE (drop-based) spatial consistency is enabled.
     *
     * This is the single switch of the feature: the 3GPP channel condition,
     * propagation loss and channel models all consult the channel condition
     * model they are configured with.
     *
     * @return The value of the InterUeSpatialConsistency attribute.
     */
    bool IsInterUeSpatialConsistencyEnabled() const;

    /**
     * @brief Identify the site and the terminal endpoints of a link.
     *
     * The spatially consistent random fields are owned by the site endpoint of
     * a link and sampled at the position of the terminal endpoint. A site is a
     * node with a net device of one of the types listed in the
     * SiteNetDeviceTypes attribute (e.g. an LTE eNB or an NR gNB). Links with
     * both or neither endpoints being sites (e.g. backhaul, sidelink, or nodes
     * without such devices) take the endpoint with the lower node id as the
     * site.
     *
     * @param a mobility model of one endpoint
     * @param b mobility model of the other endpoint
     * @return The (site, terminal) pair of mobility models.
     */
    std::pair<Ptr<const MobilityModel>, Ptr<const MobilityModel>> GetSiteAndTerminal(
        Ptr<const MobilityModel> a,
        Ptr<const MobilityModel> b) const;

    /**
     * @brief Identify the BS and the UT of a link, for the models that depend on the
     *        heights of both.
     *
     * The endpoint that is a site, i.e., a node with a net device of one of the types
     * listed in the SiteNetDeviceTypes attribute (or of a child type), is the BS
     * whatever its height, and the other endpoint is the UT.
     *
     * The links between two sites (backhaul) or between two other nodes (sidelink)
     * have no BS and UT. 3GPP defines other channel models for them, which are not
     * supported by the models of BS-UT links. These links, and the ones of nodes
     * without net devices, take the higher endpoint as the BS, so that the result
     * does not depend on the order of the endpoints.
     *
     * @param a mobility model of one endpoint
     * @param b mobility model of the other endpoint
     * @return The (BS, UT) pair of mobility models.
     */
    std::pair<Ptr<const MobilityModel>, Ptr<const MobilityModel>> GetBsAndUt(
        Ptr<const MobilityModel> a,
        Ptr<const MobilityModel> b) const;

    /**
     * @brief Get the spatial region of the terminal of a link, i.e., its floor.
     *
     * TR 38.901 Step 4 of Sec. 7.5 and Table 7.6.3.4-2 require the parameters of
     * UTs on different floors to be uncorrelated, so the spatially consistent
     * random fields of different regions are independent (see
     * SpatialGaussianField::InRegion()), while those of a region are correlated
     * with the horizontal distance. By default, O2I links are assigned the floor
     * of the UT height model of TR 38.901 Table 7.2-1,
     * \f$h_{UT} = 3(n_{fl} - 1) + 1.5\f$, and the other links region 0.
     *
     * @param terminal mobility model of the terminal endpoint, see GetSiteAndTerminal()
     * @param cond the condition of the link
     * @return The spatial region identifier.
     */
    virtual uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                                 Ptr<const ChannelCondition> cond) const;

  protected:
    /**
     * @brief Clear the values cached per node or per link. It is called by
     *        Simulator::Destroy(), as the node ids are reused by the following
     *        simulation. The subclasses with other caches override it and call the
     *        one of their parent class.
     */
    virtual void ClearCaches() const;

    /**
     * @brief Let Simulator::Destroy() call ClearCaches(). It must be called when a
     *        value is added to a cache, and only schedules one call per simulation.
     */
    void ScheduleClearCaches() const;

  private:
    /**
     * @brief Check whether a node is a site, i.e., whether it holds a net
     *        device of one of the SiteNetDeviceTypes. The result is cached per
     *        node, as devices are installed before the channel is evaluated.
     *
     * @param node The node.
     * @return True if the node is a site.
     */
    bool IsSiteNode(Ptr<const Node> node) const;

    /**
     * @brief Clear the caches when the simulation is destroyed.
     */
    void HandleSimulatorDestroy() const;

    /// enables inter-UE (drop-based) spatial consistency, see the InterUeSpatialConsistency
    /// attribute
    bool m_interUeSpatialConsistency{false};
    /// comma-separated TypeId names of the net devices identifying a site
    std::string m_siteNetDeviceTypes;
    /// whether each node queried so far is a site, keyed by node id
    mutable std::unordered_map<uint32_t, bool> m_isSiteNodeCache;
    mutable EventId
        m_clearCachesEvent; //!< event clearing the caches when the simulation is destroyed
    mutable bool m_clearCachesScheduled{false}; //!< whether m_clearCachesEvent is scheduled
};

/**
 * @ingroup propagation
 *
 * @brief Models an always in-LoS condition model
 */
class AlwaysLosChannelConditionModel : public ChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor
     */
    AlwaysLosChannelConditionModel();

    /**
     * Destructor
     */
    ~AlwaysLosChannelConditionModel() override;

    // Delete copy constructor and assignment operator to avoid misuse
    AlwaysLosChannelConditionModel(const AlwaysLosChannelConditionModel&) = delete;
    AlwaysLosChannelConditionModel& operator=(const AlwaysLosChannelConditionModel&) = delete;

    /**
     * Computes the condition of the channel between a and b, that will be always LoS
     *
     * @param a mobility model
     * @param b mobility model
     * @return the condition of the channel between a and b, that will be always LoS
     */
    Ptr<ChannelCondition> GetChannelCondition(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const override;

    /**
     * If this  model uses objects of type RandomVariableStream,
     * set the stream numbers to the integers starting with the offset
     * 'stream'. Return the number of streams (possibly zero) that
     * have been assigned.
     *
     * @param stream the offset used to set the stream numbers
     * @return the number of stream indices assigned by this model
     */
    int64_t AssignStreams(int64_t stream) override;
};

/**
 * @ingroup propagation
 *
 * @brief Models a never in-LoS condition model
 */
class NeverLosChannelConditionModel : public ChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor
     */
    NeverLosChannelConditionModel();

    /**
     * Destructor
     */
    ~NeverLosChannelConditionModel() override;

    // Delete copy constructor and assignment operator to avoid misuse
    NeverLosChannelConditionModel(const NeverLosChannelConditionModel&) = delete;
    NeverLosChannelConditionModel& operator=(const NeverLosChannelConditionModel&) = delete;

    /**
     * Computes the condition of the channel between a and b, that will be always non-LoS
     *
     * @param a mobility model
     * @param b mobility model
     * @return the condition of the channel between a and b, that will be always non-LoS
     */
    Ptr<ChannelCondition> GetChannelCondition(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const override;

    /**
     * If this  model uses objects of type RandomVariableStream,
     * set the stream numbers to the integers starting with the offset
     * 'stream'. Return the number of streams (possibly zero) that
     * have been assigned.
     *
     * @param stream the offset used to set the stream numbers
     * @return the number of stream indices assigned by this model
     */
    int64_t AssignStreams(int64_t stream) override;
};

/**
 * @ingroup propagation
 *
 * @brief Models a never in-LoS condition model caused by a blocking vehicle
 */
class NeverLosVehicleChannelConditionModel : public ChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor
     */
    NeverLosVehicleChannelConditionModel();

    /**
     * Destructor
     */
    ~NeverLosVehicleChannelConditionModel() override;

    // Delete copy constructor and assignment operator to avoid misuse
    NeverLosVehicleChannelConditionModel(const NeverLosVehicleChannelConditionModel&) = delete;
    NeverLosVehicleChannelConditionModel& operator=(const NeverLosVehicleChannelConditionModel&) =
        delete;

    /**
     * Computes the condition of the channel between a and b, that will be always NLOSv
     *
     * @param a mobility model
     * @param b mobility model
     * @return the condition of the channel between a and b, that will be always NLOSv
     */
    Ptr<ChannelCondition> GetChannelCondition(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const override;

    /**
     * If this  model uses objects of type RandomVariableStream,
     * set the stream numbers to the integers starting with the offset
     * 'stream'. Return the number of streams (possibly zero) that
     * have been assigned.
     *
     * @param stream the offset used to set the stream numbers
     * @return the number of stream indices assigned by this model
     */
    int64_t AssignStreams(int64_t stream) override;
};

/**
 * @ingroup propagation
 *
 * @brief Base class for the 3GPP channel condition models
 *
 */
class ThreeGppChannelConditionModel : public ChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppRmaChannelConditionModel class
     */
    ThreeGppChannelConditionModel();

    /**
     * Destructor for the ThreeGppRmaChannelConditionModel class
     */
    ~ThreeGppChannelConditionModel() override;

    /**
     * @brief Retrieve the condition of the channel between a and b.
     *
     * If the channel condition does not exists, the method computes it by calling
     * ComputeChannelCondition and stores it in a local cache, that will be updated
     * following the "UpdatePeriod" parameter.
     *
     * @param a mobility model
     * @param b mobility model
     * @return the condition of the channel between a and b
     */
    Ptr<ChannelCondition> GetChannelCondition(Ptr<const MobilityModel> a,
                                              Ptr<const MobilityModel> b) const override;

    /**
     * If this  model uses objects of type RandomVariableStream,
     * set the stream numbers to the integers starting with the offset
     * 'stream'. Return the number of streams (possibly zero) that
     * have been assigned.
     *
     * @param stream the offset used to set the stream numbers
     * @return the number of stream indices assigned by this model
     */
    int64_t AssignStreams(int64_t stream) override;

    /**
     * Computes and quantizes the elevation angle to a two-digits integer in [10, 90].
     * Asserts that the provided mobility models are of the expected type, i.e.,
     * GeocentricConstantPositionMobilityModel, and that the quantized
     * angle is in the expected range [10, 90].
     *
     * @param a mobility model
     * @param b mobility model
     * @return the tuple [elevation angle, quantized elevation angle] between a and b
     */
    static std::tuple<double, double> GetQuantizedElevationAngle(Ptr<const MobilityModel> a,
                                                                 Ptr<const MobilityModel> b);

    /**
     * @brief Computes the 2D distance between two 3D vectors
     * @param a the first 3D vector
     * @param b the second 3D vector
     * @return the 2D distance between a and b
     */
    static double Calculate2dDistance(const Vector& a, const Vector& b);

    /**
     * @brief Sample the spatially consistent 2D-in distance of an O2I link at a
     *        terminal position (TR 38.901 Sec. 7.6.3.3).
     *
     * @param position Terminal position (only x and y are used).
     * @param maxDistance Upper bound of the uniform variables in meters.
     * @param minOfTwo True for the minimum of two uniform variables (TR 38.901
     *        Table 7.4.3-2), false for a single one (Table 7.4.3-3).
     * @return The 2D-in distance in meters.
     */
    static double SampleO2iDistance2dIn(const Vector& position, double maxDistance, bool minOfTwo);

    /**
     * @brief Set whether the 2D-in distance of the O2I links is the one of the
     *        building penetration loss model for frequencies below 6 GHz, i.e., a
     *        single uniform variable (TR 38.901 Table 7.4.3-3) instead of the
     *        minimum of two (Table 7.4.3-2).
     *
     * It is set by the ThreeGppPropagationLossModel configured with this channel
     * condition model, which holds the carrier frequency.
     *
     * @param sub6Ghz True for a single uniform variable.
     */
    void SetO2iSub6GhzDistance2dIn(bool sub6Ghz);

  protected:
    void DoDispose() override;
    void ClearCaches() const override;

    /**
     * Determine the density of vehicles in a V2V scenario.
     */
    enum VehicleDensity
    {
        LOW,
        MEDIUM,
        HIGH,
        INVALID
    };

    Ptr<UniformRandomVariable> m_uniformVar; //!< uniform random variable

    /**
     * @brief Correlation distance of the LOS/NLOS state (TR 38.901 Table
     *        7.6.3.1-2) used by the InterUeSpatialConsistency attribute; the
     *        base implementation returns the UMa distance.
     * @return The correlation distance in meters.
     */
    virtual double GetLosNlosStateCorrelationDistance() const;

    /**
     * @brief Correlation distance of the indoor/outdoor state (TR 38.901 Table
     *        7.6.3.1-2) used by the InterUeSpatialConsistency attribute; the
     *        base implementation returns the 50 m of RMa, UMi and UMa.
     * @return The correlation distance in meters.
     */
    virtual double GetIndoorStateCorrelationDistance() const;

    /**
     * @brief Upper bound of the uniform variables of the 2D-in distance of the
     *        O2I links (TR 38.901 Sec. 7.4.3.1), e.g., 25 m for UMa and UMi-Street
     *        Canyon and 10 m for RMa. The base implementation returns 0, i.e., the
     *        LOS state of the O2I links does not depend on a 2D-in distance.
     * @return The upper bound in meters.
     */
    virtual double GetO2iDistance2dInMax() const;

  private:
    /**
     * This method computes the channel condition based on a probabilistic model
     * that is specific for the scenario of interest
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @param distance2dIn the 2D-in distance in meters drawn for a previous O2I
     *        condition of the link, if any
     * @return the channel condition
     */
    Ptr<ChannelCondition> ComputeChannelCondition(Ptr<const MobilityModel> a,
                                                  Ptr<const MobilityModel> b,
                                                  std::optional<double> distance2dIn) const;

    /**
     * Determine the 2D-in distance of an O2I link.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the 2D-in distance in meters
     */
    double ComputeO2iDistance2dIn(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const;

    /**
     * Compute the LOS probability.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    virtual double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const = 0;

    /**
     * Compute the LOS probability of an O2I link, which depends on its 2D-out
     * distance, i.e., on the outdoor part of its 2D distance (TR 38.901 Table
     * 7.4.2-1). The base implementation ignores the 2D-in distance.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @param distance2dIn the 2D-in distance in meters
     * @return the LOS probability
     */
    virtual double ComputePlosO2i(Ptr<const MobilityModel> a,
                                  Ptr<const MobilityModel> b,
                                  double distance2dIn) const;

    /**
     * Determines whether the channel condition is O2I or O2O
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the O2I channelcondition
     */
    virtual ChannelCondition::O2iConditionValue ComputeO2i(Ptr<const MobilityModel> a,
                                                           Ptr<const MobilityModel> b) const;

    /**
     * Compute the NLOS probability. By default returns 1 - PLOS
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    virtual double ComputePnlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const;

    /**
     * @brief Returns a unique and reciprocal key for the channel between a and b.
     * @param a tx mobility model
     * @param b rx mobility model
     * @return channel key
     */
    static uint32_t GetKey(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b);

    /**
     * Struct to store the channel condition in the m_channelConditionMap
     */
    struct Item
    {
        Ptr<ChannelCondition> m_condition; //!< the channel condition
        Time m_generatedTime;              //!< the time when the condition was generated
    };

    mutable std::unordered_map<uint32_t, Item>
        m_channelConditionMap; //!< map to store the channel conditions
    Time m_updatePeriod;       //!< the update period for the channel condition

    double m_o2iThreshold{
        0}; //!< the threshold for determining what is the ratio of channels with O2I
    double m_o2iLowLossThreshold{0}; //!< the threshold for determining what is the ratio of low -
                                     //!< high O2I building penetration losses
    bool m_linkO2iConditionToAntennaHeight{
        false}; //!< the indicator that determines whether the O2I/O2O condition is determined based
                //!< on the UE height
    Ptr<UniformRandomVariable> m_uniformVarO2i; //!< uniform random variable that is used for the
                                                //!< generation of the O2i conditions
    Ptr<UniformRandomVariable>
        m_uniformO2iLowHighLossVar; //!< a uniform random variable for the calculation of the
                                    //!< low/high losses and of the 2D-in distance, see
                                    //!< TR38.901 Table 7.4.3-2
    bool m_o2iSub6GhzDistance2dIn{
        false}; //!< whether the 2D-in distance is a single uniform variable
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the RMa scenario
 *
 * Computes the channel condition following the specifications for the RMa
 * scenario reported in Table 7.4.2-1 of 3GPP TR 38.901
 */
class ThreeGppRmaChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppRmaChannelConditionModel class
     */
    ThreeGppRmaChannelConditionModel();

    /**
     * Destructor for the ThreeGppRmaChannelConditionModel class
     */
    ~ThreeGppRmaChannelConditionModel() override;

    double GetLosNlosStateCorrelationDistance() const override;

  private:
    /**
     * Compute the LOS probability as specified in Table 7.4.2-1 of 3GPP TR 38.901
     * for the RMa scenario.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
    double ComputePlosO2i(Ptr<const MobilityModel> a,
                          Ptr<const MobilityModel> b,
                          double distance2dIn) const override;
    double GetO2iDistance2dInMax() const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the UMa scenario
 *
 * Computes the channel condition following the specifications for the UMa
 * scenario reported in Table 7.4.2-1 of 3GPP TR 38.901
 */
class ThreeGppUmaChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppUmaChannelConditionModel class
     */
    ThreeGppUmaChannelConditionModel();

    /**
     * Destructor for the ThreeGppUmaChannelConditionModel class
     */
    ~ThreeGppUmaChannelConditionModel() override;

  private:
    /**
     * Compute the LOS probability as specified in Table 7.4.2-1 of 3GPP TR 38.901
     * for the UMa scenario.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
    double ComputePlosO2i(Ptr<const MobilityModel> a,
                          Ptr<const MobilityModel> b,
                          double distance2dIn) const override;
    double GetO2iDistance2dInMax() const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the UMi-Street canyon scenario
 *
 * Computes the channel condition following the specifications for the
 * UMi-Street canyon scenario reported in Table 7.4.2-1 of 3GPP TR 38.901
 */
class ThreeGppUmiStreetCanyonChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppUmiStreetCanyonChannelConditionModel class
     */
    ThreeGppUmiStreetCanyonChannelConditionModel();

    /**
     * Destructor for the ThreeGppUmiStreetCanyonChannelConditionModel class
     */
    ~ThreeGppUmiStreetCanyonChannelConditionModel() override;

  private:
    /**
     * Compute the LOS probability as specified in Table 7.4.2-1 of 3GPP TR 38.901
     * for the UMi-Street Canyon scenario.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
    double ComputePlosO2i(Ptr<const MobilityModel> a,
                          Ptr<const MobilityModel> b,
                          double distance2dIn) const override;
    double GetO2iDistance2dInMax() const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the Indoor Mixed Office scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Mixed Office scenario reported in Table 7.4.2-1 of 3GPP TR 38.901
 */
class ThreeGppIndoorMixedOfficeChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppIndoorMixedOfficeChannelConditionModel class
     */
    ThreeGppIndoorMixedOfficeChannelConditionModel();

    /**
     * Destructor for the ThreeGppIndoorMixedOfficeChannelConditionModel class
     */
    ~ThreeGppIndoorMixedOfficeChannelConditionModel() override;

    double GetLosNlosStateCorrelationDistance() const override;

    /**
     * @brief Get the spatial region of the terminal of a link. All the UTs of
     *        the single-floor office share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * Compute the LOS probability as specified in Table 7.4.2-1 of 3GPP TR 38.901
     * for the Indoor Mixed Office scenario.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the Indoor Open Office scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Open Office scenario reported in Table 7.4.2-1 of 3GPP TR 38.901
 */
class ThreeGppIndoorOpenOfficeChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     * Get the type ID.
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppIndoorOpenOfficeChannelConditionModel class
     */
    ThreeGppIndoorOpenOfficeChannelConditionModel();

    /**
     * Destructor for the ThreeGppIndoorOpenOfficeChannelConditionModel class
     */
    ~ThreeGppIndoorOpenOfficeChannelConditionModel() override;

    double GetLosNlosStateCorrelationDistance() const override;

    /**
     * @brief Get the spatial region of the terminal of a link. All the UTs of
     *        the single-floor office share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * Compute the LOS probability as specified in Table 7.4.2-1 of 3GPP TR 38.901
     * for the Indoor Open Office scenario.
     *
     * @param a tx mobility model
     * @param b rx mobility model
     * @return the LOS probability
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the NTN Dense Urban Scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Mixed Office scenario reported in Table 6.6.1-1 of 3GPP TR 38.811
 */
class ThreeGppNTNDenseUrbanChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     *  Register this type.
     *  @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppNTNDenseUrbanChannelConditionModel class
     */
    ThreeGppNTNDenseUrbanChannelConditionModel() = default;

    /**
     * Destructor for the ThreeGppNTNDenseUrbanChannelConditionModel class
     */
    ~ThreeGppNTNDenseUrbanChannelConditionModel() override = default;

    /**
     * @brief Get the spatial region of the terminal of a link. NTN nodes report
     *        ECEF positions, whose z axis is not the local vertical, so all the
     *        UTs share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * @copydoc ThreeGppChannelConditionModel::ComputePlos
     *
     * Compute the LOS probability as specified in Table 6.6.1-1 of 3GPP TR 38.811
     * for the NTN Dense Urban scenario.
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the NTN Urban Scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Mixed Office scenario reported in Table 6.6.1-1 of 3GPP TR 38.811
 */
class ThreeGppNTNUrbanChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     *  Register this type.
     *  @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppNTNUrbanChannelConditionModel class
     */
    ThreeGppNTNUrbanChannelConditionModel() = default;

    /**
     * Destructor for the ThreeGppNTNUrbanChannelConditionModel class
     */
    ~ThreeGppNTNUrbanChannelConditionModel() override = default;

    /**
     * @brief Get the spatial region of the terminal of a link. NTN nodes report
     *        ECEF positions, whose z axis is not the local vertical, so all the
     *        UTs share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * @copydoc ThreeGppChannelConditionModel::ComputePlos
     *
     * Compute the LOS probability as specified in Table 6.6.1-1 of 3GPP TR 38.811
     * for the NTN Urban scenario.
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the NTN Suburban Scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Mixed Office scenario reported in Table 6.6.1-1 of 3GPP TR 38.811
 */
class ThreeGppNTNSuburbanChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     *  Register this type.
     *  @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppNTNSuburbanChannelConditionModel class
     */
    ThreeGppNTNSuburbanChannelConditionModel() = default;

    /**
     * Destructor for the ThreeGppNTNSuburbanChannelConditionModel class
     */
    ~ThreeGppNTNSuburbanChannelConditionModel() override = default;

    /**
     * @brief Get the spatial region of the terminal of a link. NTN nodes report
     *        ECEF positions, whose z axis is not the local vertical, so all the
     *        UTs share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * @copydoc ThreeGppChannelConditionModel::ComputePlos
     *
     * Compute the LOS probability as specified in Table 6.6.1-1 of 3GPP TR 38.811
     * for the NTN Suburban scenario.
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

/**
 * @ingroup propagation
 *
 * @brief Computes the channel condition for the NTN Rural Scenario
 *
 * Computes the channel condition following the specifications for the
 * Indoor Mixed Office scenario reported in Table 6.6.1-1 of 3GPP TR 38.811
 */
class ThreeGppNTNRuralChannelConditionModel : public ThreeGppChannelConditionModel
{
  public:
    /**
     *  Register this type.
     *  @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Constructor for the ThreeGppNTNRuralChannelConditionModel class
     */
    ThreeGppNTNRuralChannelConditionModel() = default;

    /**
     * Destructor for the ThreeGppNTNRuralChannelConditionModel class
     */
    ~ThreeGppNTNRuralChannelConditionModel() override = default;

    /**
     * @brief Get the spatial region of the terminal of a link. NTN nodes report
     *        ECEF positions, whose z axis is not the local vertical, so all the
     *        UTs share one region.
     *
     * @param terminal mobility model of the terminal endpoint
     * @param cond the condition of the link
     * @return 0
     */
    uint32_t GetSpatialConsistencyRegion(Ptr<const MobilityModel> terminal,
                                         Ptr<const ChannelCondition> cond) const override;

  private:
    /**
     * @copydoc ThreeGppChannelConditionModel::ComputePlos
     *
     * Compute the LOS probability as specified in Table 6.6.1-1 of 3GPP TR 38.811
     * for the NTN Rural scenario.
     */
    double ComputePlos(Ptr<const MobilityModel> a, Ptr<const MobilityModel> b) const override;
};

} // namespace ns3

#endif /* CHANNEL_CONDITION_MODEL_H */
