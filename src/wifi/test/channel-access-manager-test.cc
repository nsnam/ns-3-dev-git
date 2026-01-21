/*
 * Copyright (c) 2005,2006 INRIA
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Mathieu Lacage <mathieu.lacage@sophia.inria.fr>
 */

#include "ns3/adhoc-wifi-mac.h"
#include "ns3/ap-wifi-mac.h"
#include "ns3/channel-access-manager.h"
#include "ns3/config.h"
#include "ns3/frame-exchange-manager.h"
#include "ns3/interference-helper.h"
#include "ns3/mgt-action-headers.h"
#include "ns3/mobility-helper.h"
#include "ns3/multi-model-spectrum-channel.h"
#include "ns3/packet-socket-client.h"
#include "ns3/packet-socket-helper.h"
#include "ns3/packet-socket-server.h"
#include "ns3/pointer.h"
#include "ns3/qos-txop.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/simulator.h"
#include "ns3/spectrum-wifi-helper.h"
#include "ns3/spectrum-wifi-phy.h"
#include "ns3/sta-wifi-mac.h"
#include "ns3/string.h"
#include "ns3/test.h"
#include "ns3/wifi-net-device.h"
#include "ns3/wifi-ns3-constants.h"
#include "ns3/wifi-phy-listener.h"
#include "ns3/wifi-spectrum-phy-interface.h"

#include <iomanip>
#include <list>
#include <numeric>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("WifiChannelAccessManagerTest");

template <typename TxopType>
class ChannelAccessManagerTest;

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief TxopTest Txop Test
 */
template <typename TxopType>
class TxopTest : public TxopType
{
  public:
    /**
     * Constructor
     *
     * @param test the test channel access manager
     * @param i the index of the Txop
     */
    TxopTest(ChannelAccessManagerTest<TxopType>* test, uint32_t i);

    /**
     * Queue transmit function
     * @param txTime the transmit time
     * @param expectedGrantTime the expected grant time
     */
    void QueueTx(const Time& txTime, const Time& expectedGrantTime);

  private:
    /// allow ChannelAccessManagerTest class access
    friend class ChannelAccessManagerTest<TxopType>;

    /// @copydoc ns3::Txop::DoDispose
    void DoDispose() override;
    /// @copydoc ns3::Txop::NotifyChannelAccessed
    void NotifyChannelAccessed(uint8_t linkId, Time txopDuration = Seconds(0)) override;
    /// @copydoc ns3::Txop::HasFramesToTransmit
    bool HasFramesToTransmit(uint8_t linkId) override;
    /// @copydoc ns3::Txop::GenerateBackoff
    void GenerateBackoff(uint8_t linkId) override;

    /**
     * Callback connected to the BackoffStatus trace.
     *
     * @param info the information provided by the trace source
     */
    void BackoffStatusChangeCallback(const BackoffMonitor::StatusTrace& info);

    typedef std::pair<Time, Time> ExpectedGrant;     //!< the expected grant typedef
    typedef std::list<ExpectedGrant> ExpectedGrants; //!< the collection of expected grants typedef

    /// ExpectedBackoff structure
    struct ExpectedBackoff
    {
        Time at;         //!< at
        uint32_t nSlots; //!< number of slots
    };

    typedef std::list<ExpectedBackoff> ExpectedBackoffs; //!< expected backoffs typedef

    /// expected backoff status structure
    struct ExpectedBackoffStatus
    {
        Time at;              //!< time
        BackoffStatus status; //!< new backoff status
    };

    /// expected backoff statuses typedef
    using ExpectedBackoffStatuses = std::list<ExpectedBackoffStatus>;

    ExpectedBackoffs m_expectedInternalCollision; //!< expected backoff due to an internal collision
    ExpectedBackoffs m_expectedBackoff; //!< expected backoff (not due to an internal collision)
    ExpectedGrants m_expectedGrants;    //!< expected grants
    ExpectedBackoffStatuses m_expectedBackoffStatuses; //!< expected backoff statuses

    /**
     * Check if the Txop has frames to transmit.
     * @return true if the Txop has frames to transmit.
     */

    ChannelAccessManagerTest<TxopType>* m_test; //!< the test DCF/EDCA manager
    uint32_t m_i;                               //!< the index of the Txop
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief ChannelAccessManager Stub
 */
class ChannelAccessManagerStub : public ChannelAccessManager
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId()
    {
        static TypeId tid = TypeId("ns3::ChannelAccessManagerStub")
                                .SetParent<ns3::ChannelAccessManager>()
                                .SetGroupName("Wifi")
                                .AddConstructor<ChannelAccessManagerStub>()
                                .HideFromDocumentation();
        return tid;
    }

    /**
     * Set the Short Interframe Space (SIFS).
     *
     * @param sifs the SIFS duration
     */
    void SetSifs(Time sifs)
    {
        m_sifs = sifs;
    }

    /**
     * Set the slot duration.
     *
     * @param slot the slot duration
     */
    void SetSlot(Time slot)
    {
        m_slot = slot;
    }

    /**
     * Set the duration of EIFS - DIFS
     *
     * @param eifsNoDifs the duration of EIFS - DIFS
     */
    void SetEifsNoDifs(Time eifsNoDifs)
    {
        m_eifsNoDifs = eifsNoDifs;
    }

  private:
    Time GetSifs() const override
    {
        return m_sifs;
    }

    Time GetSlot() const override
    {
        return m_slot;
    }

    Time GetEifsNoDifs() const override
    {
        return m_eifsNoDifs;
    }

    Time m_slot;       //!< slot duration
    Time m_sifs;       //!< SIFS duration
    Time m_eifsNoDifs; //!< EIFS duration minus a DIFS
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Frame Exchange Manager Stub
 */
template <typename TxopType>
class FrameExchangeManagerStub : public FrameExchangeManager
{
  public:
    /**
     * Constructor
     *
     * @param test the test channel access manager
     */
    FrameExchangeManagerStub(ChannelAccessManagerTest<TxopType>* test)
        : m_test(test)
    {
    }

    /**
     * Request the FrameExchangeManager to start a frame exchange sequence.
     *
     * @param dcf the channel access function that gained channel access. It is
     *            the DCF on non-QoS stations and an EDCA on QoS stations.
     * @param allowedWidth the maximum allowed TX width
     * @return true if a frame exchange sequence was started, false otherwise
     */
    bool StartTransmission(Ptr<Txop> dcf, MHz_u allowedWidth) override
    {
        dcf->NotifyChannelAccessed(0);
        return true;
    }

    /// @copydoc ns3::FrameExchangeManager::NotifyInternalCollision
    void NotifyInternalCollision(Ptr<Txop> txop) override
    {
        m_test->NotifyInternalCollision(DynamicCast<TxopTest<TxopType>>(txop));
    }

    /// @copydoc ns3::FrameExchangeManager::NotifySwitchingStartNow
    void NotifySwitchingStartNow(Time duration) override
    {
        m_test->NotifyChannelSwitching();
    }

  private:
    ChannelAccessManagerTest<TxopType>* m_test; //!< the test DCF/EDCA manager
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Channel Access Manager Test
 */
template <typename TxopType>
class ChannelAccessManagerTest : public TestCase
{
  public:
    /// Input parameters for the StartTest function
    struct Params
    {
        Time slotTime{MicroSeconds(4)};          ///< the slot time
        Time sifs{MicroSeconds(6)};              ///< the SIFS
        Time eifsNoDifsNoSifs{MicroSeconds(10)}; ///< the EIFS no DIFS no SIFS
        Time ackTimeoutValue{MicroSeconds(20)};  ///< the Ack timeout value
        MHz_u chWidth{20};                       ///< the channel width
        Time resetBackoffThr{};                  ///< reset backoff threshold
    };

    ChannelAccessManagerTest();
    void DoRun() override;

    /**
     * Notify access granted function
     * @param i the index of the Txop
     */
    void NotifyAccessGranted(uint32_t i);
    /**
     * Notify internal collision function
     * @param state the Txop
     */
    void NotifyInternalCollision(Ptr<TxopTest<TxopType>> state);
    /**
     * Generate backoff function
     * @param i the index of the Txop
     */
    void GenerateBackoff(uint32_t i);
    /**
     * Check that the notified backoff status change for the given Txop is expected.
     *
     * @param status the notified backoff status
     * @param i the index of the Txop
     */
    void NotifyBackoffStatusChange(BackoffStatus status, uint32_t i);
    /**
     * Notify channel switching function
     */
    void NotifyChannelSwitching();

  private:
    /**
     * Start test function
     * @param params the parameters for this function
     */
    void StartTest(const Params& params);
    /**
     * Add Txop function
     * @param aifsn the AIFSN
     * @param enableBackoffMon whether to enable the backoff monitor for this Txop
     */
    void AddTxop(uint32_t aifsn, bool enableBackoffMon = false);
    /// End test function
    void EndTest();
    /**
     * Expect internal collision function
     * @param time the expected time
     * @param nSlots the number of slots
     * @param from the expected from
     */
    void ExpectInternalCollision(const Time& time, uint32_t nSlots, uint32_t from);
    /**
     * Expect generate backoff function
     * @param time the expected time
     * @param nSlots the number of slots
     * @param from the expected from
     */
    void ExpectBackoff(const Time& time, uint32_t nSlots, uint32_t from);
    /**
     * Schedule a check that the channel access manager is busy or idle
     * @param time the expected time
     * @param busy whether the manager is expected to be busy
     */
    void ExpectBusy(const Time& time, bool busy);
    /**
     * Expect a change in the backoff status of the given Txop.
     *
     * @param at the event time
     * @param status the new backoff status
     * @param from the index of the Txop for which the backoff status change is expected
     */
    void ExpectBackoffStatus(const Time& at, BackoffStatus status, uint32_t from);
    /**
     * Perform check that channel access manager is busy or idle
     * @param busy whether expected state is busy
     */
    void DoCheckBusy(bool busy);
    /**
     * Add receive OK event function
     * @param at the event time
     * @param duration the duration
     */
    void AddRxOkEvt(const Time& at, const Time& duration);
    /**
     * Add receive error event function for error at end of frame
     * @param at the event time
     * @param duration the duration
     */
    void AddRxErrorEvt(const Time& at, const Time& duration);
    /**
     * Add receive error event function for error during frame
     * @param at the event time
     * @param duration the duration
     * @param timeUntilError the time after event time to force the error
     */
    void AddRxErrorEvt(const Time& at, const Time& duration, const Time& timeUntilError);
    /**
     * Add receive inside SIFS event function
     * @param at the event time
     * @param duration the duration
     */
    void AddRxInsideSifsEvt(const Time& at, const Time& duration);
    /**
     * Add transmit event function
     * @param at the event time
     * @param duration the duration
     */
    void AddTxEvt(const Time& at, const Time& duration);
    /**
     * Add NAV reset function
     * @param at the event time
     * @param duration the duration
     */
    void AddNavReset(const Time& at, const Time& duration);
    /**
     * Add NAV start function
     * @param at the event time
     * @param duration the duration
     */
    void AddNavStart(const Time& at, const Time& duration);
    /**
     * Add Ack timeout reset function
     * @param at the event time
     */
    void AddAckTimeoutReset(const Time& at);
    /**
     * Add access function
     * @param at the event time
     * @param txTime the transmit time
     * @param expectedGrantTime the expected grant time
     * @param from the index of the requesting Txop
     */
    void AddAccessRequest(const Time& at,
                          const Time& txTime,
                          const Time& expectedGrantTime,
                          uint32_t from);
    /**
     * Add access request with Ack timeout
     * @param at time to schedule DoAccessRequest event
     * @param txTime the transmit time
     * @param expectedGrantTime the expected grant time
     * @param from the index of the requesting Txop
     */
    void AddAccessRequestWithAckTimeout(const Time& at,
                                        const Time& txTime,
                                        const Time& expectedGrantTime,
                                        uint32_t from);
    /**
     * Add access request with successful ack
     * @param at time to schedule DoAccessRequest event
     * @param txTime the transmit time
     * @param expectedGrantTime the expected grant time
     * @param ackDelay the delay of the Ack after txEnd
     * @param from the index of the requesting Txop
     */
    void AddAccessRequestWithSuccessfulAck(const Time& at,
                                           const Time& txTime,
                                           const Time& expectedGrantTime,
                                           const Time& ackDelay,
                                           uint32_t from);
    /**
     * Add access request with successful Ack
     * @param txTime the transmit time
     * @param expectedGrantTime the expected grant time
     * @param state TxopTest
     */
    void DoAccessRequest(const Time& txTime,
                         const Time& expectedGrantTime,
                         Ptr<TxopTest<TxopType>> state);
    /**
     * Add CCA busy event function
     * @param at the event time
     * @param duration the duration
     * @param channelType the channel type
     */
    void AddCcaBusyEvt(const Time& at,
                       const Time& duration,
                       WifiChannelListType channelType = WIFI_CHANLIST_PRIMARY);
    /**
     * Add switching event function
     * @param at the event time
     * @param duration the duration
     */
    void AddSwitchingEvt(const Time& at, const Time& duration);
    /**
     * Add receive start event function
     * @param at the event time
     * @param duration the duration
     */
    void AddRxStartEvt(const Time& at, const Time& duration);

    /**
     * Add a PHY disconnect event consisting in the PHY leaving the link and returning after a
     * given time.
     *
     * @param at the event time
     * @param duration the duration of the interval during which no PHY is connected
     * @param from the index of the Txop that has to request channel access when PHY is reconnected
     */
    void AddPhyDisconnectEvt(const Time& at, const Time& duration, uint32_t from);

    /**
     * Add a PHY reconnect event consisting in another PHY operating on the link for the given time.
     *
     * @param at the event time
     * @param duration the duration of the interval during which another PHY is connected
     */
    void AddPhyReconnectEvt(const Time& at, const Time& duration);

    /**
     * Add PHY sleep/resume events.
     *
     * @param at the event time
     * @param duration the duration of the interval during which the PHY is in sleep state
     */
    void AddPhySleepEvt(const Time& at, const Time& duration);

    /**
     * Add PHY off/on events.
     *
     * @param at the event time
     * @param duration the duration of the interval during which the PHY is in off state
     */
    void AddPhyOffEvt(const Time& at, const Time& duration);

    typedef std::vector<Ptr<TxopTest<TxopType>>> TxopTests; //!< the TXOP tests typedef

    Ptr<FrameExchangeManagerStub<TxopType>> m_feManager;  //!< the Frame Exchange Manager stubbed
    Ptr<ChannelAccessManagerStub> m_ChannelAccessManager; //!< the channel access manager
    Ptr<SpectrumWifiPhy> m_phy;                           //!< the PHY object
    TxopTests m_txop;                                     //!< the vector of Txop test instances
    Time m_ackTimeoutValue;                               //!< the Ack timeout value
};

template <typename TxopType>
void
TxopTest<TxopType>::QueueTx(const Time& txTime, const Time& expectedGrantTime)
{
    m_expectedGrants.emplace_back(txTime, expectedGrantTime);
}

template <typename TxopType>
TxopTest<TxopType>::TxopTest(ChannelAccessManagerTest<TxopType>* test, uint32_t i)
    : m_test(test),
      m_i(i)
{
}

template <typename TxopType>
void
TxopTest<TxopType>::DoDispose()
{
    m_test = nullptr;
    TxopType::DoDispose();
}

template <typename TxopType>
void
TxopTest<TxopType>::NotifyChannelAccessed(uint8_t linkId, Time txopDuration)
{
    Txop::GetLink(0).access = WifiChannelAccessStatus::GRANTED;
    Simulator::Schedule(txopDuration, [this] {
        Txop::GetLink(0).access = WifiChannelAccessStatus::NOT_REQUESTED_NO_BACKOFF;
    });
    m_test->NotifyAccessGranted(m_i);
}

template <typename TxopType>
void
TxopTest<TxopType>::GenerateBackoff(uint8_t linkId)
{
    m_test->GenerateBackoff(m_i);
}

template <typename TxopType>
bool
TxopTest<TxopType>::HasFramesToTransmit(uint8_t linkId)
{
    return !m_expectedGrants.empty();
}

template <typename TxopType>
void
TxopTest<TxopType>::BackoffStatusChangeCallback(const BackoffMonitor::StatusTrace& info)
{
    m_test->NotifyBackoffStatusChange(info.currStatus, m_i);
}

template <typename TxopType>
ChannelAccessManagerTest<TxopType>::ChannelAccessManagerTest()
    : TestCase("ChannelAccessManager")
{
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::NotifyAccessGranted(uint32_t i)
{
    Ptr<TxopTest<TxopType>> state = m_txop[i];
    NS_TEST_EXPECT_MSG_EQ(state->m_expectedGrants.empty(), false, "Have expected grants");
    if (!state->m_expectedGrants.empty())
    {
        std::pair<Time, Time> expected = state->m_expectedGrants.front();
        state->m_expectedGrants.pop_front();
        NS_TEST_EXPECT_MSG_EQ(Simulator::Now(), expected.second, "Expected access grant is now");
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyTxStart,
                                           expected.first,
                                           dBm_u{});
        m_ChannelAccessManager->NotifyAckTimeoutStartNow(m_ackTimeoutValue + expected.first);
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddTxEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyTxStart, duration, dBm_u{});
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::NotifyInternalCollision(Ptr<TxopTest<TxopType>> state)
{
    NS_TEST_EXPECT_MSG_EQ(state->m_expectedInternalCollision.empty(),
                          false,
                          "Have expected internal collisions");
    if (!state->m_expectedInternalCollision.empty())
    {
        state->GetLink(0).access = WifiChannelAccessStatus::NOT_REQUESTED_NO_BACKOFF;
        struct TxopTest<TxopType>::ExpectedBackoff expected =
            state->m_expectedInternalCollision.front();
        state->m_expectedInternalCollision.pop_front();
        NS_TEST_EXPECT_MSG_EQ(Simulator::Now(),
                              expected.at,
                              "Expected internal collision time is now");
        state->StartBackoffNow(expected.nSlots, 0);
        state->GetLink(0).access = WifiChannelAccessStatus::NOT_REQUESTED_WITH_BACKOFF;
        m_ChannelAccessManager->RequestAccess(state);
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::GenerateBackoff(uint32_t i)
{
    Ptr<TxopTest<TxopType>> state = m_txop[i];
    NS_TEST_EXPECT_MSG_EQ(state->m_expectedBackoff.empty(), false, "Have expected backoffs");
    if (!state->m_expectedBackoff.empty())
    {
        struct TxopTest<TxopType>::ExpectedBackoff expected = state->m_expectedBackoff.front();
        state->m_expectedBackoff.pop_front();
        NS_TEST_EXPECT_MSG_EQ(Simulator::Now(), expected.at, "Expected backoff is now");
        state->StartBackoffNow(expected.nSlots, 0);
        state->GetLink(0).access = WifiChannelAccessStatus::NOT_REQUESTED_WITH_BACKOFF;
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::NotifyBackoffStatusChange(BackoffStatus status, uint32_t i)
{
    const auto now = Simulator::Now();
    auto state = m_txop.at(i);
    NS_TEST_EXPECT_MSG_EQ(state->m_expectedBackoffStatuses.empty(),
                          false,
                          "Notified an unexpected backoff status ("
                              << status << ") for Txop " << i << " at time " << now.As(Time::US));
    if (!state->m_expectedBackoffStatuses.empty())
    {
        const auto expected = state->m_expectedBackoffStatuses.front();
        state->m_expectedBackoffStatuses.pop_front();
        NS_TEST_EXPECT_MSG_EQ(status,
                              expected.status,
                              "Unexpected backoff status for Txop " << i << " at time "
                                                                    << now.As(Time::US));
        NS_TEST_EXPECT_MSG_EQ(now,
                              expected.at,
                              "Unexpected time for backoff status change for Txop " << i);
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::NotifyChannelSwitching()
{
    for (auto& state : m_txop)
    {
        if (!state->m_expectedGrants.empty())
        {
            std::pair<Time, Time> expected = state->m_expectedGrants.front();
            state->m_expectedGrants.pop_front();
            NS_TEST_EXPECT_MSG_EQ(Simulator::Now(), expected.second, "Expected grant is now");
        }
        state->Txop::GetLink(0).access = WifiChannelAccessStatus::NOT_REQUESTED_NO_BACKOFF;
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::ExpectInternalCollision(const Time& time,
                                                            uint32_t nSlots,
                                                            uint32_t from)
{
    Ptr<TxopTest<TxopType>> state = m_txop[from];
    struct TxopTest<TxopType>::ExpectedBackoff col;
    col.at = time;
    col.nSlots = nSlots;
    state->m_expectedInternalCollision.push_back(col);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::ExpectBackoff(const Time& time, uint32_t nSlots, uint32_t from)
{
    Ptr<TxopTest<TxopType>> state = m_txop[from];
    struct TxopTest<TxopType>::ExpectedBackoff backoff;
    backoff.at = time;
    backoff.nSlots = nSlots;
    state->m_expectedBackoff.push_back(backoff);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::ExpectBusy(const Time& time, bool busy)
{
    Simulator::Schedule(time - Now(), &ChannelAccessManagerTest::DoCheckBusy, this, busy);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::ExpectBackoffStatus(const Time& at,
                                                        BackoffStatus status,
                                                        uint32_t from)
{
    auto state = m_txop.at(from);
    state->m_expectedBackoffStatuses.emplace_back(
        typename TxopTest<TxopType>::ExpectedBackoffStatus{.at = at, .status = status});
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::DoCheckBusy(bool busy)
{
    NS_TEST_EXPECT_MSG_EQ(m_ChannelAccessManager->IsBusy(), busy, "Incorrect busy/idle state");
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::StartTest(const Params& params)
{
    m_ChannelAccessManager =
        CreateObjectWithAttributes<ChannelAccessManagerStub>("ResetBackoffThreshold",
                                                             TimeValue(params.resetBackoffThr));
    m_feManager = CreateObject<FrameExchangeManagerStub<TxopType>>(this);
    m_ChannelAccessManager->SetupFrameExchangeManager(m_feManager);
    m_ChannelAccessManager->SetSlot(params.slotTime);
    m_ChannelAccessManager->SetSifs(params.sifs);
    m_ChannelAccessManager->SetEifsNoDifs(params.eifsNoDifsNoSifs + params.sifs);
    m_ackTimeoutValue = params.ackTimeoutValue;
    // the purpose of the following operations is to initialize the last busy struct
    // of the ChannelAccessManager. Indeed, InitLastBusyStructs(), which is called by
    // SetupPhyListener(), requires an attached PHY to determine the channel types
    // to initialize
    m_phy = CreateObject<SpectrumWifiPhy>();
    m_phy->SetInterferenceHelper(CreateObject<InterferenceHelper>());
    m_phy->AddChannel(CreateObject<MultiModelSpectrumChannel>());
    m_phy->SetOperatingChannel(WifiPhy::ChannelTuple{0, params.chWidth, WIFI_PHY_BAND_6GHZ, 0});
    m_phy->ConfigureStandard(WIFI_STANDARD_80211be); // required to use 320 MHz channels
    m_phy->SetSlot(params.slotTime);
    m_phy->SetSifs(params.sifs);
    m_ChannelAccessManager->SetupPhyListener(m_phy);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddTxop(uint32_t aifsn, bool enableBackoffMon)
{
    Ptr<TxopTest<TxopType>> txop = CreateObject<TxopTest<TxopType>>(this, m_txop.size());
    m_txop.push_back(txop);
    m_ChannelAccessManager->Add(txop);
    // the following causes the creation of a link for the txop object
    auto mac = CreateObjectWithAttributes<AdhocWifiMac>(
        "Txop",
        PointerValue(CreateObjectWithAttributes<Txop>("AcIndex", StringValue("AC_BE_NQOS"))));
    mac->SetWifiPhys({m_phy});
    mac->SetChannelAccessManagers({m_ChannelAccessManager});
    txop->SetWifiMac(mac);
    txop->SetAifsn(aifsn);
    if (enableBackoffMon)
    {
        auto dev = CreateObject<WifiNetDevice>();
        mac->SetDevice(dev);
        dev->SetPhy(m_phy);
        txop->EnableBackoffMon(true);
        txop->TraceConnectWithoutContext(
            "BackoffStatus",
            MakeCallback(&TxopTest<TxopType>::BackoffStatusChangeCallback, txop));
    }
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::EndTest()
{
    Simulator::Run();

    m_ChannelAccessManager->RemovePhyListener(m_phy);
    m_phy->Dispose();
    m_ChannelAccessManager->Dispose();
    m_ChannelAccessManager = nullptr;
    m_feManager = nullptr;

    for (auto i = m_txop.begin(); i != m_txop.end(); i++)
    {
        Ptr<TxopTest<TxopType>> state = *i;
        NS_TEST_EXPECT_MSG_EQ(state->m_expectedGrants.empty(), true, "Have no expected grants");
        NS_TEST_EXPECT_MSG_EQ(state->m_expectedInternalCollision.empty(),
                              true,
                              "Have no internal collisions");
        NS_TEST_EXPECT_MSG_EQ(state->m_expectedBackoff.empty(), true, "Have no expected backoffs");
        NS_TEST_EXPECT_MSG_EQ(state->m_expectedBackoffStatuses.empty(),
                              true,
                              "Some expected backoff status changes did not occur");

        state->TraceDisconnectWithoutContext(
            "BackoffStatus",
            MakeCallback(&TxopTest<TxopType>::BackoffStatusChangeCallback, state));
        state->Dispose();
        state = nullptr;
    }
    m_txop.clear();

    Simulator::Destroy();
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddRxOkEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxStart, duration);
    });
    Simulator::Schedule(at + duration - Now(), [this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxEndOk);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddRxInsideSifsEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxStart, duration);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddRxErrorEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxStart, duration);
    });
    Simulator::Schedule(at + duration - Now(), [this] {
        WifiTxVector txVector(OfdmPhy::GetOfdmRate6Mbps(),
                              1,
                              WIFI_PREAMBLE_LONG,
                              NanoSeconds(800),
                              1,
                              1,
                              0,
                              MHz_u{20},
                              false,
                              false,
                              false,
                              0,
                              0,
                              false);
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxEndError, txVector);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddRxErrorEvt(const Time& at,
                                                  const Time& duration,
                                                  const Time& timeUntilError)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxStart, duration);
    });
    Simulator::Schedule(at + timeUntilError - Now(), [this] {
        WifiTxVector txVector(OfdmPhy::GetOfdmRate6Mbps(),
                              1,
                              WIFI_PREAMBLE_LONG,
                              NanoSeconds(800),
                              1,
                              1,
                              0,
                              MHz_u{20},
                              false,
                              false,
                              false,
                              0,
                              0,
                              false);
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxEndError, txVector);
    });
    Simulator::Schedule(at + timeUntilError - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyCcaBusyStart,
                                           duration - timeUntilError,
                                           WIFI_CHANLIST_PRIMARY,
                                           std::vector<Time>{});
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddNavReset(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(),
                        &ChannelAccessManager::NotifyNavResetNow,
                        m_ChannelAccessManager,
                        duration);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddNavStart(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(),
                        &ChannelAccessManager::NotifyNavStartNow,
                        m_ChannelAccessManager,
                        duration);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddAckTimeoutReset(const Time& at)
{
    Simulator::Schedule(at - Now(),
                        &ChannelAccessManager::NotifyAckTimeoutResetNow,
                        m_ChannelAccessManager);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddAccessRequest(const Time& at,
                                                     const Time& txTime,
                                                     const Time& expectedGrantTime,
                                                     uint32_t from)
{
    AddAccessRequestWithSuccessfulAck(at, txTime, expectedGrantTime, Time{0}, from);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddAccessRequestWithAckTimeout(const Time& at,
                                                                   const Time& txTime,
                                                                   const Time& expectedGrantTime,
                                                                   uint32_t from)
{
    Simulator::Schedule(at - Now(),
                        &ChannelAccessManagerTest::DoAccessRequest,
                        this,
                        txTime,
                        expectedGrantTime,
                        m_txop[from]);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddAccessRequestWithSuccessfulAck(const Time& at,
                                                                      const Time& txTime,
                                                                      const Time& expectedGrantTime,
                                                                      const Time& ackDelay,
                                                                      uint32_t from)
{
    NS_ASSERT(ackDelay < m_ackTimeoutValue);
    Simulator::Schedule(at - Now(),
                        &ChannelAccessManagerTest::DoAccessRequest,
                        this,
                        txTime,
                        expectedGrantTime,
                        m_txop[from]);
    AddAckTimeoutReset(expectedGrantTime + txTime + ackDelay);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::DoAccessRequest(const Time& txTime,
                                                    const Time& expectedGrantTime,
                                                    Ptr<TxopTest<TxopType>> state)
{
    auto hadFramesToTransmit = state->HasFramesToTransmit(SINGLE_LINK_OP_ID);
    state->QueueTx(txTime, expectedGrantTime);
    if (m_ChannelAccessManager->NeedBackoffUponAccess(state, hadFramesToTransmit, true))
    {
        state->GenerateBackoff(0);
    }
    m_ChannelAccessManager->RequestAccess(state);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddCcaBusyEvt(const Time& at,
                                                  const Time& duration,
                                                  WifiChannelListType channelType)
{
    const auto chWidth = m_phy->GetChannelWidth();
    std::vector<Time> per20MhzDurations(chWidth == MHz_u{20} ? 0 : chWidth / MHz_u{20}, Seconds(0));
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyCcaBusyStart,
                                           duration,
                                           channelType,
                                           per20MhzDurations);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddSwitchingEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifySwitchingStart, duration);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddRxStartEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this] {
        m_phy->GetState()->NotifyListeners(&WifiPhyListener::NotifyRxStart, duration);
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddPhyDisconnectEvt(const Time& at,
                                                        const Time& duration,
                                                        uint32_t from)
{
    TimeValue threshold;
    m_ChannelAccessManager->GetAttribute("ResetBackoffThreshold", threshold);

    Simulator::Schedule(at - Now(),
                        &ChannelAccessManager::RemovePhyListener,
                        m_ChannelAccessManager,
                        m_phy);

    Simulator::Schedule(at + duration - Now(), [=, this]() {
        auto txop = m_txop[from];
        auto hadFramesToTransmit = txop->HasFramesToTransmit(SINGLE_LINK_OP_ID);
        m_ChannelAccessManager->SetupPhyListener(m_phy);
        if (duration > threshold.Get())
        {
            // request channel access again because all backoffs have been reset
            if (m_ChannelAccessManager->NeedBackoffUponAccess(txop, hadFramesToTransmit, true))
            {
                txop->GenerateBackoff(0);
            }
            m_ChannelAccessManager->RequestAccess(txop);
        }
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddPhyReconnectEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), [=, this]() {
        auto newPhy = CreateObject<SpectrumWifiPhy>();
        newPhy->SetInterferenceHelper(CreateObject<InterferenceHelper>());
        newPhy->AddChannel(DynamicCast<SpectrumChannel>(m_phy->GetChannel()));
        newPhy->SetOperatingChannel(m_phy->GetOperatingChannel());
        newPhy->ConfigureStandard(WIFI_STANDARD_80211be);
        // connect new PHY
        m_ChannelAccessManager->SetupPhyListener(newPhy);

        Simulator::Schedule(duration, [=, this]() {
            // disconnect new PHY
            m_ChannelAccessManager->RemovePhyListener(newPhy);
            // reconnect previous PHY
            m_ChannelAccessManager->SetupPhyListener(m_phy);
            newPhy->Dispose();
        });
    });
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddPhySleepEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), &WifiPhy::SetSleepMode, m_phy, false);
    Simulator::Schedule(at + duration - Now(), &WifiPhy::ResumeFromSleep, m_phy);
}

template <typename TxopType>
void
ChannelAccessManagerTest<TxopType>::AddPhyOffEvt(const Time& at, const Time& duration)
{
    Simulator::Schedule(at - Now(), &WifiPhy::SetOffMode, m_phy);
    Simulator::Schedule(at + duration - Now(), &WifiPhy::ResumeFromOff, m_phy);
}

/*
 * Specialization of DoRun () method for DCF
 */
template <>
void
ChannelAccessManagerTest<Txop>::DoRun()
{
    // DCF immediate access (no backoff)
    //  1      4       5    6      8     11      12
    //  | sifs | aifsn | tx | idle | sifs | aifsn | tx |
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddAccessRequest(MicroSeconds(1), MicroSeconds(1), MicroSeconds(5), 0);
    AddAccessRequest(MicroSeconds(8), MicroSeconds(2), MicroSeconds(12), 0);
    EndTest();
    // Check that receiving inside SIFS shall be cancelled properly:
    //  1      4       5    6      9    10     14     17      18
    //  | sifs | aifsn | tx | sifs | ack | idle | sifs | aifsn | tx |
    //                        |
    //                        7 start rx
    //

    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddAccessRequest(MicroSeconds(1), MicroSeconds(1), MicroSeconds(5), 0);
    AddRxInsideSifsEvt(MicroSeconds(7), MicroSeconds(10));
    AddTxEvt(MicroSeconds(9), MicroSeconds(1));
    AddAccessRequest(MicroSeconds(14), MicroSeconds(2), MicroSeconds(18), 0);
    EndTest();
    // The test below mainly intends to test the case where the medium
    // becomes busy in the middle of a backoff slot: the backoff counter
    // must not be decremented for this backoff slot. This is the case
    // below for the backoff slot starting at time 78us.
    //
    //  20          60     66      70        74        78  80    100     106      110      114 118
    //  120
    //   |    rx     | sifs | aifsn | bslot0  | bslot1  |   | rx   | sifs  |  aifsn | bslot2 |
    //   bslot3 | tx  |
    //        |
    //       30 request access. backoff slots: 4

    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddRxOkEvt(MicroSeconds(80), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(118), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0); // backoff: 4 slots
    EndTest();
    // Test the case where the backoff slots is zero.
    //
    //  20          60     66      70   72
    //   |    rx     | sifs | aifsn | tx |
    //        |
    //       30 request access. backoff slots: 0

    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(70), 0);
    ExpectBackoff(MicroSeconds(30), 0, 0); // backoff: 0 slots
    EndTest();
    // Test shows when two frames are received without interval between
    // them:
    //  20          60         100   106     110  112
    //   |    rx     |    rx     |sifs | aifsn | tx |
    //        |
    //       30 request access. backoff slots: 0

    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddRxOkEvt(MicroSeconds(60), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(110), 0);
    ExpectBackoff(MicroSeconds(30), 0, 0); // backoff: 0 slots
    EndTest();

    // Requesting access within SIFS interval (DCF immediate access)
    //
    //  20    60     62     68      72
    //   | rx  | idle | sifs | aifsn | tx |
    //
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(62), MicroSeconds(2), MicroSeconds(72), 0);
    EndTest();

    // Requesting access after DIFS (DCF immediate access)
    //
    //   20   60     70     76      80
    //   | rx  | idle | sifs | aifsn | tx |
    //
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(70), MicroSeconds(2), MicroSeconds(80), 0);
    EndTest();

    // Test an EIFS
    //
    //  20          60     66           76             86       90       94       98       102   106
    //   |    rx     | sifs | acktxttime | sifs + aifsn | bslot0 | bslot1 | bslot2 | bslot3 | tx |
    //        |      | <------eifs------>|
    //       30 request access. backoff slots: 4
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10)});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(102), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0); // backoff: 4 slots
    EndTest();

    // Test DCF immediate access after an EIFS (EIFS is greater)
    //
    //  20          60     66           76             86
    //               | <----+-eifs------>|
    //   |    rx     | sifs | acktxttime | sifs + aifsn | tx |
    //                             | sifs + aifsn |
    //             request access 70             80
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10)});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(70), MicroSeconds(2), MicroSeconds(86), 0);
    EndTest();

    // Test that channel stays busy for first frame's duration after Rx error
    //
    //  20          60
    //   |    rx     |
    //        |
    //       40 force Rx error
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10)});
    AddTxop(1);
    AddRxErrorEvt(
        MicroSeconds(20),
        MicroSeconds(40),
        MicroSeconds(20)); // At time 20, start reception for 40, but force error 20 into frame
    ExpectBusy(MicroSeconds(41), true); // channel should remain busy for remaining duration
    ExpectBusy(MicroSeconds(59), true);
    ExpectBusy(MicroSeconds(61), false);
    EndTest();

    // Test an EIFS which is interrupted by a successful transmission.
    //
    //  20          60      66  69     75     81      85       89       93       97      101  103
    //   |    rx     | sifs  |   |  rx  | sifs | aifsn | bslot0 | bslot1 | bslot2 | bslot3 | tx |
    //        |      | <--eifs-->|
    //       30 request access. backoff slots: 4
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10)});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(101), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0); // backoff: 4 slots
    AddRxOkEvt(MicroSeconds(69), MicroSeconds(6));
    EndTest();

    // Test two DCFs which suffer an internal collision. the first DCF has a higher
    // priority than the second DCF.
    //
    //      20          60      66      70       74       78    88
    // DCF0  |    rx     | sifs  | aifsn | bslot0 | bslot1 | tx  |
    // DCF1  |    rx     | sifs  | aifsn | aifsn  | aifsn  |     | sifs | aifsn | aifsn | aifsn |
    // bslot |  tx  |
    //                                                                 94      98     102     106
    //                                                                 110    112
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1); // high priority DCF
    AddTxop(3); // low priority DCF
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(10), MicroSeconds(78), 0);
    ExpectBackoff(MicroSeconds(30), 2, 0); // backoff: 2 slot
    AddAccessRequest(MicroSeconds(40), MicroSeconds(2), MicroSeconds(110), 1);
    ExpectBackoff(MicroSeconds(40), 0, 1);           // backoff: 0 slot
    ExpectInternalCollision(MicroSeconds(78), 1, 1); // backoff: 1 slot
    EndTest();

    // Test of AckTimeout handling: First queue requests access and ack procedure fails,
    // inside the Ack timeout second queue with higher priority requests access.
    //
    //            20     26      34       54            74     80
    // DCF1 - low  | sifs | aifsn |   tx   | Ack timeout | sifs |       |
    // DCF0 - high |                              |      | sifs |  tx   |
    //                                            ^ request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(0); // high priority DCF
    AddTxop(2); // low priority DCF
    AddAccessRequestWithAckTimeout(MicroSeconds(20), MicroSeconds(20), MicroSeconds(34), 1);
    AddAccessRequest(MicroSeconds(64), MicroSeconds(10), MicroSeconds(80), 0);
    EndTest();

    // Test of AckTimeout handling:
    //
    // First queue requests access and Ack is 2 us delayed (got Ack interval at the picture),
    // inside this interval second queue with higher priority requests access.
    //
    //            20     26      34           54        56     62
    // DCF1 - low  | sifs | aifsn |     tx     | got Ack | sifs |       |
    // DCF0 - high |                                |    | sifs |  tx   |
    //                                              ^ request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(0); // high priority DCF
    AddTxop(2); // low priority DCF
    AddAccessRequestWithSuccessfulAck(MicroSeconds(20),
                                      MicroSeconds(20),
                                      MicroSeconds(34),
                                      MicroSeconds(2),
                                      1);
    AddAccessRequest(MicroSeconds(55), MicroSeconds(10), MicroSeconds(62), 0);
    EndTest();

    // Repeat the same but with one queue:
    //       20     26      34         54     60    62     68      76       80
    //  DCF0  | sifs | aifsn |    tx    | sifs | Ack | sifs | aifsn | bslot0 | tx |
    //                                            ^ request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(2);
    AddAccessRequest(MicroSeconds(20), MicroSeconds(20), MicroSeconds(34), 0);
    AddRxOkEvt(MicroSeconds(60), MicroSeconds(2)); // Ack
    AddAccessRequest(MicroSeconds(61), MicroSeconds(10), MicroSeconds(80), 0);
    ExpectBackoff(MicroSeconds(61), 1, 0); // 1 slot
    EndTest();

    // test simple NAV count. This scenario models a simple Data+Ack handshake
    // where the data rate used for the Ack is higher than expected by the Data source
    // so, the data exchange completes before the end of NAV.
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddNavStart(MicroSeconds(60), MicroSeconds(15));
    AddRxOkEvt(MicroSeconds(66), MicroSeconds(5));
    AddNavStart(MicroSeconds(71), MicroSeconds(0));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(10), MicroSeconds(93), 0);
    ExpectBackoff(MicroSeconds(30), 2, 0); // backoff: 2 slots
    EndTest();

    // test more complex NAV handling by a CF-poll. This scenario models a
    // simple Data+Ack handshake interrupted by a CF-poll which resets the
    // NAV counter.
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddNavStart(MicroSeconds(60), MicroSeconds(15));
    AddRxOkEvt(MicroSeconds(66), MicroSeconds(5));
    AddNavReset(MicroSeconds(71), MicroSeconds(2));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(10), MicroSeconds(91), 0);
    ExpectBackoff(MicroSeconds(30), 2, 0); // backoff: 2 slots
    EndTest();

    //  20         60         80     86      94
    //   |    rx    |   idle   | sifs | aifsn |    tx    |
    //                         ^ request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(2);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(80), MicroSeconds(10), MicroSeconds(94), 0);
    EndTest();

    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(2);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddRxOkEvt(MicroSeconds(78), MicroSeconds(8));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(50), MicroSeconds(108), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0); // backoff: 3 slots
    EndTest();

    // Channel switching tests

    //  0          20     21     24      25   26
    //  | switching | idle | sifs | aifsn | tx |
    //                     ^ access request.
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddSwitchingEvt(MicroSeconds(0), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(21), MicroSeconds(1), MicroSeconds(25), 0);
    EndTest();

    //  20          40       50     53      54       55        56   57
    //   | switching |  busy  | sifs | aifsn | bslot0 | bslot 1 | tx |
    //         |          |
    //        30 busy.   45 access request.
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddSwitchingEvt(MicroSeconds(20), MicroSeconds(20));
    AddCcaBusyEvt(MicroSeconds(30), MicroSeconds(20));
    ExpectBackoff(MicroSeconds(45), 2, 0); // backoff: 2 slots
    AddAccessRequest(MicroSeconds(45), MicroSeconds(1), MicroSeconds(56), 0);
    EndTest();

    //  20     30          50     51     54      55   56
    //   |  rx  | switching | idle | sifs | aifsn | tx |
    //                             ^ access request.
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddRxStartEvt(MicroSeconds(20), MicroSeconds(40));
    AddSwitchingEvt(MicroSeconds(30), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(51), MicroSeconds(1), MicroSeconds(55), 0);
    EndTest();

    //  20     30          50     51     54      55   56
    //   | busy | switching | idle | sifs | aifsn | tx |
    //                             ^ access request.
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddCcaBusyEvt(MicroSeconds(20), MicroSeconds(40));
    AddSwitchingEvt(MicroSeconds(30), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(51), MicroSeconds(1), MicroSeconds(55), 0);
    EndTest();

    //  20      30          50     51     54      55   56
    //   |  nav  | switching | idle | sifs | aifsn | tx |
    //                              ^ access request.
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddNavStart(MicroSeconds(20), MicroSeconds(40));
    AddSwitchingEvt(MicroSeconds(30), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(51), MicroSeconds(1), MicroSeconds(55), 0);
    EndTest();

    //  20     23      24      44             54          59     60     63      64   65
    //   | sifs | aifsn |  tx   | Ack timeout  | switching | idle | sifs | aifsn | tx |
    //                                 |                          |
    //                                49 access request.          ^ access request.
    //
    StartTest({.slotTime = MicroSeconds(1), .sifs = MicroSeconds(3)});
    AddTxop(1);
    AddAccessRequestWithAckTimeout(MicroSeconds(20), MicroSeconds(20), MicroSeconds(24), 0);
    AddAccessRequest(MicroSeconds(49), MicroSeconds(1), MicroSeconds(54), 0);
    AddSwitchingEvt(MicroSeconds(54), MicroSeconds(5));
    AddAccessRequest(MicroSeconds(60), MicroSeconds(1), MicroSeconds(64), 0);
    EndTest();

    //  20         60     66      70       74       78  80         100    101    107     111  113
    //   |    rx    | sifs | aifsn | bslot0 | bslot1 |   | switching | idle | sifs | aifsn | tx |
    //        |                                                             |
    //       30 access request.                                             ^ access request.
    //
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(40));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(2), MicroSeconds(80), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0); // backoff: 4 slots
    AddSwitchingEvt(MicroSeconds(80), MicroSeconds(20));
    AddAccessRequest(MicroSeconds(101), MicroSeconds(2), MicroSeconds(111), 0);
    EndTest();
}

/*
 * Specialization of DoRun () method for EDCA
 */
template <>
void
ChannelAccessManagerTest<QosTxop>::DoRun()
{
    // Check alignment at slot boundary after successful reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //    20     50     56      60     80
    //            |   cca_busy   |
    //     |  rx  | sifs | aifsn |  tx  |
    //                |
    //               52 request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .chWidth = MHz_u{40}});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(10), WIFI_CHANLIST_SECONDARY);
    AddAccessRequest(MicroSeconds(52), MicroSeconds(20), MicroSeconds(60), 0);
    EndTest();

    // Check alignment at slot boundary after successful reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //    20     50     56      60     80
    //            |   cca_busy   |
    //     |  rx  | sifs | aifsn |  tx  |
    //                       |
    //                      58 request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .chWidth = MHz_u{80}});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(10), WIFI_CHANLIST_SECONDARY);
    AddAccessRequest(MicroSeconds(58), MicroSeconds(20), MicroSeconds(60), 0);
    EndTest();

    // Check alignment at slot boundary after successful reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //    20     50     56      60     64     84
    //            |      cca_busy       |
    //     |  rx  | sifs | aifsn | idle |  tx  |
    //                               |
    //                              62 request access
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .chWidth = MHz_u{80}});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(14), WIFI_CHANLIST_SECONDARY40);
    AddAccessRequest(MicroSeconds(62), MicroSeconds(20), MicroSeconds(64), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     96
    //              |             cca_busy             |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn |  tx  |
    //                   |
    //                  55 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{160}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(26), WIFI_CHANLIST_SECONDARY);
    AddAccessRequest(MicroSeconds(55), MicroSeconds(20), MicroSeconds(76), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     96
    //              |             cca_busy             |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn |  tx  |
    //                                        |
    //                                       70 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{160}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(26), WIFI_CHANLIST_SECONDARY40);
    AddAccessRequest(MicroSeconds(70), MicroSeconds(20), MicroSeconds(76), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     84
    //              |             cca_busy                    |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn | idle |  tx  |
    //                                                     |
    //                                                    82 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{160}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(34), WIFI_CHANLIST_SECONDARY80);
    AddAccessRequest(MicroSeconds(82), MicroSeconds(20), MicroSeconds(84), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     96
    //              |             cca_busy             |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn |  tx  |
    //                   |
    //                  55 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{320}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(26), WIFI_CHANLIST_SECONDARY);
    AddAccessRequest(MicroSeconds(55), MicroSeconds(20), MicroSeconds(76), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     96
    //              |             cca_busy             |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn |  tx  |
    //                                        |
    //                                       70 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{320}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(26), WIFI_CHANLIST_SECONDARY40);
    AddAccessRequest(MicroSeconds(70), MicroSeconds(20), MicroSeconds(76), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     84
    //              |             cca_busy                    |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn | idle |  tx  |
    //                                                     |
    //                                                    82 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{320}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(34), WIFI_CHANLIST_SECONDARY80);
    AddAccessRequest(MicroSeconds(82), MicroSeconds(20), MicroSeconds(84), 0);
    EndTest();

    // Check alignment at slot boundary after failed reception (backoff = 0).
    // Also, check that CCA BUSY on a secondary channel does not affect channel access:
    //  20         50     56           66             76     84
    //              |             cca_busy                    |
    //   |          | <------eifs------>|              |      |
    //   |    rx    | sifs | acktxttime | sifs + aifsn | idle |  tx  |
    //                                                     |
    //                                                    82 request access
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .eifsNoDifsNoSifs = MicroSeconds(10),
               .chWidth = MHz_u{320}});
    AddTxop(1);
    AddRxErrorEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(50), MicroSeconds(34), WIFI_CHANLIST_SECONDARY160);
    AddAccessRequest(MicroSeconds(82), MicroSeconds(20), MicroSeconds(84), 0);
    EndTest();

    // Check backoff decrement at slot boundaries. Medium idle during backoff
    //  20           50     56      60         64         68         72         76     96
    //   |     rx     | sifs | aifsn |   idle   |   idle   |   idle   |   idle   |  tx  |
    //      |                        |          |          |          |
    //     30 request access.    decrement  decrement  decrement  decrement
    //        backoff slots: 4    slots: 3   slots: 2   slots: 1   slots: 0
    // Backoff status (ONGOING is signaled a sifs + half slot after the medium busy end):
    //        30                  58        76
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(76), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(76), BackoffStatus::ZERO, 0);
    EndTest();

    // Check backoff decrement at slot boundaries. Medium becomes busy during backoff
    //  20     50     56      60     61   71     77      81     85     86     97    103     107  127
    //   |  rx  | sifs | aifsn | idle | rx | sifs | aifsn | idle | idle |  rx  | sifs | aifsn | tx |
    //      |                  |                          |      |
    //   30 request access.  decrement                decrement  decrement
    //    backoff slots: 3    slots: 2                 slots: 1   slots: 0
    // Backoff status (ONGOING is signaled a sifs + half slot after the medium busy end):
    //        30                  58        61       79        86      105       107
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | PAUSED | ONGOING | PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddRxOkEvt(MicroSeconds(61), MicroSeconds(10));
    AddRxOkEvt(MicroSeconds(86), MicroSeconds(11));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(107), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(61), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(79), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(86), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(105), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(107), BackoffStatus::ZERO, 0);
    EndTest();

    // Check backoff reset after no PHY operates on a link for more than the threshold.
    //  20     50     56      60     61       71     77      81    101
    //   |  rx  | sifs | aifsn | idle | no phy | sifs | aifsn |  tx  |
    //      |                  |               |
    //   30 request access.  decrement       reset
    //    backoff slots: 3    slots: 2       backoff
    StartTest(
        {.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .resetBackoffThr = MicroSeconds(5)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(81), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhyDisconnectEvt(MicroSeconds(61), MicroSeconds(10), 0);
    EndTest();

    // Check backoff freeze while no PHY operates on a link for less than the threshold.
    //  20     50     56      60     61       71     77      81     85     89    109
    //   |  rx  | sifs | aifsn | idle | no phy | sifs | aifsn | idle | idle |  tx  |
    //      |                  |               |              |      |
    //   30 request access.  decrement       resume      decrement  decrement
    //    backoff slots: 3    slots: 2       backoff      slots: 1   slots: 0
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .resetBackoffThr = MicroSeconds(20)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(89), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhyDisconnectEvt(MicroSeconds(61), MicroSeconds(10), 0);
    EndTest();

    // Check backoff left unmodified when previous PHY is reconnected to the link
    //  20         50     56      60 61    64       68   71  72       76   96
    //   |          |      |       |  |----- new PHY -----|   |        |    |
    //   |    rx    | sifs | aifsn |  idle  |  idle  |  idle  |  idle  | tx |
    //      |                      |        |        |        |
    //   30 request access. decrement  decrement  decrement  decrement
    //    backoff slots: 4   slots: 3   slots: 2   slots: 1   slots: 0
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(76), 0);
    ExpectBackoff(MicroSeconds(30), 4, 0);
    AddPhyReconnectEvt(MicroSeconds(61), MicroSeconds(10));
    EndTest();

    // Check reset of backoff and generation of new backoff value after that PHY is put to sleep for
    // more than the threshold.
    //  20     50     56      60     63          73     79      83       87       91       95    115
    //   |  rx  | sifs | aifsn | idle | phy sleep | sifs | aifsn |  idle  |  idle  |  idle  |  tx  |
    //      |                  |  | cca_busy |    |              |        |        |
    //      |                  | 61         71    |              |        |        |
    //   30 request access.  decrement      reset backoff    decrement  decrement decrement
    //    backoff slots: 3    slots: 2     backoff slots: 3  slots: 2   slots: 1  slots: 0
    // Backoff status (access timeout expires at 72, at this time backoff is reset):
    //        30                  58        61       72              73        95
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | PAUSED | RESET -> ZERO | ONGOING | ZERO
    StartTest(
        {.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .resetBackoffThr = MicroSeconds(5)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(61), MicroSeconds(10));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(95), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhySleepEvt(MicroSeconds(63), MicroSeconds(10));
    ExpectBackoff(MicroSeconds(73), 3, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(61), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(72), BackoffStatus::RESET, 0);
    ExpectBackoffStatus(MicroSeconds(72), BackoffStatus::ZERO, 0);
    ExpectBackoffStatus(MicroSeconds(73), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(95), BackoffStatus::ZERO, 0);
    EndTest();

    // Check backoff freeze while PHY is put to sleep for less than the threshold.
    //  20     50     56      60     61          71   75     81      85     89     93    113
    //   |  rx  | sifs | aifsn | idle | phy sleep |    | sifs | aifsn | idle | idle |  tx  |
    //      |                  |            | cca_busy |              |      |
    //      |                  |           65          |              |      |
    //   30 request access.  decrement               resume      decrement  decrement
    //    backoff slots: 3    slots: 2               backoff     slots: 1   slots: 0
    // Backoff status:
    //        30                  58        61       83        93
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .resetBackoffThr = MicroSeconds(20)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(65), MicroSeconds(10));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(93), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhySleepEvt(MicroSeconds(61), MicroSeconds(10));
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(61), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(83), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(93), BackoffStatus::ZERO, 0);
    EndTest();

    // Check reset of backoff and generation of new backoff value after that PHY is put to off for
    // more than the threshold.
    //  20     50     56      60     61           74     80      84     88     92     96    116
    //   |  rx  | sifs | aifsn | idle |  cca_busy  | sifs | aifsn | idle | idle | idle |  tx  |
    //      |                  |      | phy off |                 |      |      |
    //      |                  |               71                 |      |      |
    //   30 request access.  decrement    reset backoff     decrement decrement decrement
    //    backoff slots: 3    slots: 2   backoff slots: 3   slots: 2  slots: 1  slots: 0
    // Backoff status (when PHY resumes, backoff is reset and then a backoff value is generated):
    //        30                58        61       71                             82        96
    // UNKNOWN | ONGOING->PAUSED | ONGOING | PAUSED | RESET->ZERO->ONGOING->PAUSED | ONGOING | ZERO
    StartTest(
        {.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6), .resetBackoffThr = MicroSeconds(5)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(61), MicroSeconds(13));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(96), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhyOffEvt(MicroSeconds(61), MicroSeconds(10));
    ExpectBackoff(MicroSeconds(71), 3, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(61), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(71), BackoffStatus::RESET, 0);
    ExpectBackoffStatus(MicroSeconds(71), BackoffStatus::ZERO, 0);
    ExpectBackoffStatus(MicroSeconds(71), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(71), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(82), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(96), BackoffStatus::ZERO, 0);
    EndTest();

    // Check backoff freeze while PHY is put to off for less than the threshold.
    //  20     50     56      60     63        73     79      83     87     91    111    120   130
    //   |  rx  | sifs | aifsn | idle | phy off | sifs | aifsn | idle | idle |  tx  | idle | off |
    //      |                  |  | cca_busy |  |              |      |
    //      |                  | 61         71  |              |      |
    //   30 request access.  decrement        resume      decrement  decrement
    //    backoff slots: 3    slots: 2        backoff      slots: 1   slots: 0
    // Backoff status (PHY off state is ignored when the backoff status is ZERO):
    //        30                  58        61       73        91
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4),
               .sifs = MicroSeconds(6),
               .resetBackoffThr = MicroSeconds(20)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddCcaBusyEvt(MicroSeconds(61), MicroSeconds(10));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(91), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    AddPhyOffEvt(MicroSeconds(63), MicroSeconds(10));
    AddPhyOffEvt(MicroSeconds(120), MicroSeconds(10));
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(61), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(73), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(91), BackoffStatus::ZERO, 0);
    EndTest();

    // First NAV end exceeds RX end, backoff counter and backoff monitor are aligned to NAV end.
    // Second NAV is reset.
    //  20     50       58      62     66     68       78 80     86      90     94  114
    //   |  rx  | | sifs | aifsn | idle | idle |   rx   |  | sifs | aifsn | idle | tx |
    //   |  | nav |              |      |      |    nav    |              |
    //      |    52              |      |      |          nav             |
    //  30 request access  decrement decrement           reset        decrement
    //   backoff slots: 3  slots: 2  slots: 1                         slots: 0
    // Backoff status:
    //        30                  60        68       80        94
    // UNKNOWN | ONGOING -> PAUSED | ONGOING | PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddNavStart(MicroSeconds(20), MicroSeconds(32));
    AddRxOkEvt(MicroSeconds(68), MicroSeconds(10));
    AddNavStart(MicroSeconds(68), MicroSeconds(20));
    AddNavReset(MicroSeconds(80), MicroSeconds(0));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(94), 0);
    ExpectBackoff(MicroSeconds(30), 3, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(60), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(80), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(94), BackoffStatus::ZERO, 0);
    EndTest();

    // When one of two Txops transmits, the backoff status of the other one is set to PAUSED.
    //  20     50     56      60       64       68     88     94      98    118
    //   |  rx  | sifs | aifsn |  idle  |  idle  | tx 0 | sifs | aifsn | tx 1 |
    //      |                  |        |        |
    //  30 request access 0             |        |
    //  35 request access 1             |        |
    // 0) backoff slots: 2  slots: 1  slots: 0
    // 1) backoff slots: 3  slots: 2  slots: 1  slots: 0
    // Backoff status:
    //           30 35                 58        68       96        98
    // 0) UNKNOWN |  ONGOING -> PAUSED  | ONGOING | ZERO
    // 1) UNKNOWN   | ONGOING -> PAUSED | ONGOING | PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1, true);
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(68), 0);
    ExpectBackoff(MicroSeconds(30), 2, 0);
    AddAccessRequest(MicroSeconds(35), MicroSeconds(20), MicroSeconds(98), 1);
    ExpectBackoff(MicroSeconds(35), 3, 1);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(35), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(35), BackoffStatus::PAUSED, 1);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::ZERO, 0);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::PAUSED, 1);
    ExpectBackoffStatus(MicroSeconds(96), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(98), BackoffStatus::ZERO, 1);
    EndTest();

    // When one of two Txops transmits, the backoff status of the other one is set to PAUSED.
    //  20     50     56      60       64       68     88     94      98    102    122
    //   |  rx  | sifs | aifsn |  idle  |  idle  | tx 0 | sifs | aifsn | idle | tx 1 |
    //      |                  |        |        |                     |
    //  30 request access 0             |        |                     |
    //  35 request access 1             |        |                     |
    // 0) backoff slots: 2  slots: 1  slots: 0   |                     |
    // 1) backoff slots: 2  slots: 1  slots: 0  coll -> slots: 1    slots: 0
    // Backoff status:
    //           30 35                 58        68                      96       102
    // 0) UNKNOWN |  ONGOING -> PAUSED  | ONGOING | ZERO
    // 1) UNKNOWN   | ONGOING -> PAUSED | ONGOING | ZERO->ONGOING->PAUSED | ONGOING | ZERO
    StartTest({.slotTime = MicroSeconds(4), .sifs = MicroSeconds(6)});
    AddTxop(1, true);
    AddTxop(1, true);
    AddRxOkEvt(MicroSeconds(20), MicroSeconds(30));
    AddAccessRequest(MicroSeconds(30), MicroSeconds(20), MicroSeconds(68), 0);
    ExpectBackoff(MicroSeconds(30), 2, 0);
    AddAccessRequest(MicroSeconds(35), MicroSeconds(20), MicroSeconds(102), 1);
    ExpectBackoff(MicroSeconds(35), 2, 1);
    ExpectInternalCollision(MicroSeconds(68), 1, 1);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(30), BackoffStatus::PAUSED, 0);
    ExpectBackoffStatus(MicroSeconds(35), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(35), BackoffStatus::PAUSED, 1);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 0);
    ExpectBackoffStatus(MicroSeconds(58), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::ZERO, 0);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::ZERO, 1);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(68), BackoffStatus::PAUSED, 1);
    ExpectBackoffStatus(MicroSeconds(96), BackoffStatus::ONGOING, 1);
    ExpectBackoffStatus(MicroSeconds(102), BackoffStatus::ZERO, 1);
    EndTest();
}

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Test the calculation of the largest idle primary channel performed by
 * ChannelAccessManager::GetLargestIdlePrimaryChannel().
 *
 * In every test, the ChannelAccessManager is notified of a CCA_BUSY period and
 * subsequently of the start of RX. The value returned by GetLargestIdlePrimaryChannel()
 * is checked at different times and for different intervals. All the possible
 * combinations of operating channel width and busy channel type are tested.
 */
class LargestIdlePrimaryChannelTest : public TestCase
{
  public:
    LargestIdlePrimaryChannelTest();
    ~LargestIdlePrimaryChannelTest() override = default;

  private:
    void DoRun() override;

    /**
     * Test a specific combination of operating channel width and busy channel type.
     *
     * @param chWidth the operating channel width
     * @param busyChannel the busy channel type
     */
    void RunOne(MHz_u chWidth, WifiChannelListType busyChannel);

    Ptr<ChannelAccessManager> m_cam; //!< channel access manager
    Ptr<SpectrumWifiPhy> m_phy;      //!< PHY object
};

LargestIdlePrimaryChannelTest::LargestIdlePrimaryChannelTest()
    : TestCase("Check calculation of the largest idle primary channel")
{
}

void
LargestIdlePrimaryChannelTest::RunOne(MHz_u chWidth, WifiChannelListType busyChannel)
{
    /**
     *                 <  Interval1  >< Interval2 >
     *                                <     Interval3   >
     *                                       < Interval4>       < Interval5 >
     *                                                       <  Interval6   >
     * --------|-------^--------------^------------^-----^------^------------^---
     * P20     |       |              |            |     |  RX  |            |
     * --------|-------|-----IDLE-----|----IDLE----|-----|------|------------|---
     * S20     |       |              |            |     |      |    IDLE    |
     * --------|-------v--------------v------------v-----|------|------------|---
     * S40     |               |  CCA_BUSY   |   IDLE    |      |            |
     * --------|-----------------------------|-----------|------|------------|---
     * S80     |                             |           |      |            |
     * --------|----------------------|------v-----|-----v------|------------|---
     *       start     Check times:   t1           t2           t3           t5
     *                                                          t4           t6
     */

    Time start = Simulator::Now();

    // After 1ms, we are notified of CCA_BUSY for 1ms on the given channel
    Time ccaBusyStartDelay = MilliSeconds(1);
    Time ccaBusyDuration = MilliSeconds(1);
    Simulator::Schedule(
        ccaBusyStartDelay,
        &ChannelAccessManager::NotifyCcaBusyStartNow,
        m_cam,
        ccaBusyDuration,
        busyChannel,
        std::vector<Time>(chWidth == MHz_u{20} ? 0 : Count20MHzSubchannels(chWidth), Seconds(0)));

    // During any interval ending within CCA_BUSY period, the idle channel is the
    // primary channel contiguous to the busy secondary channel, if the busy channel
    // is a secondary channel, or there is no idle channel, otherwise.
    const auto idleWidth = (busyChannel == WifiChannelListType::WIFI_CHANLIST_PRIMARY)
                               ? MHz_u{0}
                               : ((1 << (busyChannel - 1)) * MHz_u{20});

    Time checkTime1 = start + ccaBusyStartDelay + ccaBusyDuration / 2;
    Simulator::Schedule(checkTime1 - start, [=, this]() {
        Time interval1 = (ccaBusyStartDelay + ccaBusyDuration) / 2;
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval1, checkTime1),
                              idleWidth,
                              "Incorrect width of the idle channel in an interval "
                                  << "ending within CCA_BUSY (channel width: " << chWidth
                                  << " MHz, busy channel: " << busyChannel << ")");
    });

    // During any interval starting within CCA_BUSY period, the idle channel is the
    // same as the previous case
    Time ccaBusyRxInterval = MilliSeconds(1);
    Time checkTime2 = start + ccaBusyStartDelay + ccaBusyDuration + ccaBusyRxInterval / 2;
    Simulator::Schedule(checkTime2 - start, [=, this]() {
        Time interval2 = (ccaBusyDuration + ccaBusyRxInterval) / 2;
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval2, checkTime2),
                              idleWidth,
                              "Incorrect width of the idle channel in an interval "
                                  << "starting within CCA_BUSY (channel width: " << chWidth
                                  << " MHz, busy channel: " << busyChannel << ")");
    });

    // Notify RX start
    Time rxDuration = MilliSeconds(1);
    Simulator::Schedule(ccaBusyStartDelay + ccaBusyDuration + ccaBusyRxInterval,
                        &ChannelAccessManager::NotifyRxStartNow,
                        m_cam,
                        rxDuration);

    // At RX end, we check the status of the channel during an interval immediately
    // preceding RX start and overlapping the CCA_BUSY period.
    Time checkTime3 = start + ccaBusyStartDelay + ccaBusyDuration + ccaBusyRxInterval + rxDuration;
    Simulator::Schedule(checkTime3 - start, [=, this]() {
        Time interval3 = ccaBusyDuration / 2 + ccaBusyRxInterval;
        Time end3 = checkTime3 - rxDuration;
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval3, end3),
                              idleWidth,
                              "Incorrect width of the idle channel in an interval "
                                  << "preceding RX start and overlapping CCA_BUSY "
                                  << "(channel width: " << chWidth
                                  << " MHz, busy channel: " << busyChannel << ")");
    });

    // At RX end, we check the status of the channel during the interval following
    // the CCA_BUSY period and preceding RX start. The entire operating channel is idle.
    const Time& checkTime4 = checkTime3;
    Simulator::Schedule(checkTime4 - start, [=, this]() {
        const Time& interval4 = ccaBusyRxInterval;
        Time end4 = checkTime4 - rxDuration;
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval4, end4),
                              chWidth,
                              "Incorrect width of the idle channel in the interval "
                                  << "following CCA_BUSY and preceding RX start (channel "
                                  << "width: " << chWidth << " MHz, busy channel: " << busyChannel
                                  << ")");
    });

    // After RX end, the entire operating channel is idle if the interval does not
    // overlap the RX period
    Time interval5 = MilliSeconds(1);
    Time checkTime5 = checkTime4 + interval5;
    Simulator::Schedule(checkTime5 - start, [=, this]() {
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval5, checkTime5),
                              chWidth,
                              "Incorrect width of the idle channel in an interval "
                                  << "following RX end (channel width: " << chWidth
                                  << " MHz, busy channel: " << busyChannel << ")");
    });

    // After RX end, no channel is idle if the interval overlaps the RX period
    const Time& checkTime6 = checkTime5;
    Simulator::Schedule(checkTime6 - start, [=, this]() {
        Time interval6 = interval5 + rxDuration / 2;
        NS_TEST_EXPECT_MSG_EQ(m_cam->GetLargestIdlePrimaryChannel(interval6, checkTime6),
                              MHz_u{0},
                              "Incorrect width of the idle channel in an interval "
                                  << "overlapping RX (channel width: " << chWidth
                                  << " MHz, busy channel: " << busyChannel << ")");
    });
}

void
LargestIdlePrimaryChannelTest::DoRun()
{
    m_cam = CreateObject<ChannelAccessManager>();
    uint16_t delay = 0;
    uint8_t channel = 0;
    std::list<WifiChannelListType> busyChannels;

    for (auto chWidth : {MHz_u{20}, MHz_u{40}, MHz_u{80}, MHz_u{160}, MHz_u{320}})
    {
        busyChannels.push_back(static_cast<WifiChannelListType>(channel));

        for (const auto busyChannel : busyChannels)
        {
            Simulator::Schedule(Seconds(delay), [=, this]() {
                // reset PHY
                if (m_phy)
                {
                    m_cam->RemovePhyListener(m_phy);
                    m_phy->Dispose();
                }
                // create a new PHY operating on a channel of the current width
                m_phy = CreateObject<SpectrumWifiPhy>();
                m_phy->SetInterferenceHelper(CreateObject<InterferenceHelper>());
                m_phy->AddChannel(CreateObject<MultiModelSpectrumChannel>());
                m_phy->SetOperatingChannel(
                    WifiPhy::ChannelTuple{0, chWidth, WIFI_PHY_BAND_6GHZ, 0});
                m_phy->ConfigureStandard(WIFI_STANDARD_80211be);
                // call SetupPhyListener to initialize the ChannelAccessManager
                // last busy structs
                m_cam->SetupPhyListener(m_phy);
                // run the tests
                RunOne(chWidth, busyChannel);
            });
            delay++;
        }
        channel++;
    }

    Simulator::Run();
    m_cam->RemovePhyListener(m_phy);
    m_phy->Dispose();
    m_cam->Dispose();
    Simulator::Destroy();
}

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Test the GenerateBackoffIfTxopWithoutTx and ProactiveBackoff attributes of the
 *        ChannelAccessManager. The backoff values generated by the VO AC of the AP are checked.
 *
 * The GenerateBackoffIfTxopWithoutTx test checks the generation of backoff values when the
 * attribute is set to true. A QoS data frame is queued at the AP but the queue is blocked so
 * that the frame is not transmitted. A backoff value is kept being generated as long as the
 * frame is kept in the queue.
 *
 *                                                      Backoff                          Last
 * Backoff                 Backoff          Backoff     value #3,                       backoff
 * value #0                value #1         value #2    unblock queue                    value
 *  |              ┌─────┐    |                |           |           ┌─────┐   ┌────┐    |
 *  |       ┌───┐  │Assoc│    |    | Decrement | Decrement | Decrement │ADDBA│   │QoS │    |
 *  |       │ACK│  │Resp │    |AIFS|  backoff  |  backoff  |  backoff  │ Req │. .│data│    |
 * ──┬─────┬┴───┴──┴─────┴┬───┬────────────────────────────────────────┴─────┴───┴────┴┬───┬──
 *   │Assoc│              │ACK│                                                        │ACK│
 *   │ Req │              └───┘                                                        └───┘
 *   └─────┘
 *
 * The ProactiveBackoff test checks the generation of backoff values when the attribute is set
 * to true. A noise is generated to trigger the generation of a new backoff value, provided
 * that the channel access status is not requested with no backoff. It is also checked that a
 * backoff value is not generated for the beacon Txop while the latter has requested channel
 * access (with backoff counter 0, clearly), which would reset the channel access request and
 * prevent the beacon Txop from transmitting the beacon frame.
 *
 *
 * Backoff  Backoff                 Backoff                Backoff                     Backoff
 * value #0 value #1                value #2               value #3                    value #3
 * (init)   (busy, channel       (busy, channel           (TXOP end)                  (channel not
 * |         not requested)       not requested)  ┌─────┐    |                         requested)
 * |        |                         |    ┌───┐  │Assoc│    |                           |
 * |        |noise|SIFS|noise|        |    │ACK│  │Resp │    |SIFS| noise | AIFS+backoff | noise |
 * ──────────▲──────────────────▲───┬─────┬┴───┴──┴─────┴┬───┬─────────────────────────────────────
 *           |                  |   │Assoc│              │ACK│
 *        beacon             beacon │ Req │              └───┘
 *      generation             TX   └─────┘
 */
class BackoffGenerationTest : public TestCase
{
  public:
    /**
     * Tested attributes
     */
    enum TestType : uint8_t
    {
        GEN_BACKOFF_IF_TXOP_NO_TX = 0,
        PROACTIVE_BACKOFF
    };

    /**
     * Constructor
     *
     * @param type the test type
     */
    BackoffGenerationTest(TestType type);

  private:
    void DoSetup() override;
    void DoRun() override;

    /**
     * Callback invoked when a FEM passes PSDUs to the PHY.
     *
     * @param psduMap the PSDU map
     * @param txVector the TX vector
     * @param txPowerW the tx power in Watts
     */
    void Transmit(WifiConstPsduMap psduMap, WifiTxVector txVector, double txPowerW);

    /**
     * Callback invoked when a new backoff value is generated by the given AC on the station.
     *
     * @param ac the AC index
     * @param backoff the generated backoff value
     * @param linkId the ID of the link for which the backoff value has been generated
     */
    void BackoffGenerated(AcIndex ac, uint32_t backoff, uint8_t linkId);

    /**
     * Indicate that a new backoff value has not been generated as expected.
     */
    void MissedBackoff();

    /**
     * Generate interference to make CCA busy.
     */
    void GenerateInterference();

    Ptr<ApWifiMac> m_apMac;                ///< AP wifi MAC
    Ptr<StaWifiMac> m_staMac;              ///< MAC of the non-AP STA
    bool m_generateBackoffIfTxopWithoutTx; ///< whether the GenerateBackoffIfTxopWithoutTx
                                           ///< attribute is set to true
    bool m_proactiveBackoff;              ///< whether the ProactiveBackoff attribute is set to true
    static constexpr uint8_t m_tid{6};    ///< TID of generated packet
    std::size_t m_nGenBackoff{0};         ///< number of generated backoff values
    std::size_t m_nExpectedGenBackoff{0}; ///< expected total number of generated backoff values
    EventId m_nextBackoffGen;             ///< timer elapsing when next backoff value is expected
                                          ///< to be generated
    Time m_assocReqStartTxTime{0};        ///< Association Request start TX time
    Time m_assocReqPpduHdrDuration{0};    ///< Association Request PPDU header TX duration
    std::size_t m_nAcks{0};               ///< number of transmitted Ack frames
    const Time m_interferenceDuration{MicroSeconds(10)}; ///< interference duration
    Ptr<PacketSocketClient> m_client; ///< client to be installed on the AP after association
    static constexpr double BEACON_JITTER{0.1};             ///< jitter for the initial beacon frame
    const Time m_beaconInterval{DEFAULT_BEACON_INTERVAL()}; ///< beacon interval
    Time m_firstBeaconTxTime; ///< record the time the first beacon is transmitted
};

BackoffGenerationTest::BackoffGenerationTest(TestType type)
    : TestCase("Check attributes impacting the generation of backoff values"),
      m_generateBackoffIfTxopWithoutTx(type == GEN_BACKOFF_IF_TXOP_NO_TX),
      m_proactiveBackoff(type == PROACTIVE_BACKOFF)
{
    if (m_proactiveBackoff)
    {
        m_nExpectedGenBackoff = 5;
    }
}

void
BackoffGenerationTest::DoSetup()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    int64_t streamNumber = 10;

    Config::SetDefault("ns3::ChannelAccessManager::GenerateBackoffIfTxopWithoutTx",
                       BooleanValue(m_generateBackoffIfTxopWithoutTx));
    Config::SetDefault("ns3::ChannelAccessManager::ProactiveBackoff",
                       BooleanValue(m_proactiveBackoff));

    auto apNode = CreateObject<Node>();
    auto staNode = CreateObject<Node>();

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211be);
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode",
                                 StringValue("EhtMcs0"),
                                 "ControlMode",
                                 StringValue("HtMcs0"));

    // MLDs are configured with three links
    SpectrumWifiPhyHelper phyHelper;
    phyHelper.SetPcapDataLinkType(WifiPhyHelper::DLT_IEEE802_11_RADIO);
    phyHelper.Set("ChannelSettings", StringValue("{36, 0, BAND_5GHZ, 0}"));
    phyHelper.AddChannel(CreateObject<MultiModelSpectrumChannel>());

    WifiMacHelper mac;
    mac.SetType("ns3::ApWifiMac",
                "Ssid",
                SsidValue(Ssid("ns-3-ssid")),
                "BeaconGeneration",
                BooleanValue(true),
                "BeaconInterval",
                TimeValue(m_beaconInterval));

    auto apDevice = DynamicCast<WifiNetDevice>(wifi.Install(phyHelper, mac, apNode).Get(0));

    mac.SetType("ns3::StaWifiMac",
                "Ssid",
                SsidValue(Ssid("ns-3-ssid")),
                "ActiveProbing",
                BooleanValue(false));

    auto staDevice = DynamicCast<WifiNetDevice>(wifi.Install(phyHelper, mac, staNode).Get(0));

    m_apMac = DynamicCast<ApWifiMac>(apDevice->GetMac());
    m_staMac = DynamicCast<StaWifiMac>(staDevice->GetMac());

    // set the jitter for the initial Beacon frame
    auto beaconJitter = CreateObject<DeterministicRandomVariable>();
    beaconJitter->SetValueArray({BEACON_JITTER});
    m_apMac->SetAttribute("BeaconJitter", PointerValue(beaconJitter));

    // Trace PSDUs passed to the PHY
    apDevice->GetPhy(SINGLE_LINK_OP_ID)
        ->TraceConnectWithoutContext("PhyTxPsduBegin",
                                     MakeCallback(&BackoffGenerationTest::Transmit, this));
    staDevice->GetPhy(SINGLE_LINK_OP_ID)
        ->TraceConnectWithoutContext("PhyTxPsduBegin",
                                     MakeCallback(&BackoffGenerationTest::Transmit, this));

    // Trace backoff generation
    m_apMac->GetQosTxop(AC_VO)->TraceConnectWithoutContext(
        "BackoffTrace",
        MakeCallback(&BackoffGenerationTest::BackoffGenerated, this).Bind(AC_VO));

    // Assign fixed streams to random variables in use
    streamNumber += WifiHelper::AssignStreams(NetDeviceContainer(apDevice), streamNumber);
    streamNumber += WifiHelper::AssignStreams(NetDeviceContainer(staDevice), streamNumber);

    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    positionAlloc->Add(Vector(0.0, 0.0, 0.0));
    positionAlloc->Add(Vector(1.0, 0.0, 0.0));

    MobilityHelper mobility;
    mobility.SetPositionAllocator(positionAlloc);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(apNode);
    mobility.Install(staNode);

    // // install packet socket on all nodes
    PacketSocketHelper packetSocket;
    packetSocket.Install(apNode);
    packetSocket.Install(staNode);

    // install a packet socket server on the non-AP station
    PacketSocketAddress srvAddr;
    srvAddr.SetSingleDevice(staDevice->GetIfIndex());
    srvAddr.SetProtocol(1);

    auto server = CreateObject<PacketSocketServer>();
    server->SetLocal(srvAddr);
    server->SetStartTime(Seconds(0));
    server->SetStopTime(Seconds(1));
    staNode->AddApplication(server);

    // Prepare a packet socket client that generates one packet at the AP. This client will be
    // installed as soon as association is completed
    PacketSocketAddress remoteAddr;
    remoteAddr.SetSingleDevice(apDevice->GetIfIndex());
    remoteAddr.SetPhysicalAddress(staDevice->GetAddress());
    remoteAddr.SetProtocol(1);

    m_client = CreateObject<PacketSocketClient>();
    m_client->SetAttribute("PacketSize", UintegerValue(1000));
    m_client->SetAttribute("MaxPackets", UintegerValue(1));
    m_client->SetAttribute("Interval", TimeValue(Time{0}));
    m_client->SetAttribute("Priority", UintegerValue(m_tid)); // AC VO
    m_client->SetRemote(remoteAddr);
    m_client->SetStartTime(Seconds(0));
    m_client->SetStopTime(Seconds(1));
}

void
BackoffGenerationTest::DoRun()
{
    Simulator::Stop(Seconds(1));
    Simulator::Run();

    NS_TEST_EXPECT_MSG_EQ(m_nExpectedGenBackoff,
                          m_nGenBackoff,
                          "Unexpected total number of generated backoff values");

    Simulator::Destroy();
}

void
BackoffGenerationTest::Transmit(WifiConstPsduMap psduMap, WifiTxVector txVector, double txPowerW)
{
    auto txDuration =
        WifiPhy::CalculateTxDuration(psduMap,
                                     txVector,
                                     m_apMac->GetWifiPhy(SINGLE_LINK_OP_ID)->GetPhyBand());

    for (const auto& [aid, psdu] : psduMap)
    {
        const auto& hdr = psdu->GetHeader(0);
        std::stringstream ss;
        ss << std::setprecision(10) << hdr.GetTypeString();
        if (hdr.IsAction())
        {
            ss << " ";
            WifiActionHeader actionHdr;
            psdu->GetPayload(0)->PeekHeader(actionHdr);
            actionHdr.Print(ss);
        }
        ss << " #MPDUs " << psdu->GetNMpdus() << " duration/ID " << hdr.GetDuration()
           << " RA = " << psdu->GetAddr1() << " TA = " << psdu->GetAddr2()
           << " ADDR3 = " << hdr.GetAddr3() << " ToDS = " << hdr.IsToDs()
           << " FromDS = " << hdr.IsFromDs();
        if (hdr.IsAssocReq())
        {
            m_assocReqStartTxTime = Simulator::Now();
            m_assocReqPpduHdrDuration = WifiPhy::CalculatePhyPreambleAndHeaderDuration(txVector);
        }
        else if (hdr.IsAck())
        {
            m_nAcks++;
            if (m_nAcks == 2)
            {
                // generate a packet destined to the non-AP station (this packet is held because
                // the queue is blocked) as soon as association is completed
                Simulator::Schedule(txDuration + TimeStep(1), [this] {
                    // Block VO queue so that the AP does not send QoS data frames
                    m_apMac->GetMacQueueScheduler()->BlockQueues(
                        WifiQueueBlockedReason::TID_NOT_MAPPED,
                        AC_VO,
                        {WIFI_QOSDATA_QUEUE},
                        m_staMac->GetAddress(),
                        m_apMac->GetAddress(),
                        {m_tid},
                        {SINGLE_LINK_OP_ID});
                    // generate a packet
                    m_apMac->GetDevice()->GetNode()->AddApplication(m_client);
                });
            }
        }
        else if (hdr.IsQosData())
        {
            ss << " seqNo = {";
            for (auto& mpdu : *PeekPointer(psdu))
            {
                ss << mpdu->GetHeader().GetSequenceNumber() << ",";
            }
            ss << "} TID = " << +hdr.GetQosTid();

            // after sending the QoS data frame, we expect one more backoff value to be generated
            // (at the end of the TXOP)
            m_nExpectedGenBackoff = m_nGenBackoff + 1;
        }
        else if (hdr.IsBeacon() && m_firstBeaconTxTime.IsZero())
        {
            m_firstBeaconTxTime = Simulator::Now();
            if (m_proactiveBackoff)
            {
                NS_TEST_EXPECT_MSG_LT_OR_EQ(
                    m_firstBeaconTxTime,
                    m_beaconInterval,
                    "Expected a beacon to be transmitted in the first beacon interval");
            }
        }
        NS_LOG_INFO(ss.str());
    }
    NS_LOG_INFO("TX duration = " << txDuration.As(Time::MS) << "  TXVECTOR = " << txVector << "\n");
}

void
BackoffGenerationTest::BackoffGenerated(AcIndex ac, uint32_t backoff, uint8_t linkId)
{
    NS_LOG_INFO("Backoff value " << backoff << " generated by AP on link " << +linkId << " for "
                                 << ac << "\n");

    // number of backoff values to generate when the GenerateBackoffIfTxopWithoutTx attribute is
    // set to true (can be any value >= 3)
    const std::size_t nValues = 5;
    const auto now = Simulator::Now();

    switch (m_nGenBackoff)
    {
    case 0:
        NS_TEST_EXPECT_MSG_EQ(now.IsZero(),
                              true,
                              "First backoff value should be generated at initialization time");
        if (m_proactiveBackoff)
        {
            // schedule the generation of noise just before the time when first beacon is prepared;
            // this is expected to trigger the generation of a backoff value because AC VO has not
            // yet requested the channel and the backoff counter is zero
            Simulator::Schedule(BEACON_JITTER * m_beaconInterval - TimeStep(1),
                                &BackoffGenerationTest::GenerateInterference,
                                this);
            // a SIFS after the end of the previous noise, schedule the generation of other noise;
            // this is not expected to trigger the generation of another backoff value from AC VO
            // because the previous backoff has not yet counted down to zero.
            // This second noise period is needed because it certainly starts when the beacon Txop
            // has requested channel access, the backoff counter is 0 but the beacon frame has not
            // yet been transmitted; in such a situation, a new backoff value must not be generated,
            // because it would reset the beacon Txop status to not requested (with backoff) and
            // channel access would not be granted to transmit the beacon frame. We check that a
            // beacon frame is instead transmitted during the first beacon interval
            Simulator::Schedule(BEACON_JITTER * m_beaconInterval + m_interferenceDuration +
                                    m_apMac->GetWifiPhy()->GetSifs(),
                                &BackoffGenerationTest::GenerateInterference,
                                this);
        }
        m_nGenBackoff++;
        return;
    case 1:
        if (m_generateBackoffIfTxopWithoutTx)
        {
            NS_TEST_EXPECT_MSG_EQ(m_apMac->IsAssociated(m_staMac->GetAddress()).has_value(),
                                  true,
                                  "Second backoff value should be generated after association");
        }
        if (m_proactiveBackoff)
        {
            NS_TEST_EXPECT_MSG_LT(now,
                                  BEACON_JITTER * m_beaconInterval,
                                  "Second backoff value should be generated before the scheduled "
                                  "time for the first Beacon");
        }
        break;
    case 2:
        if (m_proactiveBackoff)
        {
            NS_TEST_ASSERT_MSG_GT(
                now,
                m_assocReqStartTxTime,
                "Third backoff value should be generated after AssocReq TX start time");
            NS_TEST_EXPECT_MSG_LT(now,
                                  m_assocReqStartTxTime + m_assocReqPpduHdrDuration,
                                  "Third backoff value should be generated right after AssocReq "
                                  "PPDU payload starts");
        }
        break;
    case 3:
        if (m_proactiveBackoff)
        {
            NS_TEST_EXPECT_MSG_EQ(m_apMac->IsAssociated(m_staMac->GetAddress()).has_value(),
                                  true,
                                  "Fourth backoff value should be generated after association");
            // after a SIFS:
            Simulator::Schedule(m_apMac->GetWifiPhy(linkId)->GetSifs(), [=, this]() {
                // generate interference (lasting 10 us)
                GenerateInterference();

                // interference does not cause the generation of a new backoff value because
                // the channel access status for AC VO is requested.
                NS_TEST_EXPECT_MSG_EQ(m_nGenBackoff,
                                      4,
                                      "Unexpected number of generated backoff values");
                // At the end of the interference:
                Simulator::Schedule(m_interferenceDuration, [=, this]() {
                    auto voEdcaf = m_apMac->GetQosTxop(AC_VO);
                    // update backoff (backoff info is only updated when some event occurs)
                    m_apMac->GetChannelAccessManager(linkId)->NeedBackoffUponAccess(voEdcaf,
                                                                                    true,
                                                                                    true);
                    auto delay =
                        m_apMac->GetChannelAccessManager(linkId)->GetBackoffEndFor(voEdcaf) - now +
                        NanoSeconds(1);

                    // right after the backoff counts down to zero:
                    Simulator::Schedule(delay, [=, this]() {
                        // check that the number of generated backoff values is still 4
                        NS_TEST_EXPECT_MSG_EQ(m_nGenBackoff,
                                              4,
                                              "Unexpected number of generated backoff values");
                        GenerateInterference();
                        // check that a new backoff value is generated due to the interference
                        // (channel access is not requested and backoff has not been generated)
                        NS_TEST_EXPECT_MSG_EQ(m_nGenBackoff,
                                              5,
                                              "Unexpected number of generated backoff values");
                    });
                });
            });
        }
        break;
    case nValues:
        // Unblock VO queue so that the AP can send QoS data frames
        m_apMac->GetMacQueueScheduler()->UnblockQueues(WifiQueueBlockedReason::TID_NOT_MAPPED,
                                                       AC_VO,
                                                       {WIFI_QOSDATA_QUEUE},
                                                       m_staMac->GetAddress(),
                                                       m_apMac->GetAddress(),
                                                       {m_tid},
                                                       {SINGLE_LINK_OP_ID});
        break;
    }

    if (m_generateBackoffIfTxopWithoutTx)
    {
        Time delay; // expected time until the generation of the next backoff value
        const auto offset =
            NanoSeconds(1); // offset between expected time and the time when check is made

        if (m_nGenBackoff == 1)
        {
            // we have to wait an AIFS before invoking backoff because we get here when a backoff
            // value is generated upon the reception of the Ack in response to the Assoc Response
            delay = m_apMac->GetQosTxop(AC_VO)->GetAifsn(linkId) *
                    m_apMac->GetWifiPhy(linkId)->GetSlot();
        }
        else if (m_nGenBackoff <= nValues)
        {
            NS_TEST_EXPECT_MSG_EQ(m_nextBackoffGen.IsPending(),
                                  true,
                                  "Expected a timer to be running");
            NS_TEST_EXPECT_MSG_EQ(Simulator::GetDelayLeft(m_nextBackoffGen),
                                  offset,
                                  "Backoff value generated too early");
            m_nextBackoffGen.Cancel();
        }

        if (m_nGenBackoff < nValues)
        {
            // add the time corresponding to the generated number of slots
            delay += backoff * m_apMac->GetWifiPhy(linkId)->GetSlot();

            m_nextBackoffGen =
                Simulator::Schedule(delay + offset, &BackoffGenerationTest::MissedBackoff, this);
        }
    }

    m_nGenBackoff++;
}

void
BackoffGenerationTest::MissedBackoff()
{
    NS_TEST_EXPECT_MSG_EQ(true,
                          false,
                          "Expected a new backoff value to be generated at time "
                              << Simulator::Now().As(Time::S));
}

void
BackoffGenerationTest::GenerateInterference()
{
    NS_LOG_FUNCTION(this);
    auto phy = DynamicCast<SpectrumWifiPhy>(m_apMac->GetWifiPhy(SINGLE_LINK_OP_ID));
    auto psd = Create<SpectrumValue>(phy->GetCurrentInterface()->GetRxSpectrumModel());
    *psd = DbmToW(dBm_u{20}) / 80e6; // PSD spread across 80 MHz to generate some noise

    auto spectrumSignalParams = Create<SpectrumSignalParameters>();
    spectrumSignalParams->duration = m_interferenceDuration;
    spectrumSignalParams->txPhy = phy->GetCurrentInterface();
    spectrumSignalParams->txAntenna = phy->GetAntenna();
    spectrumSignalParams->psd = psd;

    phy->StartRx(spectrumSignalParams, phy->GetCurrentInterface());
}

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Txop Test Suite
 */
class TxopTestSuite : public TestSuite
{
  public:
    TxopTestSuite();
};

TxopTestSuite::TxopTestSuite()
    : TestSuite("wifi-devices-dcf", Type::UNIT)
{
    AddTestCase(new ChannelAccessManagerTest<Txop>, TestCase::Duration::QUICK);
}

static TxopTestSuite g_dcfTestSuite;

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief QosTxop Test Suite
 */
class QosTxopTestSuite : public TestSuite
{
  public:
    QosTxopTestSuite();
};

QosTxopTestSuite::QosTxopTestSuite()
    : TestSuite("wifi-devices-edca", Type::UNIT)
{
    AddTestCase(new ChannelAccessManagerTest<QosTxop>, TestCase::Duration::QUICK);
}

static QosTxopTestSuite g_edcaTestSuite;

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief ChannelAccessManager Test Suite
 */
class ChannelAccessManagerTestSuite : public TestSuite
{
  public:
    ChannelAccessManagerTestSuite();
};

ChannelAccessManagerTestSuite::ChannelAccessManagerTestSuite()
    : TestSuite("wifi-channel-access-manager", Type::UNIT)
{
    AddTestCase(new LargestIdlePrimaryChannelTest, TestCase::Duration::QUICK);
    AddTestCase(new BackoffGenerationTest(BackoffGenerationTest::GEN_BACKOFF_IF_TXOP_NO_TX),
                TestCase::Duration::QUICK);
    AddTestCase(new BackoffGenerationTest(BackoffGenerationTest::PROACTIVE_BACKOFF),
                TestCase::Duration::QUICK);
}

static ChannelAccessManagerTestSuite g_camTestSuite;
