/*
 * Copyright (c) 2024 DERONNE SOFTWARE ENGINEERING
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sébastien Deronne <sebastien.deronne@gmail.com>
 */

#include "uhr-frame-exchange-manager.h"

#include "ns3/mgt-action-headers.h"

#undef NS_LOG_APPEND_CONTEXT
#define NS_LOG_APPEND_CONTEXT WIFI_FEM_NS_LOG_APPEND_CONTEXT

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("UhrFrameExchangeManager");

NS_OBJECT_ENSURE_REGISTERED(UhrFrameExchangeManager);

TypeId
UhrFrameExchangeManager::GetTypeId()
{
    static TypeId tid = TypeId("ns3::UhrFrameExchangeManager")
                            .SetParent<EhtFrameExchangeManager>()
                            .AddConstructor<UhrFrameExchangeManager>()
                            .SetGroupName("Wifi");
    return tid;
}

UhrFrameExchangeManager::UhrFrameExchangeManager()
{
    NS_LOG_FUNCTION(this);
}

UhrFrameExchangeManager::~UhrFrameExchangeManager()
{
    NS_LOG_FUNCTION_NOARGS();
}

Ptr<WifiMpdu>
UhrFrameExchangeManager::EnqueueUhrLinkReconfig(Mac48Address dest,
                                                uint8_t action,
                                                const UhrLinkReconfigFrame& frame)
{
    NS_LOG_FUNCTION(this << dest << action);

    WifiMacHeader hdr;
    hdr.SetType(WIFI_MAC_MGT_ACTION);
    hdr.SetAddr1(dest);
    hdr.SetAddr2(m_self);
    hdr.SetAddr3(m_bssid);
    hdr.SetDsNotTo();
    hdr.SetDsNotFrom();

    const auto sequence = m_txMiddle->GetNextSequenceNumberFor(&hdr);
    hdr.SetSequenceNumber(sequence);

    WifiActionHeader actionHdr;
    WifiActionHeader::ActionValue actionVal;
    actionVal.protectedUhrAction = static_cast<WifiActionHeader::ProtectedUhrActionValue>(action);
    actionHdr.SetAction(WifiActionHeader::PROTECTED_UHR, actionVal);

    return std::visit(
        [this, &hdr, &actionHdr](auto&& frame) {
            return m_mac->EnqueueMgt(hdr, {frame, actionHdr}, m_linkId);
        },
        frame);
}

} // namespace ns3
