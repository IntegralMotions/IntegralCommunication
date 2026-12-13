#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace IntegralMotions::Transport {

    /** @brief Non-overlapping TX and RX storage for one exchange. Both spans must have the same nonzero size. */
    struct ExchangeBuffers {
        std::span<const std::byte> tx;
        std::span<std::byte> rx;
    };

    /** @brief Only Accepted borrows the buffers and produces a completion. */
    enum class ExchangeSubmitResult : uint8_t {
        Accepted,
        Busy,
        InvalidBuffers,
        Unavailable,
    };

    /** @brief Local transfer outcome. Completed does not imply peer delivery or usable RX data. */
    enum class ExchangeCompletionStatus : uint8_t {
        Completed,
        Aborted,
        Failed,
    };

    /** @brief Completion for an accepted exchange. */
    struct ExchangeCompletion {
        ExchangeCompletionStatus status;

        /** @brief Available bytes at the start of RX, at most its capacity. Zero means no usable bytes. */
        std::size_t receivedBytes = 0;
    };

    /**
     * @brief Non-blocking transport for one full-duplex exchange of opaque bytes at a time.
     * @details Keep accepted buffers alive and do not access their contents until pollExchangeCompletion() returns
     * a result. The transport must no longer access the buffers when it publishes completion. Another
     * submission is Busy until that result is taken. Do not destroy an endpoint with an outstanding exchange.
     * Serialize calls per endpoint. Implementations synchronize internally with their interrupt or DMA handlers.
     * The interface does not define application framing, CRC, retries, or delivery guarantees.
     */
    class TransactionTransport {
      public:
        virtual ~TransactionTransport() = default;

        /** @brief Submits the next TX/RX pair. An initiator starts the exchange; a responder arms and waits. */
        [[nodiscard]] virtual ExchangeSubmitResult trySubmitExchange(ExchangeBuffers buffers) = 0;

        /** @brief Returns and consumes the final result, or std::nullopt if none is ready. Does not wait. */
        [[nodiscard]] virtual std::optional<ExchangeCompletion> pollExchangeCompletion() = 0;

        /**
         * @brief Requests cancellation without blocking. Does nothing if no exchange is active.
         * @details Buffers remain borrowed until completion is taken. A racing exchange can still complete normally.
         */
        virtual void requestExchangeCancellation() = 0;
    };

} // namespace IntegralMotions::Transport
