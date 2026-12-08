#include "engine.hpp"
#include "ACSPLHostFunctions.hpp"

#include <cmath>
#include <limits>

namespace acspl {
namespace {
constexpr Function functions[] = {
#define ACSPL_FUNCTION(name, arity, ...) \
    {#name, arity, [](const double* args) -> double { return (__VA_ARGS__); }, #__VA_ARGS__},
#define ACSPL_EXTERNAL_FUNCTION(name, arity, symbol) \
    {#name, arity, symbol, nullptr, #symbol},
#define ACSPL_EXTERNAL_AXIS_VARIABLE(name, symbol, integer) \
    {#name, 1, symbol, nullptr, #symbol, integer, true},
    ACSPL_FUNCTION(ABS, 1, std::fabs(args[0]))
    ACSPL_FUNCTION(ACOS, 1, std::acos(args[0]))
    ACSPL_FUNCTION(ASIN, 1, std::asin(args[0]))
    ACSPL_FUNCTION(ATAN, 1, std::atan(args[0]))
    ACSPL_FUNCTION(ATAN2, 2, std::atan2(args[0], args[1]))
    ACSPL_FUNCTION(CEIL, 1, std::ceil(args[0]))
    ACSPL_FUNCTION(COS, 1, std::cos(args[0]))
    ACSPL_FUNCTION(EXP, 1, std::exp(args[0]))
    ACSPL_FUNCTION(FLOOR, 1, std::floor(args[0]))
    ACSPL_FUNCTION(HYPOT, 2, std::hypot(args[0], args[1]))
    ACSPL_FUNCTION(LDEXP, 2, args[1] >= std::numeric_limits<int>::min()
                            && args[1] <= std::numeric_limits<int>::max()
                           ? std::ldexp(args[0], static_cast<int>(args[1]))
                           : std::numeric_limits<double>::quiet_NaN())
    ACSPL_FUNCTION(LOG, 1, std::log(args[0]))
    ACSPL_FUNCTION(LOG10, 1, std::log10(args[0]))
    ACSPL_FUNCTION(POW, 2, std::pow(args[0], args[1]))
    {"ROUND", 1, [](const double* args) -> double { return std::round(args[0]); },
     "std::round(args[0])", nullptr, true},
    ACSPL_FUNCTION(SIGN, 1, (args[0] > 0.0) - (args[0] < 0.0))
    ACSPL_FUNCTION(SIN, 1, std::sin(args[0]))
    ACSPL_FUNCTION(SQRT, 1, std::sqrt(args[0]))
    ACSPL_FUNCTION(TAN, 1, std::tan(args[0]))
    ACSPL_FUNCTION(SQUARE, 1, args[0] * args[0])
    ACSPL_FUNCTION(MAX2, 2, args[0] > args[1] ? args[0] : args[1])
    ACSPL_EXTERNAL_FUNCTION(ENABLE, 1, HRAPL_InvokeEnable)
#include "functions.def"
#undef ACSPL_EXTERNAL_AXIS_VARIABLE
#undef ACSPL_EXTERNAL_FUNCTION
#undef ACSPL_FUNCTION
};
} // namespace

const Function* HRAPL_FindFunction(std::string_view name) {
    for (const auto& function : functions) {
        if (name == function.name) return &function;
    }
    return nullptr;
}

} // namespace acspl
