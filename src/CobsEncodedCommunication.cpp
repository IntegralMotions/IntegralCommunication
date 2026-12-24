#include "IntegralCommunication/CobsEncodedCommunication.h"
#include <Encoding/CobsEncoding.h>
#include <algorithm>
#include <cstring>

CobsEncodedCommunication::CobsEncodedCommunication(Communication& inner, size_t txSize, size_t rxSize)
    : _inner(&inner), _txBuffer((txSize != 0U) ? new uint8_t[txSize] : nullptr),
      _rxBuffer((rxSize != 0U) ? new uint8_t[rxSize] : nullptr), _txSize(txSize), _rxSize(rxSize), _rxIndex(0) {}

CobsEncodedCommunication::CobsEncodedCommunication(Communication& inner, size_t txSize, size_t rxSize,
                                                   IntegralMotions::Diagnostics::Logger& logger)
    : CobsEncodedCommunication(inner, txSize, rxSize) {
    _logger = &logger;
}

CobsEncodedCommunication::~CobsEncodedCommunication() {
    delete[] _txBuffer;
    delete[] _rxBuffer;
}

CobsEncodedCommunication::CobsEncodedCommunication(CobsEncodedCommunication&& other) noexcept
    : _inner(other._inner), _txBuffer(other._txBuffer), _rxBuffer(other._rxBuffer), _txSize(other._txSize),
      _rxSize(other._rxSize), _rxIndex(other._rxIndex), _discardingOversizedFrame(other._discardingOversizedFrame),
      _logger(other._logger) {
    other._txBuffer = nullptr;
    other._rxBuffer = nullptr;
    other._txSize = 0;
    other._rxSize = 0;
    other._rxIndex = 0;
    other._discardingOversizedFrame = false;
}

CobsEncodedCommunication& CobsEncodedCommunication::operator=(CobsEncodedCommunication&& other) noexcept {
    if (this != &other) {
        delete[] _txBuffer;
        delete[] _rxBuffer;

        _inner = other._inner;
        _txBuffer = other._txBuffer;
        _rxBuffer = other._rxBuffer;
        _txSize = other._txSize;
        _rxSize = other._rxSize;
        _rxIndex = other._rxIndex;
        _discardingOversizedFrame = other._discardingOversizedFrame;
        _logger = other._logger;

        other._txBuffer = nullptr;
        other._rxBuffer = nullptr;
        other._txSize = 0;
        other._rxSize = 0;
        other._rxIndex = 0;
        other._discardingOversizedFrame = false;
    }
    return *this;
}

bool CobsEncodedCommunication::writeMessage(const uint8_t* data, size_t length) {
    if ((_txBuffer == nullptr) || (_txSize == 0U)) {
        if (_logger != nullptr) {
            _logger->logWarning("COBS transmit buffer unavailable");
        }
        return false;
    }

    const size_t encodedCapacity = IntegralMotions::Encoding::CobsEncoding::getEncodedBufferSize(length);
    const size_t needed = encodedCapacity + 1U;
    if (needed > _txSize) {
        if (_logger != nullptr) {
            _logger->logWarning("COBS transmit buffer too small: needed={} capacity={}", needed, _txSize);
        }
        return false;
    }

    const size_t encodedLen = IntegralMotions::Encoding::CobsEncoding::encodeBuffer(data, length, _txBuffer);
    if (encodedLen == 0U) {
        if (_logger != nullptr) {
            _logger->logWarning("COBS encoding failed");
        }
        return false;
    }

    _txBuffer[encodedLen] = IntegralMotions::Encoding::CobsEncoding::Delimiter;
    const size_t frameSize = encodedLen + 1U;
    return _inner->write(_txBuffer, frameSize) == frameSize;
}

void CobsEncodedCommunication::resetReceive() noexcept {
    _rxIndex = 0;
    _discardingOversizedFrame = false;
}

bool CobsEncodedCommunication::readMessage(uint8_t* out, size_t maxOutLen, size_t& outLen) {
    outLen = 0;
    if ((_rxBuffer == nullptr) || (_rxSize == 0U)) {
        return false;
    }

    const size_t toRead = std::min(_inner->available(), _rxSize - _rxIndex);
    if (toRead != 0U) {
        _rxIndex += _inner->read(_rxBuffer + _rxIndex, toRead);
    }

    auto* const end = _rxBuffer + _rxIndex;
    const auto* delimiter = std::find(_rxBuffer, end, IntegralMotions::Encoding::CobsEncoding::Delimiter);
    if (delimiter == end) {
        if (_rxIndex == _rxSize && !_discardingOversizedFrame) {
            _discardingOversizedFrame = true;
            if (_logger != nullptr) {
                _logger->logWarning("COBS receive buffer full without frame delimiter: capacity={}", _rxSize);
            }
        }
        if (_discardingOversizedFrame) {
            _rxIndex = 0;
        }
        return false;
    }

    const auto frameLen = static_cast<size_t>(delimiter - _rxBuffer);
    const bool discarding = _discardingOversizedFrame;
    size_t decodedLen = 0;
    const bool decoded = !discarding && IntegralMotions::Encoding::CobsEncoding::decodeBuffer(_rxBuffer, frameLen, out,
                                                                                              maxOutLen, decodedLen);

    const size_t consumed = frameLen + 1U;
    const size_t remaining = _rxIndex - consumed;
    if (remaining > 0U) {
        std::memmove(_rxBuffer, _rxBuffer + consumed, remaining);
    }
    _rxIndex = remaining;
    _discardingOversizedFrame = false;

    if (discarding) {
        return false;
    }

    if (!decoded) {
        if (_logger != nullptr) {
            _logger->logWarning("COBS frame decode failed: encoded={} output capacity={}", frameLen, maxOutLen);
        }
        return false;
    }

    outLen = decodedLen;
    return true;
}
