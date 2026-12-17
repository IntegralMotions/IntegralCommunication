#include <IntegralCommunication/Transport/TransactionTransport.h>
#include <concepts>
#include <type_traits>

namespace IntegralMotions::Transport {

    namespace {

        static_assert(std::has_virtual_destructor_v<TransactionTransport>);
        static_assert(std::is_abstract_v<TransactionTransport>);
        static_assert(ExchangeCompletion{}.status == ExchangeCompletionStatus::Failed);

        static_assert(requires(TransactionTransport& transport, ExchangeBuffers buffers,
                               ExchangeCompletion completion) {
            { transport.trySubmitExchange(buffers) } -> std::same_as<ExchangeSubmitResult>;
            { transport.pollExchangeCompletion() } -> std::same_as<std::optional<ExchangeCompletion>>;
            { transport.requestExchangeCancellation() } -> std::same_as<void>;
            { completion.status } -> std::same_as<ExchangeCompletionStatus&>;
        });

    } // namespace

} // namespace IntegralMotions::Transport
