/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/object-factory.h"
#include "ns3/roce-config.h"
#include "ns3/roce-fabric.h"
#include "ns3/roce-nic.h"
#include "ns3/roce-port.h"
#include "ns3/roce-simulator-impl.h"
#include "ns3/roce-switch.h"
#include "ns3/simulator.h"
#include "ns3/test.h"

#include "nlohmann/json.hpp"

#include <string>
#include <vector>

/**
 * @file
 * @ingroup roce-tests
 * Tests of the RoCEv2 model: ports and PFC, switch buffers, the NIC memory
 * model and whole fabrics. Expected values are worked out by hand from
 * PackSim's code (file names in each test).
 */

using namespace ns3;
using json = nlohmann::json;

namespace
{

/// Femtosecond resolution, RoceSimulatorImpl and the heap scheduler.
void
SetUpSimulator()
{
    if (Time::GetResolution() != Time::FS)
    {
        Time::SetResolution(Time::FS);
    }
    Simulator::SetImplementation(CreateObject<RoceSimulatorImpl>());
    ObjectFactory factory;
    factory.SetTypeId("ns3::HeapScheduler");
    Simulator::SetScheduler(factory);
}

/**
 * @ingroup roce-tests
 * Node that records arrival times.
 */
class RecordingNode : public RoceNode
{
  public:
    /// @param index node index
    explicit RecordingNode(uint32_t index)
        : RoceNode(index, 1)
    {
    }

    void Receive(RocePort* port, const RocePacket& pkt) override
    {
        arrivals.push_back(Simulator::Now().GetFemtoSeconds());
    }

    void Sent(RocePort* port, const RocePacket& pkt) override
    {
    }

    std::vector<int64_t> arrivals; ///< Arrival times (fs)
};

/**
 * @param payload payload bytes
 * @return a data packet
 */
RocePacket
Data(uint32_t payload)
{
    RocePacket p;
    p.payload = payload;
    p.size = RoceFrameBytes(payload);
    return p;
}

} // namespace

/**
 * @ingroup roce-tests
 * Serialization and propagation (PackSim link-layer-scheduler.cpp
 * computeTxCompleteTime, eth-channel.cpp): a 4096 B payload is a 4190 B
 * frame plus 8 B preamble, 335.84 ns at 100 Gb/s, then 500 ns of delay;
 * back-to-back frames arrive 335.84 ns apart.
 */
class RocePortTimingTestCase : public TestCase
{
  public:
    RocePortTimingTestCase()
        : TestCase("Frame serialization and propagation")
    {
    }

  private:
    void DoRun() override
    {
        SetUpSimulator();
        RecordingNode a(0);
        RecordingNode b(1);
        RocePort* pa = a.AddPort(100000000000ULL, 500);
        RocePort* pb = b.AddPort(100000000000ULL, 500);
        pa->Connect(pb);
        pb->Connect(pa);
        Simulator::ScheduleWithContext(0, Seconds(0), [pa]() {
            pa->Send(Data(4096));
            pa->Send(Data(4096));
            pa->Send(Data(4));
        });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ(b.arrivals.size(), 3, "three frames arrive");
        NS_TEST_EXPECT_MSG_EQ(b.arrivals[0], 835840000, "335.84 + 500 ns");
        NS_TEST_EXPECT_MSG_EQ(b.arrivals[1], 1171680000, "a second frame later");
        // 98 B ACK-size frame: 106 B on the wire, 8.48 ns
        NS_TEST_EXPECT_MSG_EQ(b.arrivals[2], 1171680000 + 8480000, "control frame");
        NS_TEST_EXPECT_MSG_EQ(pa->GetStats().txBytes, 4190 + 4190 + 98, "tx bytes");
        Simulator::Destroy();
    }
};

/**
 * @ingroup roce-tests
 * PFC (PackSim pfc-controller.cpp, tx-arbiter.cpp): an XOFF is a 64 B frame
 * (5.76 ns with preamble) that pauses the peer for 65535 quanta of 512 bits
 * and is refreshed every 26214 quanta; data queued at the paused peer leaves
 * when the XON arrives.
 */
class RocePfcTestCase : public TestCase
{
  public:
    RocePfcTestCase()
        : TestCase("PFC pause, refresh and resume")
    {
    }

  private:
    void DoRun() override
    {
        SetUpSimulator();
        RecordingNode a(0);
        RecordingNode b(1);
        RocePort* pa = a.AddPort(100000000000ULL, 500);
        RocePort* pb = b.AddPort(100000000000ULL, 500);
        pa->Connect(pb);
        pb->Connect(pa);
        // a pauses b at 0; b queues data at 600 ns; the refresh XOFF goes
        // at 134215.68 ns; a resumes b at 200 us
        Simulator::ScheduleWithContext(0, Seconds(0), [pa]() { pa->SetRxPfcState(true); });
        Simulator::ScheduleWithContext(1, NanoSeconds(600), [pb]() { pb->Send(Data(4096)); });
        Simulator::ScheduleWithContext(0, MicroSeconds(200), [pa]() {
            pa->SetRxPfcState(false);
        });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ(a.arrivals.size(), 1, "the data frame arrives once");
        // XON leaves at 200 us, takes 5.76 + 500 ns; data then 335.84 + 500
        NS_TEST_EXPECT_MSG_EQ(a.arrivals[0],
                              200000000000 + 5760000 + 500000000 + 335840000 + 500000000,
                              "data leaves when the XON arrives");
        NS_TEST_EXPECT_MSG_EQ(pa->GetStats().txXoff, 2, "XOFF and one refresh");
        NS_TEST_EXPECT_MSG_EQ(pa->GetStats().txXon, 1, "one XON");
        NS_TEST_EXPECT_MSG_EQ(pb->GetStats().rxXoff, 2, "b saw both XOFFs");
        NS_TEST_EXPECT_MSG_EQ(pb->GetStats().txPauseNs, 200505 - 134721, "pause since the refresh XOFF arrived");
        Simulator::Destroy();
    }
};

/**
 * @ingroup roce-tests
 * The pause expires on its own after 65535 quanta (335539.2 ns at
 * 100 Gb/s) when no refresh or XON follows.
 */
class RocePfcExpiryTestCase : public TestCase
{
  public:
    RocePfcExpiryTestCase()
        : TestCase("PFC pause expiry")
    {
    }

  private:
    void DoRun() override
    {
        SetUpSimulator();
        RecordingNode a(0);
        RecordingNode b(1);
        RocePort* pa = a.AddPort(100000000000ULL, 500);
        RocePort* pb = b.AddPort(100000000000ULL, 500);
        pa->Connect(pb);
        pb->Connect(pa);
        // Deliver one XOFF frame to b directly: no refresh timer on a
        Simulator::ScheduleWithContext(1, Seconds(0), [pb]() {
            RocePacket pfc;
            pfc.kind = RocePacketKind::PFC;
            pfc.size = ROCE_MIN_FRAME_BYTES;
            pfc.pfcQuanta = RocePort::XOFF_QUANTA;
            pb->Receive(pfc);
            pb->Send(Data(4096));
        });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ(a.arrivals.size(), 1, "the data frame arrives");
        NS_TEST_EXPECT_MSG_EQ(a.arrivals[0],
                              335539200000 + 335840000 + 500000000,
                              "pause of 65535 x 512 bits");
        Simulator::Destroy();
    }
};

/**
 * @ingroup roce-tests
 * Ingress buffer accounting (PackSim buffer-tracker.cpp tryAddPacket,
 * removePacket, updatePfc) with 1000 cells, a 100-cell headroom pool, a
 * 17-cell port reserve, 50 headroom cells per PG, alpha 0.25 and XON
 * hysteresis 19: shared = 1000 - 100 - 17 = 883 cells. A 4190 B frame is
 * 17 cells of 254 B. Packet 1 takes the port reserve; packets 2-11 fit the
 * dynamic limit floor(0.25 * (883 - u)) - u; packet 12 takes 8 shared and 9
 * headroom cells (XOFF); packets 13 and 14 go to headroom (26, 43); packet
 * 15 needs 17 with 7 left and is dropped. Releasing one packet clears the
 * headroom but leaves 8 < 19 shared cells (still XOFF); the next makes it
 * 29 (XON).
 */
class RoceBufferTestCase : public TestCase
{
  public:
    RoceBufferTestCase()
        : TestCase("Switch buffer tiers and PFC thresholds")
    {
    }

  private:
    void DoRun() override
    {
        RoceBufferConfig cfg;
        cfg.cellSizeBytes = 254;
        cfg.totalCells = 1000;
        cfg.headroomPoolCells = 100;
        RocePortBufferConfig port;
        port.portRsvdCells = 17;
        port.portMaxSharedCells = 2147483647;
        RocePgConfig pg;
        pg.canUsePortRsvd = true;
        pg.dynamicSharing = true;
        pg.alpha = 0.25;
        pg.maxSharedCells = 2147483647;
        pg.xonHystCells = 19;
        pg.maxHdrmCells = 50;
        pg.lossless = true;
        pg.pfc = true;
        port.pgs.push_back(pg);
        cfg.ports[3] = port;
        RoceSwitchBuffer buf(cfg);
        using Change = RoceSwitchBuffer::PfcChange;
        Change c;
        for (int i = 1; i <= 11; i++)
        {
            NS_TEST_ASSERT_MSG_EQ(buf.Admit(3, 4190, c), true, "packet " << i << " fits");
            NS_TEST_ASSERT_MSG_EQ((c == Change::NONE), true, "no PFC for packet " << i);
        }
        NS_TEST_EXPECT_MSG_EQ(buf.GetPgStats(3).usedPortRsvdCells, 17, "port reserve");
        NS_TEST_EXPECT_MSG_EQ(buf.GetPgStats(3).usedSharedCells, 170, "10 x 17 shared");
        NS_TEST_ASSERT_MSG_EQ(buf.Admit(3, 4190, c), true, "packet 12 fits");
        NS_TEST_EXPECT_MSG_EQ((c == Change::XOFF), true, "packet 12 enters headroom");
        NS_TEST_EXPECT_MSG_EQ(buf.GetPgStats(3).usedHdrmCells, 9, "9 headroom cells");
        NS_TEST_ASSERT_MSG_EQ(buf.Admit(3, 4190, c), true, "packet 13 fits");
        NS_TEST_ASSERT_MSG_EQ(buf.Admit(3, 4190, c), true, "packet 14 fits");
        NS_TEST_EXPECT_MSG_EQ(buf.GetPgStats(3).usedHdrmCells, 43, "43 headroom cells");
        NS_TEST_EXPECT_MSG_EQ(buf.Admit(3, 4190, c), false, "packet 15 is dropped");
        NS_TEST_EXPECT_MSG_EQ((buf.Release(3, 4190) == Change::NONE), true, "headroom 26");
        NS_TEST_EXPECT_MSG_EQ((buf.Release(3, 4190) == Change::NONE), true, "headroom 9");
        NS_TEST_EXPECT_MSG_EQ((buf.Release(3, 4190) == Change::NONE), true, "8 < 19 shared");
        NS_TEST_EXPECT_MSG_EQ(buf.GetPgStats(3).usedHdrmCells, 0, "headroom empty");
        NS_TEST_EXPECT_MSG_EQ((buf.Release(3, 4190) == Change::XON), true, "29 >= 19 shared");
        NS_TEST_EXPECT_MSG_EQ(buf.GetStats().droppedPkts, 1, "one drop");
        NS_TEST_EXPECT_MSG_EQ(buf.GetStats().watermarkHdrmCells, 43, "headroom peak");
    }
};

/**
 * @ingroup roce-tests
 * NIC memory read model (PackSim simple-memory.cpp getReadDelayNs) at
 * 100 B/ns and 500 ns: back-to-back reads queue behind each other at
 * 40.96 ns per 4096 B, the delay is truncated to whole ns, and a read that
 * ends in the same ns as the previous one is pushed 1 ns later.
 */
class RoceMemoryTestCase : public TestCase
{
  public:
    RoceMemoryTestCase()
        : TestCase("NIC memory read delays")
    {
    }

  private:
    void DoRun() override
    {
        SetUpSimulator();
        RoceNodeConfig node;
        node.name = "nic";
        node.lpm.routes.push_back({{0}, RoceTiebreak::SPRAY});
        node.lpm.defaultRoute = 0;
        node.ports.push_back({});
        RoceNicConfig cfg;
        cfg.readGbps = 800;
        cfg.readLatencyNs = 500;
        cfg.outOfOrder = true;
        RoceNic nic(0, 1, node, cfg);
        std::vector<int64_t> d;
        Simulator::ScheduleWithContext(0, Seconds(0), [&]() {
            d.push_back(nic.ReserveTx(4096).GetNanoSeconds());
            d.push_back(nic.ReserveTx(4096).GetNanoSeconds());
            d.push_back(nic.ReserveTx(4096).GetNanoSeconds());
            d.push_back(nic.ReserveTx(4).GetNanoSeconds());
        });
        Simulator::Run();
        NS_TEST_ASSERT_MSG_EQ(d.size(), 4, "four reads");
        NS_TEST_EXPECT_MSG_EQ(d[0], 540, "500 + 40.96");
        NS_TEST_EXPECT_MSG_EQ(d[1], 581, "queued: 581.92");
        NS_TEST_EXPECT_MSG_EQ(d[2], 622, "queued: 622.88");
        NS_TEST_EXPECT_MSG_EQ(d[3], 623, "622.92 ends in the same ns: +1");
        Simulator::Destroy();
    }
};

namespace
{

/**
 * @param links link ids
 * @param spray spray (true) or ECMP
 * @return PackSim LpmEntry
 */
json
Entry(const std::vector<uint32_t>& links, bool spray)
{
    return {{"links", links},
            {"tiebreak", spray ? json{{"spray", json::object()}} : json{{"ecmp", json::object()}}}};
}

/**
 * @param ports port numbers
 * @return PackSim switch config with one buffer
 */
json
SwitchCfg(const std::vector<uint32_t>& ports)
{
    json pg = {{"rsvdCells", 0},
               {"canUsePortRsvd", true},
               {"dynamicSharing", true},
               {"alpha", 0.25},
               {"maxSharedCells", 2147483647},
               {"xonHystCells", 19},
               {"maxHdrmCells", 1000},
               {"lossless", true},
               {"pfc", true}};
    json cfgPorts = json::object();
    json single = json::object();
    for (const uint32_t n : ports)
    {
        cfgPorts[std::to_string(n)] = {{"port", n},
                                       {"portRsvdCells", 17},
                                       {"portMaxSharedCells", 2147483647},
                                       {"pgs", json::array({pg})},
                                       {"queueCfg", json::array({json::object()})}};
        single[std::to_string(n)] = 0;
    }
    return {{"bufs",
             json::array({{{"cellSizeBytes", 254},
                           {"totalCells", 300000},
                           {"headroomPoolCells", 1000},
                           {"ports", cfgPorts}}})},
            {"portGroups", {{"downlinks", ports}}},
            {"egressBufs", json::array()},
            {"pipelineDelayNs", 1200},
            {"expDelayNs", 0},
            {"portToBufMap", {{"singleMap", single}, {"pairMap", json::object()}}},
            {"useIngress", true},
            {"useEgress", false},
            {"enableFatalOnDrop", true}};
}

/**
 * Two accelerators exchanging one 8192 B chunk each way (all-to-all, two
 * ranks, one chunk). Intra-pod: both on one T0. Inter-pod: each on its own
 * T0, the T0s joined by a T1.
 *
 * @param interPod topology
 * @return config text
 */
std::string
TwoNicConfig(bool interPod)
{
    json nodes = json::object();
    json links = json::object();
    auto link = [&links](uint32_t id, const std::string& n1, const std::string& n2) {
        links[std::to_string(id)] = {{"linkId", id},
                                     {"node1", n1},
                                     {"node2", n2},
                                     {"node1PortGroup", "uplinks"},
                                     {"node2PortGroup", "downlinks"},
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
                    {"defaultRoute", Entry({a}, true)}};
        nodes[name] = {{"name", name},
                       {"id", {1, interPod ? a + 1 : 1, 1, interPod ? 1 : a + 1}},
                       {"role", "ACCEL"},
                       {"lpmSpec", lpm},
                       {"endpointCfgs",
                        json::array({{{"nicConfig", "default"},
                                      {"linkIds", json::array()},
                                      {"lpmSpec", lpm},
                                      {"portIdx", 0}}})}};
    }
    json switchCfgs = json::object();
    if (!interPod)
    {
        nodes["t0"] = {{"name", "t0"},
                       {"id", {2, 1, 1}},
                       {"role", "T0"},
                       {"endpointCfgs", json::array()},
                       {"lpmSpec",
                        {{"prefixTable",
                          {{"1.1.1.1", Entry({0}, false)}, {"1.1.1.2", Entry({1}, false)}}},
                         {"validPrefixLengths", json::array({4})},
                         {"defaultRoute", Entry({}, false)}}}};
        link(0, "accel0", "t0");
        link(1, "accel1", "t0");
        switchCfgs["T0"] = SwitchCfg({0, 1});
    }
    else
    {
        for (uint32_t p = 0; p < 2; p++)
        {
            const std::string t0 = "t0p" + std::to_string(p);
            const std::string accel = "accel" + std::to_string(p);
            nodes[t0] = {{"name", t0},
                         {"id", {2, p + 1, 1}},
                         {"role", "T0"},
                         {"endpointCfgs", json::array()},
                         {"lpmSpec",
                          {{"prefixTable",
                            {{"1." + std::to_string(p + 1) + ".1.1", Entry({p}, false)}}},
                           {"validPrefixLengths", json::array({4})},
                           {"defaultRoute", Entry({2 + p}, true)}}}};
            link(p, accel, t0);
            link(2 + p, t0, "t1");
        }
        nodes["t1"] = {{"name", "t1"},
                       {"id", {3, 1, 1}},
                       {"role", "T1"},
                       {"endpointCfgs", json::array()},
                       {"lpmSpec",
                        {{"prefixTable", {{"1.1", Entry({2}, false)}, {"1.2", Entry({3}, false)}}},
                         {"validPrefixLengths", json::array({2})},
                         {"defaultRoute", Entry({}, false)}}}};
        json t0 = SwitchCfg({0, 1});
        t0["portGroups"] = {{"downlinks", {0}}, {"uplinks", {1}}};
        switchCfgs["T0"] = t0;
        switchCfgs["T1"] = SwitchCfg({0, 1});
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
                {"dataCos", 1},
                {"ackCos", 0},
                {"queueCfg", json::array({json::object()})},
                {"dcqcnCfg", {{"dcqcnEnable", false}}},
                {"transport",
                 {{"roceV2",
                   {{"congestionControl", {{"dummy", json::object()}}},
                    {"lossRecovery", {{"dummy", json::object()}}}}}}}};
    json workload = {
        {"name", "A2A_0"},
        {"workloadId", 0},
        {"numEndpoints", 2},
        {"startTimeNs", 0},
        {"maxStaggeredStartTimeNs", 0},
        {"explicitStaggeredStartTimeNs", json::array()},
        {"qpTemplates", json::array()},
        {"config",
         {{"allToAll",
           {{"sizeBytes", 16384}, {"numChunks", 1}, {"maxChunksInFlight", 1}, {"workloadMode", 1}}}}},
        {"rankToId",
         {{"0", nodes["accel0"]["id"]}, {"1", nodes["accel1"]["id"]}}}};
    json doc = {{"random", {{"seed", 1}}},
                {"nicConfigMap", json::object()},
                {"switchConfigMap", switchCfgs},
                {"nic", nic},
                {"flex_topology", {{"nodes", nodes}, {"links", links}}},
                {"newWorkloadSchedule", {{"workloads", json::array({workload})}}}};
    return doc.dump();
}

} // namespace

/**
 * @ingroup roce-tests
 * A whole exchange, timed by hand. Each rank posts its RECV, sends a 4 B
 * notify (memory read 500 ns), receives the peer's notify, then sends its
 * 8192 B chunk (two packets read 540 and 581 ns later) and completes when
 * the ACK of its chunk arrives. Events per packet (PackSim): data 7
 * intra-pod / 13 inter-pod (memory read, tx per hop, receive and pipeline
 * per switch, NIC receive, NIC drain), ACK 5 / 11; plus Run and
 * SendNotifies per rank.
 *
 * Intra-pod: notify drained at 2724.80 ns; chunk packets leave the NIC at
 * 3600.64 and 3936.48; last arrives 6472.32; its ACK arrives 8689.28.
 * Inter-pod: notify drained at 6141.76; chunk packets reach the receiver at
 * 13625.12 and 13960.96; the ACK arrives 19594.88.
 */
class RoceFabricTestCase : public TestCase
{
  public:
    /**
     * @param interPod topology
     * @param endNs expected job end (ns)
     * @param events expected event count
     */
    RoceFabricTestCase(bool interPod, int64_t endNs, uint64_t events)
        : TestCase(interPod ? "Two NICs across pods" : "Two NICs in one pod"),
          m_interPod(interPod),
          m_endNs(endNs),
          m_events(events)
    {
    }

  private:
    void DoRun() override
    {
        SetUpSimulator();
        const RoceConfig cfg = RoceConfig::Parse(TwoNicConfig(m_interPod));
        RoceFabric fabric(cfg);
        fabric.Run();
        NS_TEST_EXPECT_MSG_EQ(fabric.GetEndNs(), m_endNs, "job end");
        NS_TEST_EXPECT_MSG_EQ(fabric.GetJobs()[0]->GetStartNs(), 0, "job start");
        NS_TEST_EXPECT_MSG_EQ(fabric.GetBytesDelivered(), 2 * 8192 + 2 * 4, "bytes delivered");
        // Events left after the last completion (a late notify ACK, drains)
        Simulator::Run();
        NS_TEST_EXPECT_MSG_EQ(Simulator::GetEventCount(), m_events, "events");
        Simulator::Destroy();
    }

    bool m_interPod;   ///< Topology
    int64_t m_endNs;   ///< Expected end
    uint64_t m_events; ///< Expected events
};

/**
 * @ingroup roce-tests
 * Partition by pod: with as many processes as pods each pod (its NICs and
 * T0s) gets one; with more, pods split evenly by host and plane; T1s are
 * dealt round robin.
 */
class RocePartitionTestCase : public TestCase
{
  public:
    RocePartitionTestCase()
        : TestCase("Partition by pod")
    {
    }

  private:
    void DoRun() override
    {
        const RoceConfig cfg = RoceConfig::Parse(TwoNicConfig(true));
        auto owner = [&cfg](const std::vector<uint32_t>& part, const std::string& name) {
            return part[cfg.nodeByName.at(name)];
        };
        const auto two = RocePartition(cfg, 2);
        NS_TEST_EXPECT_MSG_EQ(owner(two, "accel0"), 0, "pod 1");
        NS_TEST_EXPECT_MSG_EQ(owner(two, "t0p0"), 0, "pod 1 T0");
        NS_TEST_EXPECT_MSG_EQ(owner(two, "accel1"), 1, "pod 2");
        NS_TEST_EXPECT_MSG_EQ(owner(two, "t0p1"), 1, "pod 2 T0");
        NS_TEST_EXPECT_MSG_EQ(owner(two, "t1"), 0, "first T1");
        const auto four = RocePartition(cfg, 4);
        NS_TEST_EXPECT_MSG_EQ(owner(four, "accel1"), 2, "pod 2 starts at process 2");
        NS_TEST_EXPECT_MSG_EQ(owner(four, "t0p1"), 2, "its single plane too");
        const auto one = RocePartition(cfg, 1);
        for (const uint32_t p : one)
        {
            NS_TEST_EXPECT_MSG_EQ(p, 0, "one process owns everything");
        }
    }
};

/**
 * @ingroup roce-tests
 * PackSim header fields after three switches: accel1 is left to another
 * process, so accel0's notify (4 B, one packet) is caught on its way from
 * t0p1. Expected as PackSim sets them: SEND_FIRST_AND_LAST, hop limit
 * 64 - 3, DSCP CS1 and PG 1 for dataCos 1, tag port 1 (t0p1's uplink),
 * UDP 4791 from an ephemeral port >= 1024, egress NIC port 0.
 */
class RoceHeaderFieldsTestCase : public TestCase
{
  public:
    RoceHeaderFieldsTestCase()
        : TestCase("PackSim header fields")
    {
    }

  private:
    /// Records frames for the other process
    class Recorder : public RoceRemote
    {
      public:
        void Post(uint32_t node,
                  uint32_t port,
                  uint64_t ts,
                  uint64_t sortId,
                  const RocePacket& pkt) override
        {
            frames.push_back(pkt);
        }

        std::vector<RocePacket> frames; ///< Frames posted
    };

    void DoRun() override
    {
        SetUpSimulator();
        const RoceConfig cfg = RoceConfig::Parse(TwoNicConfig(true));
        std::vector<uint32_t> owner(cfg.nodes.size(), 0);
        owner[cfg.nodeByName.at("accel1")] = 1;
        Recorder rec;
        RoceFabric fabric(cfg, owner, 0, &rec);
        fabric.Start();
        Simulator::Run();
        Simulator::Destroy();
        NS_TEST_ASSERT_MSG_EQ(rec.frames.size(), 1, "one notify reaches accel1");
        const RocePacket& p = rec.frames[0];
        NS_TEST_EXPECT_MSG_EQ(static_cast<int>(p.kind),
                              static_cast<int>(RocePacketKind::DATA),
                              "kind");
        NS_TEST_EXPECT_MSG_EQ(p.payload, ROCE_CONTROL_BYTES, "notify payload");
        NS_TEST_EXPECT_MSG_EQ(+p.opcode, +ROCE_OP_SEND_FIRST_AND_LAST, "opcode");
        NS_TEST_EXPECT_MSG_EQ(+p.hopLimit, ROCE_DEFAULT_HOP_LIMIT - 3, "hop limit");
        NS_TEST_EXPECT_MSG_EQ(+p.dscp, 8, "DSCP CS1");
        NS_TEST_EXPECT_MSG_EQ(+p.tagPg, 1, "priority group");
        NS_TEST_EXPECT_MSG_EQ(p.tagPort, 1, "ingress port of the last switch");
        NS_TEST_EXPECT_MSG_EQ(+p.tagColor, +ROCE_COLOR_GREEN, "colour");
        NS_TEST_EXPECT_MSG_EQ(p.headerSize, ROCE_HEADER_BYTES, "header size");
        NS_TEST_EXPECT_MSG_EQ(p.dstPort, ROCE_UDP_PORT, "UDP destination port");
        NS_TEST_EXPECT_MSG_GT_OR_EQ(p.srcPort, ROCE_FIRST_SRC_PORT, "UDP source port");
        NS_TEST_EXPECT_MSG_EQ(p.egressNicPort, 0, "egress NIC port");
        NS_TEST_EXPECT_MSG_EQ(p.dstNicPort, 0, "destination NIC port");
        NS_TEST_EXPECT_MSG_EQ(+p.nackTimer, 255, "NACK timer unset");
    }
};

/**
 * @ingroup roce-tests
 * RoCEv2 model test suite.
 */
class RoceModelTestSuite : public TestSuite
{
  public:
    RoceModelTestSuite();
};

RoceModelTestSuite::RoceModelTestSuite()
    : TestSuite("roce-model", Type::UNIT)
{
    AddTestCase(new RocePortTimingTestCase, Duration::QUICK);
    AddTestCase(new RocePfcTestCase, Duration::QUICK);
    AddTestCase(new RocePfcExpiryTestCase, Duration::QUICK);
    AddTestCase(new RoceBufferTestCase, Duration::QUICK);
    AddTestCase(new RoceMemoryTestCase, Duration::QUICK);
    AddTestCase(new RocePartitionTestCase, Duration::QUICK);
    AddTestCase(new RoceHeaderFieldsTestCase, Duration::QUICK);
    // 4 + 2 x 7 + 2 x 5 + 4 x 7 + 2 x 5
    AddTestCase(new RoceFabricTestCase(false, 8689, 66), Duration::QUICK);
    // 4 + 2 x 13 + 2 x 11 + 4 x 13 + 2 x 11
    AddTestCase(new RoceFabricTestCase(true, 19594, 126), Duration::QUICK);
}

/// Static instance
static RoceModelTestSuite g_roceModelTestSuite;
