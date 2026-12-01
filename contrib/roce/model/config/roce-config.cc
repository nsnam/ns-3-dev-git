/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "roce-config.h"

#include "ns3/abort.h"
#include "ns3/log.h"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>

/**
 * @file
 * @ingroup roce
 * PackSim config loader.
 */

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("RoceConfig");

using json = nlohmann::json;

namespace
{

/**
 * SAX handler that builds the document as a DOM, except that the values at
 * chosen paths (e.g. every member of flex_topology.nodes) are built one at a
 * time, handed to a callback and dropped, so a document far larger than
 * memory allows as a DOM can be read.
 */
class StreamingHandler
{
  public:
    /// Receives a streamed value and its key (empty for array elements)
    using Callback = std::function<void(const std::string&, json&&)>;

    /**
     * Stream the values at a path.
     *
     * @param path keys from the root; "*" matches any key, "#" an array element
     * @param callback receives each value
     */
    void AddStream(std::vector<std::string> path, Callback callback)
    {
        m_streams.push_back({std::move(path), std::move(callback)});
    }

    /// @return the document without the streamed values
    json& Root()
    {
        return m_root;
    }

    /// @cond SAX interface (nlohmann::json_sax)
    bool null()
    {
        return Scalar(nullptr);
    }

    bool boolean(bool v)
    {
        return Scalar(v);
    }

    bool number_integer(json::number_integer_t v)
    {
        return Scalar(v);
    }

    bool number_unsigned(json::number_unsigned_t v)
    {
        return Scalar(v);
    }

    bool number_float(json::number_float_t v, const json::string_t&)
    {
        return Scalar(v);
    }

    bool string(json::string_t& v)
    {
        return Scalar(std::move(v));
    }

    bool binary(json::binary_t&)
    {
        NS_FATAL_ERROR("RoceConfig: binary JSON values are not supported");
        return false;
    }

    bool start_object(std::size_t)
    {
        Open(json::object());
        m_path.emplace_back();
        return true;
    }

    bool key(json::string_t& k)
    {
        m_path.back() = k;
        return true;
    }

    bool end_object()
    {
        m_path.pop_back();
        Close();
        return true;
    }

    bool start_array(std::size_t)
    {
        Open(json::array());
        m_path.emplace_back("#");
        return true;
    }

    bool end_array()
    {
        m_path.pop_back();
        Close();
        return true;
    }

    bool parse_error(std::size_t position, const std::string&, const nlohmann::detail::exception& e)
    {
        NS_FATAL_ERROR("RoceConfig: JSON parse error at byte " << position << ": " << e.what());
        return false;
    }

    /// @endcond

  private:
    /// A streamed path
    struct Stream
    {
        std::vector<std::string> path; ///< Keys from the root
        Callback callback;             ///< Receives each value
    };

    /// @return the stream whose path is the current one, or null
    Stream* Match()
    {
        for (auto& s : m_streams)
        {
            if (s.path.size() != m_path.size())
            {
                continue;
            }
            bool ok = true;
            for (size_t i = 0; i < m_path.size() && ok; i++)
            {
                ok = s.path[i] == "*" ? m_path[i] != "#" : s.path[i] == m_path[i];
            }
            if (ok)
            {
                return &s;
            }
        }
        return nullptr;
    }

    /// Start streaming if a value begins at a streamed path
    void BeginValue()
    {
        if (m_active == nullptr && !m_path.empty())
        {
            m_active = Match();
            if (m_active != nullptr)
            {
                m_activeKey = m_path.back() == "#" ? std::string() : m_path.back();
                m_elem = json();
            }
        }
    }

    /// @return the stack of open containers of the current document
    std::vector<json*>& Stack()
    {
        return m_active != nullptr ? m_elemStack : m_rootStack;
    }

    /**
     * Add a value to the open container (or make it the document).
     *
     * @param v the value
     * @return where it is stored
     */
    json* Insert(json&& v)
    {
        auto& stack = Stack();
        if (stack.empty())
        {
            json& doc = m_active != nullptr ? m_elem : m_root;
            doc = std::move(v);
            return &doc;
        }
        json* top = stack.back();
        if (top->is_array())
        {
            top->push_back(std::move(v));
            return &top->back();
        }
        json& slot = (*top)[m_path.back()];
        slot = std::move(v);
        return &slot;
    }

    /// Hand a finished streamed value to its callback
    void Finish()
    {
        Stream* s = m_active;
        m_active = nullptr;
        s->callback(m_activeKey, std::move(m_elem));
        m_elem = json();
    }

    /**
     * @param v a scalar value
     * @return true
     */
    bool Scalar(json&& v)
    {
        BeginValue();
        Insert(std::move(v));
        if (m_active != nullptr && m_elemStack.empty())
        {
            Finish();
        }
        return true;
    }

    /**
     * @param v an empty container
     */
    void Open(json&& v)
    {
        BeginValue();
        json* slot = Insert(std::move(v));
        Stack().push_back(slot);
    }

    /// Close the innermost container
    void Close()
    {
        auto& stack = Stack();
        stack.pop_back();
        if (m_active != nullptr && stack.empty())
        {
            Finish();
        }
    }

    std::vector<Stream> m_streams;    ///< Streamed paths
    std::vector<std::string> m_path;  ///< Key (or "#") of each open level
    json m_root;                      ///< Document without streamed values
    std::vector<json*> m_rootStack;   ///< Open containers of m_root
    Stream* m_active{nullptr};        ///< Stream being built, if any
    std::string m_activeKey;          ///< Its key
    json m_elem;                      ///< Value being streamed
    std::vector<json*> m_elemStack;   ///< Open containers of m_elem
};

/**
 * @param j a JSON value
 * @param key a member
 * @param where context for the error message
 * @return the member; aborts if missing
 */
const json&
At(const json& j, const char* key, const std::string& where)
{
    auto it = j.find(key);
    NS_ABORT_MSG_IF(it == j.end(), "RoceConfig: " << where << " has no '" << key << "'");
    return *it;
}

/**
 * @param s a rate such as "100Gbps"
 * @return bit/s
 */
uint64_t
ParseRate(const std::string& s)
{
    size_t pos = 0;
    const double value = std::stod(s, &pos);
    const std::string unit = s.substr(pos);
    double mult = 0;
    if (unit == "bps")
    {
        mult = 1;
    }
    else if (unit == "Kbps")
    {
        mult = 1e3;
    }
    else if (unit == "Mbps")
    {
        mult = 1e6;
    }
    else if (unit == "Gbps")
    {
        mult = 1e9;
    }
    else if (unit == "Tbps")
    {
        mult = 1e12;
    }
    NS_ABORT_MSG_IF(mult == 0, "RoceConfig: unknown rate unit in '" << s << "'");
    return static_cast<uint64_t>(value * mult + 0.5);
}

/**
 * @param j array of integers
 * @return the address
 */
RoceFlexId
ParseId(const json& j)
{
    RoceFlexId id;
    NS_ABORT_MSG_IF(!j.is_array() || j.size() > id.v.size(),
                    "RoceConfig: bad device id " << j.dump());
    for (const auto& c : j)
    {
        id.v[id.len++] = c.get<uint32_t>();
    }
    return id;
}

/**
 * @param s dotted prefix such as "1.2.3"
 * @return the prefix as an address
 */
RoceFlexId
ParsePrefix(const std::string& s)
{
    RoceFlexId id;
    std::istringstream in(s);
    std::string part;
    while (std::getline(in, part, '.'))
    {
        NS_ABORT_MSG_IF(id.len >= id.v.size(), "RoceConfig: prefix too long: " << s);
        id.v[id.len++] = static_cast<uint32_t>(std::stoul(part));
    }
    return id;
}

/**
 * Parse a route; its ports hold link ids until the links are resolved.
 *
 * @param j PackSim LpmEntry
 * @param where context for errors
 * @return the route
 */
RoceRoute
ParseRoute(const json& j, const std::string& where)
{
    RoceRoute r;
    for (const auto& l : At(j, "links", where))
    {
        r.ports.push_back(l.get<uint32_t>());
    }
    const json& tb = At(j, "tiebreak", where);
    if (tb.contains("spray"))
    {
        r.tiebreak = RoceTiebreak::SPRAY;
    }
    else if (tb.contains("ecmp") || tb.empty())
    {
        r.tiebreak = RoceTiebreak::ECMP;
        NS_ABORT_MSG_IF(r.ports.size() > 1,
                        "RoceConfig: " << where
                                       << ": ECMP over several links is not supported");
    }
    else
    {
        NS_FATAL_ERROR("RoceConfig: " << where << ": unsupported tiebreak " << tb.dump());
    }
    return r;
}

/**
 * @param j PackSim LpmSpec
 * @param where context for errors
 * @return the table (routes still hold link ids)
 */
RoceLpm
ParseLpm(const json& j, const std::string& where)
{
    RoceLpm lpm;
    for (const auto& len : At(j, "validPrefixLengths", where))
    {
        lpm.prefixLengths.push_back(len.get<uint8_t>());
    }
    std::sort(lpm.prefixLengths.rbegin(), lpm.prefixLengths.rend());
    for (const auto& [prefix, entry] : At(j, "prefixTable", where).items())
    {
        const RoceFlexId p = ParsePrefix(prefix);
        lpm.prefixes[p.Key(p.len)] = static_cast<uint32_t>(lpm.routes.size());
        lpm.routes.push_back(ParseRoute(entry, where + " prefix " + prefix));
    }
    const json& def = At(j, "defaultRoute", where);
    if (!At(def, "links", where).empty())
    {
        lpm.defaultRoute = static_cast<int32_t>(lpm.routes.size());
        lpm.routes.push_back(ParseRoute(def, where + " default route"));
    }
    return lpm;
}

/**
 * @param j a PackSim queueCfg list
 * @param where context for errors
 */
void
CheckSingleQueue(const json& j, const std::string& where)
{
    NS_ABORT_MSG_IF(j.size() > 1,
                    "RoceConfig: " << where << ": only one queue (traffic class) is supported");
}

/**
 * @param j PackSim SwitchConfig
 * @param role its role
 * @return the config
 */
RoceSwitchConfig
ParseSwitch(const json& j, const std::string& role)
{
    const std::string where = "switchConfigMap." + role;
    RoceSwitchConfig s;
    NS_ABORT_MSG_IF(!At(j, "useIngress", where).get<bool>() ||
                        At(j, "useEgress", where).get<bool>() ||
                        !At(j, "egressBufs", where).empty(),
                    "RoceConfig: " << where << ": only ingress buffers are supported");
    NS_ABORT_MSG_IF(At(j, "expDelayNs", where).get<int64_t>() != 0,
                    "RoceConfig: " << where << ": random pipeline delay is not supported");
    s.pipelineDelayNs = At(j, "pipelineDelayNs", where).get<int64_t>();
    s.fatalOnDrop = At(j, "enableFatalOnDrop", where).get<bool>();
    for (const auto& [group, ports] : At(j, "portGroups", where).items())
    {
        s.portGroups[group] = ports.get<std::vector<uint32_t>>();
    }
    const json& map = At(j, "portToBufMap", where);
    NS_ABORT_MSG_IF(!At(map, "pairMap", where).empty(),
                    "RoceConfig: " << where << ": portToBufMap.pairMap is not supported");
    for (const auto& [port, buf] : At(map, "singleMap", where).items())
    {
        s.portToBuf[static_cast<uint32_t>(std::stoul(port))] = buf.get<uint32_t>();
    }
    for (const auto& b : At(j, "bufs", where))
    {
        RoceBufferConfig buf;
        buf.cellSizeBytes = At(b, "cellSizeBytes", where).get<uint32_t>();
        buf.totalCells = At(b, "totalCells", where).get<uint32_t>();
        buf.headroomPoolCells = At(b, "headroomPoolCells", where).get<uint32_t>();
        NS_ABORT_MSG_IF(buf.cellSizeBytes == 0, "RoceConfig: " << where << ": zero cell size");
        for (const auto& [portKey, p] : At(b, "ports", where).items())
        {
            const std::string pw = where + " port " + portKey;
            RocePortBufferConfig port;
            port.portRsvdCells = At(p, "portRsvdCells", pw).get<uint32_t>();
            port.portMaxSharedCells = At(p, "portMaxSharedCells", pw).get<uint32_t>();
            if (p.contains("queueCfg"))
            {
                CheckSingleQueue(p["queueCfg"], pw);
            }
            for (const auto& g : At(p, "pgs", pw))
            {
                RocePgConfig pg;
                pg.rsvdCells = At(g, "rsvdCells", pw).get<uint32_t>();
                pg.canUsePortRsvd = At(g, "canUsePortRsvd", pw).get<bool>();
                pg.dynamicSharing = At(g, "dynamicSharing", pw).get<bool>();
                pg.alpha = At(g, "alpha", pw).get<double>();
                pg.maxSharedCells = At(g, "maxSharedCells", pw).get<uint32_t>();
                pg.xonHystCells = At(g, "xonHystCells", pw).get<uint32_t>();
                pg.maxHdrmCells = At(g, "maxHdrmCells", pw).get<uint32_t>();
                pg.lossless = At(g, "lossless", pw).get<bool>();
                pg.pfc = At(g, "pfc", pw).get<bool>();
                port.pgs.push_back(pg);
            }
            NS_ABORT_MSG_IF(port.pgs.size() != 1,
                            "RoceConfig: " << pw << ": exactly one priority group is supported");
            buf.ports[At(p, "port", pw).get<uint32_t>()] = port;
        }
        s.bufs.push_back(std::move(buf));
    }
    return s;
}

/**
 * @param j PackSim NicConfig
 * @return the config
 */
RoceNicConfig
ParseNic(const json& j)
{
    const std::string where = "nic";
    RoceNicConfig n;
    n.readGbps = At(j, "readGbps", where).get<double>();
    n.readLatencyNs = At(j, "readLatencyNs", where).get<int64_t>();
    n.writeEff = At(j, "writeEff", where).get<uint32_t>();
    n.txLatencyNs = At(j, "txLatencyNs", where).get<int64_t>();
    n.rxLatencyNs = At(j, "rxLatencyNs", where).get<int64_t>();
    n.perCosBufferSize = At(j, "perCosBufferSize", where).get<std::vector<uint64_t>>();
    n.perCosXon = At(j, "perCosXon", where).get<std::vector<uint64_t>>();
    n.perCosXoff = At(j, "perCosXoff", where).get<std::vector<uint64_t>>();
    n.outOfOrder = At(j, "outofOrderPktSupport", where).get<bool>();
    n.dataCos = j.value("dataCos", 0U);
    n.ackCos = j.value("ackCos", 0U);
    NS_ABORT_MSG_IF(n.dataCos > 7 || n.ackCos > 7,
                    "RoceConfig: " << where << ": dataCos/ackCos must be 0..7");
    CheckSingleQueue(At(j, "queueCfg", where), where);
    const json& roce = At(At(j, "transport", where), "roceV2", where + ".transport");
    const json& cc = At(roce, "congestionControl", where);
    const json& lr = At(roce, "lossRecovery", where);
    NS_ABORT_MSG_IF(!cc.contains("dummy") || !lr.contains("dummy"),
                    "RoceConfig: only dummy congestion control and loss recovery are "
                    "supported, got "
                        << cc.dump() << " / " << lr.dump());
    if (j.contains("dcqcnCfg"))
    {
        NS_ABORT_MSG_IF(At(j["dcqcnCfg"], "dcqcnEnable", where).get<bool>(),
                        "RoceConfig: DCQCN is not supported");
    }
    return n;
}

/**
 * @param j PackSim Workload
 * @param cfg config holding the nodes
 * @return the workload
 */
RoceWorkloadConfig
ParseWorkload(const json& j, const RoceConfig& cfg)
{
    RoceWorkloadConfig w;
    w.name = At(j, "name", "workload").get<std::string>();
    const std::string where = "workload " + w.name;
    w.id = At(j, "workloadId", where).get<uint32_t>();
    w.startTimeNs = At(j, "startTimeNs", where).get<int64_t>();
    NS_ABORT_MSG_IF(j.value("maxStaggeredStartTimeNs", 0) != 0 ||
                        !j.value("explicitStaggeredStartTimeNs", json::array()).empty(),
                    "RoceConfig: " << where << ": staggered start is not supported");
    NS_ABORT_MSG_IF(!j.value("qpTemplates", json::array()).empty(),
                    "RoceConfig: " << where << ": qpTemplates are not supported");
    const json& c = At(j, "config", where);
    if (c.contains("allToAll"))
    {
        const json& a = c["allToAll"];
        w.type = RoceWorkloadType::ALL_TO_ALL;
        w.sizeBytes = At(a, "sizeBytes", where).get<uint64_t>();
        w.numChunks = At(a, "numChunks", where).get<uint32_t>();
        w.maxChunksInFlight = At(a, "maxChunksInFlight", where).get<uint32_t>();
        NS_ABORT_MSG_IF(At(a, "workloadMode", where).get<int>() != 1,
                        "RoceConfig: " << where << ": only SENDRCV all-to-all is supported");
        NS_ABORT_MSG_IF(!a.value("vectorizedSizesBytes", json::array()).empty() ||
                            !a.value("msgDelaysNs", json::array()).empty() ||
                            a.value("usePxn", false) || a.value("numGpusPerNvDomain", 1) != 1,
                        "RoceConfig: " << where << ": unsupported all-to-all options");
    }
    else if (c.contains("allReduce"))
    {
        const json& a = c["allReduce"];
        w.type = RoceWorkloadType::ALL_REDUCE_RING;
        w.sizeBytes = At(a, "sizeBytes", where).get<uint64_t>();
        w.numChunks = At(a, "numChunks", where).get<uint32_t>();
        w.maxChunksInFlight = At(a, "maxChunksInFlight", where).get<uint32_t>();
        w.numRails = At(a, "numRails", where).get<uint32_t>();
        NS_ABORT_MSG_IF(At(a, "algorithm", where).get<int>() != 1,
                        "RoceConfig: " << where << ": only the RING all-reduce is supported");
        NS_ABORT_MSG_IF(w.numRails != 1,
                        "RoceConfig: " << where << ": only one rail is supported");
    }
    else
    {
        NS_FATAL_ERROR("RoceConfig: " << where << ": unsupported workload " << c.dump());
    }
    const json& ranks = At(j, "rankToId", where);
    w.rankToNode.assign(ranks.size(), std::numeric_limits<uint32_t>::max());
    for (const auto& [rank, id] : ranks.items())
    {
        const auto r = static_cast<size_t>(std::stoul(rank));
        NS_ABORT_MSG_IF(r >= w.rankToNode.size(),
                        "RoceConfig: " << where << ": ranks are not 0..n-1");
        w.rankToNode[r] = cfg.NodeOf(ParseId(id));
    }
    NS_ABORT_MSG_IF(j.contains("numEndpoints") &&
                        At(j, "numEndpoints", where).get<size_t>() != w.rankToNode.size(),
                    "RoceConfig: " << where << ": numEndpoints does not match rankToId");
    if (j.contains("rankToNvDomain") && !j["rankToNvDomain"].empty())
    {
        w.rankToNvDomain.assign(w.rankToNode.size(), -1);
        for (const auto& [rank, domain] : j["rankToNvDomain"].items())
        {
            const auto r = static_cast<size_t>(std::stoul(rank));
            NS_ABORT_MSG_IF(r >= w.rankToNvDomain.size(),
                            "RoceConfig: " << where << ": rankToNvDomain rank out of range");
            w.rankToNvDomain[r] = domain.get<int64_t>();
        }
        NS_ABORT_MSG_IF(std::find(w.rankToNvDomain.begin(), w.rankToNvDomain.end(), -1) !=
                            w.rankToNvDomain.end(),
                        "RoceConfig: " << where << ": rankToNvDomain misses a rank");
    }
    return w;
}

/**
 * Parse a node.
 *
 * @param name its name
 * @param j PackSim FlexNode
 * @return the node (routes hold link ids)
 */
RoceNodeConfig
ParseNode(const std::string& name, const json& j)
{
    const std::string where = "node " + name;
    RoceNodeConfig n;
    n.name = name;
    n.id = ParseId(At(j, "id", where));
    n.role = At(j, "role", where).get<std::string>();
    const json& eps = At(j, "endpointCfgs", where);
    if (eps.empty())
    {
        n.kind = RoceNodeKind::SWITCH;
        n.lpm = ParseLpm(At(j, "lpmSpec", where), where);
    }
    else
    {
        n.kind = RoceNodeKind::ACCEL;
        NS_ABORT_MSG_IF(eps.size() != 1,
                        "RoceConfig: " << where << ": one endpoint per node is supported");
        const json& ep = eps[0];
        NS_ABORT_MSG_IF(!At(ep, "linkIds", where).empty() || ep.value("portIdx", 0) != 0,
                        "RoceConfig: " << where << ": port-addressed endpoints are not supported");
        NS_ABORT_MSG_IF(ep.value("nicConfig", std::string("default")) != "default",
                        "RoceConfig: " << where << ": only the default NIC config is supported");
        n.lpm = ParseLpm(At(ep, "lpmSpec", where), where + " endpoint");
    }
    return n;
}

/**
 * Number the ports of every node in link-id order (PackSim FlexTopology::
 * makeLink): a switch port takes the next number of its port group, an
 * endpoint port the next of 1, 2, ...; then turn route link ids into port
 * indices.
 *
 * @param cfg the config
 */
void
Resolve(RoceConfig& cfg)
{
    std::sort(cfg.links.begin(), cfg.links.end(), [](const auto& a, const auto& b) {
        return a.id < b.id;
    });
    std::vector<std::map<std::string, uint32_t>> groupCounters(cfg.nodes.size());
    for (const auto& l : cfg.links)
    {
        std::array<uint32_t, 2> index{};
        for (int e = 0; e < 2; e++)
        {
            RoceNodeConfig& n = cfg.nodes[l.node[e]];
            RocePortConfig p;
            p.link = l.id;
            p.bitRate = l.bitRate;
            p.delayNs = l.delayNs;
            p.peerNode = l.node[1 - e];
            if (n.kind == RoceNodeKind::SWITCH)
            {
                auto it = cfg.switches.find(n.role);
                NS_ABORT_MSG_IF(it == cfg.switches.end(),
                                "RoceConfig: no switch config for role " << n.role);
                auto git = it->second.portGroups.find(l.group[e]);
                NS_ABORT_MSG_IF(git == it->second.portGroups.end(),
                                "RoceConfig: role " << n.role << " has no port group '"
                                                    << l.group[e] << "'");
                uint32_t& counter = groupCounters[l.node[e]][l.group[e]];
                NS_ABORT_MSG_IF(counter >= git->second.size(),
                                "RoceConfig: " << n.name << ": port group '" << l.group[e]
                                               << "' has too few ports");
                p.portNum = git->second[counter++];
            }
            else
            {
                p.portNum = static_cast<uint32_t>(n.ports.size() + 1);
            }
            index[e] = static_cast<uint32_t>(n.ports.size());
            n.ports.push_back(p);
        }
        cfg.nodes[l.node[0]].ports[index[0]].peerPort = index[1];
        cfg.nodes[l.node[1]].ports[index[1]].peerPort = index[0];
    }
    for (auto& n : cfg.nodes)
    {
        std::unordered_map<uint32_t, uint32_t> linkToPort;
        for (uint32_t i = 0; i < n.ports.size(); i++)
        {
            linkToPort[n.ports[i].link] = i;
        }
        for (auto& r : n.lpm.routes)
        {
            for (auto& p : r.ports)
            {
                auto it = linkToPort.find(p);
                NS_ABORT_MSG_IF(it == linkToPort.end(),
                                "RoceConfig: " << n.name << " routes over link " << p
                                               << ", which is not attached to it");
                p = it->second;
            }
        }
    }
}

/**
 * Read a config from a SAX input.
 *
 * @param parse runs the SAX parser with the given handler
 * @return the config
 */
RoceConfig
Read(const std::function<void(StreamingHandler&)>& parse)
{
    RoceConfig cfg;
    StreamingHandler h;
    h.AddStream({"flex_topology", "nodes", "*"}, [&cfg](const std::string& name, json&& j) {
        NS_ABORT_MSG_IF(cfg.nodeByName.count(name), "RoceConfig: duplicate node " << name);
        const auto index = static_cast<uint32_t>(cfg.nodes.size());
        cfg.nodes.push_back(ParseNode(name, j));
        cfg.nodeByName[name] = index;
        const RoceFlexId& id = cfg.nodes.back().id;
        NS_ABORT_MSG_IF(!cfg.nodeById.emplace(id.Key(id.len), index).second,
                        "RoceConfig: duplicate device id " << id.ToString());
    });
    std::vector<json> pendingLinks;
    auto addLink = [&cfg](const json& j) {
        const std::string where = "link " + std::to_string(At(j, "linkId", "link").get<uint32_t>());
        RoceLinkConfig l;
        l.id = At(j, "linkId", where).get<uint32_t>();
        for (int e = 0; e < 2; e++)
        {
            const std::string nodeKey = e == 0 ? "node1" : "node2";
            const std::string groupKey = e == 0 ? "node1PortGroup" : "node2PortGroup";
            const auto name = At(j, nodeKey.c_str(), where).get<std::string>();
            auto it = cfg.nodeByName.find(name);
            NS_ABORT_MSG_IF(it == cfg.nodeByName.end(),
                            "RoceConfig: " << where << " names unknown node " << name);
            l.node[e] = it->second;
            l.group[e] = j.value(groupKey, std::string());
        }
        l.bitRate = ParseRate(At(j, "speed", where).get<std::string>());
        const json& d = At(j, "delayConfig", where);
        l.delayNs = At(d, "delayNs", where).get<int64_t>();
        NS_ABORT_MSG_IF(d.value("expDelayNs", 0) != 0,
                        "RoceConfig: " << where << ": random link delay is not supported");
        NS_ABORT_MSG_IF(j.value("status", 1) != 1,
                        "RoceConfig: " << where << ": links that are down are not supported");
        NS_ABORT_MSG_IF(j.value("log10Ber", 1.0) < 0,
                        "RoceConfig: " << where << ": bit errors are not supported");
        cfg.links.push_back(std::move(l));
    };
    h.AddStream({"flex_topology", "links", "*"}, [&](const std::string&, json&& j) {
        // Links listed before the nodes are resolved after them
        if (cfg.nodes.empty())
        {
            pendingLinks.push_back(std::move(j));
        }
        else
        {
            addLink(j);
        }
    });
    std::vector<json> pendingWorkloads;
    h.AddStream({"newWorkloadSchedule", "workloads", "#"},
                [&pendingWorkloads](const std::string&, json&& j) {
                    pendingWorkloads.push_back(std::move(j));
                });
    parse(h);

    for (const auto& j : pendingLinks)
    {
        addLink(j);
    }
    json& root = h.Root();
    NS_ABORT_MSG_IF(!root.is_object(), "RoceConfig: the document is not an object");
    if (root.contains("random"))
    {
        cfg.seed = root["random"].value("seed", uint64_t{1});
    }
    NS_ABORT_MSG_IF(!root.value("nicConfigMap", json::object()).empty(),
                    "RoceConfig: per-node NIC configs (nicConfigMap) are not supported");
    cfg.nic = ParseNic(At(root, "nic", "config"));
    for (const auto& [role, s] : At(root, "switchConfigMap", "config").items())
    {
        cfg.switches[role] = ParseSwitch(s, role);
    }
    Resolve(cfg);
    for (const auto& w : pendingWorkloads)
    {
        cfg.workloads.push_back(ParseWorkload(w, cfg));
    }
    NS_ABORT_MSG_IF(cfg.workloads.empty(), "RoceConfig: no workloads (newWorkloadSchedule)");
    return cfg;
}

} // namespace

uint64_t
RoceFlexId::Key(uint8_t prefixLen) const
{
    uint64_t key = static_cast<uint64_t>(prefixLen) << 60;
    for (uint8_t i = 0; i < prefixLen; i++)
    {
        NS_ABORT_MSG_IF(v[i] >= (1U << 15), "RoceFlexId: component " << v[i] << " too large");
        key |= static_cast<uint64_t>(v[i]) << (15 * i);
    }
    return key;
}

std::string
RoceFlexId::ToString() const
{
    std::string s;
    for (uint8_t i = 0; i < len; i++)
    {
        s += (i ? "." : "") + std::to_string(v[i]);
    }
    return s;
}

const RoceRoute*
RoceLpm::Lookup(const RoceFlexId& dst) const
{
    for (uint8_t len : prefixLengths)
    {
        if (len > dst.len)
        {
            continue;
        }
        auto it = prefixes.find(dst.Key(len));
        if (it != prefixes.end())
        {
            return &routes[it->second];
        }
    }
    return defaultRoute >= 0 ? &routes[defaultRoute] : nullptr;
}

uint32_t
RoceConfig::NodeOf(const RoceFlexId& id) const
{
    auto it = nodeById.find(id.Key(id.len));
    NS_ABORT_MSG_IF(it == nodeById.end(), "RoceConfig: unknown device id " << id.ToString());
    return it->second;
}

RoceConfig
RoceConfig::Load(const std::string& path)
{
    NS_LOG_FUNCTION(path);
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(path.c_str(), "rb"), &std::fclose);
    NS_ABORT_MSG_IF(!f, "RoceConfig: cannot open " << path);
    return Read([&f](StreamingHandler& h) { json::sax_parse(f.get(), &h); });
}

RoceConfig
RoceConfig::Parse(const std::string& text)
{
    return Read([&text](StreamingHandler& h) { json::sax_parse(text, &h); });
}

} // namespace ns3
