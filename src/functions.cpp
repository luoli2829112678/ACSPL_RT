#include "engine.hpp"
#include "ACSPLHostFunctions.hpp"

#include <cmath>
#include <limits>

namespace acspl {
namespace {
constexpr Function writeMFLAGS{"MFLAGS", 3, HRAPL_WriteMFLAGS, nullptr, "HRAPL_WriteMFLAGS"};
constexpr Function writeVEL{"VEL", 3, HRAPL_WriteVEL, nullptr, "HRAPL_WriteVEL"};
constexpr Function writeACC{"ACC", 3, HRAPL_WriteACC, nullptr, "HRAPL_WriteACC"};
constexpr Function writeDEC{"DEC", 3, HRAPL_WriteDEC, nullptr, "HRAPL_WriteDEC"};
constexpr Function writeJERK{"JERK", 3, HRAPL_WriteJERK, nullptr, "HRAPL_WriteJERK"};
constexpr Function writeKDEC{"KDEC", 3, HRAPL_WriteKDEC, nullptr, "HRAPL_WriteKDEC"};
constexpr Function writeOUT{"OUT", 3, HRAPL_WriteOUT, nullptr, "HRAPL_WriteOUT"};
constexpr Function writeCTIME{"CTIME", 3, HRAPL_WriteCTIME, nullptr, "HRAPL_WriteCTIME"};
constexpr Function functions[] = {
    {"PST", 1, HRAPL_ReadPST, nullptr, "HRAPL_ReadPST", true, true, nullptr, true},
    {"MFLAGS", 1, HRAPL_ReadMFLAGS, nullptr, "HRAPL_ReadMFLAGS", true, true, &writeMFLAGS, true},
    {"VEL", 1, HRAPL_ReadVEL, nullptr, "HRAPL_ReadVEL", false, true, &writeVEL, true},
    {"ACC", 1, HRAPL_ReadACC, nullptr, "HRAPL_ReadACC", false, true, &writeACC, true},
    {"DEC", 1, HRAPL_ReadDEC, nullptr, "HRAPL_ReadDEC", false, true, &writeDEC, true},
    {"JERK", 1, HRAPL_ReadJERK, nullptr, "HRAPL_ReadJERK", false, true, &writeJERK, true},
    {"KDEC", 1, HRAPL_ReadKDEC, nullptr, "HRAPL_ReadKDEC", false, true, &writeKDEC, true},
    {"IN", 1, HRAPL_ReadIN, nullptr, "HRAPL_ReadIN", true, true, nullptr, true},
    {"OUT", 1, HRAPL_ReadOUT, nullptr, "HRAPL_ReadOUT", true, true, &writeOUT, true},
    {"CTIME", 0, HRAPL_ReadCTIME, nullptr, "HRAPL_ReadCTIME", false, false, &writeCTIME, true},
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
