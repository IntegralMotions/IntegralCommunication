#include "IntegralCommunication/BufferedCommunication.h"
#include "IntegralCommunication/CobsEncodedCommunication.h"
#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

class TestBufferedCommunication : public BufferedCommunication {
  public:
    using BufferedCommunication::buffer;
    using BufferedCommunication::bufferIndex;
    using BufferedCommunication::bufferSize;

    TestBufferedCommunication(uint8_t* buffer, size_t bufferSize) : BufferedCommunication(buffer, bufferSize) {}

    bool blocked = false;

    const std::vector<uint8_t>& sink() const {
        return _sink;
    }

  private:
    size_t writeImpl(const uint8_t* data, size_t size) override {
        if (blocked) {
            return 0;
        }
        _sink.insert(_sink.end(), data, data + size);
        return size; // simulate full write
    }

    size_t availableImpl() override {
        return 0;
    }
    size_t readImpl(uint8_t*, size_t) override {
        return 0;
    }

    std::vector<uint8_t> _sink;
};

TEST(BufferedCommunicationTests, FlushingPartialCobsFrameDoesNotRestoreFrameBoundary) {
    uint8_t buffer[3]{};
    TestBufferedCommunication transport(buffer, sizeof(buffer));
    CobsEncodedCommunication comm(transport, 32, 32);
    const uint8_t payload[] = {1, 2};

    transport.blocked = true;
    ASSERT_FALSE(comm.writeMessage(payload, sizeof(payload)));
    EXPECT_TRUE(transport.sink().empty());
    transport.blocked = false;
    transport.flush();
    ASSERT_EQ(transport.sink(), (std::vector<uint8_t>{3, 1, 2}));

    // Here the missing suffix is known: only the delimiter was rejected.
    const uint8_t delimiter = 0;
    ASSERT_EQ(transport.write(&delimiter, 1), 1U);
    ASSERT_TRUE(comm.writeMessage(payload, sizeof(payload)));
    transport.flush();
    EXPECT_EQ(transport.sink(), (std::vector<uint8_t>{3, 1, 2, 0, 3, 1, 2, 0}));
}

TEST(BufferedCommunicationTests, WriteDoesNotFlushWhenNotFull) {
    uint8_t buffer[8] = {};
    TestBufferedCommunication comm(buffer, sizeof(buffer));

    const uint8_t data[] = {1, 2, 3};
    comm.write(data, sizeof(data));

    EXPECT_EQ(comm.sink().size(), 0u);
    EXPECT_EQ(comm.bufferIndex(), sizeof(data));
    for (size_t i = 0; i < sizeof(data); ++i) {
        EXPECT_EQ(comm.buffer()[i], data[i]);
    }
}

TEST(BufferedCommunicationTests, WriteFlushesWhenBufferFullAndKeepsRemainderInBuffer) {
    uint8_t buffer[4] = {};
    TestBufferedCommunication comm(buffer, sizeof(buffer));

    const uint8_t data[] = {10, 20, 30, 40, 50, 60};
    comm.write(data, sizeof(data));

    const auto& sink = comm.sink();
    ASSERT_EQ(sink.size(), 4u);
    EXPECT_EQ(sink[0], 10);
    EXPECT_EQ(sink[1], 20);
    EXPECT_EQ(sink[2], 30);
    EXPECT_EQ(sink[3], 40);

    EXPECT_EQ(comm.bufferIndex(), 2u);
    EXPECT_EQ(comm.buffer()[0], 50);
    EXPECT_EQ(comm.buffer()[1], 60);
}

class TestBufferedCommunicationPartial : public BufferedCommunication {
  public:
    using BufferedCommunication::bufferIndex;

    TestBufferedCommunicationPartial(uint8_t* buffer, size_t bufferSize, size_t maxPerCall)
        : BufferedCommunication(buffer, bufferSize), _maxPerCall(maxPerCall) {}

    const std::vector<uint8_t>& sink() const {
        return _sink;
    }

  private:
    size_t writeImpl(const uint8_t* data, size_t size) override {
        const size_t toWrite = std::min(size, _maxPerCall);
        _sink.insert(_sink.end(), data, data + toWrite);
        return toWrite;
    }

    size_t availableImpl() override {
        return 0;
    }
    size_t readImpl(uint8_t*, size_t) override {
        return 0;
    }

    std::vector<uint8_t> _sink;
    size_t _maxPerCall;
};

TEST(BufferedCommunicationTests, FlushHandlesPartialWritesCorrectly) {
    uint8_t buffer[8] = {};
    TestBufferedCommunicationPartial comm(buffer, sizeof(buffer), 3);

    const uint8_t data[] = {1, 2, 3, 4, 5};
    comm.write(data, sizeof(data));

    comm.flush();

    const auto& sink = comm.sink();
    ASSERT_EQ(sink.size(), sizeof(data));
    for (size_t i = 0; i < sizeof(data); ++i) {
        EXPECT_EQ(sink[i], data[i]);
    }
    EXPECT_EQ(comm.bufferIndex(), 0u);
}
