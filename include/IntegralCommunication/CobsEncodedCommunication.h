#pragma once

#include <cstddef>
#include <cstdint>

#include "Communication.h"
#include <Diagnostics/Logger.h>

/**
 * @brief Communication wrapper that frames messages with COBS encoding.
 *
 * CobsEncodedCommunication writes each message as a COBS-encoded payload
 * followed by the COBS delimiter byte. Reads collect bytes until the delimiter
 * is found, decode one complete frame, and keep any later bytes buffered for
 * the next readMessage call.
 */
class CobsEncodedCommunication {
  public:
    /**
     * @brief Creates a COBS-framed communication wrapper.
     *
     * @param inner Underlying transport; must outlive the wrapper and any wrapper it is moved into.
     * @param txSize Number of bytes allocated for encoded outgoing frames.
     * @param rxSize Receive capacity in bytes, including the frame delimiter.
     */
    CobsEncodedCommunication(Communication& inner, size_t txSize, size_t rxSize);
    /** The non-owning logger must outlive this wrapper. */
    CobsEncodedCommunication(Communication& inner, size_t txSize, size_t rxSize,
                             IntegralMotions::Diagnostics::Logger& logger);

    /**
     * @brief Releases the internal transmit and receive buffers.
     */
    ~CobsEncodedCommunication();

    CobsEncodedCommunication(const CobsEncodedCommunication&) = delete;
    CobsEncodedCommunication& operator=(const CobsEncodedCommunication&) = delete;

    /**
     * @brief Moves the buffers, receive state, and transport association from another wrapper.
     *
     * @param other Wrapper to move from.
     */
    CobsEncodedCommunication(CobsEncodedCommunication&& other) noexcept;

    /**
     * @brief Replaces the buffers, receive state, and transport association with the source's.
     *
     * @param other Wrapper to move from.
     * @return Reference to this wrapper.
     */
    CobsEncodedCommunication& operator=(CobsEncodedCommunication&& other) noexcept;

    /**
     * @brief Encodes and writes one complete COBS-framed message.
     *
     * The frame delimiter is appended automatically after the encoded payload.
     *
     * @param data Payload bytes to send. May be nullptr when length is 0.
     * @param length Number of payload bytes to send.
     * @return True only if the transport accepted the entire frame including the delimiter.
     * A failed write may leave an unterminated prefix in the stream. Unless the
     * transport guarantees all-or-nothing writes, finish the outstanding frame
     * or reset framing at both ends before sending another frame. Flushing a
     * partial buffer alone does not restore the missing delimiter.
     */
    bool writeMessage(const uint8_t* data, size_t length);

    /**
     * @brief Reads and decodes one complete COBS-framed message.
     *
     * This non-blocking function makes at most one transport read of up to rxSize bytes.
     * It returns false for incomplete or malformed frames and while discarding an oversized
     * frame. An oversized frame is discarded through its delimiter, keeping any later
     * bytes for the next call. If a logger is configured, each oversized frame warns once.
     *
     * @param out Buffer that receives decoded payload bytes.
     * @param maxOutLen Capacity of out in bytes.
     * @param outLen Receives the number of decoded payload bytes.
     * @return Whether a full frame was decoded.
     */
    bool readMessage(uint8_t* out, size_t maxOutLen, size_t& outLen);

    /**
     * @brief Discards buffered receive bytes and resets framing after a session ends.
     *
     * The caller must discard old bytes still held by the underlying transport and
     * serialize this call with readMessage().
     */
    void resetReceive() noexcept;

  private:
    Communication* _inner;

    uint8_t* _txBuffer;
    uint8_t* _rxBuffer;
    size_t _txSize;
    size_t _rxSize;
    size_t _rxIndex;
    bool _discardingOversizedFrame = false;
    IntegralMotions::Diagnostics::Logger* _logger = nullptr;
};
