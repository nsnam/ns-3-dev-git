/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_CONFIG_H
#define ROCE_CONFIG_H

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * @file
 * @ingroup roce
 * PackSim simulation config, reduced to the fields that drive the model.
 */

namespace ns3
{

/**
 * @ingroup roce
 * Hierarchical device address (PackSim FlexDeviceId), e.g. [1, plane, host,
 * accel] for an accelerator.
 */
struct RoceFlexId
{
    std::array<uint32_t, 4> v{}; ///< Components
    uint8_t len{0};              ///< Number of components used

    /**
     * @param prefixLen number of leading components
     * @return the prefix as a hash key (prefix length and 15 bits per component)
     */
    uint64_t Key(uint8_t prefixLen) const;

    /// @return dotted form, e.g. "1.2.3.4"
    std::string ToString() const;
};

/**
 * @ingroup roce
 * How a route with several links picks one.
 */
enum class RoceTiebreak : uint8_t
{
    ECMP,  ///< Flow hash (only single-link routes are supported)
    SPRAY, ///< Uniform random link per packet
};

/**
 * @ingroup roce
 * A route: candidate egress ports of a node and how to choose among them.
 */
struct RoceRoute
{
    std::vector<uint32_t> ports; ///< Local port indices (resolved from link ids)
    RoceTiebreak tiebreak{RoceTiebreak::ECMP}; ///< Choice among several ports
};

/**
 * @ingroup roce
 * Longest-prefix-match table of a node (PackSim LpmSpec).
 */
struct RoceLpm
{
    std::vector<uint8_t> prefixLengths;              ///< Tried longest first
    std::unordered_map<uint64_t, uint32_t> prefixes; ///< RoceFlexId::Key -> route index
    std::vector<RoceRoute> routes;                   ///< Routes
    int32_t defaultRoute{-1};                        ///< Route index, -1 if none

    /**
     * @param dst destination address
     * @return the matching route, or null if there is none
     */
    const RoceRoute* Lookup(const RoceFlexId& dst) const;
};

/**
 * @ingroup roce
 * Kind of topology node.
 */
enum class RoceNodeKind : uint8_t
{
    ACCEL,  ///< Endpoint with a NIC
    SWITCH, ///< Switch
};

/**
 * @ingroup roce
 * One egress/ingress port of a node, resolved from the links.
 */
struct RocePortConfig
{
    uint32_t link{0};      ///< Link id
    uint32_t peerNode{0};  ///< Node index at the other end
    uint32_t peerPort{0};  ///< Port index at the other end
    uint32_t portNum{0};   ///< PackSim port number (switch config numbering)
    uint64_t bitRate{0};   ///< Link rate (bit/s)
    int64_t delayNs{0};    ///< Propagation delay (ns)
};

/**
 * @ingroup roce
 * A topology node.
 */
struct RoceNodeConfig
{
    std::string name;            ///< Unique name
    RoceFlexId id;               ///< Address
    RoceNodeKind kind{RoceNodeKind::ACCEL}; ///< Endpoint or switch
    std::string role;            ///< "ACCEL", "T0", "T1", ... (switch config key)
    RoceLpm lpm;                 ///< Routing (the endpoint's table for an accel)
    std::vector<RocePortConfig> ports; ///< Ports in PackSim's numbering order
};

/**
 * @ingroup roce
 * A link between two node ports.
 */
struct RoceLinkConfig
{
    uint32_t id{0};                   ///< Link id
    std::array<uint32_t, 2> node{};   ///< Node indices
    std::array<std::string, 2> group; ///< Port group at each end (switches)
    uint64_t bitRate{0};              ///< Rate (bit/s)
    int64_t delayNs{0};               ///< Propagation delay (ns)
};

/**
 * @ingroup roce
 * Priority group of an ingress port (PackSim PgConfig).
 */
struct RocePgConfig
{
    uint32_t rsvdCells{0};       ///< Guaranteed cells
    bool canUsePortRsvd{false};  ///< May draw on the port reserve
    bool dynamicSharing{false};  ///< Shared limit is alpha * free
    double alpha{0};             ///< Dynamic sharing factor
    uint32_t maxSharedCells{0};  ///< Static shared limit
    uint32_t xonHystCells{0};    ///< XON hysteresis
    uint32_t maxHdrmCells{0};    ///< Headroom limit
    bool lossless{false};        ///< Lossless class
    bool pfc{false};             ///< Sends PFC
};

/**
 * @ingroup roce
 * Ingress accounting of one switch port.
 */
struct RocePortBufferConfig
{
    uint32_t portRsvdCells{0};      ///< Port reserve
    uint32_t portMaxSharedCells{0}; ///< Port shared limit
    std::vector<RocePgConfig> pgs;  ///< Priority groups
};

/**
 * @ingroup roce
 * One ingress buffer of a switch (PackSim SimpleSwitchBuffer).
 */
struct RoceBufferConfig
{
    uint32_t cellSizeBytes{0};     ///< Cell size
    uint32_t totalCells{0};        ///< Buffer size
    uint32_t headroomPoolCells{0}; ///< Headroom pool
    std::map<uint32_t, RocePortBufferConfig> ports; ///< By port number
};

/**
 * @ingroup roce
 * Switch config of one role (PackSim SwitchConfig).
 */
struct RoceSwitchConfig
{
    std::vector<RoceBufferConfig> bufs;                       ///< Ingress buffers
    std::map<std::string, std::vector<uint32_t>> portGroups;  ///< Port numbers per group
    std::unordered_map<uint32_t, uint32_t> portToBuf;         ///< Port number -> buffer
    int64_t pipelineDelayNs{0};                               ///< Ingress pipeline delay
    bool fatalOnDrop{false};                                  ///< Abort on a drop
};

/**
 * @ingroup roce
 * NIC config (PackSim NicConfig).
 */
struct RoceNicConfig
{
    double readGbps{0};                ///< Memory read bandwidth
    int64_t readLatencyNs{0};          ///< Memory read latency
    uint32_t writeEff{100};            ///< Receive drain efficiency (percent)
    int64_t txLatencyNs{0};            ///< Port transmit latency
    int64_t rxLatencyNs{0};            ///< Port receive latency
    std::vector<uint64_t> perCosBufferSize; ///< Receive buffer per class
    std::vector<uint64_t> perCosXon;   ///< Receive buffer XON
    std::vector<uint64_t> perCosXoff;  ///< Receive buffer XOFF
    bool outOfOrder{false};            ///< outofOrderPktSupport
    uint32_t dataCos{0};               ///< Class of service of data packets
    uint32_t ackCos{0};                ///< Class of service of ACKs
};

/**
 * @ingroup roce
 * Collective type.
 */
enum class RoceWorkloadType : uint8_t
{
    ALL_TO_ALL,      ///< PackSim AllToAll, SEND/RECV
    ALL_REDUCE_RING, ///< PackSim AllReduce, RING algorithm
};

/**
 * @ingroup roce
 * One job (PackSim Workload).
 */
struct RoceWorkloadConfig
{
    std::string name;                ///< Name
    uint32_t id{0};                  ///< workloadId
    RoceWorkloadType type{RoceWorkloadType::ALL_TO_ALL}; ///< Collective
    uint64_t sizeBytes{0};           ///< Collective size
    uint32_t numChunks{1};           ///< Chunks
    uint32_t maxChunksInFlight{1};   ///< Chunks in flight
    uint32_t numRails{1};            ///< AllReduce rails
    int64_t startTimeNs{0};          ///< Start time
    std::vector<uint32_t> rankToNode; ///< Node index of each rank
    std::vector<int64_t> rankToNvDomain; ///< NVLink domain of each rank, empty if not given
};

/**
 * @ingroup roce
 * A PackSim simulation config.
 *
 * Load() streams the JSON (a 512-pod config is 1.5 GB), keeps the fields the
 * model uses and aborts with a message on any setting it does not support
 * (congestion control, loss recovery, ECMP over several links, egress
 * buffers, ...). Fields with no effect in PackSim for these configs are
 * ignored.
 */
struct RoceConfig
{
    uint64_t seed{1};                                ///< random.seed
    std::vector<RoceNodeConfig> nodes;               ///< Nodes
    std::vector<RoceLinkConfig> links;               ///< Links, by increasing id
    std::map<std::string, RoceSwitchConfig> switches; ///< Switch config by role
    RoceNicConfig nic;                               ///< NIC config
    std::vector<RoceWorkloadConfig> workloads;       ///< Jobs
    std::unordered_map<std::string, uint32_t> nodeByName; ///< Name -> node index
    std::unordered_map<uint64_t, uint32_t> nodeById; ///< Full RoceFlexId::Key -> node index

    /**
     * @param path JSON file
     * @return the config
     */
    static RoceConfig Load(const std::string& path);

    /**
     * @param json JSON text
     * @return the config
     */
    static RoceConfig Parse(const std::string& json);

    /**
     * @param id an address
     * @return node index; aborts if unknown
     */
    uint32_t NodeOf(const RoceFlexId& id) const;
};

} // namespace ns3

#endif /* ROCE_CONFIG_H */
