/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ROCE_PACKET_H
#define ROCE_PACKET_H

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

namespace ns3
{

/// Ethernet (22) + IPv6 (40) + UDP (8) + BTH (24) bytes: PackSim's RoCE header
constexpr uint32_t ROCE_HEADER_BYTES = 94;
/// Preamble added on the wire (PackSim EthernetPacket::kPreambleSize)
constexpr uint32_t ROCE_PREAMBLE_BYTES = 8;
/// Minimum frame and MAC control frame size
constexpr uint32_t ROCE_MIN_FRAME_BYTES = 64;
/// Largest RDMA payload of one packet (PackSim kMaxRdmaPayload)
constexpr uint32_t ROCE_MAX_PAYLOAD = 4096;
/// Payload of an ACK or a notify message (PackSim kControlPacketBytes)
constexpr uint32_t ROCE_CONTROL_BYTES = 4;
/// RoCEv2 UDP destination port (PackSim kRoceV2UdpPort)
constexpr uint16_t ROCE_UDP_PORT = 4791;
/// First UDP source port a NIC hands out (PackSim Transport::ephemeralPortCounter_)
constexpr uint16_t ROCE_FIRST_SRC_PORT = 1024;
/// Hop limit of a new packet (PackSim kDefaultHopLimit)
constexpr uint8_t ROCE_DEFAULT_HOP_LIMIT = 64;
/// PackSim thrift PacketColor::GREEN
constexpr uint8_t ROCE_COLOR_GREEN = 0;
/// No NIC port chosen (PackSim std::nullopt)
constexpr uint16_t ROCE_NO_NIC_PORT = 0xffff;
/// BTH opcodes (PackSim BthOpcode)
constexpr uint8_t ROCE_OP_SEND_FIRST = 0;
constexpr uint8_t ROCE_OP_SEND_MIDDLE = 1;         ///< SEND_MIDDLE
constexpr uint8_t ROCE_OP_SEND_LAST = 2;           ///< SEND_LAST
constexpr uint8_t ROCE_OP_SEND_FIRST_AND_LAST = 3; ///< SEND_FIRST_AND_LAST

/**
 * @param first first packet of a send
 * @param last last packet of a message
 * @return the BTH opcode (PackSim RocePacket::setOpcode)
 */
inline uint8_t
RoceOpcode(bool first, bool last)
{
    if (first)
    {
        return last ? ROCE_OP_SEND_FIRST_AND_LAST : ROCE_OP_SEND_FIRST;
    }
    return last ? ROCE_OP_SEND_LAST : ROCE_OP_SEND_MIDDLE;
}

/**
 * @param cos class of service
 * @return DSCP class selector for it (PackSim Ipv6Packet::setDscpFromCos)
 */
inline uint8_t
RoceDscpFromCos(uint32_t cos)
{
    return static_cast<uint8_t>(cos << 3);
}

/**
 * @ingroup roce
 * Kind of a frame.
 */
enum class RocePacketKind : uint8_t
{
    DATA, ///< RoCEv2 SEND packet
    ACK,  ///< RoCEv2 ACK
    PFC,  ///< 802.1Qbb PFC frame
};

/**
 * @ingroup roce
 * A frame. Trivially copyable and stored by value in queues and event
 * arguments; headers are not serialized, their sizes are constants.
 */
struct RocePacket
{
    static constexpr uint8_t ACK_REQ = 1;     ///< Receiver must ACK (message's last packet)
    static constexpr uint8_t LAST = 2;        ///< Last packet of a message
    static constexpr uint8_t TX_CALLBACK = 4; ///< Ends a NIC send turn when transmitted
    static constexpr uint8_t RX_FINAL = 8;    ///< Completes a message once written to memory

    uint32_t srcNode{0}; ///< Source node index
    uint32_t dstNode{0}; ///< Destination node index
    uint32_t srcQpn{0};  ///< Sender's QPN
    uint32_t dstQpn{0};  ///< Receiver's QPN
    uint32_t psn{0};     ///< Packet sequence number
    uint32_t seq{0};     ///< Message sequence number on the QP
    uint32_t payload{0}; ///< Payload bytes
    uint16_t size{0};    ///< Frame bytes without preamble (PackSim getSize)
    uint16_t inPort{0};  ///< Ingress port index at the current node
    uint16_t pfcQuanta{0};                  ///< PFC pause quanta (PFC frames)
    RocePacketKind kind{RocePacketKind::DATA}; ///< Frame kind
    uint8_t flags{0};                       ///< ACK_REQ, LAST, TX_CALLBACK, RX_FINAL

    // PackSim Packet, Ipv6Packet, UdpPacket and RocePacket fields not covered
    // above. The model does not act on them; they are set as PackSim sets them.
    uint16_t tagPort{0}; ///< Ingress port number at the current switch (Packet::Tag::port)
    uint8_t tagPg{0};    ///< Priority group at the current switch (Packet::Tag::pg)
    uint8_t tagColor{ROCE_COLOR_GREEN}; ///< Packet colour (Packet::Tag::color)
    uint16_t heldCredits{0};            ///< Credits held (Packet::heldCredits)
    uint16_t headerSize{0};             ///< Header bytes (Packet::headerSize)
    uint8_t dscp{0};                    ///< DSCP (Ipv6Packet::dscp)
    uint8_t ecn{0};                     ///< ECN, 0 = not ECT (Ipv6Packet::ecn)
    uint8_t hopLimit{255};              ///< Hop limit (Ipv6Packet::hopLimit)
    uint8_t opcode{ROCE_OP_SEND_FIRST}; ///< BTH opcode (RocePacket::opcode)
    uint16_t srcPort{0};                ///< UDP source port (UdpPacket::srcPort)
    uint16_t dstPort{0};                ///< UDP destination port (UdpPacket::dstPort)
    uint32_t immData{0};                ///< Immediate data (RocePacket::immData)
    uint32_t sendOrWriteData{0};        ///< Message data word (RocePacket::sendOrWriteData)
    uint8_t nackTimer{255};             ///< NACK timer (RocePacket::nackTimer)
    bool isNack{false};                 ///< NACK (RocePacket::isNack)
    bool isCnp{false};                  ///< CNP (RocePacket::isCnp)
    bool isWrite{false};                ///< RDMA WRITE (RocePacket::isWrite)
    bool isWriteImm{false};             ///< WRITE with immediate (RocePacket::isWriteImm)
    bool lossRecoveryEnabled{false};    ///< QP has loss recovery (RocePacket::lossRecoveryEnabled)
    uint16_t egressNicPort{ROCE_NO_NIC_PORT}; ///< Sending NIC port (RocePacket::egressNicPort)
    uint16_t dstNicPort{ROCE_NO_NIC_PORT};    ///< Destination NIC port (RocePacket::dstNicPort)

    /**
     * @param f flag
     * @return whether the flag is set
     */
    bool Has(uint8_t f) const
    {
        return (flags & f) != 0;
    }
};

/**
 * @param payload payload bytes
 * @return PackSim getSize() of a RoCE packet with this payload
 */
inline uint16_t
RoceFrameBytes(uint32_t payload)
{
    return static_cast<uint16_t>(std::max(ROCE_HEADER_BYTES + payload, ROCE_MIN_FRAME_BYTES));
}

/**
 * @ingroup roce
 * FIFO ring buffer that allocates nothing until the first push, so that
 * millions of idle ports cost one pointer and three integers each.
 */
template <typename T>
class RoceRing
{
  public:
    /// @return number of elements
    uint32_t Size() const
    {
        return m_size;
    }

    /// @return whether there are no elements
    bool Empty() const
    {
        return m_size == 0;
    }

    /// @return the oldest element
    T& Front()
    {
        return m_buf[m_head];
    }

    /// @return the oldest element
    const T& Front() const
    {
        return m_buf[m_head];
    }

    /**
     * Append an element.
     * @param v element
     */
    void Push(const T& v)
    {
        if (m_size == m_cap)
        {
            Grow();
        }
        m_buf[(m_head + m_size) & (m_cap - 1)] = v;
        m_size++;
    }

    /// Remove the oldest element.
    void Pop()
    {
        m_head = (m_head + 1) & (m_cap - 1);
        m_size--;
    }

  private:
    /// Double the capacity (powers of two).
    void Grow()
    {
        const uint32_t cap = m_cap == 0 ? 4 : 2 * m_cap;
        std::unique_ptr<T[]> buf(new T[cap]);
        for (uint32_t i = 0; i < m_size; i++)
        {
            buf[i] = m_buf[(m_head + i) & (m_cap - 1)];
        }
        m_buf = std::move(buf);
        m_head = 0;
        m_cap = cap;
    }

    std::unique_ptr<T[]> m_buf; ///< Storage
    uint32_t m_head{0};         ///< Index of the oldest element
    uint32_t m_size{0};         ///< Elements stored
    uint32_t m_cap{0};          ///< Capacity (0 or a power of two)
};

/**
 * @ingroup roce
 * xoshiro256++ generator, one per node (PackSim keeps one per context).
 * Seeded from the global seed and the node index so that draws do not depend
 * on the order nodes are built in or on the partition.
 */
class RoceRng
{
  public:
    /**
     * @param seed global seed
     * @param stream stream number (node index)
     */
    void Seed(uint64_t seed, uint64_t stream)
    {
        uint64_t x = seed * 0x9E3779B97F4A7C15ULL ^ (stream + 0x632BE59BD9B4E019ULL);
        for (auto& w : m_s)
        {
            // splitmix64
            x += 0x9E3779B97F4A7C15ULL;
            uint64_t z = x;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            w = z ^ (z >> 31);
        }
    }

    /// @return next 64 random bits
    uint64_t Next()
    {
        const uint64_t result = Rotl(m_s[0] + m_s[3], 23) + m_s[0];
        const uint64_t t = m_s[1] << 17;
        m_s[2] ^= m_s[0];
        m_s[3] ^= m_s[1];
        m_s[1] ^= m_s[2];
        m_s[0] ^= m_s[3];
        m_s[2] ^= t;
        m_s[3] = Rotl(m_s[3], 45);
        return result;
    }

    /**
     * @param n bound, > 0
     * @return uniform integer in [0, n)
     */
    uint32_t Uniform(uint32_t n)
    {
        return static_cast<uint32_t>(((Next() >> 32) * n) >> 32);
    }

    /**
     * Fisher-Yates shuffle.
     * @param first first element
     * @param last one past the last element
     */
    template <typename It>
    void Shuffle(It first, It last)
    {
        const auto n = static_cast<uint32_t>(last - first);
        for (uint32_t i = n; i > 1; i--)
        {
            std::swap(first[i - 1], first[Uniform(i)]);
        }
    }

  private:
    /**
     * @param x value
     * @param k bits
     * @return x rotated left by k
     */
    static uint64_t Rotl(uint64_t x, int k)
    {
        return (x << k) | (x >> (64 - k));
    }

    uint64_t m_s[4]{}; ///< State
};

} // namespace ns3

#endif /* ROCE_PACKET_H */
