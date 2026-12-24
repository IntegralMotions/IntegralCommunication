#include "IntegralCommunication/CobsEncodedCommunication.h"
#include "IntegralCommunication/Communication.h"

#include <Encoding/CobsEncoding.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <gtest/gtest.h>
#include <limits>
#include <utility>
#include <vector>

class CobsFakeCommunication : public Communication {
  public:
    size_t writeLimit = std::numeric_limits<size_t>::max();

    const std::vector<uint8_t>& written() const {
        return _written;
    }

    void pushIncoming(const std::vector<uint8_t>& data) {
        _incoming.insert(_incoming.end(), data.begin(), data.end());
    }

  private:
    size_t writeImpl(const uint8_t* data, size_t size) override {
        size = std::min(size, writeLimit);
        _written.insert(_written.end(), data, data + size);
        return size;
    }

    size_t availableImpl() override {
        return _incoming.size();
    }

    size_t readImpl(uint8_t* data, size_t size) override {
        const size_t toRead = std::min(size, _incoming.size());
        if (toRead == 0U) {
            return 0;
        }

        std::memcpy(data, _incoming.data(), toRead);
        _incoming.erase(_incoming.begin(), _incoming.begin() + static_cast<std::ptrdiff_t>(toRead));
        return toRead;
    }

    std::vector<uint8_t> _written;
    std::vector<uint8_t> _incoming;
};

std::vector<uint8_t> encodeCobsFrame(const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> frame(IntegralMotions::Encoding::CobsEncoding::getEncodedBufferSize(payload.size()) + 1U);
    const size_t encodedLen =
        IntegralMotions::Encoding::CobsEncoding::encodeBuffer(payload.data(), payload.size(), frame.data());
    frame.resize(encodedLen + 1U);
    frame[encodedLen] = IntegralMotions::Encoding::CobsEncoding::Delimiter;
    return frame;
}

TEST(CobsEncodedCommunicationTests, WriteMessageEncodesAndForwardsDelimitedFrame) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    const std::vector<uint8_t> payload = {0x01, 0x00, 0x02, 0xFF};
    const std::vector<uint8_t> expected = encodeCobsFrame(payload);

    ASSERT_TRUE(comm.writeMessage(payload.data(), payload.size()));
    EXPECT_EQ(fake.written(), expected);
}

TEST(CobsEncodedCommunicationTests, WriteMessageReturnsFalseWhenTransportIsBusy) {
    CobsFakeCommunication fake;
    fake.writeLimit = 0;
    CobsEncodedCommunication comm(fake, 128, 128);
    const uint8_t payload[] = {0x01, 0x02};

    EXPECT_FALSE(comm.writeMessage(payload, sizeof(payload)));
    EXPECT_TRUE(fake.written().empty());
}

TEST(CobsEncodedCommunicationTests, WriteMessageReturnsFalseWhenOnlyDelimiterIsRejected) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);
    const std::vector<uint8_t> payload = {0x01, 0x00, 0x02};
    auto prefix = encodeCobsFrame(payload);
    prefix.pop_back();
    fake.writeLimit = prefix.size();

    EXPECT_FALSE(comm.writeMessage(payload.data(), payload.size()));
    EXPECT_EQ(fake.written(), prefix);
}

TEST(CobsEncodedCommunicationTests, WriteMessageReturnsFalseWhenTransmitBufferIsTooSmall) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 4, 128);

    const std::vector<uint8_t> payload = {0x01, 0x02, 0x03, 0x04};

    EXPECT_FALSE(comm.writeMessage(payload.data(), payload.size()));
    EXPECT_TRUE(fake.written().empty());
}

TEST(CobsEncodedCommunicationTests, ResetReceiveDiscardsBufferedFramesAndPrefixes) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 32, 32);
    auto incoming = encodeCobsFrame({1});
    const auto oldFrame = encodeCobsFrame({2});
    incoming.insert(incoming.end(), oldFrame.begin(), oldFrame.end());
    incoming.push_back(3); // Start an incomplete third frame.
    fake.pushIncoming(incoming);

    uint8_t decoded[32]{};
    size_t length = 0;
    ASSERT_TRUE(comm.readMessage(decoded, sizeof(decoded), length));
    ASSERT_EQ(length, 1U);
    EXPECT_EQ(decoded[0], 1U);

    comm.resetReceive();
    fake.pushIncoming(encodeCobsFrame({4}));
    ASSERT_TRUE(comm.readMessage(decoded, sizeof(decoded), length));
    ASSERT_EQ(length, 1U);
    EXPECT_EQ(decoded[0], 4U);
    EXPECT_FALSE(comm.readMessage(decoded, sizeof(decoded), length));
}

TEST(CobsEncodedCommunicationTests, ResetReceiveClearsOversizedFrameDiscardMode) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 32, 4);
    fake.pushIncoming({1, 1, 1, 1});
    uint8_t decoded[4]{};
    size_t length = 0;
    ASSERT_FALSE(comm.readMessage(decoded, sizeof(decoded), length));

    comm.resetReceive();
    fake.pushIncoming(encodeCobsFrame({5}));
    ASSERT_TRUE(comm.readMessage(decoded, sizeof(decoded), length));
    ASSERT_EQ(length, 1U);
    EXPECT_EQ(decoded[0], 5U);
}

TEST(CobsEncodedCommunicationTests, ReadMessageReturnsFalseWhenNoData) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    uint8_t out[32] = {};
    size_t outLen = 0;

    const bool result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_FALSE(result);
    EXPECT_EQ(outLen, 0U);
}

TEST(CobsEncodedCommunicationTests, ReadMessageNonBlockingPartialThenFull) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    const std::vector<uint8_t> payload = {0x10, 0x00, 0x20, 0x30};
    const std::vector<uint8_t> encoded = encodeCobsFrame(payload);

    ASSERT_GT(encoded.size(), 1U);

    const size_t partialLen = encoded.size() - 1U;
    fake.pushIncoming(std::vector<uint8_t>(encoded.begin(), encoded.begin() + static_cast<std::ptrdiff_t>(partialLen)));

    uint8_t out[32] = {};
    size_t outLen = 0;
    bool result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_FALSE(result);
    EXPECT_EQ(outLen, 0U);

    fake.pushIncoming(std::vector<uint8_t>(encoded.begin() + static_cast<std::ptrdiff_t>(partialLen), encoded.end()));

    result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_TRUE(result);
    EXPECT_EQ(outLen, payload.size());
    for (size_t i = 0; i < payload.size(); i++) {
        EXPECT_EQ(out[i], payload[i]) << "byte " << i << " mismatch";
    }
}

TEST(CobsEncodedCommunicationTests, ReadTwoMessagesBackToBack) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    const std::vector<uint8_t> msg1 = {0x01, 0x00, 0x03};
    const std::vector<uint8_t> msg2 = {0xAA, 0xBB, 0x00, 0xDD};
    const std::vector<uint8_t> enc1 = encodeCobsFrame(msg1);
    const std::vector<uint8_t> enc2 = encodeCobsFrame(msg2);

    std::vector<uint8_t> combined;
    combined.reserve(enc1.size() + enc2.size());
    combined.insert(combined.end(), enc1.begin(), enc1.end());
    combined.insert(combined.end(), enc2.begin(), enc2.end());
    fake.pushIncoming(combined);

    uint8_t out[32] = {};
    size_t outLen = 0;

    bool result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_TRUE(result);
    EXPECT_EQ(outLen, msg1.size());
    for (size_t i = 0; i < msg1.size(); i++) {
        EXPECT_EQ(out[i], msg1[i]) << "msg1 byte " << i << " mismatch";
    }

    std::memset(out, 0, sizeof(out));
    result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_TRUE(result);
    EXPECT_EQ(outLen, msg2.size());
    for (size_t i = 0; i < msg2.size(); i++) {
        EXPECT_EQ(out[i], msg2[i]) << "msg2 byte " << i << " mismatch";
    }

    result = comm.readMessage(out, sizeof(out), outLen);
    EXPECT_FALSE(result);
    EXPECT_EQ(outLen, 0U);
}

TEST(CobsEncodedCommunicationTests, ReadsEmptyPayload) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    fake.pushIncoming(encodeCobsFrame({}));

    uint8_t out[1] = {};
    size_t outLen = 123;

    EXPECT_TRUE(comm.readMessage(out, sizeof(out), outLen));
    EXPECT_EQ(outLen, 0U);
}

TEST(CobsEncodedCommunicationTests, ConsumesMalformedFrameAndContinuesWithNextFrame) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 128, 128);

    const std::vector<uint8_t> validPayload = {0x44, 0x00, 0x55};
    std::vector<uint8_t> incoming = {0x03, 0x11, IntegralMotions::Encoding::CobsEncoding::Delimiter};
    const std::vector<uint8_t> validFrame = encodeCobsFrame(validPayload);
    incoming.insert(incoming.end(), validFrame.begin(), validFrame.end());
    fake.pushIncoming(incoming);

    uint8_t out[32] = {};
    size_t outLen = 0;

    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));
    EXPECT_EQ(outLen, 0U);

    EXPECT_TRUE(comm.readMessage(out, sizeof(out), outLen));
    ASSERT_EQ(outLen, validPayload.size());
    for (size_t i = 0; i < validPayload.size(); i++) {
        EXPECT_EQ(out[i], validPayload[i]) << "byte " << i << " mismatch";
    }
}

TEST(CobsEncodedCommunicationTests, DropsOversizedFrameAcrossReadsAndKeepsFollowingFrame) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 8, 8);
    uint8_t out[16]{};
    size_t outLen = 0;

    fake.pushIncoming({0x0C, 1, 2, 3});
    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));
    fake.pushIncoming({4, 5, 6, 7});
    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));
    fake.pushIncoming({8, 9});
    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));

    // The oversized tail looks like its own COBS frame. Only the frame after its delimiter is valid.
    fake.pushIncoming({0x02, 0xAA, 0x00, 0x02, 0x55, 0x00});
    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));
    EXPECT_EQ(outLen, 0U);
    EXPECT_EQ(fake.available(), 0U);

    ASSERT_TRUE(comm.readMessage(out, sizeof(out), outLen));
    ASSERT_EQ(outLen, 1U);
    EXPECT_EQ(out[0], 0x55);
}

TEST(CobsEncodedCommunicationTests, AcceptsFrameThatFitsExactlyIncludingDelimiter) {
    CobsFakeCommunication fake;
    CobsEncodedCommunication comm(fake, 4, 4);
    uint8_t out[2]{};
    size_t outLen = 0;

    fake.pushIncoming({0x03, 0x44, 0x55});
    EXPECT_FALSE(comm.readMessage(out, sizeof(out), outLen));
    fake.pushIncoming({0x00});

    ASSERT_TRUE(comm.readMessage(out, sizeof(out), outLen));
    ASSERT_EQ(outLen, 2U);
    EXPECT_EQ(out[0], 0x44);
    EXPECT_EQ(out[1], 0x55);
}

TEST(CobsEncodedCommunicationTests, MovesPreserveOversizedFrameDiscardAndItsTransport) {
    CobsFakeCommunication sourceTransport;
    CobsFakeCommunication destinationTransport;
    CobsEncodedCommunication source(sourceTransport, 4, 4);
    CobsEncodedCommunication destination(destinationTransport, 4, 4);
    uint8_t out[4]{};
    size_t outLen = 0;

    sourceTransport.pushIncoming({0x05, 0x11, 0x22, 0x33});
    EXPECT_FALSE(source.readMessage(out, sizeof(out), outLen));

    CobsEncodedCommunication moved(std::move(source));
    sourceTransport.pushIncoming({0x44});
    EXPECT_FALSE(moved.readMessage(out, sizeof(out), outLen));
    EXPECT_EQ(sourceTransport.available(), 0U);

    destination = std::move(moved);
    sourceTransport.pushIncoming({0x00, 0x02, 0x66, 0x00});
    destinationTransport.pushIncoming({0x02, 0x77, 0x00});
    EXPECT_FALSE(destination.readMessage(out, sizeof(out), outLen));
    ASSERT_TRUE(destination.readMessage(out, sizeof(out), outLen));
    ASSERT_EQ(outLen, 1U);
    EXPECT_EQ(out[0], 0x66);
    EXPECT_EQ(destinationTransport.available(), 3U);
}
