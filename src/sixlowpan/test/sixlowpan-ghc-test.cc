/*
 * Copyright (c) 2026 SRM Institute of Science and Technology
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Usham Roy <ushamroy80@gmail.com>
 *
 * Tests for 6LoWPAN-GHC (RFC 7400) implementation.
 */

#include "ns3/boolean.h"
#include "ns3/enum.h"
#include "ns3/inet6-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/random-variable-stream.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/simple-channel.h"
#include "ns3/simple-net-device.h"
#include "ns3/simulator.h"
#include "ns3/sixlowpan-ghc.h"
#include "ns3/sixlowpan-header.h"
#include "ns3/sixlowpan-net-device.h"
#include "ns3/socket-factory.h"
#include "ns3/socket.h"
#include "ns3/test.h"
#include "ns3/udp-socket-factory.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace ns3;

// ============================================================================
//  Test 1: GHC engine (compress/decompress)
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief GHC engine in-memory compress/decompress test.
 *
 * Tests that the GHC engine can compress data and decompress it
 * back to the original, verifying the LZ77 bytecode pipeline.
 */
class SixlowpanGhcEngineTest : public TestCase
{
  public:
    SixlowpanGhcEngineTest();
    void DoRun() override;
};

SixlowpanGhcEngineTest::SixlowpanGhcEngineTest()
    : TestCase("GHC engine compress then decompress (in-memory)")
{
}

void
SixlowpanGhcEngineTest::DoRun()
{
    Ipv6Address srcAddr("2001:1::1");
    Ipv6Address dstAddr("2001:1::2");

    // Subtest 1: Data with lots of zeros (should compress well via zero-insert)
    {
        auto input = std::to_array<uint8_t>({0x3a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                             0x80, 0x00, 0x12, 0x34, 0x00, 0x01, 0x00, 0x01,
                                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
        const auto inputLen = static_cast<uint32_t>(input.size());

        std::array<uint8_t, 256> compressed{};
        const auto compBufLen = static_cast<uint32_t>(compressed.size());
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        input.data(),
                                                        inputLen,
                                                        compressed.data(),
                                                        compBufLen,
                                                        false);

        // The last 11 input bytes are one copy of destination address bytes 1-11.
        NS_TEST_ASSERT_MSG_GT(compLen, 0u, "Subtest 1: compressor produced no output");
        NS_TEST_ASSERT_MSG_EQ(compLen, 11u, "Subtest 1: exact compressed size");
        {
            NS_TEST_ASSERT_MSG_LT(compLen, inputLen, "Compressed size should be less than input");

            std::array<uint8_t, 1280> decompressed{};
            const auto decompBufLen = static_cast<uint32_t>(decompressed.size());
            uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                                dstAddr,
                                                                compressed.data(),
                                                                compLen,
                                                                decompressed.data(),
                                                                decompBufLen,
                                                                false);

            NS_TEST_ASSERT_MSG_EQ(decompLen, inputLen, "Decompressed length must match original");
            NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), inputLen),
                                  0,
                                  "Decompressed data must match original");
        }
    }

    // Subtest 2: Data that matches the static dictionary
    {
        // Include bytes from static dictionary: 0x16, 0xfe, 0xfd, 0x17...
        auto input = std::to_array<uint8_t>({0x16,
                                             0xfe,
                                             0xfd,
                                             0x17,
                                             0xfe,
                                             0xfd,
                                             0x00,
                                             0x01,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x01,
                                             0x00,
                                             0x00});
        const auto inputLen = static_cast<uint32_t>(input.size());

        std::array<uint8_t, 256> compressed{};
        const auto compBufLen = static_cast<uint32_t>(compressed.size());
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        input.data(),
                                                        inputLen,
                                                        compressed.data(),
                                                        compBufLen,
                                                        false);

        NS_TEST_ASSERT_MSG_GT(compLen, 0u, "Subtest 2: compressor produced no output");
        NS_TEST_ASSERT_MSG_EQ(compLen, 2u, "Subtest 2: exact compressed size");
        {
            std::array<uint8_t, 1280> decompressed{};
            const auto decompBufLen = static_cast<uint32_t>(decompressed.size());
            uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                                dstAddr,
                                                                compressed.data(),
                                                                compLen,
                                                                decompressed.data(),
                                                                decompBufLen,
                                                                false);

            NS_TEST_ASSERT_MSG_EQ(decompLen,
                                  inputLen,
                                  "Dictionary match: decompressed length must match");
            NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), inputLen),
                                  0,
                                  "Dictionary match: decompressed data must match");
        }
    }

    // Subtest 3: Data with address-derived dictionary match
    {
        // Use bytes that match the source IPv6 address (first 16 bytes of dictionary)
        std::array<uint8_t, 16> srcBuf{};
        srcAddr.GetBytes(srcBuf.data());
        const auto srcBufLen = static_cast<uint32_t>(srcBuf.size());

        std::array<uint8_t, 256> compressed{};
        const auto compBufLen = static_cast<uint32_t>(compressed.size());
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        srcBuf.data(),
                                                        srcBufLen,
                                                        compressed.data(),
                                                        compBufLen,
                                                        false);

        NS_TEST_ASSERT_MSG_GT(compLen, 0u, "Subtest 3: compressor produced no output");
        NS_TEST_ASSERT_MSG_EQ(compLen, 2u, "Subtest 3: exact compressed size");
        {
            NS_TEST_ASSERT_MSG_LT(compLen, srcBufLen, "Address data should compress significantly");

            std::array<uint8_t, 1280> decompressed{};
            const auto decompBufLen = static_cast<uint32_t>(decompressed.size());
            uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                                dstAddr,
                                                                compressed.data(),
                                                                compLen,
                                                                decompressed.data(),
                                                                decompBufLen,
                                                                false);

            NS_TEST_ASSERT_MSG_EQ(decompLen,
                                  srcBufLen,
                                  "Address match: decompressed length must match");
            NS_TEST_ASSERT_MSG_EQ(std::memcmp(srcBuf.data(), decompressed.data(), srcBufLen),
                                  0,
                                  "Address match: decompressed data must match");
        }
    }

    // Subtest 4: Stop code handling for extension headers (compressible input)
    {
        auto input = std::to_array<uint8_t>({0x80,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00,
                                             0x00});
        const auto inputLen = static_cast<uint32_t>(input.size());

        std::array<uint8_t, 256> compressed{};
        const auto compBufLen = static_cast<uint32_t>(compressed.size());
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        input.data(),
                                                        inputLen,
                                                        compressed.data(),
                                                        compBufLen,
                                                        true);

        NS_TEST_ASSERT_MSG_GT(compLen, 0u, "Subtest 4: compressor produced no output");
        NS_TEST_ASSERT_MSG_EQ(compLen, 4u, "Subtest 4: exact compressed size");
        {
            std::array<uint8_t, 1280> decompressed{};
            const auto decompBufLen = static_cast<uint32_t>(decompressed.size());
            uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                                dstAddr,
                                                                compressed.data(),
                                                                compLen,
                                                                decompressed.data(),
                                                                decompBufLen,
                                                                true);

            NS_TEST_ASSERT_MSG_EQ(decompLen, inputLen, "Stop code: decompressed length must match");
            NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), inputLen),
                                  0,
                                  "Stop code: decompressed data must match");
        }
    }

    // Subtest 5: Payload larger than the IPv6 minimum MTU (1280). The engine
    // sizes its working buffers from the caller's lengths, so payloads from
    // larger-MTU links (e.g. Ethernet) must round-trip too.
    {
        constexpr uint32_t largeLen = 2000;
        std::vector<uint8_t> input(largeLen);
        for (uint32_t i = 0; i < largeLen; i++)
        {
            // Repetitive pattern with zero runs: compressible via backrefs
            input[i] = (i % 8 < 4) ? static_cast<uint8_t>(i % 4) : 0;
        }

        std::vector<uint8_t> compressed(largeLen);
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        input.data(),
                                                        largeLen,
                                                        compressed.data(),
                                                        largeLen,
                                                        false);

        NS_TEST_ASSERT_MSG_GT(compLen, 0u, "Subtest 5: compressor produced no output");
        NS_TEST_ASSERT_MSG_LT(compLen, largeLen, "Subtest 5: no compression benefit");

        std::vector<uint8_t> decompressed(largeLen);
        uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                            dstAddr,
                                                            compressed.data(),
                                                            compLen,
                                                            decompressed.data(),
                                                            largeLen,
                                                            false);

        NS_TEST_ASSERT_MSG_EQ(decompLen, largeLen, "Subtest 5: decompressed length mismatch");
        NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), largeLen),
                              0,
                              "Subtest 5: decompressed data must match original");
    }

    // Subtest 6: ZERO_INSERT versus BACKREF is decided by encoded cost.
    // A zero-free, compressible prefix (the bytes 1..16 repeated over 250
    // bytes, coded as a 16-byte literal and 26 one-byte copies of 9 bytes
    // from 16 bytes back) is followed by "00 00 00 00 01", which matches the
    // static dictionary. That source lies more than 247 bytes back, so the
    // backref needs three extended-args bytes (4 bytes in all), while
    // ZERO_INSERT for the four zeros plus a literal for the last byte costs 3.
    // The encoder must choose the cheaper form: 46 bytes in all instead of 47.
    {
        constexpr uint32_t prefixLen = 250;
        constexpr uint32_t inputLen = prefixLen + 5;
        std::vector<uint8_t> input(inputLen);
        for (uint32_t i = 0; i < prefixLen; i++)
        {
            input[i] = static_cast<uint8_t>(1 + (i % 16));
        }
        input[prefixLen + 4] = 0x01;

        std::vector<uint8_t> compressed(inputLen);
        uint32_t compLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                        dstAddr,
                                                        input.data(),
                                                        inputLen,
                                                        compressed.data(),
                                                        inputLen,
                                                        false);

        NS_TEST_ASSERT_MSG_EQ(compLen,
                              46u,
                              "Subtest 6: ZERO_INSERT plus literal must be chosen over a "
                              "4-byte backref");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(compressed[compLen - 3]),
                              0x82,
                              "Subtest 6: expected ZERO_INSERT of four zeros");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(compressed[compLen - 2]),
                              0x01,
                              "Subtest 6: expected a one-byte literal run");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(compressed[compLen - 1]),
                              0x01,
                              "Subtest 6: expected the literal byte 0x01");

        std::vector<uint8_t> decompressed(inputLen);
        uint32_t decompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                            dstAddr,
                                                            compressed.data(),
                                                            compLen,
                                                            decompressed.data(),
                                                            inputLen,
                                                            false);
        NS_TEST_ASSERT_MSG_EQ(decompLen, inputLen, "Subtest 6: decompressed length mismatch");
        NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), inputLen),
                              0,
                              "Subtest 6: decompressed data must match original");
    }

    // Subtest 7: Bytecode classification
    {
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0x00)),
                              static_cast<int>(GhcBytecodeType::LITERAL),
                              "0x00 should be LITERAL");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0x7F)),
                              static_cast<int>(GhcBytecodeType::LITERAL),
                              "0x7F should be LITERAL");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0x80)),
                              static_cast<int>(GhcBytecodeType::ZERO_INSERT),
                              "0x80 should be ZERO_INSERT");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0x8F)),
                              static_cast<int>(GhcBytecodeType::ZERO_INSERT),
                              "0x8F should be ZERO_INSERT");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0x90)),
                              static_cast<int>(GhcBytecodeType::STOP_CODE),
                              "0x90 should be STOP_CODE");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0xA0)),
                              static_cast<int>(GhcBytecodeType::EXTENDED_ARGS),
                              "0xA0 should be EXTENDED_ARGS");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0xBF)),
                              static_cast<int>(GhcBytecodeType::EXTENDED_ARGS),
                              "0xBF should be EXTENDED_ARGS");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0xC0)),
                              static_cast<int>(GhcBytecodeType::BACKREF),
                              "0xC0 should be BACKREF");
        NS_TEST_ASSERT_MSG_EQ(static_cast<int>(SixLowPanGhcEngine::ClassifyBytecode(0xFF)),
                              static_cast<int>(GhcBytecodeType::BACKREF),
                              "0xFF should be BACKREF");
    }
}

// ============================================================================
//  Test 2: GHC NHC header (serialize/deserialize)
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief GHC NHC header serialize/deserialize test.
 */
class SixlowpanGhcHeaderTest : public TestCase
{
  public:
    SixlowpanGhcHeaderTest();
    void DoRun() override;
};

SixlowpanGhcHeaderTest::SixlowpanGhcHeaderTest()
    : TestCase("GHC NHC header serialize then deserialize (in-memory)")
{
}

void
SixlowpanGhcHeaderTest::DoRun()
{
    // Test GHC Extension Header
    {
        SixLowPanGhcExtension original;
        original.SetEid(SixLowPanGhcExtension::EID_HOPBYHOP_OPTIONS_H);
        original.SetNh(true);
        // 3 literal bytes + stop code
        auto blob = std::to_array<uint8_t>({0x01, 0x02, 0x03, 0x90});
        original.SetBlob(blob.data(), static_cast<uint32_t>(blob.size()));

        // Serialize
        Buffer buf;
        buf.AddAtStart(original.GetSerializedSize());
        original.Serialize(buf.Begin());

        // Deserialize
        SixLowPanGhcExtension decoded;
        decoded.Deserialize(buf.Begin());

        NS_TEST_ASSERT_MSG_EQ(decoded.GetEid(),
                              SixLowPanGhcExtension::EID_HOPBYHOP_OPTIONS_H,
                              "EID must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetNh(), true, "NH flag must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetBlobLength(), 4u, "Blob length must match");

        std::array<uint8_t, 256> decodedBlob{};
        decoded.CopyBlob(decodedBlob.data(), static_cast<uint32_t>(decodedBlob.size()));
        NS_TEST_ASSERT_MSG_EQ(std::memcmp(blob.data(), decodedBlob.data(), blob.size()),
                              0,
                              "Blob data must match");

        // Check dispatch type
        NS_TEST_ASSERT_MSG_EQ(decoded.GetNhcDispatchType(),
                              SixLowPanDispatch::LOWPAN_GHC_EXT,
                              "Dispatch type must be LOWPAN_GHC_EXT");
    }

    // Test GHC UDP Header
    {
        SixLowPanGhcUdp original;
        original.SetPorts(SixLowPanGhcUdp::PORTS_INLINE);
        original.SetSrcPort(1234);
        original.SetDstPort(5678);
        original.SetC(false);
        original.SetChecksum(0xABCD);

        Buffer buf;
        buf.AddAtStart(original.GetSerializedSize());
        original.Serialize(buf.Begin());

        SixLowPanGhcUdp decoded;
        decoded.Deserialize(buf.Begin());

        NS_TEST_ASSERT_MSG_EQ(decoded.GetSrcPort(), 1234u, "Src port must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetDstPort(), 5678u, "Dst port must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetC(), false, "C flag must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetChecksum(), 0xABCDu, "Checksum must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetNhcDispatchType(),
                              SixLowPanDispatch::LOWPAN_GHC_UDP,
                              "Dispatch type must be LOWPAN_GHC_UDP");
    }

    // Test GHC ICMPv6 Header
    {
        SixLowPanGhcIcmpv6 original;
        auto blob = std::to_array<uint8_t>({0x05, 0x80, 0x00, 0x12, 0x34, 0x84});
        original.SetBlob(blob.data(), static_cast<uint32_t>(blob.size()));

        Buffer buf;
        buf.AddAtStart(original.GetSerializedSize());
        original.Serialize(buf.Begin());

        SixLowPanGhcIcmpv6 decoded;
        decoded.Deserialize(buf.Begin(), buf.End());

        NS_TEST_ASSERT_MSG_EQ(decoded.GetBlobLength(), 6u, "Blob length must match");
        NS_TEST_ASSERT_MSG_EQ(decoded.GetNhcDispatchType(),
                              SixLowPanDispatch::LOWPAN_GHC_ICMPV6,
                              "Dispatch type must be LOWPAN_GHC_ICMPV6");

        std::array<uint8_t, 256> decodedBlob{};
        decoded.CopyBlob(decodedBlob.data(), static_cast<uint32_t>(decodedBlob.size()));
        NS_TEST_ASSERT_MSG_EQ(std::memcmp(blob.data(), decodedBlob.data(), blob.size()),
                              0,
                              "Blob data must match");
    }

    // Test 6CIO Option Header
    {
        SixLowPan6Cio original;
        original.SetGhcCapable(true);

        Buffer buf;
        buf.AddAtStart(original.GetSerializedSize());
        original.Serialize(buf.Begin());

        SixLowPan6Cio decoded;
        decoded.Deserialize(buf.Begin());

        NS_TEST_ASSERT_MSG_EQ(decoded.GetGhcCapable(), true, "GHC capable flag must match");
    }

    // Test dispatch type recognition
    {
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xB0),
                              SixLowPanDispatch::LOWPAN_GHC_EXT,
                              "0xB0 must be GHC_EXT");
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xBF),
                              SixLowPanDispatch::LOWPAN_GHC_EXT,
                              "0xBF must be GHC_EXT");
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xD0),
                              SixLowPanDispatch::LOWPAN_GHC_UDP,
                              "0xD0 must be GHC_UDP");
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xD7),
                              SixLowPanDispatch::LOWPAN_GHC_UDP,
                              "0xD7 must be GHC_UDP");
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xDF),
                              SixLowPanDispatch::LOWPAN_GHC_ICMPV6,
                              "0xDF must be GHC_ICMPV6");
        // Ensure standard NHC is still recognized
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xE0),
                              SixLowPanDispatch::LOWPAN_NHC,
                              "0xE0 must still be NHC");
        NS_TEST_ASSERT_MSG_EQ(SixLowPanDispatch::GetNhcDispatchType(0xF0),
                              SixLowPanDispatch::LOWPAN_UDPNHC,
                              "0xF0 must still be UDPNHC");
    }
}

// ============================================================================
//  Test 3: End-to-End GHC UDP Compression Test
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief 6LoWPAN GHC end-to-end UDP test.
 *
 * Sends a UDP packet between two nodes with GHC enabled and verifies
 * the packet arrives intact after compression + decompression.
 */
class SixlowpanGhcUdpImplTest : public TestCase
{
    Ptr<Packet> m_receivedPacket; ///< The received packet.

    /**
     * @brief Schedule-friendly wrapper that performs the actual send.
     * @param [in] socket The sending socket.
     * @param [in] to Destination address in text form.
     */
    void DoSendData(Ptr<Socket> socket, std::string to);

    /**
     * @brief Schedule data to be sent through the socket.
     * @param [in] socket The sending socket.
     * @param [in] to Destination address in text form.
     */
    void SendData(Ptr<Socket> socket, std::string to);

  public:
    void DoRun() override;
    SixlowpanGhcUdpImplTest();

    /**
     * @brief Receive data callback.
     * @param [in] socket The receiving socket.
     * @param [in] packet The received packet.
     * @param [in] from The sender address.
     */
    void ReceivePacket(Ptr<Socket> socket, Ptr<Packet> packet, const Address& from);

    /**
     * @brief Receive data from the socket's RX buffer.
     * @param [in] socket The receiving socket.
     */
    void ReceivePkt(Ptr<Socket> socket);
};

SixlowpanGhcUdpImplTest::SixlowpanGhcUdpImplTest()
    : TestCase("Sixlowpan GHC UDP end-to-end")
{
}

void
SixlowpanGhcUdpImplTest::ReceivePacket(Ptr<Socket> socket, Ptr<Packet> packet, const Address& from)
{
    m_receivedPacket = packet;
}

void
SixlowpanGhcUdpImplTest::ReceivePkt(Ptr<Socket> socket)
{
    uint32_t availableData [[maybe_unused]] = socket->GetRxAvailable();
    m_receivedPacket = socket->Recv(std::numeric_limits<uint32_t>::max(), 0);
    NS_ASSERT(availableData == m_receivedPacket->GetSize());
}

void
SixlowpanGhcUdpImplTest::DoSendData(Ptr<Socket> socket, std::string to)
{
    Address realTo = Inet6SocketAddress(Ipv6Address(to.c_str()), 1234);
    const char* msg = "GHC RFC 7400 compression test - Generic Header Compression for "
                      "6LoWPAN IPv6 over Low-Power Wireless Personal Area Networks.";
    std::array<uint8_t, 128> buffer{};
    std::memcpy(buffer.data(), msg, std::strlen(msg));

    Ptr<Packet> packet = Create<Packet>(buffer.data(), static_cast<uint32_t>(buffer.size()));
    NS_TEST_EXPECT_MSG_EQ(socket->SendTo(packet, 0, realTo),
                          static_cast<int>(buffer.size()),
                          "Send should succeed");
}

void
SixlowpanGhcUdpImplTest::SendData(Ptr<Socket> socket, std::string to)
{
    m_receivedPacket = Create<Packet>();
    Simulator::ScheduleWithContext(socket->GetNode()->GetId(),
                                   Seconds(0),
                                   &SixlowpanGhcUdpImplTest::DoSendData,
                                   this,
                                   socket,
                                   to);
    Simulator::Run();
}

void
SixlowpanGhcUdpImplTest::DoRun()
{
    InternetStackHelper internet;
    internet.SetIpv4StackInstall(false);

    // Receiver Node
    Ptr<Node> rxNode = CreateObject<Node>();
    internet.Install(rxNode);
    Ptr<SimpleNetDevice> rxDev;
    {
        rxDev = CreateObject<SimpleNetDevice>();
        rxDev->SetAddress(Mac48Address::ConvertFrom(Mac48Address::Allocate()));
        rxNode->AddDevice(rxDev);

        Ptr<SixLowPanNetDevice> rxSix = CreateObject<SixLowPanNetDevice>();
        rxSix->SetAttribute("CompressionType", EnumValue(SixLowPanNetDevice::GHC));
        rxNode->AddDevice(rxSix);
        rxSix->SetNetDevice(rxDev);

        Ptr<Ipv6> ipv6 = rxNode->GetObject<Ipv6>();
        ipv6->AddInterface(rxDev);
        uint32_t netdev_idx = ipv6->AddInterface(rxSix);
        Ipv6InterfaceAddress ipv6Addr =
            Ipv6InterfaceAddress(Ipv6Address("2001:0100::1"), Ipv6Prefix(64));
        ipv6->AddAddress(netdev_idx, ipv6Addr);
        ipv6->SetUp(netdev_idx);
    }

    // Sender Node
    Ptr<Node> txNode = CreateObject<Node>();
    internet.Install(txNode);
    Ptr<SimpleNetDevice> txDev;
    {
        txDev = CreateObject<SimpleNetDevice>();
        txDev->SetAddress(Mac48Address::ConvertFrom(Mac48Address::Allocate()));
        txNode->AddDevice(txDev);

        Ptr<SixLowPanNetDevice> txSix = CreateObject<SixLowPanNetDevice>();
        txSix->SetAttribute("CompressionType", EnumValue(SixLowPanNetDevice::GHC));
        txNode->AddDevice(txSix);
        txSix->SetNetDevice(txDev);

        Ptr<Ipv6> ipv6 = txNode->GetObject<Ipv6>();
        ipv6->AddInterface(txDev);
        uint32_t netdev_idx = ipv6->AddInterface(txSix);
        Ipv6InterfaceAddress ipv6Addr =
            Ipv6InterfaceAddress(Ipv6Address("2001:0100::2"), Ipv6Prefix(64));
        ipv6->AddAddress(netdev_idx, ipv6Addr);
        ipv6->SetUp(netdev_idx);
    }

    // Link the two nodes
    Ptr<SimpleChannel> channel1 = CreateObject<SimpleChannel>();
    rxDev->SetChannel(channel1);
    txDev->SetChannel(channel1);

    // Create the UDP sockets
    Ptr<SocketFactory> rxSocketFactory = rxNode->GetObject<UdpSocketFactory>();
    Ptr<Socket> rxSocket = rxSocketFactory->CreateSocket();
    NS_TEST_EXPECT_MSG_EQ(rxSocket->Bind(Inet6SocketAddress(Ipv6Address("2001:0100::1"), 1234)),
                          0,
                          "trivial");
    rxSocket->SetRecvCallback(MakeCallback(&SixlowpanGhcUdpImplTest::ReceivePkt, this));

    Ptr<SocketFactory> txSocketFactory = txNode->GetObject<UdpSocketFactory>();
    Ptr<Socket> txSocket = txSocketFactory->CreateSocket();
    txSocket->SetAllowBroadcast(true);

    // Unicast test
    SendData(txSocket, "2001:0100::1");
    NS_TEST_EXPECT_MSG_EQ(m_receivedPacket->GetSize(), 128, "Received packet size must match");

    std::array<uint8_t, 128> rxBuffer{};
    std::array<uint8_t, 128> txBuffer{};
    const char* msg = "GHC RFC 7400 compression test - Generic Header Compression for "
                      "6LoWPAN IPv6 over Low-Power Wireless Personal Area Networks.";
    std::memcpy(txBuffer.data(), msg, std::strlen(msg));
    m_receivedPacket->CopyData(rxBuffer.data(), static_cast<uint32_t>(rxBuffer.size()));
    NS_TEST_EXPECT_MSG_EQ((rxBuffer == txBuffer), true, "Received data must match sent data");

    m_receivedPacket->RemoveAllByteTags();
    Simulator::Destroy();
}

// ============================================================================
//  Test 4: RFC 7400 Appendix A Test Vectors
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief RFC 7400 Appendix A test vectors (Figures 8 - 17).
 *
 * For every one of the ten worked examples in RFC 7400 Appendix A the test
 * carries three reference byte arrays: the source/destination IPv6 addresses
 * (extracted from the example's IP header, seeding the GHC dictionary), the
 * original uncompressed payload (RefUncomp), and the RFC-provided compressed
 * form (RefComp).
 *
 * For each vector, the test runs two steps in the order suggested by the
 * RFC 7400 authors:
 *
 *   1. Compress(RefUncomp) -> MyComp. RFC 7400 does not mandate a unique
 *      encoding, but the engine reproduces the RFC bytecode for all ten
 *      examples, so the test asserts MyComp == RefComp to catch encoder
 *      regressions.
 *
 *   2. Decompress(MyComp) -> MyUncomp. Decompression must recover
 *      RefUncomp byte-for-byte: this is the primary correctness check for
 *      codec consistency and is strict.
 *
 * A third independent check decompresses RefComp (the RFC-provided stream)
 * and verifies that it recovers RefUncomp; this validates interoperability
 * of the decompressor with third-party (and typically optimal) encodings.
 */
class SixlowpanGhcAppendixATest : public TestCase
{
  public:
    SixlowpanGhcAppendixATest();
    void DoRun() override;

  private:
    /**
     * @brief One RFC 7400 Appendix A reference vector.
     *
     * Uses std::vector<uint8_t> for the byte arrays so that the compressed
     * and uncompressed sizes travel with the data (per RFC 7400 guidance:
     * lexicographic std::vector comparison makes size + content checks
     * implicit).
     */
    struct Vector
    {
        /// Figure number / short description.
        std::string label;
        /// Source IPv6 address (text form).
        std::string src;
        /// Destination IPv6 address (text form).
        std::string dst;
        /// Original (uncompressed) payload.
        std::vector<uint8_t> payload;
        /// RFC-provided compressed bytes.
        std::vector<uint8_t> compressed;
    };

    /**
     * @brief Run one reference vector through Compress and Decompress.
     * @param [in] v The reference vector.
     */
    void RunVector(const Vector& v);
};

SixlowpanGhcAppendixATest::SixlowpanGhcAppendixATest()
    : TestCase("GHC RFC 7400 Appendix A test vectors (Figures 8-17)")
{
}

void
SixlowpanGhcAppendixATest::RunVector(const Vector& v)
{
    Ipv6Address srcAddr(v.src.c_str());
    Ipv6Address dstAddr(v.dst.c_str());
    const std::string& tag = v.label;

    // --- Step 1: Compress RefUncomp into MyComp ------------------------------
    // RFC 7400 does not mandate a unique encoding, but the engine reproduces
    // the RFC bytecode for every Appendix A example, so an exact comparison
    // guards against encoder regressions.
    std::array<uint8_t, 512> myCompBuf{};
    const auto myPayloadLen = static_cast<uint32_t>(v.payload.size());
    const auto myCompBufLen = static_cast<uint32_t>(myCompBuf.size());
    uint32_t myCompLen = SixLowPanGhcEngine::Compress(srcAddr,
                                                      dstAddr,
                                                      v.payload.data(),
                                                      myPayloadLen,
                                                      myCompBuf.data(),
                                                      myCompBufLen);
    NS_TEST_EXPECT_MSG_GT(myCompLen, 0u, tag + ": compressor produced empty output");
    NS_TEST_EXPECT_MSG_LT(myCompLen, myCompBufLen, tag + ": compressed fits in buffer");

    std::vector<uint8_t> myComp(myCompBuf.begin(), myCompBuf.begin() + myCompLen);
    NS_TEST_EXPECT_MSG_EQ((myComp == v.compressed),
                          true,
                          tag + ": compressed output must equal the RFC reference bytecode");

    // --- Step 2: Decompress MyComp into MyUncomp; must equal RefUncomp ------
    // This compress/decompress recovery is the primary correctness check. The
    // codec must recover the original payload byte-for-byte regardless of
    // whether MyComp matches RefComp exactly.
    std::array<uint8_t, 512> myUncompBuf{};
    const auto myUncompBufLen = static_cast<uint32_t>(myUncompBuf.size());
    uint32_t myUncompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                          dstAddr,
                                                          myComp.data(),
                                                          myCompLen,
                                                          myUncompBuf.data(),
                                                          myUncompBufLen);
    std::vector<uint8_t> myUncomp(myUncompBuf.begin(), myUncompBuf.begin() + myUncompLen);
    NS_TEST_EXPECT_MSG_EQ((myUncomp == v.payload),
                          true,
                          tag + ": decompression must recover original payload");

    // --- Step 3: Decompress RefComp; must equal RefUncomp --------------------
    // Independent interop check: our decompressor must handle the RFC-
    // provided (optimal) encoding produced by a third-party compressor.
    std::array<uint8_t, 512> refUncompBuf{};
    const auto refCompLen = static_cast<uint32_t>(v.compressed.size());
    const auto refUncompBufLen = static_cast<uint32_t>(refUncompBuf.size());
    uint32_t refUncompLen = SixLowPanGhcEngine::Decompress(srcAddr,
                                                           dstAddr,
                                                           v.compressed.data(),
                                                           refCompLen,
                                                           refUncompBuf.data(),
                                                           refUncompBufLen);
    std::vector<uint8_t> refUncomp(refUncompBuf.begin(), refUncompBuf.begin() + refUncompLen);
    NS_TEST_EXPECT_MSG_EQ((refUncomp == v.payload),
                          true,
                          tag + ": decompressed RFC reference must equal payload");
}

void
SixlowpanGhcAppendixATest::DoRun()
{
    // clang-format off
    const std::vector<Vector> vectors = {
        // ---- Figure 8: A Simple RPL Example ----------------------------------
        {"Fig 8 (RPL simple)",
         "fe80::21c:daff:fe00:2024",
         "ff02::1a",
         {0x9b, 0x00, 0x6b, 0xde, 0x00, 0x00, 0x00, 0x00},
         {0x04, 0x9b, 0x00, 0x6b, 0xde, 0x82}},

        // ---- Figure 9: A Longer RPL Example ----------------------------------
        {"Fig 9 (RPL longer)",
         "fe80::21c:daff:fe00:3023",
         "ff02::1a",
         {0x9b, 0x01, 0x7a, 0x5f, 0x00, 0xf0, 0x01, 0x00, 0x88, 0x00, 0x00, 0x00,
          0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff,
          0xfe, 0x00, 0xfa, 0xce, 0x04, 0x0e, 0x00, 0x14, 0x09, 0xff, 0x00, 0x00,
          0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x1e, 0x80, 0x20,
          0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
          0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff,
          0xfe, 0x00, 0xfa, 0xce, 0x03, 0x0e, 0x40, 0x00, 0xff, 0xff, 0xff, 0xff,
          0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00},
         {0x06, 0x9b, 0x01, 0x7a, 0x5f, 0x00, 0xf0, 0xc7, 0x01, 0x88, 0x81, 0x04,
          0x20, 0x02, 0x0d, 0xb8, 0x85, 0xa7, 0xc9, 0x08, 0xfa, 0xce, 0x04, 0x0e,
          0x00, 0x14, 0x09, 0xff, 0xa4, 0xda, 0x83, 0x06, 0x08, 0x1e, 0x80, 0x20,
          0xff, 0xff, 0xc0, 0xd0, 0x82, 0xb4, 0xf0, 0x03, 0x03, 0x0e, 0x40, 0xc7,
          0xa3, 0xc9, 0xa2, 0xf0}},

        // ---- Figure 10: A RPL DAO Message ------------------------------------
        {"Fig 10 (RPL DAO)",
         "2002:db8::ff:fe00:3344",
         "2002:db8::ff:fe00:1122",
         {0x9b, 0x02, 0x58, 0x7d, 0x01, 0x80, 0x00, 0xf1, 0x05, 0x12, 0x00, 0x80,
          0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff,
          0xfe, 0x00, 0x33, 0x44, 0x06, 0x14, 0x00, 0x80, 0xf1, 0x00, 0xfe, 0x80,
          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xfe, 0x00,
          0x11, 0x22},
         {0x0c, 0x9b, 0x02, 0x58, 0x7d, 0x01, 0x80, 0x00, 0xf1, 0x05, 0x12, 0x00,
          0x80, 0xb5, 0xf4, 0x08, 0x06, 0x14, 0x00, 0x80, 0xf1, 0x00, 0xfe, 0x80,
          0x87, 0xa7, 0xdd}},

        // ---- Figure 11: An ND Neighbor Solicitation --------------------------
        {"Fig 11 (ND NS)",
         "2002:db8::ff:fe00:3bd3",
         "fe80::21c:daff:fe00:3023",
         {0x87, 0x00, 0xa7, 0x68, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x80, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00, 0x02, 0x1c, 0xda, 0xff, 0xfe, 0x00, 0x30, 0x23,
          0x01, 0x01, 0x3b, 0xd3, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x02, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x06, 0x00, 0x1c, 0xda, 0xff, 0xfe, 0x00, 0x20, 0x24},
         {0x04, 0x87, 0x00, 0xa7, 0x68, 0x82, 0xb3, 0xf0, 0x04, 0x01, 0x01, 0x3b,
          0xd3, 0x82, 0x02, 0x1f, 0x02, 0x83, 0x02, 0x06, 0x00, 0xa2, 0xdb, 0x02,
          0x20, 0x24}},

        // ---- Figure 12: An ND Neighbor Advertisement -------------------------
        {"Fig 12 (ND NA)",
         "fe80::21c:daff:fe00:3023",
         "2002:db8::ff:fe00:3bd3",
         {0x88, 0x00, 0x26, 0x6c, 0xc0, 0x00, 0x00, 0x00, 0xfe, 0x80, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00, 0x02, 0x1c, 0xda, 0xff, 0xfe, 0x00, 0x30, 0x23,
          0x02, 0x01, 0xfa, 0xce, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x02, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x06, 0x00, 0x1c, 0xda, 0xff, 0xfe, 0x00, 0x20, 0x24},
         {0x05, 0x88, 0x00, 0x26, 0x6c, 0xc0, 0x81, 0xb5, 0xf0, 0x04, 0x02, 0x01,
          0xfa, 0xce, 0x82, 0x02, 0x1f, 0x02, 0x83, 0x02, 0x06, 0x00, 0xa2, 0xdb,
          0x02, 0x20, 0x24}},

        // ---- Figure 13: An ND Router Solicitation ----------------------------
        {"Fig 13 (ND RS)",
         "fe80::aede:4800:0:1",
         "ff02::2",
         {0x85, 0x00, 0x90, 0x65, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0xac, 0xde,
          0x48, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
         {0x04, 0x85, 0x00, 0x90, 0x65, 0xde, 0x02, 0x02, 0xac, 0xa5, 0xeb, 0x84}},

        // ---- Figure 14: An ND Router Advertisement ---------------------------
        {"Fig 14 (ND RA)",
         "fe80::1034:ff:fe00:1122",
         "fe80::aede:4800:0:1",
         {0x86, 0x00, 0x55, 0xc9, 0x40, 0x00, 0x0f, 0xa0, 0x1c, 0x5a, 0x38, 0x17,
          0x00, 0x00, 0x07, 0xd0, 0x01, 0x01, 0x11, 0x22, 0x00, 0x00, 0x00, 0x00,
          0x03, 0x04, 0x40, 0x40, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
          0x00, 0x00, 0x00, 0x00, 0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x02, 0x40, 0x10,
          0x00, 0x00, 0x03, 0xe8, 0x20, 0x02, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00,
          0x21, 0x03, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x20, 0x02, 0x0d, 0xb8,
          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xfe, 0x00, 0x11, 0x22},
         {0x0c, 0x86, 0x00, 0x55, 0xc9, 0x40, 0x00, 0x0f, 0xa0, 0x1c, 0x5a, 0x38,
          0x17, 0x80, 0x06, 0x07, 0xd0, 0x01, 0x01, 0x11, 0x22, 0x82, 0x06, 0x03,
          0x04, 0x40, 0x40, 0xff, 0xff, 0xc0, 0xd0, 0x82, 0x04, 0x20, 0x02, 0x0d,
          0xb8, 0x8a, 0x04, 0x20, 0x02, 0x40, 0x10, 0xa4, 0xcb, 0x01, 0xe8, 0xa2,
          0xf0, 0x02, 0x21, 0x03, 0xa9, 0xe6, 0xb3, 0xcd, 0xaf, 0xdb}},

        // ---- Figure 15: A DTLS Application Data Packet -----------------------
        {"Fig 15 (DTLS AppData)",
         "::",
         "::",
         {0x17, 0xfe, 0xfd, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
          0x1d, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x09, 0xb2, 0x0e,
          0x82, 0xc1, 0x6e, 0xb6, 0x96, 0xc5, 0x1f, 0x36, 0x8d, 0x17, 0x61, 0xe2,
          0xb5, 0xd4, 0x22, 0xd4, 0xed, 0x2b},
         {0xb0, 0xd1, 0x01, 0x1d, 0xf2, 0x15, 0x09, 0xb2, 0x0e, 0x82, 0xc1, 0x6e,
          0xb6, 0x96, 0xc5, 0x1f, 0x36, 0x8d, 0x17, 0x61, 0xe2, 0xb5, 0xd4, 0x22,
          0xd4, 0xed, 0x2b}},

        // ---- Figure 16: Another DTLS Application Data Packet -----------------
        {"Fig 16 (DTLS AppData 2)",
         "::",
         "::",
         {0x17, 0xfe, 0xfd, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00,
          0x16, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0xae, 0xa0, 0x15,
          0x56, 0x67, 0x92, 0x4d, 0xff, 0x8a, 0x24, 0xe4, 0xcb, 0x35, 0xb9},
         {0xb0, 0xc3, 0x03, 0x05, 0x00, 0x16, 0xf2, 0x0e, 0xae, 0xa0, 0x15, 0x56,
          0x67, 0x92, 0x4d, 0xff, 0x8a, 0x24, 0xe4, 0xcb, 0x35, 0xb9}},

        // ---- Figure 17: A DTLS Handshake Packet (Client Hello) ---------------
        {"Fig 17 (DTLS ClientHello)",
         "::",
         "::",
         {0x16, 0xfe, 0xfd, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
          0x36, 0x01, 0x00, 0x00, 0x2a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
          0x2a, 0xfe, 0xfd, 0x51, 0x52, 0xed, 0x79, 0xa4, 0x20, 0xc9, 0x62, 0x56,
          0x11, 0x47, 0xc9, 0x39, 0xee, 0x6c, 0xc0, 0xa4, 0xfe, 0xc6, 0x89, 0x2f,
          0x32, 0x26, 0x9a, 0x16, 0x4e, 0x31, 0x7e, 0x9f, 0x20, 0x92, 0x92, 0x00,
          0x00, 0x00, 0x02, 0xc0, 0xa8, 0x01, 0x00},
         {0xa1, 0xcd, 0x87, 0x01, 0x36, 0xa1, 0xcd, 0x01, 0x2a, 0x85, 0x23, 0x2a,
          0xfe, 0xfd, 0x51, 0x52, 0xed, 0x79, 0xa4, 0x20, 0xc9, 0x62, 0x56, 0x11,
          0x47, 0xc9, 0x39, 0xee, 0x6c, 0xc0, 0xa4, 0xfe, 0xc6, 0x89, 0x2f, 0x32,
          0x26, 0x9a, 0x16, 0x4e, 0x31, 0x7e, 0x9f, 0x20, 0x92, 0x92, 0x81, 0x05,
          0x02, 0xc0, 0xa8, 0x01, 0x00}},
    };
    // clang-format on

    for (const auto& v : vectors)
    {
        RunVector(v);
    }
}

// ============================================================================
//  Test 5: Minimum-size bytecode
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief The 16-byte static dictionary of RFC 7400 Section 2.
 */
// clang-format off
static constexpr std::array<uint8_t, 16> g_ghcStaticDictionary = {
    0x16, 0xfe, 0xfd, 0x17, 0xfe, 0xfd, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
// clang-format on

/**
 * @ingroup sixlowpan-tests
 * @brief GHC compressor output has the minimum size.
 *
 * Inputs on which a longest-match encoder limited to 17-byte copies is not
 * minimal, and backreferences with several extended-args bytes in a row.
 */
class SixlowpanGhcMinimumSizeTest : public TestCase
{
  public:
    SixlowpanGhcMinimumSizeTest();
    void DoRun() override;

  private:
    /**
     * @brief Compress into an output buffer of a given size.
     *
     * Also checks that nothing is written past that size.
     *
     * @param [in] src          Source address.
     * @param [in] dst          Destination address.
     * @param [in] input        Uncompressed data.
     * @param [in] outputMaxLen Output buffer size.
     * @param [in] emitStopCode Whether to append the stop code.
     * @return The compressed bytes, empty if Compress returned 0.
     */
    std::vector<uint8_t> Compress(const Ipv6Address& src,
                                  const Ipv6Address& dst,
                                  const std::vector<uint8_t>& input,
                                  uint32_t outputMaxLen,
                                  bool emitStopCode = false);

    /**
     * @brief Check that a bytecode decompresses to the expected data.
     * @param [in] src      Source address.
     * @param [in] dst      Destination address.
     * @param [in] code     Bytecode.
     * @param [in] expected Expected decompressed data.
     * @param [in] tag      Label for the failure messages.
     */
    void CheckDecompress(const Ipv6Address& src,
                         const Ipv6Address& dst,
                         const std::vector<uint8_t>& code,
                         const std::vector<uint8_t>& expected,
                         const std::string& tag);
};

SixlowpanGhcMinimumSizeTest::SixlowpanGhcMinimumSizeTest()
    : TestCase("GHC minimum-size bytecode and chained extended arguments")
{
}

std::vector<uint8_t>
SixlowpanGhcMinimumSizeTest::Compress(const Ipv6Address& src,
                                      const Ipv6Address& dst,
                                      const std::vector<uint8_t>& input,
                                      uint32_t outputMaxLen,
                                      bool emitStopCode)
{
    constexpr uint32_t guard = 16;
    std::vector<uint8_t> output(outputMaxLen + guard, 0xee);
    const uint32_t len = SixLowPanGhcEngine::Compress(src,
                                                      dst,
                                                      input.data(),
                                                      static_cast<uint32_t>(input.size()),
                                                      output.data(),
                                                      outputMaxLen,
                                                      emitStopCode);
    NS_TEST_EXPECT_MSG_EQ(
        static_cast<uint32_t>(std::count(output.begin() + outputMaxLen, output.end(), 0xee)),
        guard,
        "Compress wrote past outputMaxLen");
    output.resize(len);
    return output;
}

void
SixlowpanGhcMinimumSizeTest::CheckDecompress(const Ipv6Address& src,
                                             const Ipv6Address& dst,
                                             const std::vector<uint8_t>& code,
                                             const std::vector<uint8_t>& expected,
                                             const std::string& tag)
{
    std::vector<uint8_t> output(expected.size() + 16);
    const uint32_t len = SixLowPanGhcEngine::Decompress(src,
                                                        dst,
                                                        code.data(),
                                                        static_cast<uint32_t>(code.size()),
                                                        output.data(),
                                                        static_cast<uint32_t>(output.size()),
                                                        false);
    output.resize(len);
    NS_TEST_EXPECT_MSG_EQ((output == expected), true, tag + ": decompressed data must match");
}

void
SixlowpanGhcMinimumSizeTest::DoRun()
{
    const Ipv6Address src("fe80::21c:daff:fe00:2024");
    const Ipv6Address dst("ff02::1a");
    std::vector<uint8_t> dictionary(SixLowPanGhcEngine::DICTIONARY_SIZE);
    src.GetBytes(dictionary.data());
    dst.GetBytes(dictionary.data() + 16);
    std::copy(g_ghcStaticDictionary.begin(), g_ghcStaticDictionary.end(), dictionary.begin() + 32);

    // The source address and the first two bytes of the destination address
    // are one 18-byte copy of the dictionary: b3 b0 c6, n = 16 + 0 + 2 and
    // s = 6 + 24 + 18. With copies of at most 17 bytes it takes 4 bytes.
    const std::vector<uint8_t> echo(dictionary.begin(), dictionary.begin() + 18);
    const std::vector<uint8_t> echoCode{0xb3, 0xb0, 0xc6};
    NS_TEST_EXPECT_MSG_EQ((Compress(src, dst, echo, 64) == echoCode),
                          true,
                          "address echo: expected b3 b0 c6");
    NS_TEST_EXPECT_MSG_EQ((Compress(src, dst, echo, 3) == echoCode),
                          true,
                          "address echo: must fit in 3 bytes");
    NS_TEST_EXPECT_MSG_EQ(Compress(src, dst, echo, 2).empty(),
                          true,
                          "address echo: does not fit in 2 bytes");
    CheckDecompress(src, dst, echoCode, echo, "address echo");

    // A 20-byte record sent twice: a literal, then one copy of 20 bytes from
    // 20 bytes back, b0 b0 d0 (n = 16 + 2 + 2, s = 0 + 0 + 20). 24 bytes in
    // all; with copies of at most 17 bytes it takes 25.
    const std::vector<uint8_t> record{0xa3, 0x01, 0x64, 0x74, 0x65, 0x6d, 0x70, 0x02, 0x65, 0x31,
                                      0x38, 0x2e, 0x35, 0x03, 0x63, 0x6b, 0x65, 0x6c, 0x76, 0x69};
    std::vector<uint8_t> twice(record);
    twice.insert(twice.end(), record.begin(), record.end());
    std::vector<uint8_t> twiceCode{0x14};
    twiceCode.insert(twiceCode.end(), record.begin(), record.end());
    twiceCode.insert(twiceCode.end(), {0xb0, 0xb0, 0xd0});
    NS_TEST_EXPECT_MSG_EQ((Compress(src, dst, twice, 64) == twiceCode),
                          true,
                          "record sent twice: expected literal then b0 b0 d0");
    CheckDecompress(src, dst, twiceCode, twice, "record sent twice");

    // Five number adjusts in a row copy the whole dictionary:
    // n = 40 + 6 + 2, s = 0 + 0 + 48.
    CheckDecompress(src,
                    dst,
                    {0xb0, 0xb0, 0xb0, 0xb0, 0xb0, 0xf0},
                    dictionary,
                    "five extended-args bytes");

    // No 2-byte sequence of these bytes repeats or occurs in the dictionary.
    std::vector<uint8_t> data(190);
    for (uint32_t t = 0; t < data.size(); t++)
    {
        data[t] = static_cast<uint8_t>(7 * t + 3);
    }
    // Literal opcodes of up to 95 bytes.
    auto literals = [](const std::vector<uint8_t>& bytes) {
        std::vector<uint8_t> code;
        for (uint32_t from = 0; from < bytes.size(); from += SixLowPanGhcEngine::MAX_LITERAL_RUN)
        {
            const auto chunk = std::min<uint32_t>(SixLowPanGhcEngine::MAX_LITERAL_RUN,
                                                  static_cast<uint32_t>(bytes.size()) - from);
            code.push_back(static_cast<uint8_t>(chunk));
            code.insert(code.end(), bytes.begin() + from, bytes.begin() + from + chunk);
        }
        return code;
    };

    // The 190 bytes, then their first 26 bytes again: two full literals and
    // one copy of 26 bytes from 190 bytes back. The number adjust (24) and the
    // start adjust (160) are spread over bf b5 b0, then c4:
    // n = 24 + 0 + 2, s = 4 + 160 + 26. With copies of at most 17 bytes the
    // repeat takes 6 bytes instead of 4.
    std::vector<uint8_t> repeated(data);
    repeated.insert(repeated.end(), data.begin(), data.begin() + 26);
    std::vector<uint8_t> farCode = literals(data);
    farCode.insert(farCode.end(), {0xbf, 0xb5, 0xb0, 0xc4});
    CheckDecompress(src, dst, farCode, repeated, "far copy with three extended-args bytes");
    NS_TEST_EXPECT_MSG_EQ((Compress(src, dst, repeated, 512) == farCode),
                          true,
                          "far copy: expected two literals then bf b5 b0 c4");

    // A 3-byte repeat from 131 bytes back has a gap of 128, which needs two
    // extended-args bytes: the backreference is no smaller than the literal, so
    // the size is that of two literals (134 + 2 bytes) and one zero run.
    std::vector<uint8_t> nearMiss(data.begin(), data.begin() + 131);
    nearMiss.insert(nearMiss.end(), data.begin(), data.begin() + 3);
    nearMiss.insert(nearMiss.end(), 17, 0);
    const std::vector<uint8_t> nearMissCode = Compress(src, dst, nearMiss, 512);
    NS_TEST_EXPECT_MSG_EQ(nearMissCode.size(), 137u, "3-byte repeat with a 128-byte gap");
    CheckDecompress(src, dst, nearMissCode, nearMiss, "3-byte repeat with a 128-byte gap");

    // As two literals 131 of these bytes take 133 bytes, plus the stop code:
    // no benefit, so the result is 0.
    const std::vector<uint8_t> plain(data.begin(), data.begin() + 131);
    NS_TEST_EXPECT_MSG_EQ(Compress(src, dst, plain, 512, true).empty(),
                          true,
                          "incompressible input with stop code: expected 0");

    // Zero runs around two 0x89 bytes: 10 bytes at minimum, 11 greedily.
    const Ipv6Address src2("656b:ab3:b85c:d922:e6c1:1261:fa9e:c333");
    const Ipv6Address dst2("fe80::2100:d79a:d8e5:e064");
    std::vector<uint8_t> zeroRuns(35, 0);
    zeroRuns.push_back(0x89);
    zeroRuns.insert(zeroRuns.end(), 27, 0);
    zeroRuns.push_back(0x89);
    zeroRuns.insert(zeroRuns.end(), 40, 0);
    const std::vector<uint8_t> zeroRunsCode = Compress(src2, dst2, zeroRuns, 512);
    NS_TEST_EXPECT_MSG_EQ(zeroRunsCode.size(), 10u, "zero runs: expected 10 bytes");
    CheckDecompress(src2, dst2, zeroRunsCode, zeroRuns, "zero runs");

    // The addresses hold no zero byte, so the copies come from the static
    // dictionary: 3 bytes at minimum, 4 greedily.
    const Ipv6Address src3("7c33:1495:a0e6:796f:7af6:d889:1136:3280");
    const Ipv6Address dst3("8eb:a1ac:1ac5:b230:63e6:a41f:b8e1:8b3d");
    std::vector<uint8_t> staticZeros(6, 0);
    staticZeros.insert(staticZeros.end(), {0x01, 0x00, 0x01, 0x00, 0x00});
    const std::vector<uint8_t> staticZerosCode = Compress(src3, dst3, staticZeros, 512);
    NS_TEST_EXPECT_MSG_EQ(staticZerosCode.size(), 3u, "static dictionary zeros: expected 3 bytes");
    CheckDecompress(src3, dst3, staticZerosCode, staticZeros, "static dictionary zeros");
}

// ============================================================================
//  Test 6: Compressed size against an exhaustive search
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief GHC compressed size equals an exhaustive search on short inputs.
 *
 * The reference is a shortest path over the decompressor states (input
 * position, start adjust, number adjust) with every transition of RFC 7400
 * Section 2, so it shares no code with the compressor.
 */
class SixlowpanGhcExhaustiveTest : public TestCase
{
  public:
    SixlowpanGhcExhaustiveTest();
    void DoRun() override;

  private:
    /**
     * @brief Minimum bytecode size of an input, by exhaustive search.
     * @param [in] buffer   Dictionary followed by the input.
     * @param [in] inputLen Input length.
     * @return Minimum size in bytes, without Stop Code.
     */
    static uint32_t MinimumSize(const std::vector<uint8_t>& buffer, uint32_t inputLen);
};

SixlowpanGhcExhaustiveTest::SixlowpanGhcExhaustiveTest()
    : TestCase("GHC compressed size equals an exhaustive search on short inputs")
{
}

uint32_t
SixlowpanGhcExhaustiveTest::MinimumSize(const std::vector<uint8_t>& buffer, uint32_t inputLen)
{
    const uint32_t dict = SixLowPanGhcEngine::DICTIONARY_SIZE;
    // Accumulators in units of 8; larger values cannot address the buffer.
    const uint32_t saMax = (dict + inputLen) / 8;
    const uint32_t naMax = inputLen / 8;
    const uint32_t unreached = std::numeric_limits<uint32_t>::max();
    std::vector<uint32_t> size((inputLen + 1) * (saMax + 1) * (naMax + 1), unreached);
    auto at = [&](uint32_t pos, uint32_t sa, uint32_t na) -> uint32_t& {
        return size[(pos * (saMax + 1) + sa) * (naMax + 1) + na];
    };
    auto relax = [](uint32_t& slot, uint32_t value) { slot = std::min(slot, value); };

    at(0, 0, 0) = 0;
    uint32_t minimum = unreached;
    for (uint32_t pos = 0; pos <= inputLen; pos++)
    {
        for (uint32_t sa = 0; sa <= saMax; sa++)
        {
            for (uint32_t na = 0; na <= naMax; na++)
            {
                const uint32_t current = at(pos, sa, na);
                if (current == unreached)
                {
                    continue;
                }
                if (pos == inputLen)
                {
                    minimum = std::min(minimum, current);
                    continue;
                }
                // 101nssss
                for (uint32_t nBit = 0; nBit <= 1; nBit++)
                {
                    for (uint32_t ssss = 0; ssss <= 15; ssss++)
                    {
                        if ((nBit != 0 || ssss != 0) && sa + ssss <= saMax && na + nBit <= naMax)
                        {
                            relax(at(pos, sa + ssss, na + nBit), current + 1);
                        }
                    }
                }
                // 0kkkkkkk
                for (uint32_t k = 1;
                     k <= SixLowPanGhcEngine::MAX_LITERAL_RUN && pos + k <= inputLen;
                     k++)
                {
                    relax(at(pos + k, sa, na), current + 1 + k);
                }
                // 1000nnnn
                for (uint32_t z = 0; z < SixLowPanGhcEngine::MAX_ZERO_RUN && pos + z < inputLen &&
                                     buffer[dict + pos + z] == 0;
                     z++)
                {
                    if (z >= 1)
                    {
                        relax(at(pos + z + 1, sa, na), current + 1);
                    }
                }
                // 11nnnkkk: copy n = na + nnn + 2 bytes from s = kkk + sa + n bytes back
                for (uint32_t nnn = 0; nnn <= 7; nnn++)
                {
                    const uint32_t n = 8 * na + nnn + 2;
                    for (uint32_t kkk = 0; kkk <= 7 && pos + n <= inputLen; kkk++)
                    {
                        const uint32_t s = kkk + 8 * sa + n;
                        if (s <= dict + pos &&
                            std::memcmp(&buffer[dict + pos], &buffer[dict + pos - s], n) == 0)
                        {
                            relax(at(pos + n, 0, 0), current + 1);
                        }
                    }
                }
            }
        }
    }
    return minimum;
}

void
SixlowpanGhcExhaustiveTest::DoRun()
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    Ptr<UniformRandomVariable> rng = CreateObject<UniformRandomVariable>();
    rng->SetStream(1411);

    const std::array<std::pair<std::string, std::string>, 3> addresses{
        {{"fe80::21c:daff:fe00:2024", "ff02::1a"},
         {"2001:db8::ff:fe00:3344", "2001:db8::ff:fe00:1122"},
         {"::", "::"}}};
    const auto alphabet = std::to_array<uint8_t>({0x00, 0x01, 0x02, 0xfe, 0xff});
    constexpr uint32_t maxLen = 24;

    for (uint32_t round = 0; round < 1000; round++)
    {
        const Ipv6Address src(addresses[round % addresses.size()].first.c_str());
        const Ipv6Address dst(addresses[round % addresses.size()].second.c_str());
        std::vector<uint8_t> buffer(SixLowPanGhcEngine::DICTIONARY_SIZE);
        src.GetBytes(buffer.data());
        dst.GetBytes(buffer.data() + 16);
        std::copy(g_ghcStaticDictionary.begin(), g_ghcStaticDictionary.end(), buffer.begin() + 32);

        // Zero runs, dictionary slices, repeats of earlier input, bytes of a small alphabet.
        const uint32_t inputLen = rng->GetInteger(1, maxLen);
        std::vector<uint8_t> input;
        while (input.size() < inputLen)
        {
            switch (rng->GetInteger(0, 3))
            {
            case 0:
                input.insert(input.end(), rng->GetInteger(1, 6), 0);
                break;
            case 1: {
                const uint32_t from = rng->GetInteger(0, 46);
                const uint32_t len = rng->GetInteger(2, 48 - from);
                input.insert(input.end(), buffer.begin() + from, buffer.begin() + from + len);
                break;
            }
            case 2:
                if (!input.empty())
                {
                    const uint32_t from =
                        rng->GetInteger(0, static_cast<uint32_t>(input.size()) - 1);
                    const uint32_t len = rng->GetInteger(1, 8);
                    for (uint32_t t = 0; t < len; t++)
                    {
                        const uint8_t value = input[from + t];
                        input.push_back(value);
                    }
                }
                break;
            default:
                input.push_back(
                    alphabet[rng->GetInteger(0, static_cast<uint32_t>(alphabet.size()) - 1)]);
            }
        }
        input.resize(inputLen);
        buffer.insert(buffer.end(), input.begin(), input.end());

        const uint32_t minimum = MinimumSize(buffer, inputLen);
        const bool stopCode = (round % 4 == 3);
        const uint32_t expected = (minimum < inputLen) ? minimum + (stopCode ? 1 : 0) : 0;
        const std::string tag = "input " + std::to_string(round);

        std::array<uint8_t, 64> compressed{};
        const uint32_t compLen =
            SixLowPanGhcEngine::Compress(src,
                                         dst,
                                         input.data(),
                                         inputLen,
                                         compressed.data(),
                                         static_cast<uint32_t>(compressed.size()),
                                         stopCode);
        NS_TEST_ASSERT_MSG_EQ(compLen,
                              expected,
                              tag + ": size differs from the exhaustive minimum");
        if (compLen > 0)
        {
            std::array<uint8_t, maxLen> decompressed{};
            const uint32_t decompLen = SixLowPanGhcEngine::Decompress(src,
                                                                      dst,
                                                                      compressed.data(),
                                                                      compLen,
                                                                      decompressed.data(),
                                                                      maxLen,
                                                                      stopCode);
            NS_TEST_ASSERT_MSG_EQ(decompLen, inputLen, tag + ": decompressed length mismatch");
            NS_TEST_ASSERT_MSG_EQ(std::memcmp(input.data(), decompressed.data(), inputLen),
                                  0,
                                  tag + ": decompressed data must match");
        }
    }
}

// ============================================================================
//  Test Suite
// ============================================================================

/**
 * @ingroup sixlowpan-tests
 * @brief 6LoWPAN GHC (RFC 7400) Test Suite.
 */
class SixlowpanGhcTestSuite : public TestSuite
{
  public:
    SixlowpanGhcTestSuite();
};

SixlowpanGhcTestSuite::SixlowpanGhcTestSuite()
    : TestSuite("sixlowpan-ghc", Type::UNIT)
{
    AddTestCase(new SixlowpanGhcEngineTest(), TestCase::Duration::QUICK);
    AddTestCase(new SixlowpanGhcHeaderTest(), TestCase::Duration::QUICK);
    AddTestCase(new SixlowpanGhcUdpImplTest(), TestCase::Duration::QUICK);
    AddTestCase(new SixlowpanGhcAppendixATest(), TestCase::Duration::QUICK);
    AddTestCase(new SixlowpanGhcMinimumSizeTest(), TestCase::Duration::QUICK);
    AddTestCase(new SixlowpanGhcExhaustiveTest(), TestCase::Duration::QUICK);
}

static SixlowpanGhcTestSuite g_sixlowpanGhcTestSuite;
