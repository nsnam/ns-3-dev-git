/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/roce-config.h"
#include "ns3/test.h"

#include "nlohmann/json.hpp"

#include <string>

/**
 * @file
 * @ingroup roce-tests
 * RoceConfig test suite.
 */

using namespace ns3;
using json = nlohmann::json;

namespace
{

/**
 * @param links link ids
 * @param spray true for a spray tiebreak, else ECMP
 * @return a PackSim LpmEntry
 */
json
Entry(const std::vector<uint32_t>& links, bool spray)
{
    return {{"links", links},
            {"tiebreak", spray ? json{{"spray", json::object()}} : json{{"ecmp", json::object()}}}};
}

/**
 * @return a PackSim switch config with the given port groups, one ingress
 *         buffer per listed port
 * @param groups port numbers per group
 */
json
SwitchCfg(const json& groups)
{
    json pg = {{"priority", 0},
               {"rsvdCells", 0},
               {"canUsePortRsvd", true},
               {"dynamicSharing", true},
               {"alpha", 0.25},
               {"maxSharedCells", 2147483647},
               {"xonHystCells", 19},
               {"maxHdrmCells", 1000},
               {"lossless", true},
               {"pfc", true}};
    json ports = json::object();
    json single = json::object();
    for (const auto& [g, list] : groups.items())
    {
        for (const auto& p : list)
        {
            const auto n = p.get<uint32_t>();
            ports[std::to_string(n)] = {{"port", n},
                                        {"portRsvdCells", 17},
                                        {"portMaxSharedCells", 2147483647},
                                        {"pgs", json::array({pg})},
                                        {"queueCfg", json::array({json::object()})}};
            single[std::to_string(n)] = 0;
        }
    }
    return {{"bufs",
             json::array({{{"cellSizeBytes", 254},
                           {"totalCells", 1000000},
                           {"headroomPoolCells", 1000},
                           {"ports", ports}}})},
            {"portGroups", groups},
            {"egressBufs", json::array()},
            {"pipelineDelayNs", 1200},
            {"expDelayNs", 0},
            {"portToBufMap", {{"singleMap", single}, {"pairMap", json::object()}}},
            {"useIngress", true},
            {"useEgress", false},
            {"enableFatalOnDrop", true}};
}

/**
 * A small fabric in PackSim's MRC config format: 1 pod, 2 planes, 2
 * accelerators, one T0 per plane, 2 T1 per plane. Link ids: accel a to the
 * T0 of plane p is 2p + a; T0 of plane p to its T1 t is 4 + 2p + t. The T0
 * lists its uplink ports before its downlinks in the config, and the link
 * from the T1 side is written with the T1 as node1.
 *
 * @return the config text
 */
std::string
SmallConfig()
{
    json nodes = json::object();
    json links = json::object();
    auto link = [&links](uint32_t id,
                         const std::string& n1,
                         const std::string& g1,
                         const std::string& n2,
                         const std::string& g2) {
        links[std::to_string(id)] = {{"linkId", id},
                                     {"node1", n1},
                                     {"node2", n2},
                                     {"node1PortGroup", g1},
                                     {"node2PortGroup", g2},
                                     {"speed", "100Gbps"},
                                     {"status", 1},
                                     {"log10Ber", 1},
                                     {"delayConfig", {{"delayNs", 500}, {"expDelayNs", 0}}}};
    };
    for (uint32_t a = 0; a < 2; a++)
    {
        const std::string name = "accel" + std::to_string(a);
        json lpm = {{"prefixTable", json::object()},
                    {"validPrefixLengths", json::array()},
                    {"defaultRoute", Entry({a, 2 + a}, true)}};
        nodes[name] = {{"name", name},
                       {"id", {1, 1, 1, a + 1}},
                       {"role", "ACCEL"},
                       {"lpmSpec", lpm},
                       {"endpointCfgs",
                        json::array({{{"nicConfig", "default"},
                                      {"linkIds", json::array()},
                                      {"lpmSpec", lpm},
                                      {"portIdx", 0}}})}};
    }
    for (uint32_t p = 0; p < 2; p++)
    {
        const std::string t0 = "t0p" + std::to_string(p);
        json table = json::object();
        for (uint32_t a = 0; a < 2; a++)
        {
            table["1.1.1." + std::to_string(a + 1)] = Entry({2 * p + a}, false);
            link(2 * p + a, "accel" + std::to_string(a), "uplinks", t0, "downlinks");
        }
        nodes[t0] = {{"name", t0},
                     {"id", {2, p + 1, 1}},
                     {"role", "T0"},
                     {"endpointCfgs", json::array()},
                     {"lpmSpec",
                      {{"prefixTable", table},
                       {"validPrefixLengths", json::array({4})},
                       {"defaultRoute", Entry({4 + 2 * p, 5 + 2 * p}, true)}}}};
        for (uint32_t t = 0; t < 2; t++)
        {
            const std::string t1 = "t1p" + std::to_string(p) + "_" + std::to_string(t);
            nodes[t1] = {{"name", t1},
                         {"id", {3, p + 1, t + 1}},
                         {"role", "T1"},
                         {"endpointCfgs", json::array()},
                         {"lpmSpec",
                          {{"prefixTable", {{"1.1", Entry({4 + 2 * p + t}, false)}}},
                           {"validPrefixLengths", json::array({2})},
                           {"defaultRoute", Entry({}, false)}}}};
            link(4 + 2 * p + t, t1, "downlinks", t0, "uplinks");
        }
    }
    json nic = {{"readGbps", 800},
                {"readLatencyNs", 500},
                {"writeEff", 100},
                {"txLatencyNs", 0},
                {"rxLatencyNs", 0},
                {"perCosBufferSize", json::array({1048576})},
                {"perCosXon", json::array({991947})},
                {"perCosXoff", json::array({996147})},
                {"outofOrderPktSupport", true},
                {"queueCfg", json::array({json::object()})},
                {"dcqcnCfg", {{"dcqcnEnable", false}}},
                {"transport",
                 {{"roceV2",
                   {{"congestionControl", {{"dummy", json::object()}}},
                    {"lossRecovery", {{"dummy", json::object()}}}}}}}};
    json workload = {{"name", "A2A_0"},
                     {"workloadId", 0},
                     {"numEndpoints", 2},
                     {"startTimeNs", 0},
                     {"maxStaggeredStartTimeNs", 0},
                     {"explicitStaggeredStartTimeNs", json::array()},
                     {"qpTemplates", json::array()},
                     {"config",
                      {{"allToAll",
                        {{"sizeBytes", 1 << 20},
                         {"numChunks", 4},
                         {"maxChunksInFlight", 2},
                         {"workloadMode", 1}}}}},
                     {"rankToId", {{"0", {1, 1, 1, 2}}, {"1", {1, 1, 1, 1}}}}};
    json doc = {{"random", {{"seed", 7}}},
                {"nicConfigMap", json::object()},
                {"switchConfigMap",
                 {{"T0", SwitchCfg({{"uplinks", {0, 1}}, {"downlinks", {2, 3}}})},
                  {"T1", SwitchCfg({{"downlinks", json::array({0})}})}}},
                {"nic", nic},
                {"flex_topology", {{"nodes", nodes}, {"links", links}}},
                {"newWorkloadSchedule", {{"workloads", json::array({workload})}}}};
    return doc.dump();
}

} // namespace

/**
 * @ingroup roce-tests
 * Loading a small fabric: nodes, port numbering, peers, routes, workload.
 */
class RoceConfigSmallTestCase : public TestCase
{
  public:
    RoceConfigSmallTestCase();

  private:
    void DoRun() override;
};

RoceConfigSmallTestCase::RoceConfigSmallTestCase()
    : TestCase("Small fabric")
{
}

void
RoceConfigSmallTestCase::DoRun()
{
    const RoceConfig cfg = RoceConfig::Parse(SmallConfig());
    NS_TEST_ASSERT_MSG_EQ(cfg.seed, 7, "seed");
    NS_TEST_ASSERT_MSG_EQ(cfg.nodes.size(), 8, "nodes");
    NS_TEST_ASSERT_MSG_EQ(cfg.links.size(), 8, "links");
    NS_TEST_ASSERT_MSG_EQ(cfg.switches.size(), 2, "switch roles");
    NS_TEST_ASSERT_MSG_EQ(cfg.switches.at("T0").pipelineDelayNs, 1200, "pipeline delay");
    NS_TEST_ASSERT_MSG_EQ(cfg.nic.readLatencyNs, 500, "nic read latency");

    const RoceNodeConfig& a0 = cfg.nodes[cfg.nodeByName.at("accel0")];
    NS_TEST_ASSERT_MSG_EQ((a0.kind == RoceNodeKind::ACCEL), true, "accel kind");
    NS_TEST_ASSERT_MSG_EQ(a0.ports.size(), 2, "accel ports");
    NS_TEST_ASSERT_MSG_EQ(a0.ports[0].portNum, 1, "accel ports are numbered from 1");
    NS_TEST_ASSERT_MSG_EQ(a0.ports[1].link, 2, "second port is the plane-1 link");
    NS_TEST_ASSERT_MSG_EQ(a0.ports[0].bitRate, 100000000000ULL, "rate");
    NS_TEST_ASSERT_MSG_EQ(a0.ports[0].delayNs, 500, "delay");

    // T0 of plane 0: links 0, 1 (downlinks) then 4, 5 (uplinks), in link-id
    // order; numbers come from each group's list
    const uint32_t t0 = cfg.nodeByName.at("t0p0");
    const RoceNodeConfig& sw = cfg.nodes[t0];
    NS_TEST_ASSERT_MSG_EQ(sw.ports.size(), 4, "T0 ports");
    NS_TEST_ASSERT_MSG_EQ(sw.ports[0].portNum, 2, "first downlink");
    NS_TEST_ASSERT_MSG_EQ(sw.ports[1].portNum, 3, "second downlink");
    NS_TEST_ASSERT_MSG_EQ(sw.ports[2].portNum, 0, "first uplink");
    NS_TEST_ASSERT_MSG_EQ(sw.ports[3].portNum, 1, "second uplink");

    // Peers point back at each other
    const RocePortConfig& up = sw.ports[2];
    const RocePortConfig& back = cfg.nodes[up.peerNode].ports[up.peerPort];
    NS_TEST_ASSERT_MSG_EQ(cfg.nodes[up.peerNode].name, "t1p0_0", "uplink peer");
    NS_TEST_ASSERT_MSG_EQ(back.peerNode, t0, "peer of the peer");
    NS_TEST_ASSERT_MSG_EQ(back.peerPort, 2, "peer port of the peer");

    // Routes: exact match down, spray up, T1 prefix down, accel spray
    const RoceFlexId accel1 = cfg.nodes[cfg.nodeByName.at("accel1")].id;
    const RoceRoute* r = sw.lpm.Lookup(accel1);
    NS_TEST_ASSERT_MSG_NE(r, nullptr, "route to accel1");
    NS_TEST_ASSERT_MSG_EQ(r->ports.size(), 1, "one port");
    NS_TEST_ASSERT_MSG_EQ(r->ports[0], 1, "accel1's downlink");
    RoceFlexId other;
    other.len = 4;
    other.v = {1, 2, 1, 1};
    r = sw.lpm.Lookup(other);
    NS_TEST_ASSERT_MSG_NE(r, nullptr, "default route");
    NS_TEST_ASSERT_MSG_EQ((r->tiebreak == RoceTiebreak::SPRAY), true, "spray up");
    NS_TEST_ASSERT_MSG_EQ(r->ports.size(), 2, "two uplinks");
    NS_TEST_ASSERT_MSG_EQ(r->ports[0], 2, "first uplink port");
    const RoceNodeConfig& t1 = cfg.nodes[cfg.nodeByName.at("t1p1_1")];
    r = t1.lpm.Lookup(accel1);
    NS_TEST_ASSERT_MSG_NE(r, nullptr, "T1 route");
    NS_TEST_ASSERT_MSG_EQ(r->ports[0], 0, "T1 single downlink");
    NS_TEST_ASSERT_MSG_EQ(t1.lpm.Lookup(other), nullptr, "T1 has no default route");
    r = a0.lpm.Lookup(accel1);
    NS_TEST_ASSERT_MSG_EQ(r->ports.size(), 2, "accel sprays over both planes");

    NS_TEST_ASSERT_MSG_EQ(cfg.workloads.size(), 1, "workloads");
    const RoceWorkloadConfig& w = cfg.workloads[0];
    NS_TEST_ASSERT_MSG_EQ((w.type == RoceWorkloadType::ALL_TO_ALL), true, "type");
    NS_TEST_ASSERT_MSG_EQ(w.sizeBytes, 1 << 20, "size");
    NS_TEST_ASSERT_MSG_EQ(w.maxChunksInFlight, 2, "in flight");
    NS_TEST_ASSERT_MSG_EQ(w.rankToNode[0], cfg.nodeByName.at("accel1"), "rank 0");
    NS_TEST_ASSERT_MSG_EQ(w.rankToNode[1], cfg.nodeByName.at("accel0"), "rank 1");
}

/**
 * @ingroup roce-tests
 * RoceConfig test suite.
 */
class RoceConfigTestSuite : public TestSuite
{
  public:
    RoceConfigTestSuite();
};

RoceConfigTestSuite::RoceConfigTestSuite()
    : TestSuite("roce-config", Type::UNIT)
{
    AddTestCase(new RoceConfigSmallTestCase, Duration::QUICK);
}

/// Static instance
static RoceConfigTestSuite g_roceConfigTestSuite;
