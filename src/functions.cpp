#include "engine.hpp"
#include "ACSPL.hpp"
#include "ACSPLHostFunctions.hpp"

#include <atomic>
#include <cmath>
#include <limits>

namespace {
std::atomic<acspl::host::EnableHandler> enable_handler{nullptr};
}

void acspl::host::setEnableHandler(EnableHandler handler) noexcept {
    enable_handler.store(handler, std::memory_order_relaxed);
}

extern "C" double acspl_ext_enable_command(const double* args) noexcept {
    const auto axis = args[0];
    const auto handler = enable_handler.load(std::memory_order_relaxed);
    if (!handler || !std::isfinite(axis) || axis < 0
        || axis > std::numeric_limits<std::uint32_t>::max() || std::trunc(axis) != axis
        || handler(static_cast<std::uint32_t>(axis)) != 0)
        return std::numeric_limits<double>::quiet_NaN();
    return 0;
}

namespace acspl {
namespace {
constexpr Function functions[] = {
#define ACSPL_FUNCTION(name, arity, ...) \
    {#name, arity, [](const double* args) -> double { return (__VA_ARGS__); }, #__VA_ARGS__},
#define ACSPL_EXTERNAL_FUNCTION(name, arity, symbol) \
    {#name, arity, symbol, nullptr, #symbol},
    ACSPL_FUNCTION(ABS, 1, std::fabs(args[0]))
    ACSPL_FUNCTION(SQRT, 1, std::sqrt(args[0]))
    ACSPL_FUNCTION(SQUARE, 1, args[0] * args[0])
    ACSPL_FUNCTION(MAX2, 2, args[0] > args[1] ? args[0] : args[1])
    ACSPL_EXTERNAL_FUNCTION(ENABLE, 1, acspl_ext_enable_command)
#include "functions.def"
#undef ACSPL_EXTERNAL_FUNCTION
#undef ACSPL_FUNCTION
};
} // namespace

const Function* find_function(std::string_view name) {
    for (const auto& function : functions) {
        if (name == function.name) return &function;
    }
    return nullptr;
}

} // namespace acspl
