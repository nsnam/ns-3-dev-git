/*
 * Copyright (c) 2020 Universita' degli Studi di Napoli Federico II
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Stefano Avallone <stavallo@unina.it>
 */

#ifndef QOS_FRAME_EXCHANGE_MANAGER_H
#define QOS_FRAME_EXCHANGE_MANAGER_H

#include "frame-exchange-manager.h"

#include "ns3/wifi-export.h"

#include <optional>

namespace ns3
{

/**
 * @ingroup wifi
 *
 * QosFrameExchangeManager handles the frame exchange sequences
 * for QoS stations.
 * Note that Basic Block Ack is not supported.
 */
class WIFI_EXPORT QosFrameExchangeManager : public FrameExchangeManager
{
  public:
    /**
     * @brief Get the type ID.
     * @return the object TypeId
     */
    static TypeId GetTypeId();
    QosFrameExchangeManager();
    ~QosFrameExchangeManager() override;

    /**
     * Request the FrameExchangeManager to start a frame exchange sequence. This function is not
     * expected to be overridden. If needed, the StartFrameExchange function shall be overridden.
     *
     * @param edca the channel access function that gained channel access
     * @param allowedWidth the allowed width for the frame exchange sequence
     * @return true if a frame exchange sequence was started, false otherwise
     */
    bool StartTransmission(Ptr<Txop> edca, MHz_u allowedWidth) final;

    /**
     * Recompute the protection and acknowledgment methods to use if the given MPDU
     * is added to the frame being built (as described by the given TX parameters)
     * and check whether the duration of the frame exchange sequence (including
     * protection and acknowledgment) does not exceed the given available time.
     * The protection and acknowledgment methods held by the given TX parameters are
     * only updated if the given MPDU can be added.
     *
     * @param mpdu the MPDU to add to the frame being built
     * @param txParams the TX parameters describing the frame being built
     * @param availableTime the time limit (if any) on the frame exchange sequence
     * @return true if the given MPDU can be added to the frame being built
     */
    bool TryAddMpdu(Ptr<const WifiMpdu> mpdu,
                    WifiTxParameters& txParams,
                    const std::optional<Time>& availableTime) const;

    /**
     * Check whether the given MPDU can be added to the frame being built (as described
     * by the given TX parameters) without violating the given constraint on the
     * PPDU transmission duration.
     *
     * @param mpdu the MPDU to add to the frame being built
     * @param txParams the TX parameters describing the frame being built
     * @param ppduDurationLimit the time limit (if any) on the PPDU transmission duration
     * @return true if the given MPDU can be added to the frame being built
     */
    virtual bool IsWithinLimitsIfAddMpdu(Ptr<const WifiMpdu> mpdu,
                                         const WifiTxParameters& txParams,
                                         const std::optional<Time>& ppduDurationLimit) const;

    /**
     * Check whether the transmission time of the frame being built (as described
     * by the given TX parameters) does not exceed the given PPDU duration limit
     * if the size of the PSDU addressed to the given receiver becomes
     * <i>ppduPayloadSize</i>. Also check that the PSDU size does not exceed the
     * max PSDU size for the modulation class being used.
     *
     * @param ppduPayloadSize the new PSDU size
     * @param receiver the MAC address of the receiver of the PSDU
     * @param txParams the TX parameters describing the frame being built
     * @param ppduDurationLimit the limit (if any) on the PPDU duration
     * @return true if the constraints on the PPDU duration limit and the maximum PSDU size are met
     */
    virtual bool IsWithinSizeAndTimeLimits(uint32_t ppduPayloadSize,
                                           Mac48Address receiver,
                                           const WifiTxParameters& txParams,
                                           const std::optional<Time>& ppduDurationLimit) const;

    /**
     * Create an alias of the given MPDU for transmission by this Frame Exchange Manager.
     * This is required by 11be MLDs to support translation of MAC addresses. For single
     * link devices, the given MPDU is simply returned.
     *
     * @param mpdu the given MPDU
     * @return the alias of the given MPDU for transmission on this link
     */
    virtual Ptr<WifiMpdu> CreateAliasIfNeeded(Ptr<WifiMpdu> mpdu) const;

    /**
     * @return the TXOP holder (if any)
     */
    std::optional<Mac48Address> GetTxopHolder() const;

  protected:
    void DoDispose() override;

    void ReceiveMpdu(Ptr<const WifiMpdu> mpdu,
                     RxSignalInfo rxSignalInfo,
                     const WifiTxVector& txVector,
                     bool inAmpdu) override;
    void PreProcessFrame(Ptr<const WifiPsdu> psdu, const WifiTxVector& txVector) override;
    void PostProcessFrame(Ptr<const WifiPsdu> psdu, const WifiTxVector& txVector) override;
    void NavResetTimeout() override;
    void Reset() override;
    void UpdateNav(const WifiMacHeader& hdr,
                   const WifiTxVector& txVector,
                   const Time& surplus = Time{0}) override;
    Time GetFrameDurationId(const WifiMacHeader& header,
                            uint32_t size,
                            const WifiTxParameters& txParams,
                            Ptr<Packet> fragmentedPacket) const override;
    Time GetRtsDurationId(const WifiTxVector& rtsTxVector,
                          Time txDuration,
                          Time response) const override;
    Time GetCtsToSelfDurationId(const WifiTxVector& ctsTxVector,
                                Time txDuration,
                                Time response) const override;
    void TransmissionSucceeded() override;
    void TransmissionFailed(bool forceCurrentCw = false) override;
    void NotifyChannelReleased(ChannelReleaseReason reason) override;
    void ForwardMpduDown(Ptr<WifiMpdu> mpdu, WifiTxVector& txVector) override;
    void ReceivedMacHdr(const WifiMacHeader& macHdr,
                        const WifiTxVector& txVector,
                        Time psduDuration) override;
    void NotifyProtectionCompleted() override;

    /**
     * Request the FrameExchangeManager to start a frame exchange sequence by using the EDCAF
     * that got channel access.
     *
     * @return true if a frame exchange sequence was started, false otherwise
     */
    bool StartTransmission();

    /**
     * This method is intended to be called when this device is the TXOP holder and returns the
     * amount of time that can be used to transmit within the TXOP. If a receiver is specified,
     * this function returns the amount of time that can be used to transmit to the given receiver.
     *
     * @param receiver the (MLD or link) MAC address of the receiver
     * @return the amount of time that can be used to transmit
     */
    WifiAvailTime GetAvailTxopTime(
        const std::optional<Mac48Address>& receiver = std::nullopt) const;

    /**
     * Start a frame exchange (including protection frames and acknowledgment frames
     * as needed).
     *
     * @return true if a frame exchange is started, false otherwise
     */
    virtual bool StartFrameExchange();

    /**
     * Perform a PIFS recovery as a response to transmission failure within a TXOP.
     * If the carrier sense indicates that the medium is idle, continue the TXOP.
     * Otherwise, release the channel.
     *
     * @param forceCurrentCw whether to force the contention window to stay equal to the current
     *                       value if PIFs recovery fails (normally, contention window is updated)
     */
    void PifsRecovery(bool forceCurrentCw);

    /**
     * Notify that the ongoing TXOP is being resumed after PIFS recovery.
     */
    virtual void NotifyTxopResumedUponPifsRecovery();

    /**
     * Handle the given STA (that did not respond) when the ongoing TXOP is being resumed after PIFS
     * recovery.
     *
     * @param address the MAC address  of the given STA
     */
    virtual void HandleStaOnTxopResumedUponPifsRecovery(Mac48Address address);

    /**
     * Notify that backoff procedure has been invoked after a TX failure.
     */
    virtual void NotifyBackoffInvokedAfterTxFailure();

    /**
     * Handle the given STA (that did not respond) when the backoff procedure has been invoked after
     * a TX failure.
     *
     * @param address the MAC address  of the given STA
     */
    virtual void HandleStaOnBackoffInvokedAfterTxFailure(Mac48Address address);

    /**
     * Send a CF-End frame to indicate the completion of the TXOP, provided that
     * the remaining duration is long enough to transmit this frame.
     *
     * @return true if a CF-End frame was sent, false otherwise
     */
    virtual bool SendCfEndIfNeeded();

    /**
     * Determine the holder of the TXOP, if possible, based on the received frame
     *
     * @param hdr the MAC header of an MPDU included in the received PSDU
     * @param txVector TX vector of the received PSDU
     * @return the holder of the TXOP, if one was found
     */
    virtual std::optional<Mac48Address> FindTxopHolder(const WifiMacHeader& hdr,
                                                       const WifiTxVector& txVector);

    /**
     * Clear the TXOP holder if the NAV counted down to zero (includes the case of NAV reset).
     */
    virtual void ClearTxopHolderIfNeeded();

    /**
     * Record the value the TXNAV will be set to if the transmission of the given MPDU is
     * successful. The TXNAV is actually set to this value by calling the UpdateTxNav function.
     *
     * @param mpdu the MPDU being sent
     * @param txDuration the TX duration of the MPDU
     */
    void SetTxNavIfAcked(Ptr<const WifiMpdu> mpdu, const Time& txDuration);

    /**
     * This method is called to update the TXNAV to the recorded value when a transmission made by a
     * TXOP holder is successful.
     */
    void UpdateTxNav();

    /// @return the TXNAV
    Time GetTxNav() const;

    /**
     * Get the value for the Duration/ID field of a frame sent by a QoS STA that is the TXOP holder.
     *
     * @param singleDurationId the Duration/ID value to use in case of single protection settings
     * @param txDuration the TX duration of the frame for which the Duration/ID value is computed
     * @return the value for the Duration/ID field
     */
    Time GetQosDurationId(const Time& singleDurationId, const Time& txDuration) const;

    Ptr<QosTxop> m_edca;                      //!< the EDCAF that gained channel access
    std::optional<Mac48Address> m_txopHolder; //!< MAC address of the TXOP holder
    bool m_setQosQueueSize;                   /**< whether to set the Queue Size subfield of the
                                                   QoS Control field of QoS data frames */
    bool m_protectSingleExchange; /**< true if the Duration/ID field in frames establishing
                                     protection only covers the immediate frame exchange instead of
                                     rest of the TXOP limit when the latter is non-zero */
    Time m_singleExchangeProtectionSurplus; /**< additional time to protect beyond end of the
                                               immediate frame exchange in case of non-zero TXOP
                                               limit when a single frame exchange is protected */
    bool m_keepProtectedIfNotResponded; /**< whether a STA is assumed to be still protected even if
                                             it did not reply to a frame requiring acknowledgment */

  private:
    /**
     * Set the TXOP holder, if needed, based on the received frame
     *
     * @param hdr the MAC header of the received PSDU
     * @param txVector TX vector of the received PSDU
     */
    void SetTxopHolder(const WifiMacHeader& hdr, const WifiTxVector& txVector);

    /**
     * Handle recovery after a QoS transmission failure. If PIFS recovery is allowed and the
     * medium is busy, resume recovery when the medium is expected to become idle.
     *
     * @param forceCurrentCw whether to leave the contention window unchanged
     */
    void RecoverFromTransmissionFailure(bool forceCurrentCw);

    /**
     * Cancel the PIFS recovery event (if any) and have the EDCAF attempting PIFS recovery (if any)
     * release the channel.
     */
    void CancelPifsRecovery();

    bool m_initialFrame;            //!< true if transmitting the initial frame of a TXOP
    bool m_pifsRecovery;            //!< true if performing a PIFS recovery after failure
    EventId m_pifsRecoveryEvent;    //!< event associated with an attempt of PIFS recovery
    EventId m_delayedTxFailedEvent; //!< event scheduled when PIFS recovery can be attempted but
                                    //!< the start of the PIFS period must be delayed
    Ptr<Txop> m_edcaBackingOff;     //!< channel access function that invoked backoff during TXOP
    Time m_txNav;                   //!< the TXNAV timer
    std::optional<Time> m_txNavIfAcked; //!< the value the TXNAV timer must be set to
                                        //!< when the transmitted frame is acknowledged
};

} // namespace ns3

#endif /* QOS_FRAME_EXCHANGE_MANAGER_H */
