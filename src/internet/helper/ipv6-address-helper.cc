/*
 * Copyright (c) 2008-2009 Strasbourg University
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Sebastien Vincent <vincent@clarinet.u-strasbg.fr>
 */

#include "ipv6-address-helper.h"

#include "ns3/assert.h"
#include "ns3/ipv6.h"
#include "ns3/log.h"
#include "ns3/loopback-net-device.h"
#include "ns3/mac16-address.h"
#include "ns3/mac48-address.h"
#include "ns3/mac64-address.h"
#include "ns3/net-device-queue-interface.h"
#include "ns3/net-device.h"
#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simulation-singleton.h"
#include "ns3/traffic-control-helper.h"
#include "ns3/traffic-control-layer.h"

#include <iterator>
#include <map>
#include <utility>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("Ipv6AddressHelper");

/**
 * @ingroup address
 *
 * @brief IPv6 allocated address checker
 *
 * This class helps tracking allocated IPv6 addresses, ensuring that
 * no duplication arises.
 *
 * For testing purposes, or if a duplication is explicitly wanted,
 * it is possible to disable the fatal errors by using `AllowDuplicates`.
 */
class Ipv6AddressDuplicateChecker
{
  public:
    /**
     * @brief Add the IPv6 address to the allocated ranges
     *
     * Typically, this is used by external address allocators that want
     * to make use of this class's ability to track duplicates.
     *
     * @param addr The IPv6 address to be added
     * @returns true on success
     */
    bool AddAllocated(const Ipv6Address& addr);

    /**
     * @brief Check whether an IPv6 address is allocated
     *
     * @param addr The IPv6 address to be checked
     * @returns true if the address is already allocated
     */
    bool IsAddressAllocated(const Ipv6Address& addr);

    /**
     * @brief Used to turn off fatal errors and assertions, for testing or special cases
     * @param allow allow duplicates
     */
    void AllowDuplicates(bool allow = true);

  private:
    std::map<Ipv6Address, Ipv6Address> m_entries; //!< allocated ranges, keyed by lowest address
    bool m_allowDuplicates{false};                //!< allow duplicates (if true)
};

bool
Ipv6AddressDuplicateChecker::AddAllocated(const Ipv6Address& address)
{
    NS_LOG_FUNCTION(this << address);

    auto areAdjacent = [](Ipv6Address lower, Ipv6Address higher) {
        uint8_t bytes[16];
        lower.GetBytes(bytes);
        for (int i = 15; i >= 0; --i)
        {
            if (++bytes[i] != 0)
            {
                return Ipv6Address(bytes) == higher;
            }
        }
        return false;
    };

    auto next = m_entries.lower_bound(address);
    auto previous = next == m_entries.begin() ? m_entries.end() : std::prev(next);

    if ((next != m_entries.end() && next->first == address) ||
        (previous != m_entries.end() && address <= previous->second))
    {
        NS_LOG_LOGIC("Ipv6AddressDuplicateChecker::Add(): Address Collision: " << address);
        if (!m_allowDuplicates)
        {
            NS_FATAL_ERROR("Ipv6AddressDuplicateChecker::Add(): Address Collision: " << address);
        }
        return false;
    }

    bool appendToPrevious = previous != m_entries.end() && areAdjacent(previous->second, address);
    bool prependToNext = next != m_entries.end() && areAdjacent(address, next->first);

    if (appendToPrevious && prependToNext)
    {
        // the address fills the gap between two blocks, merge them
        previous->second = next->second;
        m_entries.erase(next);
    }
    else if (appendToPrevious)
    {
        // add the address at the end of an existing block
        previous->second = address;
    }
    else if (prependToNext)
    {
        // add the address at the start of an existing block
        auto hint = std::next(next);
        auto node = m_entries.extract(next);
        node.key() = address;
        m_entries.insert(hint, std::move(node));
    }
    else
    {
        // the address does not belong to any existing block
        m_entries.emplace_hint(next, address, address);
    }
    return true;
}

bool
Ipv6AddressDuplicateChecker::IsAddressAllocated(const Ipv6Address& address)
{
    NS_LOG_FUNCTION(this << address);

    auto next = m_entries.upper_bound(address);
    if (next != m_entries.begin() && std::prev(next)->second >= address)
    {
        NS_LOG_LOGIC(
            "Ipv6AddressDuplicateChecker::IsAddressAllocated(): Address is already allocated: "
            << address);
        return true;
    }
    return false;
}

void
Ipv6AddressDuplicateChecker::AllowDuplicates(bool allow)
{
    NS_LOG_FUNCTION(this << allow);
    m_allowDuplicates = allow;
}

Ipv6AddressHelper::Ipv6AddressHelper()
{
    NS_LOG_FUNCTION(this);
    m_network = Ipv6Address("2001:db8::");
    m_prefix = 32;
    m_address = Ipv6Address("::1");
    m_base = m_address;
}

Ipv6AddressHelper::Ipv6AddressHelper(Ipv6Address network, Ipv6Prefix prefix, Ipv6Address base)
{
    NS_LOG_FUNCTION(this << network << prefix << base);

    m_network = network;
    m_prefix = prefix;
    m_address = base;
    m_base = base;

    NS_ASSERT_MSG(m_network == network.CombinePrefix(prefix),
                  "Ipv6AddressHelper: network address and prefix mismatch: " << m_network << " "
                                                                             << m_prefix);

    NS_ASSERT_MSG(base.CombinePrefix(prefix) == Ipv6Address::GetZero(),
                  "Ipv6AddressHelper: base address and prefix mismatch: " << base << " "
                                                                          << m_prefix);
}

void
Ipv6AddressHelper::SetBase(Ipv6Address network, Ipv6Prefix prefix, Ipv6Address base)
{
    NS_LOG_FUNCTION(this << network << prefix << base);

    m_network = network;
    m_prefix = prefix;
    m_address = base;
    m_base = base;

    NS_ASSERT_MSG(m_network == network.CombinePrefix(prefix),
                  "Ipv6AddressHelper::SetBase(): network address and prefix mismatch: "
                      << m_network << " " << m_prefix);

    NS_ASSERT_MSG(base.CombinePrefix(prefix) == Ipv6Address::GetZero(),
                  "Ipv6AddressHelper::SetBase(): base address and prefix mismatch: " << base << " "
                                                                                     << m_prefix);
}

Ipv6Address
Ipv6AddressHelper::NewAddress(Address addr)
{
    NS_LOG_FUNCTION(this << addr);

    Ipv6Address address = Ipv6Address::MakeAutoconfiguredAddress(addr, m_network);
    SimulationSingleton<Ipv6AddressDuplicateChecker>::Get()->AddAllocated(address);
    return address;
}

Ipv6Address
Ipv6AddressHelper::NewAddress()
{
    NS_LOG_FUNCTION(this);
    //
    // The way this is expected to be used is that an address and network number
    // are initialized, and then NewAddress() is called repeatedly to allocate and
    // get new addresses on a given subnet.  The client will expect that the first
    // address she gets back is the one she used to initialize the generator with.
    // This implies that this operation is a post-increment.

    uint8_t netBuf[16];
    uint8_t hostBuf[16];
    uint8_t addrBuf[16];
    m_network.GetBytes(netBuf);
    m_address.GetBytes(hostBuf);

    NS_ASSERT_MSG(m_address.CombinePrefix(m_prefix) == Ipv6Address::GetZero(),
                  "Ipv6AddressHelper::NewAddress(): Too many hosts in the network: "
                      << m_address << " " << m_prefix);

    for (uint8_t i = 0; i < 16; i++)
    {
        addrBuf[i] = netBuf[i] | hostBuf[i];
    }

    auto addr = Ipv6Address(addrBuf);

    // Remember: hostBuf[15] is the Least Significant Byte.
    uint16_t sum;
    sum = static_cast<uint16_t>(hostBuf[15]) + 1;
    hostBuf[15] += 1;
    for (uint8_t index = 0; index < 15; index++)
    {
        if (sum > hostBuf[15 - index])
        {
            sum = static_cast<uint16_t>(hostBuf[14 - index]) + 1;
            hostBuf[14 - index] += 1;
        }
        else
        {
            break;
        }
    }
    m_address = Ipv6Address(hostBuf);

    SimulationSingleton<Ipv6AddressDuplicateChecker>::Get()->AddAllocated(addr);
    return addr;
}

void
Ipv6AddressHelper::NewNetwork()
{
    NS_LOG_FUNCTION(this);

    uint8_t netBuf[16];
    uint8_t addBuf[16];
    m_network.GetBytes(netBuf);

    // A zero-length routing prefix uses the same subnet boundary as /64.
    uint8_t prefixLength = m_prefix.GetPrefixLength() == 0 ? 64 : m_prefix.GetPrefixLength();
    uint8_t prefixIndex = (prefixLength - 1) / 8;
    uint8_t prefixPosition = (8 - (prefixLength % 8)) % 8;

    for (uint8_t index = 0; index < 16; index++)
    {
        addBuf[index] = 0;
        if (index == prefixIndex)
        {
            addBuf[index] = (1 << prefixPosition);
        }
    }

    uint16_t sum[16];
    for (uint8_t index = 0; index < 16; index++)
    {
        sum[index] = static_cast<uint16_t>(netBuf[index]) + static_cast<uint16_t>(addBuf[index]);
        netBuf[index] += addBuf[index];
    }

    for (uint8_t index = 0; index < 15; index++)
    {
        if (sum[15 - index] > netBuf[15 - index])
        {
            sum[14 - index] = static_cast<uint16_t>(netBuf[14 - index]) + 1;
            netBuf[14 - index] += 1;
        }
    }

    m_network = Ipv6Address(netBuf);
    m_address = m_base;
}

Ipv6InterfaceContainer
Ipv6AddressHelper::Assign(const NetDeviceContainer& c)
{
    NS_LOG_FUNCTION(this);
    std::vector<bool> withConfiguration(c.GetN(), true);
    return Assign(c, withConfiguration);
}

Ipv6InterfaceContainer
Ipv6AddressHelper::Assign(const NetDeviceContainer& c, std::vector<bool> withConfiguration)
{
    NS_LOG_FUNCTION(this);
    std::vector<bool> onLink(c.GetN(), true);
    return Assign(c, withConfiguration, onLink);
}

Ipv6InterfaceContainer
Ipv6AddressHelper::Assign(const NetDeviceContainer& c,
                          std::vector<bool> withConfiguration,
                          std::vector<bool> onLink)
{
    NS_LOG_FUNCTION(this);
    Ipv6InterfaceContainer retval;
    for (uint32_t i = 0; i < c.GetN(); ++i)
    {
        Ptr<NetDevice> device = c.Get(i);

        Ptr<Node> node = device->GetNode();
        NS_ASSERT_MSG(node, "Ipv6AddressHelper::Allocate (): Bad node");

        Ptr<Ipv6> ipv6 = node->GetObject<Ipv6>();
        NS_ASSERT_MSG(ipv6, "Ipv6AddressHelper::Allocate (): Bad ipv6");

        int32_t ifIndex = ipv6->GetInterfaceForDevice(device);
        if (ifIndex == -1)
        {
            ifIndex = ipv6->AddInterface(device);
        }
        NS_ASSERT_MSG(ifIndex >= 0,
                      "Ipv6AddressHelper::Allocate (): "
                      "Interface index not found");

        // the first round is to make sure that the interface is set up, including its link-local
        // addresses.
        ipv6->SetUp(ifIndex);

        ipv6->SetMetric(ifIndex, 1);

        if (withConfiguration.at(i))
        {
            Ipv6InterfaceAddress ipv6Addr = Ipv6InterfaceAddress(NewAddress(device->GetAddress()),
                                                                 Ipv6Prefix(64),
                                                                 onLink.at(i));
            ipv6->AddAddress(ifIndex, ipv6Addr, onLink.at(i));
        }

        ipv6->SetUp(ifIndex);
        retval.Add(ipv6, ifIndex);

        // Install the default traffic control configuration if the traffic
        // control layer has been aggregated, if this is not
        // a loopback interface, and there is no queue disc installed already
        Ptr<TrafficControlLayer> tc = node->GetObject<TrafficControlLayer>();
        if (tc && !DynamicCast<LoopbackNetDevice>(device) && !tc->GetRootQueueDiscOnDevice(device))
        {
            Ptr<NetDeviceQueueInterface> ndqi = device->GetObject<NetDeviceQueueInterface>();
            // It is useless to install a queue disc if the device has no
            // NetDeviceQueueInterface attached: the device queue is never
            // stopped and every packet enqueued in the queue disc is
            // immediately dequeued, hence there will never be backlog
            if (ndqi)
            {
                std::size_t nTxQueues = ndqi->GetNTxQueues();
                NS_LOG_LOGIC("Installing default traffic control configuration ("
                             << nTxQueues << " device queue(s))");
                TrafficControlHelper tcHelper = TrafficControlHelper::Default(nTxQueues);
                tcHelper.Install(device);
            }
        }
    }
    return retval;
}

// Helper API that is redundant with Assign (c, false);
Ipv6InterfaceContainer
Ipv6AddressHelper::AssignWithoutAddress(const NetDeviceContainer& c)
{
    NS_LOG_FUNCTION(this);
    std::vector<bool> withConfiguration(c.GetN(), false);
    return Assign(c, withConfiguration);
}

Ipv6InterfaceContainer
Ipv6AddressHelper::AssignWithoutOnLink(const NetDeviceContainer& c)
{
    NS_LOG_FUNCTION(this);

    std::vector<bool> withConfiguration(c.GetN(), true);
    std::vector<bool> onLink(c.GetN(), false);

    return Assign(c, withConfiguration, onLink);
}

void
Ipv6AddressHelper::AllowDuplicates(bool allow)
{
    SimulationSingleton<Ipv6AddressDuplicateChecker>::Get()->AllowDuplicates(allow);
}

bool
Ipv6AddressHelper::IsAddressAllocated(const Ipv6Address& address)
{
    return SimulationSingleton<Ipv6AddressDuplicateChecker>::Get()->IsAddressAllocated(address);
}

bool
Ipv6AddressHelper::AddAllocated(const Ipv6Address& address)
{
    return SimulationSingleton<Ipv6AddressDuplicateChecker>::Get()->AddAllocated(address);
}

} /* namespace ns3 */
