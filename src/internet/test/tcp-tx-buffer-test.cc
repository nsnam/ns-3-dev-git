/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#include "ns3/log.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"
#include "ns3/tcp-tx-buffer.h"
#include "ns3/test.h"

#include <algorithm>
#include <limits>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("TcpTxBufferTestSuite");

/**
 * @ingroup internet-test
 * @ingroup tests
 *
 * @brief The TcpTxBuffer Test
 */
class TcpTxBufferTestCase : public TestCase
{
  public:
    /** @brief Constructor */
    TcpTxBufferTestCase();

  private:
    void DoRun() override;
    void DoTeardown() override;

    /** @brief Test if a segment is really set as lost */
    void TestIsLost();
    /** @brief Test the generation of an unsent block */
    void TestNewBlock();
    /** @brief Test the generation of a previously sent block */
    void TestTransmittedBlock();
    /** @brief Test that a guessed (Reno) SACK on the new head is not a loss (see @issueid{1107}) */
    void TestRenoSackDiscard();
    /** @brief Test the duplicate ACK accounting without SACK (see @issueid{1384}) */
    void TestRenoSackPartialAck();
    /** @brief Test the duplicate ACK accounting without SACK, with small segments */
    void TestRenoSackSmallSegments();
    /** @brief Test the generation of the "next" block */
    void TestNextSeg();
    /** @brief Test the logic of merging items in GetTransmittedSegment()
     * which is triggered by CopyFromSequence()*/
    void TestMergeItemsWhenGetTransmittedSegment();
    /** @brief Test that the retransmit accounting is cleared when a
     * retransmitted segment is SACKed (@issueid{1190}) */
    void TestRetransmittedSegmentSacked();
    /**
     * @brief Callback to provide a value of receiver window
     * @returns the receiver window size
     */
    uint32_t GetRWnd() const;
};

TcpTxBufferTestCase::TcpTxBufferTestCase()
    : TestCase("TcpTxBuffer Test")
{
}

void
TcpTxBufferTestCase::DoRun()
{
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestIsLost, this);
    /*
     * Cases for new block:
     * -> is exactly the same as stored
     * -> starts over the boundary, but ends earlier
     * -> starts over the boundary, but ends after
     */
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestNewBlock, this);

    /*
     * Cases for transmitted block:
     * -> is exactly the same as previous
     * -> starts over the boundary, but ends earlier
     * -> starts over the boundary, but ends after
     * -> starts inside a packet, ends right
     * -> starts inside a packet, ends earlier in the same packet
     * -> starts inside a packet, ends in another packet
     */
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestTransmittedBlock, this);
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestNextSeg, this);
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestRenoSackDiscard, this);
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestRenoSackPartialAck, this);
    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestRenoSackSmallSegments, this);

    /*
     * Case for transmitted block:
     *  -> transmitted packets are marked differently for m_lost under some scenarios
     *  -> packets could be small than MSS when socket buffer is not a multiple of MSS.
     *  -> during retransmission, the sender tries to send a full segment but it
     *     should stop to merge items when they have different values for m_lost.
     */
    Simulator::Schedule(Seconds(0),
                        &TcpTxBufferTestCase::TestMergeItemsWhenGetTransmittedSegment,
                        this);

    Simulator::Schedule(Seconds(0), &TcpTxBufferTestCase::TestRetransmittedSegmentSacked, this);

    Simulator::Run();
    Simulator::Destroy();
}

void
TcpTxBufferTestCase::TestIsLost()
{
    Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
    txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
    SequenceNumber32 head(1);
    txBuf->SetHeadSequence(head);
    Ptr<TcpOptionSack> sack = CreateObject<TcpOptionSack>();
    txBuf->SetSegmentSize(1000);
    txBuf->SetDupAckThresh(3);

    txBuf->Add(Create<Packet>(10000));

    for (uint8_t i = 0; i < 10; ++i)
    {
        txBuf->CopyFromSequence(1000, SequenceNumber32((i * 1000) + 1));
    }

    for (uint8_t i = 0; i < 10; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32((i * 1000) + 1)),
                              false,
                              "Lost is true, but it's not");
    }

    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(1001), SequenceNumber32(2001)));
    txBuf->Update(sack->GetSackList());

    for (uint8_t i = 0; i < 10; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32((i * 1000) + 1)),
                              false,
                              "Lost is true, but it's not");
    }

    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(2001), SequenceNumber32(3001)));
    txBuf->Update(sack->GetSackList());

    for (uint8_t i = 0; i < 10; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32((i * 1000) + 1)),
                              false,
                              "Lost is true, but it's not");
    }

    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(3001), SequenceNumber32(4001)));
    txBuf->Update(sack->GetSackList());

    NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32(1)), true, "Lost is true, but it's not");

    for (uint8_t i = 1; i < 10; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32((i * 1000) + 1)),
                              false,
                              "Lost is true, but it's not");
    }
}

uint32_t
TcpTxBufferTestCase::GetRWnd() const
{
    // Assume unlimited receiver window
    return std::numeric_limits<uint32_t>::max();
}

void
TcpTxBufferTestCase::TestNextSeg()
{
    Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
    ;
    txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
    SequenceNumber32 head(1);
    SequenceNumber32 ret;
    SequenceNumber32 retHigh;
    txBuf->SetSegmentSize(150);
    txBuf->SetDupAckThresh(3);
    uint32_t dupThresh = 3;
    uint32_t segmentSize = 150;
    Ptr<TcpOptionSack> sack = CreateObject<TcpOptionSack>();

    // At the beginning the values of dupThresh and segmentSize don't matter
    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          false,
                          "NextSeq should not be returned at the beginning");

    txBuf->SetHeadSequence(head);
    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          false,
                          "NextSeq should not be returned with no data");

    // Add a single, 30000-bytes long, packet
    txBuf->Add(Create<Packet>(30000));
    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          true,
                          "No NextSeq with data at beginning");
    NS_TEST_ASSERT_MSG_EQ(ret.GetValue(),
                          head.GetValue(),
                          "Different NextSeq than expected at the beginning");

    // Simulate sending 100 packets, 150 bytes long each, from seq 1
    for (uint32_t i = 0; i < 100; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                              true,
                              "No NextSeq with data while \"transmitting\"");
        NS_TEST_ASSERT_MSG_EQ(ret,
                              head + (segmentSize * i),
                              "Different NextSeq than expected while \"transmitting\"");
        txBuf->CopyFromSequence(segmentSize, ret);
    }

    // Ok, now simulate we lost the first segment [1;151], and that we have
    // limited transmit. NextSeg should return (up to dupThresh-1) new pieces of data
    SequenceNumber32 lastRet = ret;          // This is like m_highTx
    for (uint32_t i = 1; i < dupThresh; ++i) // iterate dupThresh-1 times (limited transmit)
    {
        SequenceNumber32 begin = head + (segmentSize * i);
        SequenceNumber32 end = begin + segmentSize;
        sack->AddSackBlock(TcpOptionSack::SackBlock(begin, end));
        txBuf->Update(sack->GetSackList());

        // new data expected and sent
        NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                              true,
                              "No NextSeq with SACK block while \"transmitting\"");
        NS_TEST_ASSERT_MSG_EQ(ret,
                              lastRet + segmentSize,
                              "Different NextSeq than expected in limited transmit");
        txBuf->CopyFromSequence(segmentSize, ret);
        sack->ClearSackList();
        lastRet = ret;
    }

    // Limited transmit was ok; now there is the dupThresh-th dupack.
    // Now we need to retransmit the first block..
    sack->AddSackBlock(TcpOptionSack::SackBlock(head + (segmentSize * (dupThresh)),
                                                head + (segmentSize * (dupThresh)) + segmentSize));
    txBuf->Update(sack->GetSackList());
    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          true,
                          "No NextSeq with SACK block for Fast Recovery");
    NS_TEST_ASSERT_MSG_EQ(ret, head, "Different NextSeq than expected for Fast Recovery");
    txBuf->CopyFromSequence(segmentSize, ret);
    sack->ClearSackList();

    // Fast Retransmission was ok; now check some additional dupacks.
    for (uint32_t i = 1; i <= 4; ++i)
    {
        sack->AddSackBlock(
            TcpOptionSack::SackBlock(head + (segmentSize * (dupThresh + i)),
                                     head + (segmentSize * (dupThresh + i)) + segmentSize));
        txBuf->Update(sack->GetSackList());
        NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                              true,
                              "No NextSeq with SACK block after recv dupacks in FR");
        NS_TEST_ASSERT_MSG_EQ(ret,
                              lastRet + segmentSize,
                              "Different NextSeq than expected after recv dupacks in FR");
        txBuf->CopyFromSequence(segmentSize, ret);
        sack->ClearSackList();
        lastRet = ret;
    }

    // Well now we receive a partial ACK, corresponding to the segment we retransmitted.
    // Unfortunately, the next one is lost as well; but NextSeg should be smart enough
    // to give us the next segment (head + segmentSize) to retransmit.
    /* In this particular case, we are checking the fact that we have badly crafted
     * the SACK blocks. Talking in segment, we transmitted 1,2,3,4,5 ... and then
     * received dupack for 1. While receiving these, we crafted SACK block in the
     * way that 2,3,4,... were correctly received. Now, if we receive an ACK for 2,
     * we clearly crafted the corresponding ACK wrongly. TcpTxBuffer should be able
     * to "backoff" that flag on its HEAD (segment 2). We still don't know for segment
     * 3,4 .. so keep them.
     */
    head = head + segmentSize;
    txBuf->DiscardUpTo(head);

    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          true,
                          "No NextSeq with SACK block after receiving partial ACK");
    NS_TEST_ASSERT_MSG_EQ(ret,
                          head,
                          "Different NextSeq than expected after receiving partial ACK ");
    txBuf->CopyFromSequence(segmentSize, ret);

    // Now, check for one more dupack...
    sack->AddSackBlock(
        TcpOptionSack::SackBlock(head + (segmentSize * (dupThresh + 6)),
                                 head + (segmentSize * (dupThresh + 6)) + segmentSize));
    txBuf->Update(sack->GetSackList());
    NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                          true,
                          "No NextSeq with SACK block after recv dupacks after partial ack");
    NS_TEST_ASSERT_MSG_EQ(ret,
                          lastRet + segmentSize,
                          "Different NextSeq than expected after recv dupacks after partial ack");
    txBuf->CopyFromSequence(segmentSize, ret);
    sack->ClearSackList();
    head = lastRet = ret + segmentSize;

    // And now ack everything we sent to date!
    txBuf->DiscardUpTo(head);

    // And continue normally until the end
    for (uint32_t i = 0; i < 93; ++i)
    {
        NS_TEST_ASSERT_MSG_EQ(txBuf->NextSeg(&ret, &retHigh, false),
                              true,
                              "No NextSeq with data while \"transmitting\"");
        NS_TEST_ASSERT_MSG_EQ(ret,
                              head + (segmentSize * i),
                              "Different NextSeq than expected while \"transmitting\"");
        txBuf->CopyFromSequence(segmentSize, ret);
    }

    txBuf->DiscardUpTo(ret + segmentSize);
    NS_TEST_ASSERT_MSG_EQ(txBuf->Size(), 0, "Data inside the buffer");
}

void
TcpTxBufferTestCase::TestRenoSackDiscard()
{
    // With SACK disabled, each dupack is accounted for by presuming that one
    // segment has been delivered (AddRenoSack), without marking any segment.
    // A cumulative ACK for the head alone does not change that amount, and
    // the buffer must not mark the new head as lost; whether it is lost is
    // decided by the socket
    const uint32_t segmentSize = 100;
    const uint32_t dupAckThresh = 3;

    for (uint32_t guesses = 1; guesses <= dupAckThresh; ++guesses)
    {
        Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
        txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
        txBuf->SetHeadSequence(SequenceNumber32(1));
        txBuf->SetSegmentSize(segmentSize);
        txBuf->SetSackEnabled(false);
        txBuf->SetDupAckThresh(dupAckThresh);

        txBuf->Add(Create<Packet>(segmentSize * 8));
        for (uint32_t i = 0; i < 8; ++i)
        {
            txBuf->CopyFromSequence(segmentSize, SequenceNumber32(1 + i * segmentSize));
        }

        for (uint32_t i = 0; i < guesses; ++i)
        {
            txBuf->AddRenoSack();
        }
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(),
                              guesses * segmentSize,
                              "Reno SACKs not accounted for");
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetSacked(), 0, "Reno SACKs written to the scoreboard");
        NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                              (8 - guesses) * segmentSize,
                              "Reno SACKs not removed from the bytes in flight");

        // The cumulative ACK acknowledges the first segment only
        txBuf->DiscardUpTo(SequenceNumber32(1 + segmentSize));
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(),
                              guesses * segmentSize,
                              "Reno SACKs not kept with " << guesses << " guessed SACKs");
        NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                              (7 - guesses) * segmentSize,
                              "Wrong bytes in flight with " << guesses << " guessed SACKs");
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetLost(),
                              0,
                              "A segment was marked as lost with " << guesses << " guessed SACKs");
        NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32(1 + segmentSize)),
                              false,
                              "New head marked as lost with " << guesses << " guessed SACKs");

        txBuf->ResetRenoSack();
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(), 0, "Guessed SACKs not reset");
        NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                              7 * segmentSize,
                              "Guessed SACKs not returned to the bytes in flight");
    }
}

void
TcpTxBufferTestCase::TestRenoSackPartialAck()
{
    // With SACK disabled and segments of full size, a cumulative ACK for n
    // segments removes n - 1 guesses (RFC 6582, Section 3.2, step 3), and the
    // guesses never exceed the segments outstanding after the head
    const uint32_t segmentSize = 100;
    const uint32_t numSegments = 8;

    /// Parameters and expected result of a cumulative ACK
    struct PartialAckCase
    {
        uint32_t dupAcks;         //!< Duplicate ACKs received before the cumulative ACK
        uint32_t ackedSegments;   //!< Segments acknowledged by the cumulative ACK
        uint32_t expectedGuesses; //!< Guesses expected after the cumulative ACK
    };

    const std::vector<PartialAckCase> cases{
        {3, 2, 2},  // one guess acknowledged
        {3, 3, 1},  // two guesses acknowledged
        {3, 4, 0},  // all the guesses acknowledged
        {1, 3, 0},  // more segments acknowledged than guesses
        {7, 2, 5},  // limited to the five segments after the new head
        {10, 1, 6}, // surplus dupacks, limited before and after the ACK
        {7, 7, 0},  // only the new head is left
    };

    for (const auto& c : cases)
    {
        Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
        txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
        txBuf->SetHeadSequence(SequenceNumber32(1));
        txBuf->SetSegmentSize(segmentSize);
        txBuf->SetSackEnabled(false);
        txBuf->SetDupAckThresh(3);

        txBuf->Add(Create<Packet>(segmentSize * numSegments));
        for (uint32_t i = 0; i < numSegments; ++i)
        {
            txBuf->CopyFromSequence(segmentSize, SequenceNumber32(1 + i * segmentSize));
        }

        for (uint32_t i = 0; i < c.dupAcks; ++i)
        {
            txBuf->AddRenoSack();
        }
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(),
                              std::min(c.dupAcks, numSegments - 1) * segmentSize,
                              "Wrong guesses after " << c.dupAcks << " dupacks");

        const uint32_t left = numSegments - c.ackedSegments;
        txBuf->DiscardUpTo(SequenceNumber32(1 + c.ackedSegments * segmentSize));
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(),
                              c.expectedGuesses * segmentSize,
                              "Wrong guesses after " << c.dupAcks << " dupacks and an ACK for "
                                                     << c.ackedSegments << " segments");
        NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                              (left - c.expectedGuesses) * segmentSize,
                              "Wrong bytes in flight after "
                                  << c.dupAcks << " dupacks and an ACK for " << c.ackedSegments
                                  << " segments");

        // The socket marks the new head as lost on a partial ACK; that does
        // not change the guesses
        txBuf->MarkHeadAsLost();
        NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(),
                              c.expectedGuesses * segmentSize,
                              "Guesses changed by marking the head as lost");
        NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                              (left - 1 - c.expectedGuesses) * segmentSize,
                              "Wrong bytes in flight after marking the head as lost");
    }
}

void
TcpTxBufferTestCase::TestRenoSackSmallSegments()
{
    // The accounting is in bytes: a dupack adds one segment size whatever the
    // size of the segments sent (RFC 5681, Section 3.2), and a cumulative ACK
    // removes the bytes acknowledged, less one segment size if it acknowledges
    // at least that much (RFC 6582, Section 3.2)
    const uint32_t segmentSize = 100;
    const uint32_t smallSegment = 40;
    const uint32_t numSegments = 20;

    Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
    txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
    txBuf->SetHeadSequence(SequenceNumber32(1));
    txBuf->SetSegmentSize(segmentSize);
    txBuf->SetSackEnabled(false);
    txBuf->SetDupAckThresh(3);

    txBuf->Add(Create<Packet>(smallSegment * numSegments));
    for (uint32_t i = 0; i < numSegments; ++i)
    {
        txBuf->CopyFromSequence(smallSegment, SequenceNumber32(1 + i * smallSegment));
    }

    for (uint32_t i = 0; i < 3; ++i)
    {
        txBuf->AddRenoSack();
    }
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(), 300, "A dupack is not one segment size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(), 500, "Wrong bytes in flight after 3 dupacks");

    // 40 bytes acknowledged, less than a segment size: nothing is added back
    txBuf->DiscardUpTo(SequenceNumber32(1 + smallSegment));
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(), 260, "Wrong guesses after a small ACK");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(), 500, "Wrong bytes in flight after a small ACK");

    // 120 bytes acknowledged: 120 removed and one segment size added back
    txBuf->DiscardUpTo(SequenceNumber32(1 + 4 * smallSegment));
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(), 240, "Wrong guesses after a larger ACK");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(), 400, "Wrong bytes in flight after a larger ACK");

    // The guesses are limited to the 600 bytes sent after the head
    for (uint32_t i = 0; i < 10; ++i)
    {
        txBuf->AddRenoSack();
    }
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRenoSacked(), 600, "Guesses not limited");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(), smallSegment, "The head is not in flight");
}

void
TcpTxBufferTestCase::TestNewBlock()
{
    // Manually recreating all the conditions
    Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
    txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
    txBuf->SetHeadSequence(SequenceNumber32(1));
    txBuf->SetSegmentSize(100);

    // get a packet which is exactly the same stored
    Ptr<Packet> p1 = Create<Packet>(100);
    txBuf->Add(p1);

    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(1)),
                          100,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          0,
                          "TxBuf miscalculates size of in flight segments");

    Ptr<Packet> ret = txBuf->CopyFromSequence(100, SequenceNumber32(1))->GetPacketCopy();
    NS_TEST_ASSERT_MSG_EQ(ret->GetSize(), 100, "Returned packet has different size than requested");
    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(1)),
                          100,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          100,
                          "TxBuf miscalculates size of in flight segments");

    txBuf->DiscardUpTo(SequenceNumber32(101));
    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(101)),
                          0,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          0,
                          "TxBuf miscalculates size of in flight segments");

    // starts over the boundary, but ends earlier

    Ptr<Packet> p2 = Create<Packet>(100);
    txBuf->Add(p2);

    ret = txBuf->CopyFromSequence(50, SequenceNumber32(101))->GetPacketCopy();
    NS_TEST_ASSERT_MSG_EQ(ret->GetSize(), 50, "Returned packet has different size than requested");
    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(151)),
                          50,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          50,
                          "TxBuf miscalculates size of in flight segments");

    // starts over the boundary, but ends after
    Ptr<Packet> p3 = Create<Packet>(100);
    txBuf->Add(p3);

    ret = txBuf->CopyFromSequence(70, SequenceNumber32(151))->GetPacketCopy();
    NS_TEST_ASSERT_MSG_EQ(ret->GetSize(), 70, "Returned packet has different size than requested");
    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(221)),
                          80,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          120,
                          "TxBuf miscalculates size of in flight segments");

    ret = txBuf->CopyFromSequence(3000, SequenceNumber32(221))->GetPacketCopy();
    NS_TEST_ASSERT_MSG_EQ(ret->GetSize(), 80, "Returned packet has different size than requested");
    NS_TEST_ASSERT_MSG_EQ(txBuf->SizeFromSequence(SequenceNumber32(301)),
                          0,
                          "TxBuf miscalculates size");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          200,
                          "TxBuf miscalculates size of in flight segments");

    // Clear everything
    txBuf->DiscardUpTo(SequenceNumber32(381));
    NS_TEST_ASSERT_MSG_EQ(txBuf->Size(), 0, "Size is different than expected");
}

void
TcpTxBufferTestCase::TestMergeItemsWhenGetTransmittedSegment()
{
    TcpTxBuffer txBuf;
    SequenceNumber32 head(1);
    txBuf.SetHeadSequence(head);
    txBuf.SetSegmentSize(2000);

    txBuf.Add(Create<Packet>(2000));
    txBuf.CopyFromSequence(1000, SequenceNumber32(1));
    txBuf.CopyFromSequence(1000, SequenceNumber32(1001));
    txBuf.MarkHeadAsLost();

    // GetTransmittedSegment() will be called and handle the case that two items
    // have different m_lost value.
    txBuf.CopyFromSequence(2000, SequenceNumber32(1));
}

void
TcpTxBufferTestCase::TestRetransmittedSegmentSacked()
{
    // @issueid{1190}: when a retransmitted segment is SACKed (before its cumulative
    // ACK), the retransmit byte counter must be decremented; otherwise
    // BytesInFlight() keeps over-counting that segment.
    const uint32_t segmentSize = 1000;
    Ptr<TcpTxBuffer> txBuf = CreateObject<TcpTxBuffer>();
    txBuf->SetRWndCallback(MakeCallback(&TcpTxBufferTestCase::GetRWnd, this));
    txBuf->SetHeadSequence(SequenceNumber32(1));
    txBuf->SetSegmentSize(segmentSize);
    txBuf->SetDupAckThresh(3);

    // Send 10 segments (seq 1..10000).
    txBuf->Add(Create<Packet>(10 * segmentSize));
    for (uint8_t i = 0; i < 10; ++i)
    {
        txBuf->CopyFromSequence(segmentSize, SequenceNumber32((i * segmentSize) + 1));
    }
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRetransmitsCount(), 0, "No retransmits yet");
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(), 10 * segmentSize, "All segments in flight");

    // SACK segments 6, 7 and 8 so that the earlier segments (including seg 2) are
    // declared lost while the head (seq 1) remains unacknowledged. The head is
    // never SACKed: it advances only via cumulative ACK.
    Ptr<TcpOptionSack> sack = CreateObject<TcpOptionSack>();
    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(5001), SequenceNumber32(6001)));
    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(6001), SequenceNumber32(7001)));
    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(7001), SequenceNumber32(8001)));
    txBuf->Update(sack->GetSackList());
    NS_TEST_ASSERT_MSG_EQ(txBuf->IsLost(SequenceNumber32(1001)), true, "Segment 2 should be lost");

    // Retransmit segment 2 (a non-head segment): it is now accounted as a
    // retransmission.
    txBuf->CopyFromSequence(segmentSize, SequenceNumber32(1001));
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRetransmitsCount(),
                          segmentSize,
                          "Retransmitted segment must be counted in m_retrans");

    // The retransmitted segment is now SACKed. Its retransmit accounting must be
    // cleared, and it must no longer be counted as bytes in flight.
    sack->AddSackBlock(TcpOptionSack::SackBlock(SequenceNumber32(1001), SequenceNumber32(2001)));
    txBuf->Update(sack->GetSackList());
    NS_TEST_ASSERT_MSG_EQ(txBuf->GetRetransmitsCount(),
                          0,
                          "m_retrans must be cleared when the retransmitted segment is SACKed");
    // Of the 10 segments: 4 are SACKed (2, 6, 7, 8) and 4 are lost (1, 3, 4, 5),
    // leaving 2 genuinely in flight (9, 10). With the retransmit accounting
    // correctly cleared this is 2 * segmentSize; the bug left it inflated by the
    // stale retransmit (one extra segment).
    NS_TEST_ASSERT_MSG_EQ(txBuf->BytesInFlight(),
                          2 * segmentSize,
                          "SACKed retransmitted segment must not inflate BytesInFlight");
}

void
TcpTxBufferTestCase::TestTransmittedBlock()
{
}

void
TcpTxBufferTestCase::DoTeardown()
{
}

/**
 * @ingroup internet-test
 *
 * @brief the TestSuite for the TcpTxBuffer test case
 */
class TcpTxBufferTestSuite : public TestSuite
{
  public:
    TcpTxBufferTestSuite()
        : TestSuite("tcp-tx-buffer", Type::UNIT)
    {
        AddTestCase(new TcpTxBufferTestCase, TestCase::Duration::QUICK);
    }
};

static TcpTxBufferTestSuite g_tcpTxBufferTestSuite; //!< Static variable for test initialization
