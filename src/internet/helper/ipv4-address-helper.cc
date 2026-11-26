/*
 * Copyright (c) 2008 University of Washington
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ipv4-address-helper.h"

#include "ns3/assert.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/loopback-net-device.h"
#include "ns3/net-device-queue-interface.h"
#include "ns3/net-device.h"
#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simulation-singleton.h"
#include "ns3/simulator.h"
#include "ns3/traffic-control-helper.h"
#include "ns3/traffic-control-layer.h"

#include <iterator>
#include <map>
#include <utility>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("Ipv4AddressHelper");

/**
 * @ingroup address
 *
 * @brief IPv4 allocated address checker
 *
 * This class helps tracking allocated IPv4 addresses, ensuring that
 * no duplication arises.
 *
 * For testing purposes, or if a duplication is explicitly wanted,
 * it is possible to disable the fatal errors by using `AllowDuplicates`.
 */
class Ipv4AddressDuplicateChecker
{
  public:
    /**
     * @brief Add the Ipv4Address to the list of IPv4 entries
     *
     * Typically, this is used by external address allocators that want
     * to make use of this class's ability to track duplicates.
     *
     * @param addr The Ipv4Address to be added to the list of Ipv4 entries
     * @returns true on success
     */
    bool AddAllocated(const Ipv4Address& addr);

    /**
     * @brief Check the Ipv4Address allocation in the list of IPv4 entries
     *
     * @param addr The Ipv4Address to be checked in the list of Ipv4 entries
     * @returns true if the address is already allocated
     */
    bool IsAddressAllocated(const Ipv4Address& addr);

    /**
     * @brief Used to turn off fatal errors and assertions, for testing or special cases
     * @param allow allow duplicates
     */
    void AllowDuplicates(bool allow = true);

  private:
    std::map<uint32_t, uint32_t> m_entries; //!< allocated ranges, keyed by their lowest address
    bool m_allowDuplicates{false};          //!< allow duplicates (if true)
};

bool
Ipv4AddressDuplicateChecker::AddAllocated(const Ipv4Address& address)
{
    NS_LOG_FUNCTION(this << address);

    uint32_t addr = address.Get();

    NS_ABORT_MSG_UNLESS(
        addr,
        "Ipv4AddressDuplicateChecker::Add(): Allocating the broadcast address is not a good idea");

    auto next = m_entries.lower_bound(addr);
    auto previous = next == m_entries.begin() ? m_entries.end() : std::prev(next);

    if ((next != m_entries.end() && next->first == addr) ||
        (previous != m_entries.end() && addr <= previous->second))
    {
        NS_LOG_LOGIC(
            "Ipv4AddressDuplicateChecker::Add(): Address Collision: " << Ipv4Address(addr));
        if (!m_allowDuplicates)
        {
            NS_FATAL_ERROR(
                "Ipv4AddressDuplicateChecker::Add(): Address Collision: " << Ipv4Address(addr));
        }
        return false;
    }

    bool appendToPrevious = previous != m_entries.end() && addr == previous->second + 1;
    bool prependToNext = next != m_entries.end() && next->first == addr + 1;

    if (appendToPrevious && prependToNext)
    {
        // the address fills the gap between two blocks, merge them
        previous->second = next->second;
        m_entries.erase(next);
    }
    else if (appendToPrevious)
    {
        // add the address at the end of an existing block
        previous->second = addr;
    }
    else if (prependToNext)
    {
        // add the address at the start of an existing block
        auto hint = std::next(next);
        auto node = m_entries.extract(next);
        node.key() = addr;
        m_entries.insert(hint, std::move(node));
    }
    else
    {
        // the address does not belong to any existing block
        m_entries.emplace_hint(next, addr, addr);
    }
    return true;
}

bool
Ipv4AddressDuplicateChecker::IsAddressAllocated(const Ipv4Address& address)
{
    NS_LOG_FUNCTION(this << address);

    uint32_t addr = address.Get();

    NS_ABORT_MSG_UNLESS(addr,
                        "Ipv4AddressDuplicateChecker::IsAddressAllocated(): Don't check for the "
                        "broadcast address...");

    auto next = m_entries.upper_bound(addr);
    if (next != m_entries.begin() && std::prev(next)->second >= addr)
    {
        NS_LOG_LOGIC(
            "Ipv4AddressDuplicateChecker::IsAddressAllocated(): Address is already allocated: "
            << Ipv4Address(addr));
        return true;
    }
    return false;
}

void
Ipv4AddressDuplicateChecker::AllowDuplicates(bool allow)
{
    NS_LOG_FUNCTION(this << allow);
    m_allowDuplicates = allow;
}

Ipv4AddressHelper::Ipv4AddressHelper()
{
    NS_LOG_FUNCTION_NOARGS();

    //
    // Set the default values to an illegal state.  Do this so the client is
    // forced to think at least briefly about what addresses get used and what
    // is going on here.
    //
    m_network = 0xffffffff;
    m_mask = 0;
    m_address = 0xffffffff;
    m_base = 0xffffffff;
    m_shift = 0;
    m_max = 0xffffffff;
}

Ipv4AddressHelper::Ipv4AddressHelper(const Ipv4Address network,
                                     const Ipv4Mask mask,
                                     const Ipv4Address address)
{
    NS_LOG_FUNCTION_NOARGS();
    SetBase(network, mask, address);
}

void
Ipv4AddressHelper::SetBase(const Ipv4Address network,
                           const Ipv4Mask mask,
                           const Ipv4Address address)
{
    NS_LOG_FUNCTION_NOARGS();

    m_network = network.Get();
    m_mask = mask.Get();
    m_base = m_address = address.Get();

    //
    // Some quick reasonableness testing.
    //
    NS_ASSERT_MSG((m_network & ~m_mask) == 0,
                  "Ipv4AddressHelper::SetBase(): Inconsistent network and mask");

    //
    // Figure out how much to shift network numbers to get them aligned, and what
    // the maximum allowed address is with respect to the current mask.
    //
    m_shift = NumAddressBits(m_mask);

    NS_ASSERT_MSG(m_shift > 0 && m_shift < 32,
                  "Ipv4AddressHelper::SetBase(): Unsupported IPv4 mask");
    m_max = (1u << m_shift) - 2;

    //
    // Shift the network down into the normalized position.
    //
    m_network >>= m_shift;

    NS_LOG_LOGIC("m_network == " << m_network);
    NS_LOG_LOGIC("m_mask == " << m_mask);
    NS_LOG_LOGIC("m_address == " << m_address);
}

Ipv4Address
Ipv4AddressHelper::NewAddress()
{
    //
    // The way this is expected to be used is that an address and network number
    // are initialized, and then NewAddress() is called repeatedly to allocate and
    // get new addresses on a given subnet.  The client will expect that the first
    // address she gets back is the one she used to initialize the generator with.
    // This implies that this operation is a post-increment.
    //
    NS_ASSERT_MSG(m_address <= m_max, "Ipv4AddressHelper::NewAddress(): Address overflow");

    Ipv4Address addr((m_network << m_shift) | m_address);
    ++m_address;
    //
    // The Ipv4AddressDuplicateChecker allows us to keep track of the addresses we have
    // allocated and will assert if we accidentally generate a duplicate.  This
    // avoids some really hard to debug problems.
    //
    SimulationSingleton<Ipv4AddressDuplicateChecker>::Get()->AddAllocated(addr);
    return addr;
}

Ipv4Address
Ipv4AddressHelper::NewNetwork()
{
    NS_LOG_FUNCTION_NOARGS();
    ++m_network;
    m_address = m_base;
    return Ipv4Address(m_network << m_shift);
}

Ipv4InterfaceContainer
Ipv4AddressHelper::Assign(const NetDeviceContainer& c)
{
    NS_LOG_FUNCTION_NOARGS();
    Ipv4InterfaceContainer retval;
    for (uint32_t i = 0; i < c.GetN(); ++i)
    {
        Ptr<NetDevice> device = c.Get(i);

        Ptr<Node> node = device->GetNode();
        NS_ASSERT_MSG(node,
                      "Ipv4AddressHelper::Assign(): NetDevice is not not associated "
                      "with any node -> fail");

        Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();
        NS_ASSERT_MSG(ipv4,
                      "Ipv4AddressHelper::Assign(): NetDevice is associated"
                      " with a node without IPv4 stack installed -> fail "
                      "(maybe need to use InternetStackHelper?)");

        int32_t interface = ipv4->GetInterfaceForDevice(device);
        if (interface == -1)
        {
            interface = ipv4->AddInterface(device);
        }
        NS_ASSERT_MSG(interface >= 0,
                      "Ipv4AddressHelper::Assign(): "
                      "Interface index not found");

        Ipv4InterfaceAddress ipv4Addr = Ipv4InterfaceAddress(NewAddress(), m_mask);
        ipv4->AddAddress(interface, ipv4Addr);
        ipv4->SetMetric(interface, 1);
        ipv4->SetUp(interface);
        retval.Add(ipv4, interface);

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

const uint32_t N_BITS = 32; //!< number of bits in a IPv4 address

uint32_t
Ipv4AddressHelper::NumAddressBits(uint32_t maskbits) const
{
    NS_LOG_FUNCTION_NOARGS();

    const uint32_t result = std::countr_zero(maskbits);
    NS_ASSERT_MSG(maskbits != 0 && (result + std::countl_one(maskbits)) == N_BITS,
                  "Ipv4AddressHelper::NumAddressBits(): Bad Mask");

    NS_LOG_LOGIC("NumAddressBits -> " << result);

    return result;
}

void
Ipv4AddressHelper::AllowDuplicates(bool allow)
{
    SimulationSingleton<Ipv4AddressDuplicateChecker>::Get()->AllowDuplicates(allow);
}

bool
Ipv4AddressHelper::IsAddressAllocated(const Ipv4Address& address)
{
    return SimulationSingleton<Ipv4AddressDuplicateChecker>::Get()->IsAddressAllocated(address);
}

bool
Ipv4AddressHelper::AddAllocated(const Ipv4Address& address)
{
    return SimulationSingleton<Ipv4AddressDuplicateChecker>::Get()->AddAllocated(address);
}

} // namespace ns3
