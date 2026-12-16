#include "ACSPLHostFunctions.hpp"
#include <cmath>
#include <cstdio>
#include <limits>

namespace {
constexpr double invalid = std::numeric_limits<double>::quiet_NaN();

/// 占位读取。name 用于日志，args[0] 为轴号或端口等索引，limit 为允许的最大索引。
/// 索引必须是 0 到 limit 的整数。合法时返回 0，非法时返回 NaN，不访问硬件。
double HRAPL_StubRead(const char* name, const double* args, double limit) noexcept
{
    if (!args || !(args[0] >= 0 && args[0] <= limit) || std::trunc(args[0]) != args[0]) return invalid;
#if DEBUG_API
    std::printf("HRAPL %s(%.0f) -> 0\n", name, args[0]);
#endif
    return 0;
}

/// 占位写入。name 用于日志，args 为 [索引, 位号或 -1, 值]，limit 为最大索引。
/// word 表示允许整字或按位写入。仅校验并按 DEBUG_API 打印，不保存写入值。
double HRAPL_StubWrite(const char* name, const double* args, bool word, double limit) noexcept
{
    if (!args || !(args[0] >= 0 && args[0] <= limit) || std::trunc(args[0]) != args[0]
        || !std::isfinite(args[2])) return invalid;
    const double bit = args[1], value = args[2];
    if (bit != -1 && (!word || !(bit >= 0 && bit <= 31) || bit != std::trunc(bit)
        || (value != 0 && value != 1))) return invalid;
    if (word && bit == -1 && (value < -2147483648.0 || value > 4294967295.0 || value != std::trunc(value)))
        return invalid;
#if DEBUG_API
    std::printf("HRAPL %s(%.0f)", name, args[0]);
    if (bit != -1) std::printf(".%.0f", bit);
    std::printf(" = %.17g\n", value);
#endif
    return 0;
}
}

double HRAPL_CheckSystemBit(const double* args) noexcept
{
    return args && args[0] >= 0 && args[0] <= 31 && args[0] == std::trunc(args[0]) ? args[0] : invalid;
}

double HRAPL_ReadPST(const double* args) noexcept
{
    return HRAPL_StubRead("PST", args, 4294967295.0);
}

double HRAPL_ReadMFLAGS(const double* args) noexcept
{
    return HRAPL_StubRead("MFLAGS", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteMFLAGS(const double* args) noexcept
{
    return HRAPL_StubWrite("MFLAGS", args, true, ACSPLAxisMaxIndex);
}

double HRAPL_ReadVEL(const double* args) noexcept
{
    return HRAPL_StubRead("VEL", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteVEL(const double* args) noexcept
{
    return HRAPL_StubWrite("VEL", args, false, ACSPLAxisMaxIndex);
}

double HRAPL_ReadACC(const double* args) noexcept
{
    return HRAPL_StubRead("ACC", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteACC(const double* args) noexcept
{
    return HRAPL_StubWrite("ACC", args, false, ACSPLAxisMaxIndex);
}

double HRAPL_ReadDEC(const double* args) noexcept
{
    return HRAPL_StubRead("DEC", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteDEC(const double* args) noexcept
{
    return HRAPL_StubWrite("DEC", args, false, ACSPLAxisMaxIndex);
}

double HRAPL_ReadJERK(const double* args) noexcept
{
    return HRAPL_StubRead("JERK", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteJERK(const double* args) noexcept
{
    return HRAPL_StubWrite("JERK", args, false, ACSPLAxisMaxIndex);
}

double HRAPL_ReadKDEC(const double* args) noexcept
{
    return HRAPL_StubRead("KDEC", args, ACSPLAxisMaxIndex);
}

double HRAPL_WriteKDEC(const double* args) noexcept
{
    return HRAPL_StubWrite("KDEC", args, false, ACSPLAxisMaxIndex);
}

double HRAPL_ReadIN(const double* args) noexcept
{
    return HRAPL_StubRead("IN", args, 4294967295.0);
}

double HRAPL_ReadOUT(const double* args) noexcept
{
    return HRAPL_StubRead("OUT", args, 4294967295.0);
}

double HRAPL_WriteOUT(const double* args) noexcept
{
    return HRAPL_StubWrite("OUT", args, true, 4294967295.0);
}

double HRAPL_ReadCTIME(const double*) noexcept
{
#if DEBUG_API
    std::printf("HRAPL CTIME -> 1 ms\n");
#endif
    return 1;
}

double HRAPL_WriteCTIME(const double* args) noexcept
{
    if (!args || (args[2] != 0.2 && args[2] != 0.25 && args[2] != 0.5 && args[2] != 1)) return invalid;
#if DEBUG_API
    std::printf("HRAPL CTIME = %g ms\n", args[2]);
#endif
    return 0;
}
