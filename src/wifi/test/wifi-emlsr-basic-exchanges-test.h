/*
 * Copyright (c) 2023 Universita' degli Studi di Napoli Federico II
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Stefano Avallone <stavallo@unina.it>
 */

#ifndef WIFI_EMLSR_BASIC_EXCHANGES_TEST_H
#define WIFI_EMLSR_BASIC_EXCHANGES_TEST_H

#include "wifi-emlsr-test-base.h"

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Test the transmission of DL frames to EMLSR clients.
 *
 * This test considers an AP MLD and a configurable number of non-AP MLDs that support EMLSR
 * and a configurable number of non-AP MLDs that do not support EMLSR. All MLDs have three
 * setup links, while the set of EMLSR links for the EMLSR clients is configurable.
 * Block ack agreements (for TID 0, with the AP MLD as originator) are established with all
 * the non-AP MLDs before that EMLSR clients send the EML Operating Mode Notification frame
 * to enable the EMLSR mode on their EMLSR links.
 *
 * Before enabling EMLSR mode, it is checked that:
 *
 * - all EMLSR links (but the link used for ML setup) of the EMLSR clients are considered to
 *   be in power save mode and are blocked by the AP MLD; all the other links have transitioned
 *   to active mode and are not blocked
 * - no MU-RTS Trigger Frame is sent as Initial control frame
 * - In case of EMLSR clients having no link that is not an EMLSR link and is different than
 *   the link used for ML setup, the two A-MPDUs used to trigger BA establishment are
 *   transmitted one after another on the link used for ML setup. Otherwise, the two A-MPDUs
 *   are sent concurrently on two distinct links
 *
 * After enabling EMLSR mode, it is checked that:
 *
 * - all EMLSR links of the EMLSR clients are considered to be in active mode and are not
 *   blocked by the AP MLD
 * - If all setup links are EMLSR links, the first two frame exchanges are both protected by
 *   MU-RTS TF and occur one after another. Otherwise, one frame exchange occurs on the
 *   non-EMLSR link and is not protected by MU-RTS TF; the other frame exchange occurs on an
 *   EMLSR link and is protected by MU-RTS TF
 * - the AP MLD blocks transmission on all other EMLSR links when sending an ICF to an EMLSR client
 * - After completing a frame exchange with an EMLSR client, the AP MLD can start another frame
 *   exchange with that EMLSR client within the same TXOP (after a SIFS) without sending an ICF
 * - During the transition delay, all EMLSR links are not used for DL transmissions
 * - The padding added to Initial Control frames is the largest among all the EMLSR clients
 *   solicited by the ICF
 *
 * After disabling EMLSR mode, it is checked that:
 *
 * - all EMLSR links (but the link used to exchange EML Notification frames) of the EMLSR clients
 *   are considered to be in power save mode and are blocked by the AP MLD
 * - an MU-RTS Trigger Frame is sent by the AP MLD as ICF for sending the EML Notification
 *   response, unless the link used to exchange EML Notification frames is a non-EMLSR link
 * - no MU-RTS Trigger Frame is used as ICF for QoS data frames
 * - In case of EMLSR clients having no link that is not an EMLSR link and is different than
 *   the link used to exchange EML Notification frames, the two A-MPDUs are transmitted one
 *   after another on the link used to exchange EML Notification frames. Otherwise, the two
 *   A-MPDUs are sent concurrently on two distinct links
 *
 * Also, if the PutAuxPhyToSleep attribute is set to true, it is checked that aux PHYs are in
 * sleep mode after receiving an ICF and are resumed from sleep after receiving the CF-End frame.
 */
class EmlsrDlTxopTest : public EmlsrOperationsTestBase
{
  public:
    /**
     * Parameters for the EMLSR DL TXOP test
     */
    struct Params
    {
        std::size_t nEmlsrStations;    //!< number of non-AP MLDs that support EMLSR
        std::size_t nNonEmlsrStations; //!< number of non-AP MLDs that do not support EMLSR
        std::set<uint8_t>
            linksToEnableEmlsrOn;       //!< IDs of links on which EMLSR mode should be enabled
        std::vector<Time> paddingDelay; //!< vector (whose size equals <i>nEmlsrStations</i>) of the
                                        //!< padding delay values advertised by non-AP MLDs
        std::vector<Time>
            transitionDelay;    //!< vector (whose size equals <i>nEmlsrStations</i>) of
                                //!< transition the delay values advertised by non-AP MLDs
        Time transitionTimeout; //!< the Transition Timeout advertised by the AP MLD
        bool putAuxPhyToSleep;  //!< whether aux PHYs are put to sleep during DL/UL TXOPs
    };

    /**
     * Constructor
     *
     * @param params parameters for the EMLSR DL TXOP test
     */
    EmlsrDlTxopTest(const Params& params);
    ~EmlsrDlTxopTest() override = default;

  protected:
    void DoSetup() override;
    void DoRun() override;
    void Transmit(Ptr<WifiMac> mac,
                  uint8_t phyId,
                  WifiConstPsduMap psduMap,
                  WifiTxVector txVector,
                  double txPowerW) override;

    /**
     * Check that the simulation produced the expected results.
     */
    void CheckResults();

    /**
     * Check that the AP MLD considers the correct Power Management mode for the links setup
     * with the given non-AP MLD. This method is intended to be called shortly after ML setup.
     *
     * @param address a link address of the given non-AP MLD
     */
    void CheckPmModeAfterAssociation(const Mac48Address& address);

    /**
     * Check that appropriate actions are taken when the AP MLD transmits an EML Operating Mode
     * Notification response frame to an EMLSR client on the given link.
     *
     * @param mpdu the MPDU carrying the EML Operating Mode Notification frame
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckApEmlNotificationFrame(Ptr<const WifiMpdu> mpdu,
                                     const WifiTxVector& txVector,
                                     uint8_t linkId);

    /**
     * Check that appropriate actions are taken when an EMLSR client transmits an EML Operating
     * Mode Notification frame to the AP MLD on the given link.
     *
     * @param mpdu the MPDU carrying the EML Operating Mode Notification frame
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckStaEmlNotificationFrame(Ptr<const WifiMpdu> mpdu,
                                      const WifiTxVector& txVector,
                                      uint8_t linkId);

    /**
     * Check that appropriate actions are taken by the AP MLD transmitting an initial
     * Control frame to an EMLSR client on the given link.
     *
     * @param mpdu the MPDU carrying the MU-RTS TF
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckInitialControlFrame(Ptr<const WifiMpdu> mpdu,
                                  const WifiTxVector& txVector,
                                  uint8_t linkId);

    /**
     * Check that appropriate actions are taken by the AP MLD transmitting a PPDU containing
     * QoS data frames to EMLSR clients on the given link.
     *
     * @param psduMap the PSDU(s) carrying QoS data frames
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckQosFrames(const WifiConstPsduMap& psduMap,
                        const WifiTxVector& txVector,
                        uint8_t linkId);

    /**
     * Check that appropriate actions are taken by the AP MLD receiving a PPDU containing
     * BlockAck frames from EMLSR clients on the given link.
     *
     * @param psduMap the PSDU carrying BlockAck frames
     * @param txVector the TXVECTOR used to send the PPDU
     * @param phyId the ID of the PHY transmitting the PSDU(s)
     */
    void CheckBlockAck(const WifiConstPsduMap& psduMap,
                       const WifiTxVector& txVector,
                       uint8_t phyId);

  private:
    void StartTraffic() override;

    /**
     * Enable EMLSR mode on the next EMLSR client
     */
    void EnableEmlsrMode();

    std::set<uint8_t> m_emlsrLinks; /**< IDs of the links on which EMLSR mode has to be enabled */
    Time m_emlsrEnabledTime;        //!< when EMLSR mode has been enabled on all EMLSR clients
    const Time m_fe2to3delay;       /**< time interval between 2nd and 3rd frame exchange sequences
                                         after the enablement of EMLSR mode */
    std::size_t m_countQoSframes;   //!< counter for QoS frames (transition delay test)
    std::size_t m_countBlockAck;    //!< counter for BlockAck frames (transition delay test)
    Ptr<ListErrorModel> m_errorModel; ///< error rate model to corrupt BlockAck at AP MLD
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Test the transmission of UL frames from EMLSR clients.
 *
 * This test considers an AP MLD and a non-AP MLD that support EMLSR. The non-AP MLD setups three
 * links, while the set of EMLSR links is configurable. Block ack agreements (for TID 0) for both
 * DL and UL directions are established after that the EML Operating Mode Notification frames are
 * exchanged to enable the EMLSR mode on the EMLSR links. Aux PHYs on the EMLSR client do not
 * switch link, hence the main PHY will switch link (if needed) when terminating a TXOP.
 *
 * It is checked that:
 *
 * - Initially, aux PHYs are configured so that they are unable to transmit frames. Before
 *   generating the packets for the first UL data frame, transmissions on the link where the
 *   main PHY is operating and on the non-EMLSR link (if any) are blocked. Thus, the first UL data
 *   frame is held until transmissions on the link where the main PHY is operating are unblocked.
 *   The first UL data frame is sent by the main PHY without RTS protection. When the data frame
 *   exchange terminates, the MediumSyncDelay timer is started on the other EMLSR links and the
 *   CCA ED threshold is set as expected
 * - If there is a non-EMLSR link, another data frame can be sent concurrently (without protection)
 *   on the non-EMLSR link
 * - When the first UL data frame is transmitted, we make the aux PHYs on the EMLSR client capable
 *   of transmitting, we block transmissions on the link where the main PHY is operating and
 *   generate new UL packets, which will then be transmitted on a link where an aux PHY is
 *   operating. Thus, the aux PHY transmits an RTS frame and the main PHY will take over and
 *   transmit the second UL data frame. We check that, while the link on which the main PHY was
 *   operating is blocked because another EMLSR link is being used, new backoff values for that
 *   link are generated if and only if the QosTxop::GenerateBackoffIfTxopWithoutTx attribute is
 *   true; otherwise, a new backoff value is generated when the link is unblocked.
 * - When the exchange of the second UL data frame terminates, we make the aux PHY unable to
 *   transmit, block transmissions on the non-EMLSR link (if any) and generate some more UL
 *   packets, which will then be transmitted by the main PHY. However, a MediumSyncDelay timer
 *   is now running on the link where the main PHY is operating, hence transmissions are protected
 *   by an RTS frame. We install a post reception error model on the AP MLD so that all RTS frames
 *   sent by the EMLSR client are not received by the AP MLD. We check that the EMLSR client makes
 *   at most the configured max number of transmission attempts and that another UL data frame is
 *   sent once the MediumSyncDelay timer is expired. We also check that the TX width of the RTS
 *   frames and the UL data frame equal the channel width used by the main PHY.
 * - We check that no issue arises in case an aux PHY sends an RTS frame but the CTS response is
 *   not transmitted successfully. Specifically, we check that the main PHY is completing the
 *   channel switch when the (unsuccessful) reception of the CTS ends and that a new RTS/CTS
 *   exchange is carried out to protect the transmission of the last data frame.
 * - While the main PHY is operating on the same link as an aux PHY (which does not switch
 *   channel), the aux PHY is put in sleep mode as soon as the main PHY starts operating on the
 *   link, stays in sleep mode until the TXOP ends and is resumed from sleep mode right after the
 *   end of the DL/UL TXOP.
 *
 * Also, if the PutAuxPhyToSleep attribute is set to true, it is checked that aux PHYs are in
 * sleep mode a SIFS after receiving the ICF and are still in sleep mode right before receiving
 * a Block Ack frame, and they are resumed from sleep after receiving the Block Ack frame.
 */
class EmlsrUlTxopTest : public EmlsrOperationsTestBase
{
  public:
    /**
     * Parameters for the EMLSR UL TXOP test
     */
    struct Params
    {
        std::set<uint8_t>
            linksToEnableEmlsrOn;       //!< IDs of links on which EMLSR mode should be enabled
        MHz_u channelWidth;             //!< width of the channels used by MLDs
        MHz_u auxPhyChannelWidth;       //!< max width supported by aux PHYs
        Time mediumSyncDuration;        //!< duration of the MediumSyncDelay timer
        uint8_t msdMaxNTxops;           //!< Max number of TXOPs that an EMLSR client is allowed
                                        //!< to attempt to initiate while the MediumSyncDelay
                                        //!< timer is running (zero indicates no limit)
        bool genBackoffIfTxopWithoutTx; //!< whether the backoff should be invoked when the AC gains
                                        //!< a TXOP but it does not transmit any frame
        bool putAuxPhyToSleep;          //!< whether aux PHYs are put to sleep during DL/UL TXOPs
        bool switchMainPhyBackDelayTimeout; //!< whether a SwitchMainPhyBackDelay timer expires
                                            //!< after that the main PHY moved to an aux PHY link
    };

    /**
     * Constructor
     *
     * @param params parameters for the EMLSR UL TXOP test
     */
    EmlsrUlTxopTest(const Params& params);
    ~EmlsrUlTxopTest() override = default;

  protected:
    void DoSetup() override;
    void DoRun() override;
    void Transmit(Ptr<WifiMac> mac,
                  uint8_t phyId,
                  WifiConstPsduMap psduMap,
                  WifiTxVector txVector,
                  double txPowerW) override;

    /**
     * Check that the simulation produced the expected results.
     */
    void CheckResults();

    /**
     * Check that appropriate actions are taken by the EMLSR client when transmitting an RTS
     * frame on the given link.
     *
     * @param mpdu the MPDU carrying the RTS frame
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckRtsFrames(Ptr<const WifiMpdu> mpdu, const WifiTxVector& txVector, uint8_t linkId);

    /**
     * Check that appropriate actions are taken by the EMLSR client when receiving a CTS
     * frame on the given link.
     *
     * @param mpdu the MPDU carrying the CTS frame
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckCtsFrames(Ptr<const WifiMpdu> mpdu, const WifiTxVector& txVector, uint8_t linkId);

    /**
     * Check that appropriate actions are taken when an MLD transmits a PPDU containing
     * QoS data frames on the given link.
     *
     * @param psduMap the PSDU(s) carrying QoS data frames
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckQosFrames(const WifiConstPsduMap& psduMap,
                        const WifiTxVector& txVector,
                        uint8_t linkId);

    /**
     * Check that appropriate actions are taken when an MLD transmits a PPDU containing
     * BlockAck frames on the given link.
     *
     * @param psduMap the PSDU carrying BlockAck frames
     * @param txVector the TXVECTOR used to send the PPDU
     * @param linkId the ID of the given link
     */
    void CheckBlockAck(const WifiConstPsduMap& psduMap,
                       const WifiTxVector& txVector,
                       uint8_t linkId);

  private:
    void StartTraffic() override;

    /**
     * Callback invoked when a new backoff value is generated by the EMLSR client.
     *
     * @param backoff the generated backoff value
     * @param linkId the ID of the link for which the backoff value has been generated
     */
    void BackoffGenerated(uint32_t backoff, uint8_t linkId);

    std::set<uint8_t> m_emlsrLinks; /**< IDs of the links on which EMLSR mode has to be enabled */
    MHz_u m_channelWidth;           //!< width of the channels used by MLDs
    MHz_u m_auxPhyChannelWidth;     //!< max width supported by aux PHYs
    Time m_mediumSyncDuration;      //!< duration of the MediumSyncDelay timer
    uint8_t m_msdMaxNTxops;         //!< Max number of TXOPs that an EMLSR client is allowed
                                    //!< to attempt to initiate while the MediumSyncDelay
                                    //!< timer is running (zero indicates no limit)
    std::optional<uint8_t> m_nonEmlsrLink; //!< ID of the non-EMLSR link (if any)
    Time m_emlsrEnabledTime;              //!< when EMLSR mode has been enabled on all EMLSR clients
    Time m_firstUlPktsGenTime;            //!< generation time of the first two UL packets
    const Time m_unblockMainPhyLinkDelay; //!< delay between the time the first two UL packets are
                                          //!< generated and the time transmissions are unblocked
                                          //!< on the link where the main PHY is operating on
    Time m_lastMsdExpiryTime;             //!< expiry time of the last MediumSyncDelay timer
    bool m_checkBackoffStarted;           //!< whether we are checking the generated backoff values
    std::optional<Time> m_backoffEndTime; //!< expected backoff end time on main PHY link
    Ptr<ListErrorModel> m_errorModel;     ///< error rate model to corrupt packets
    std::size_t m_countQoSframes;         //!< counter for QoS frames
    std::size_t m_countBlockAck;          //!< counter for BlockAck frames
    std::size_t m_countRtsframes;         //!< counter for RTS frames
    bool m_genBackoffIfTxopWithoutTx;     //!< whether the backoff should be invoked when the AC
                                          //!< gains the right to start a TXOP but it does not
                                          //!< transmit any frame
    std::optional<bool> m_corruptCts;     //!< whether the transmitted CTS must be corrupted
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief Check UL OFDMA operations with EMLSR clients.
 *
 * This test considers an AP MLD and an EMLSR client and a non-AP MLD that setup three links with
 * the AP MLD. Once block ack agreements (for TID 0) are established for the UL direction, the
 * AP MLD starts requesting channel access (on all the links) through the Multi-User scheduler.
 * Given that links are idle, AP MLD accesses the channel on all the links and concurrently sends
 * Trigger Frames. When the transmission of the first Trigger Frame is over, a client application
 * on the EMLSR client generates two packets addressed to the AP MLD.
 *
 * It is checked that:
 * - when sending BSRP TF is disabled, the first Trigger Frame sent is an MU-RTS; otherwise, it is
 *   a BSRP Trigger Frame. In both cases, such Trigger Frame acts as an ICF for the EMLSR client
 * - the other Trigger Frames sent concurrently with the ICF only solicit the non-EMLSR client
 *   (AP MLD has blocked transmissions to the EMLSR client upon preparing the first Trigger Frame)
 * - the buffer status reported in QoS Null frames is as expected
 * - the EMLSR client sends a QoS Data frame in a TB PPDU
 *
 * It is also checked that, when sending BSRP TF is enabled and the single protection mechanism is
 * used, the QoS Null frames sent in response to the BSRP TF acting as ICF have a Duration/ID of
 * zero but the EMLSR client does not consider the TXOP ended when the transmission of the QoS Null
 * frame ends (because in this case the ns3::EhtFrameExchangeManager::EarlyTxopEndDetect attribute
 * is set to false) and therefore correctly receives the Basic Trigger Frame sent after a SIFS.
 */
class EmlsrUlOfdmaTest : public EmlsrOperationsTestBase
{
  public:
    /**
     * Constructor
     *
     * @param enableBsrp whether MU scheduler sends BSRP TFs
     * @param protectSingleExchange whether single protection mechanism is used
     */
    EmlsrUlOfdmaTest(bool enableBsrp, bool protectSingleExchange);

  protected:
    void DoSetup() override;
    void DoRun() override;
    void Transmit(Ptr<WifiMac> mac,
                  uint8_t phyId,
                  WifiConstPsduMap psduMap,
                  WifiTxVector txVector,
                  double txPowerW) override;

    /**
     * Check that the simulation produced the expected results.
     */
    void CheckResults();

  private:
    void StartTraffic() override;

    bool m_enableBsrp;            //!< whether MU scheduler sends BSRP TFs
    bool m_protectSingleExchange; //!< whether single protection mechanism is used
    std::size_t m_txPsdusPos;     //!< position in the vector of TX PSDUs of the first ICF
    Time m_startAccessReq; //!< start time of the first AP MLD access request via MU scheduler
    std::optional<uint8_t> m_1stTfLinkId; //!< ID of the link on which the first TF is sent
};

/**
 * @brief Check that AP MLD starts transition delay when expected after a successful ICF exchange
 *
 * This test considers an AP MLD and an associated EMLSR client, both having 3 links. The aux PHYs
 * of the EMLSR client do not switch link and the AP MLD maps DL packets with TID 0 to an aux PHY
 * link, so that the main PHY switches to the aux PHY link when a DL TXOP starts on that link and
 * switches back to the preferred link when the DL TXOP terminates.
 *
 * MEDIUM_IDLE_SINCE_TX_NO_PIFS_RECOVERY_1 scenario:
 * The EMLSR client receives the PHY-RXSTART.indication for the QoS data frame, but it does not
 * decode the frame successfully, thus it immediately switches back to listening operation after
 * the PSDU RX error. The AP MLD sets an ack timer that expires a SIFS + slot + PhyRxHeader after
 * the end of the transmission of the QoS data frame. In this scenario, PIFS recovery is not
 * attempted at ack timeout (because TXOP limit is zero) and the transition delay is shorter than
 * the ack timeout, hence the AP does not start the transition delay
 *
 *                  ┌────┐                         Ack              ┌────┐
 *        ┌───┐     │QoS │ SIFS+slot+PhyRxHeader  Timeout ┌───┐     │QoS │                  aux PHY
 *  AP    │ICF│     │Data│--------------------------│     │ICF│     │Data│                     link
 *  ──────┴───┴┬───┬┴────X────────────────────────────────┴───┴┬───┬┴────┴┬──┬─────────────────────
 *  EMLSR      │CTS│ ▲   │-------------------│                 │CTS│      │BA│
 *  client     └───┘ │     main PHY switches                   └───┘      └──┘
 *                RXSTART  back to preferred link
 *              indication
 *
 *
 * MEDIUM_IDLE_SINCE_TX_NO_PIFS_RECOVERY_2 scenario:
 * The EMLSR client receives the PHY-RXSTART.indication for the QoS data frame, but it does not
 * decode the frame successfully, thus it immediately switches back to listening operation after the
 * PSDU RX error. The AP MLD sets an ack timer that expires a SIFS + slot + PhyRxHeader after the
 * end of the transmission of the QoS data frame. In this scenario, PIFS recovery is not attempted
 * at ack timeout (because TXOP limit is zero) and the transition delay is longer than the ack
 * timeout, hence the AP blocks transmissions to the EMLSR client for the amount of time that summed
 * to the ack timeout yields the transition delay.
 *
 *                  ┌────┐                         Ack   Transition               ┌────┐
 *        ┌───┐     │QoS │ SIFS+slot+PhyRxHeader Timeout  Delay         ┌───┐     │QoS │    aux PHY
 *  AP    │ICF│     │Data│---------------------------│--------│         │ICF│     │Data│       link
 *  ──────┴───┴┬───┬┴────X──────────────────────────────────────────────┴───┴┬───┬┴────┴┬──┬───────
 *  EMLSR      │CTS│ ▲   │------------------------------------│              │CTS│      │BA│
 *  client     └───┘ │           main PHY switches                           └───┘      └──┘
 *                RXSTART      back to preferred link
 *              indication
 *
 *
 * BA_RX_FAILED_NO_PIFS_RECOVERY scenario:
 * The AP MLD receives the PHY-RXSTART.indication for the BlockAck frame, but it does not
 * decode the frame successfully and, given that the TXOP limit is zero, it terminates the TXOP
 * without attempting PIFS recovery. Also, the AP MLD immediately starts the transition delay
 * because the EMLSR client switches back to listening operation as soon as it completes the
 * transmission of the BlockAck frame, given that the contained Duration/ID is zero.
 *
 *                  ┌────┐   Ack   Transition                      ┌────┐
 *        ┌───┐     │QoS │ Timeout  Delay                ┌───┐     │QoS │                   aux PHY
 *  AP    │ICF│     │Data│   │------------------------│  │ICF│     │Data│                      link
 *  ──────┴───┴┬───┬┴────┴┬──X───────────────────────────┴───┴┬───┬┴────┴┬──┬──────────────────────
 *  EMLSR      │CTS│      │BA│------------------------│       │CTS│      │BA│
 *  client     └───┘      └──┘   main PHY switches            └───┘      └──┘
 *                             back to preferred link
 *
 *
 * BA_NO_RXSTART_NO_PIFS_RECOVERY scenario:
 * The AP MLD does not receive the PHY-RXSTART.indication for the BlockAck frame, thus, given that
 * the TXOP limit is zero, it terminates the TXOP without attempting PIFS recovery. When the medium
 * returns idle, the AP MLD starts the transition delay because the EMLSR client switches back to
 * listening operation as soon as it completes the transmission of the BlockAck frame, given that
 * the contained Duration/ID is zero.
 *
 *                  ┌────┐ Ack     Transition                      ┌────┐
 *        ┌───┐     │QoS │ Timeout  Delay                ┌───┐     │QoS │                   aux PHY
 *  AP    │ICF│     │Data│ │ │------------------------│  │ICF│     │Data│                      link
 *  ──────┴───┴┬───┬┴────┴┬X─┬───────────────────────────┴───┴┬───┬┴────┴┬──┬──────────────────────
 *  EMLSR      │CTS│      │BA│------------------------│       │CTS│      │BA│
 *  client     └───┘      └──┘   main PHY switches            └───┘      └──┘
 *                             back to preferred link
 *
 *
 * MEDIUM_IDLE_SINCE_TX_PIFS_RECOVERY_1 scenario:
 * The EMLSR client receives the PHY-RXSTART.indication for the QoS data frame, but it does not
 * decode the frame successfully, thus it immediately switches back to listening operation after
 * the PSDU RX error. The AP MLD sets an ack timer that expires a SIFS + slot + PhyRxHeader after
 * the end of the transmission of the QoS data frame. In this scenario, the TXOP limit is non-zero,
 * thus the AP MLD continues the TXOP at the ack timeout because the medium has been idle in the
 * last PIFS interval; the transition delay is shorter than the ack timeout, hence the AP does not
 * start the transition delay, but it considers the EMLSR client as no longer protected and
 * therefore transmits another ICF to protect the QoS data frame.
 *
 *                                                     Ack
 *                  ┌────┐                          ┌►Timeout ┌────┐
 *        ┌───┐     │QoS │  SIFS+slot+PhyRxHeader   ┌───┐     │QoS │                        aux PHY
 *  AP    │ICF│     │Data│--------------------------│ICF│     │Data│                           link
 *  ──────┴───┴┬───┬┴────X──────────────────────────┴───┴┬───┬┴────┴┬──┬───────────────────────────
 *  EMLSR      │CTS│ ▲   │-------------------│           │CTS│      │BA│
 *  client     └───┘ │     main PHY switches             └───┘      └──┘
 *                RXSTART  back to preferred link
 *              indication
 *
 *
 * MEDIUM_IDLE_SINCE_TX_PIFS_RECOVERY_2 scenario:
 * The EMLSR client receives the PHY-RXSTART.indication for the QoS data frame, but it does not
 * decode the frame successfully, thus it immediately switches back to listening operation after the
 * PSDU RX error. The AP MLD sets an ack timer that expires a SIFS + slot + PhyRxHeader after the
 * end of the transmission of the QoS data frame. In this scenario, the TXOP limit is non-zero,
 * thus the AP MLD continues the TXOP at the ack timeout because the medium has been idle in the
 * last PIFS interval; the transition delay is longer than the ack timeout, hence the AP blocks
 * transmissions to the EMLSR client for the amount of time that summed to the ack timeout yields
 * the transition delay. Therefore, the AP sends a CF-End and terminates the TXOP.
 *
 *                                                   Transition delay
 *                                              Ack ◄┤--------│
 *                  ┌────┐                    Timeout┌───┐                        ┌────┐
 *        ┌───┐     │QoS │ SIFS+slot+PhyRxHeader     │CF-│              ┌───┐     │QoS │    aux PHY
 *  AP    │ICF│     │Data│---------------------------│End│              │ICF│     │Data│       link
 *  ──────┴───┴┬───┬┴────X───────────────────────────┴───┴──────────────┴───┴┬───┬┴────┴┬──┬───────
 *  EMLSR      │CTS│ ▲   │------------------------------------│              │CTS│      │BA│
 *  client     └───┘ │           main PHY switches                           └───┘      └──┘
 *                RXSTART      back to preferred link
 *              indication
 *
 *
 * BA_RX_FAILED_PIFS_RECOVERY scenario:
 * The AP MLD receives the PHY-RXSTART.indication for the BlockAck frame, but it does not
 * decode the frame successfully and, given that the TXOP limit is non-zero, it attempts PIFS
 * recovery. The EMLSR client does not switch back to listening operation because the Duration/ID
 * in the BlockAck is greater than SIFS and waits for SIFS + slot + PHY Header to receive another
 * PPDU. After a PIFS, the AP MLD resumes the TXOP and transmits an ICF (the EMLSR client is no
 * longer considered protected), the EMLSR client detects a PHY header and receives the frame. In
 * this scenario, the EMLSR client does not switch back to listening operation after the first frame
 * exchange and the AP MLD does not start the transition delay.
 *
 *                  ┌────┐                  ┌────┐
 *        ┌───┐     │QoS │    PIFS┌───┐     │QoS │                                          aux PHY
 *  AP    │ICF│     │Data│   │----│ICF│     │Data│                                             link
 *  ──────┴───┴┬───┬┴────┴┬──X────┴───┴┬───┬┴────┴┬──┬─────────────────────────────────────────────
 *  EMLSR      │CTS│      │BA│         │CTS│      │BA│
 *  client     └───┘      └──┘         └───┘      └──┘
 *
 *
 * BA_NO_RXSTART_PIFS_RECOVERY scenario:
 * The AP MLD does not receive the PHY-RXSTART.indication for the BlockAck frame and experiences a
 * BlockAck timeout while the BlockAck frame is being transmitted. Given that the TXOP limit is
 * non-zero and the medium is busy, the AP MLD postpones PIFS recovery until the medium becomes idle
 * (at the end of the BlockAck frame). The EMLSR client does not switch back to listening operation
 * because the Duration/ID in the BlockAck is greater than SIFS and waits for SIFS + slot + PHY
 * Header to receive another PPDU. After a PIFS, the AP MLD resumes the TXOP and transmits an ICF
 * (the EMLSR client is no longer considered protected), the EMLSR client detects a PHY header and
 * receives the frame. In this scenario, the EMLSR client does not switch back to listening
 * operation after the first frame exchange and the AP MLD does not start the transition delay.
 *
 *                  ┌────┐                  ┌────┐
 *        ┌───┐     │QoS │    PIFS┌───┐     │QoS │                                          aux PHY
 *  AP    │ICF│     │Data│   │----│ICF│     │Data│                                             link
 *  ──────┴───┴┬───┬┴────┴┬X─┬────┴───┴┬───┬┴────┴┬──┬─────────────────────────────────────────────
 *  EMLSR      │CTS│      │BA│         │CTS│      │BA│
 *  client     └───┘      └──┘         └───┘      └──┘
 *
 *
 * BA_NO_RXSTART_MEDIUM_BUSY_PIFS_RECOVERY scenario:
 * The AP MLD does not receives the PHY-RXSTART.indication for the BlockAck frame and experiences a
 * BlockAck timeout while the BlockAck frame is being transmitted. Given that the TXOP limit is
 * non-zero and the medium is busy, the AP MLD postpones PIFS recovery until the medium becomes idle
 * (at the end of the BlockAck frame). The EMLSR client does not switch back to listening operation
 * because the Duration/ID in the BlockAck is greater than SIFS and waits for SIFS + slot +
 * aRxPHYStartDelay (20us) to receive another PPDU. After a SIFS, an interfering non-Wi-Fi signal is
 * generated, so that the attempt to recover the TXOP after a PIFS fails. The AP MLD starts the
 * transition delay timer when PIFS recovery fails, while the EMLSR client switches back to
 * listening operation at the end of the SIFS + slot + PHY Header interval.
 *
 *                  ┌────┐     PIFS  Transition delay                              ┌────┐
 *        ┌───┐     │QoS │   │-----│----------------│                    ┌───┐     │QoS │   aux PHY
 *  AP    │ICF│     │Data│             medium busy       AIFS + backoff  │ICF│     │Data│      link
 *  ──────┴───┴┬───┬┴────┴┬X─┬───│/////////////////////│─────────────────┴───┴┬───┬┴────┴┬──┬──────
 *  EMLSR      │CTS│      │BA│SIFS+slot+RxPhyStartD│----------------│         │CTS│      │BA│
 *  client     └───┘      └──┘                      main PHY switches         └───┘      └──┘
 *                                               back to preferred link
 *
 *
 * INVOKE_BACKOFF_PROCEDURE scenario:
 * The AP MLD does not receive the PHY-RXSTART.indication for the BlockAck frame and experiences a
 * BlockAck timeout while the BlockAck frame is being transmitted. Given that the TXOP limit is
 * non-zero and PifsRecovery attribute is false, the AP MLD invokes the backoff procedure to resume
 * the TXOP, starts the transition delay timer for the EMLSR client and removes the EMLSR client
 * from the set of protected stations. The backoff value is computed such that the TXOP is resumed
 * while the main PHY is switching back to the preferred link and the main PHY switch ends before
 * the padding of the next ICF starts, so that the EMLSR client can switch to the aux PHY link
 * during the ICF padding and the frame exchange including the data frame retransmission is carried
 * out in the same TXOP as the first frame exchange.
 *
 *                  ┌────┐                                                      ┌────┐
 *        ┌───┐     │QoS │  │---- transition delay ----│          ┌───────┐     │QoS │      aux PHY
 *  AP    │ICF│     │Data│   │----------- AIFS + backoff ---------│ICF|Pad│     │Data│         link
 *  ──────┴───┴┬───┬┴────┴┬X─┬────────────────────────────────────┴───────┴┬───┬┴────┴┬──┬─────────
 *  EMLSR      │CTS│      │BA│SIFS+slot+RxPhyStartD│----------------│      │CTS│      │BA│
 *  client     └───┘      └──┘                      main PHY switches      └───┘      └──┘
 *                                               back to preferred link
 *
 * INSUFFICIENT_TIME_FOR_CF_END scenario:
 * The AP MLD receives the BlockAck and releases the TXOP after a SIFS because the queue is empty
 * and the remaining TXNAV cannot accommodate CF-End. The AP MLD starts the transition delay when
 * the EMLSR client is expected to stop waiting for another PPDU.
 * The test also checks that the MU-RTS reservation extends past the BlockAck by one surplus.
 *
 * @verbatim
 *                             ┌────┐          TXOP
 *           ┌───┐             │QoS │         release                                      aux PHY
 * AP MLD    │ICF│             │Data│            |         |Transition delay|                 link
 * ──────────┴───┴────┬───┬────┴────┴────┬──┬────┼─────────┼────────────────┴──────────────────────
 * EMLSR              │CTS│              │BA│    |         |
 * client             └───┘              └──┘    |Remaining|
 *                                          |SIFS|  TXNAV  |Client switches back
 * @endverbatim
 *
 * CANCEL_PIFS_RECOVERY scenario:
 * The AP MLD fails to receive the BlockAck and attempts PIFS recovery. Another AC is granted
 * channel access one SIFS after the BlockAck ends, cancelling the pending recovery. The AP MLD
 * starts the transition delay at cancellation and unblocks the EMLSR client when it expires.
 *
 * @verbatim
 *                             ┌────┐     BA RX  AC_VO grant           AP unblocks
 *           ┌───┐             │QoS │     error  Cancel PIFS                |               aux PHY
 * AP MLD    │ICF│             │Data│       |    |---- transition delay ----|                  link
 * ──────────┴───┴────┬───┬────┴────┴────┬──X────┼──────────────────────────┴──────────────────────
 * EMLSR              │CTS│              │BA│    |
 * client             └───┘              └──┘    |
 *                                          |SIFS|
 * @endverbatim
 */
class EmlsrTransitionDelayTest : public EmlsrOperationsTestBase
{
  public:
    /**
     * Enumeration of the tested scenarios.
     */
    enum Scenario : uint8_t
    {
        MEDIUM_IDLE_SINCE_TX_NO_PIFS_RECOVERY_1 = 0,
        MEDIUM_IDLE_SINCE_TX_NO_PIFS_RECOVERY_2,
        BA_RX_FAILED_NO_PIFS_RECOVERY,
        BA_NO_RXSTART_NO_PIFS_RECOVERY,
        MEDIUM_IDLE_SINCE_TX_PIFS_RECOVERY_1,
        MEDIUM_IDLE_SINCE_TX_PIFS_RECOVERY_2,
        BA_RX_FAILED_PIFS_RECOVERY,
        BA_NO_RXSTART_PIFS_RECOVERY,
        BA_NO_RXSTART_MEDIUM_BUSY_PIFS_RECOVERY,
        INVOKE_BACKOFF_PROCEDURE,
        INSUFFICIENT_TIME_FOR_CF_END,
        CANCEL_PIFS_RECOVERY,
        COUNT
    };

    /**
     * Constructor
     *
     * @param scenario the scenario to test
     * @param keepProtectedAttrib the value for the KeepProtectedIfNotResponded attribute (the goal
     *                            is to verify that EMLSR operations are not affected by the value
     *                            of this attribute)
     */
    EmlsrTransitionDelayTest(Scenario scenario, bool keepProtectedAttrib);

  protected:
    void DoSetup() override;
    void DoRun() override;
    void Transmit(Ptr<WifiMac> mac,
                  uint8_t phyId,
                  WifiConstPsduMap psduMap,
                  WifiTxVector txVector,
                  Watt_u txPower) override;

    /// Actions and checks to perform upon the transmission of each frame
    struct Events
    {
        /**
         * Constructor.
         *
         * @param type the frame MAC header type
         * @param f function to perform actions and checks
         */
        Events(WifiMacType type,
               std::function<void(Ptr<const WifiPsdu>, const WifiTxVector&, linkId_t)>&& f = {})
            : hdrType(type),
              func(f)
        {
        }

        WifiMacType hdrType; ///< MAC header type of frame being transmitted
        std::function<void(Ptr<const WifiPsdu>, const WifiTxVector&, linkId_t)>
            func; ///< function to perform actions and checks
    };

    /// Insert elements in the list of expected events (transmitted frames)
    void InsertEvents();

  private:
    const Scenario m_scenario;          ///< the scenario to test
    bool m_keepProtectedAttrib;         ///< the value for the KeepProtectedIfNotResponded attribute
    const linkId_t m_auxPhyLinkId{1};   ///< ID of the aux PHY link the main PHY switches to
    std::list<Events> m_events;         ///< list of events for a test run
    Time m_ackTimeout;                  ///< the time when the ack timeout occurs (if any)
    Time m_txopResumeTime;              ///< the time when the TXOP resumes (for selected cases)
    Time m_surplusDurationId;           ///< the surplus Duration/ID for single exchange protection
    Ptr<ListErrorModel> m_apErrorModel; ///< error rate model to corrupt frames at the AP MLD
    Ptr<ListErrorModel> m_staErrorModel; ///< error rate model to corrupt frames at the EMLSR client
};

/**
 * @ingroup wifi-test
 * @ingroup tests
 *
 * @brief wifi EMLSR suite to test basic frame exchanges.
 */
class WifiEmlsrBasicExchangesTestSuite : public TestSuite
{
  public:
    WifiEmlsrBasicExchangesTestSuite();
};

#endif /* WIFI_EMLSR_BASIC_EXCHANGES_TEST_H */
