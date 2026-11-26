/*
 * Copyright (c) 2008 University of Washington
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/ipv4-address-generator.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/simulator.h"
#include "ns3/test.h"

using namespace ns3;

/**
 * @ingroup internet-test
 *
 * @brief IPv4 network allocator helper Test
 */
class NetworkAllocatorHelperTestCase : public TestCase
{
  public:
    NetworkAllocatorHelperTestCase();

  private:
    void DoRun() override;
    void DoTeardown() override;
};

NetworkAllocatorHelperTestCase::NetworkAllocatorHelperTestCase()
    : TestCase("Make sure the network allocator part is working on some common network prefixes.")
{
}

void
NetworkAllocatorHelperTestCase::DoTeardown()
{
    Simulator::Destroy();
}

void
NetworkAllocatorHelperTestCase::DoRun()
{
    Ipv4Address address;
    Ipv4Address network;
    Ipv4AddressHelper h;

    h.SetBase("1.0.0.0", "255.0.0.0");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("2.0.0.0"), "100");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("2.0.0.1"), "101");

    h.SetBase("0.1.0.0", "255.255.0.0");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("0.2.0.0"), "102");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.2.0.1"), "103");

    h.SetBase("0.0.1.0", "255.255.255.0");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("0.0.2.0"), "104");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.2.1"), "105");
}

/**
 * @ingroup internet-test
 *
 * @brief IPv4 address allocator helper Test
 */
class AddressAllocatorHelperTestCase : public TestCase
{
  public:
    AddressAllocatorHelperTestCase();

  private:
    void DoRun() override;
    void DoTeardown() override;
};

AddressAllocatorHelperTestCase::AddressAllocatorHelperTestCase()
    : TestCase("Make sure the address allocator part is working")
{
}

void
AddressAllocatorHelperTestCase::DoTeardown()
{
    Simulator::Destroy();
}

void
AddressAllocatorHelperTestCase::DoRun()
{
    Ipv4Address address;
    Ipv4AddressHelper h;

    h.SetBase("1.0.0.0", "255.0.0.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("1.0.0.3"), "200");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("1.0.0.4"), "201");

    h.SetBase("0.1.0.0", "255.255.0.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.1.0.3"), "202");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.1.0.4"), "203");

    h.SetBase("0.0.1.0", "255.255.255.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.1.3"), "204");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.1.4"), "205");

    auto allocate = [&](const char* base, const char* expected) {
        h.SetBase("10.0.0.0", "255.255.255.0", base);
        NS_TEST_EXPECT_MSG_EQ(h.NewAddress(),
                              Ipv4Address(expected),
                              "Unexpected address allocated");
    };
    allocate("0.0.0.1", "10.0.0.1");
    allocate("0.0.0.5", "10.0.0.5");
    allocate("0.0.0.3", "10.0.0.3");
    allocate("0.0.0.2", "10.0.0.2");
    allocate("0.0.0.4", "10.0.0.4");
    allocate("0.0.0.6", "10.0.0.6");
    allocate("0.0.0.10", "10.0.0.10");
    allocate("0.0.0.9", "10.0.0.9");

    h.SetBase("10.2.0.0", "255.255.255.0");
    Ipv4Address generated = h.NewAddress();
    Ipv4AddressHelper::AllowDuplicates(true);
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::AddAllocated(generated),
                          false,
                          "Generated address was not registered");

    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::AddAllocated("10.2.1.1"),
                          true,
                          "New address was not registered");
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::AddAllocated("10.2.1.3"),
                          true,
                          "New address was not registered");
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::AddAllocated("10.2.1.5"),
                          true,
                          "New address was not registered");
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::AddAllocated("10.2.1.5"),
                          false,
                          "Duplicate address was not detected");
}

/**
 * @ingroup internet-test
 *
 * @brief IPv4 reset allocator helper Test
 */
class ResetAllocatorHelperTestCase : public TestCase
{
  public:
    ResetAllocatorHelperTestCase();
    void DoRun() override;
    void DoTeardown() override;
};

ResetAllocatorHelperTestCase::ResetAllocatorHelperTestCase()
    : TestCase("Make sure the reset to base behavior is working")
{
}

void
ResetAllocatorHelperTestCase::DoRun()
{
    Ipv4Address network;
    Ipv4Address address;
    Ipv4AddressHelper h;

    h.SetBase("1.0.0.0", "255.0.0.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("1.0.0.3"), "301");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("1.0.0.4"), "302");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("2.0.0.0"), "303");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("2.0.0.3"), "304");

    h.SetBase("0.1.0.0", "255.255.0.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.1.0.3"), "305");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.1.0.4"), "306");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("0.2.0.0"), "307");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.2.0.3"), "308");

    h.SetBase("0.0.1.0", "255.255.255.0", "0.0.0.3");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.1.3"), "309");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.1.4"), "310");
    network = h.NewNetwork();
    NS_TEST_EXPECT_MSG_EQ(network, Ipv4Address("0.0.2.0"), "311");
    address = h.NewAddress();
    NS_TEST_EXPECT_MSG_EQ(address, Ipv4Address("0.0.2.3"), "312");
}

void
ResetAllocatorHelperTestCase::DoTeardown()
{
    Simulator::Destroy();
}

/**
 * @ingroup internet-test
 *
 * @brief IPv4 address helper Test
 */
class IpAddressHelperTestCasev4 : public TestCase
{
  public:
    IpAddressHelperTestCasev4();
    ~IpAddressHelperTestCasev4() override;

  private:
    void DoRun() override;
    void DoTeardown() override;
};

IpAddressHelperTestCasev4::IpAddressHelperTestCasev4()
    : TestCase("IpAddressHelper Ipv4 test case (similar to IPv6)")
{
}

IpAddressHelperTestCasev4::~IpAddressHelperTestCasev4()
{
}

void
IpAddressHelperTestCasev4::DoRun()
{
    Ipv4AddressHelper ip1;
    Ipv4Address ipAddr1;
    ipAddr1 = ip1.NewAddress();
    // Ipv4AddressHelper that is unconfigured
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("255.255.255.255"), "Ipv4AddressHelper failure");

    ip1.SetBase("192.168.0.0", "255.255.255.0");
    ipAddr1 = ip1.NewAddress();
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.0.1"), "Ipv4AddressHelper failure");
    ipAddr1 = ip1.NewAddress();
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.0.2"), "Ipv4AddressHelper failure");
    ip1.NewNetwork();
    ipAddr1 = ip1.NewAddress();
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.1.1"), "Ipv4AddressHelper failure");
    ip1.NewNetwork();           // 192.168.2
    ip1.NewNetwork();           // 192.168.3
    ip1.NewNetwork();           // 192.168.4
    ipAddr1 = ip1.NewAddress(); // 4.1
    ipAddr1 = ip1.NewAddress(); // 4.2
    ipAddr1 = ip1.NewAddress(); // 4.3
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.4.3"), "Ipv4AddressHelper failure");

    // reset base to start at 192.168.0.100
    ip1.SetBase("192.168.0.0", "255.255.255.0", "0.0.0.100");
    ipAddr1 = ip1.NewAddress();
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.0.100"), "Ipv4AddressHelper failure");

    // rollover
    ip1.SetBase("192.168.0.0", "255.255.255.0", "0.0.0.254");
    ipAddr1 = ip1.NewAddress(); // .254
    NS_TEST_ASSERT_MSG_EQ(ipAddr1, Ipv4Address("192.168.0.254"), "Ipv4AddressHelper failure");
    // The below will overflow and assert, so it is commented out
    // ipAddr1 = ip1.NewAddress (); // .255

    // create with arguments
    Ipv4AddressHelper ip2 = Ipv4AddressHelper("192.168.1.0", "255.255.255.0", "0.0.0.1");
    // duplicate assignment
    ip2.NewNetwork(); // 192.168.2
    ip2.NewNetwork(); // 192.168.3
    ip2.NewNetwork(); // 192.168.4

    // Uncomment below, and 192.168.4.1 will crash since it was allocated above
    // if we allow duplicates, it won't crash.
    Ipv4AddressHelper::AllowDuplicates(true);
    ipAddr1 = ip2.NewAddress(); // 4.1
}

void
IpAddressHelperTestCasev4::DoTeardown()
{
    Simulator::Destroy();
}

/**
 * @ingroup internet-test
 *
 * @brief IPv4 allocated address query Test
 *
 * Checks that unassigned addresses are not found, that addresses assigned by two helpers are
 * found, and that Simulator::Destroy() clears the record.
 */
class AllocatedAddressQueryTestCase : public TestCase
{
  public:
    AllocatedAddressQueryTestCase();

  private:
    void DoRun() override;
    void DoTeardown() override;
};

AllocatedAddressQueryTestCase::AllocatedAddressQueryTestCase()
    : TestCase("Make sure the allocated addresses can be queried")
{
}

void
AllocatedAddressQueryTestCase::DoRun()
{
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.1.1.1"),
                          false,
                          "No address allocated yet");

    Ipv4AddressHelper h("10.1.1.0", "255.255.255.0");
    h.NewAddress(); // 10.1.1.1
    h.NewAddress(); // 10.1.1.2

    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.1.1.1"),
                          true,
                          "10.1.1.1 allocated");
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.1.1.2"),
                          true,
                          "10.1.1.2 allocated");
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.1.1.3"),
                          false,
                          "10.1.1.3 not allocated");

    // The record is shared by all the helpers
    Ipv4AddressHelper h2("10.2.0.0", "255.255.0.0");
    h2.NewAddress(); // 10.2.0.1
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.2.0.1"),
                          true,
                          "10.2.0.1 allocated by a second helper");

    // The record is cleared by Simulator::Destroy()
    Simulator::Destroy();
    NS_TEST_EXPECT_MSG_EQ(Ipv4AddressHelper::IsAddressAllocated("10.1.1.1"),
                          false,
                          "Record cleared by Simulator::Destroy()");
}

void
AllocatedAddressQueryTestCase::DoTeardown()
{
    Simulator::Destroy();
}

/**
 * @ingroup internet-test
 *
 * @brief IPv4 Address Helper TestSuite
 */
class Ipv4AddressHelperTestSuite : public TestSuite
{
  public:
    Ipv4AddressHelperTestSuite();

  private:
};

Ipv4AddressHelperTestSuite::Ipv4AddressHelperTestSuite()
    : TestSuite("ipv4-address-helper", Type::UNIT)
{
    AddTestCase(new NetworkAllocatorHelperTestCase(), TestCase::Duration::QUICK);
    AddTestCase(new AddressAllocatorHelperTestCase(), TestCase::Duration::QUICK);
    AddTestCase(new ResetAllocatorHelperTestCase(), TestCase::Duration::QUICK);
    AddTestCase(new IpAddressHelperTestCasev4(), TestCase::Duration::QUICK);
    AddTestCase(new AllocatedAddressQueryTestCase(), TestCase::Duration::QUICK);
}

static Ipv4AddressHelperTestSuite
    g_ipv4AddressHelperTestSuite; //!< Static variable for test initialization
