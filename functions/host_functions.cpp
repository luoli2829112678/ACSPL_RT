#include "ACSPLHostFunctions.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <limits>

extern "C" double STEE_FunDemo1(const double* args) noexcept {
    return args == nullptr ? 10.0 : std::numeric_limits<double>::quiet_NaN();
}

extern "C" double STEE_FunDemo2(const double* args) noexcept {
    return args[0] * 2.0;
}

extern "C" double STEE_FunDemo3(const double* args) noexcept {
    return args[0] - args[1];
}

namespace {
using EnableHandler = int (*)(std::uint32_t axis) noexcept;
std::atomic<EnableHandler> enable_handler{nullptr};

bool STEE_IsValidAxis(const double* args, double maximum) noexcept {
    if (!args) return false;
    const auto axis = args[0];
    return std::isfinite(axis) && axis >= 0 && axis <= maximum && std::trunc(axis) == axis;
}

void STEE_PrintMotionAxes(const char* name, const double* values, std::size_t axis_count,
                       std::uint32_t switches) noexcept {
    std::printf("ACSPL %s", name);
    if (switches & ACSPLAxisSwitchBptp2) std::printf("/2");
    for (unsigned bit = 0; bit < 26; ++bit) {
        if (switches & (std::uint32_t{1} << bit)) std::printf("/%c", 'a' + static_cast<int>(bit));
    }
    if (switches & ACSPLAxisSwitchSystem) {
        std::printf(" axes=SYSTEM");
    } else if (axis_count == 0) {
        std::printf(" axes=ALL");
    } else {
        std::printf(" axes=[");
        for (std::size_t i = 0; i < axis_count; ++i) {
            std::printf("%s%.17g", i == 0 ? "" : ",", values[i]);
        }
        std::printf("]");
    }
}

void STEE_PrintAxisCommand(const char* name, const double* values, std::size_t axis_count,
                        std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintMotionAxes(name, values, axis_count, switches);
    std::printf(" args=[");
    for (std::size_t i = 0; i < arg_count; ++i) {
        std::printf("%s%.17g", i == 0 ? "" : ",", values[axis_count + i]);
    }
    std::printf("]\n");
}

double STEE_ReadAxisVariable(const char* name, const double* args) noexcept {
    if (!STEE_IsValidAxis(args, ACSPLAxisMaxIndex)) return std::numeric_limits<double>::quiet_NaN();
    STEE_PrintAxisCommand(name, args, 1, 0, 0);
    return 0;
}

void STEE_PrintMotionFormula(const char* name, std::uint32_t axis, const char* formula, std::size_t size) noexcept {
    std::printf("ACSPL %s axes=[%lu] formula=[", name, static_cast<unsigned long>(axis));
    if (size != 0) std::fwrite(formula, 1, size, stdout);
    std::printf("]\n");
}
} // namespace

namespace acspl::host {

void setEnableHandler(EnableHandler handler) noexcept {
    enable_handler.store(handler, std::memory_order_relaxed);
}

} // namespace acspl::host

extern "C" double STEE_InvokeEnable(const double* args) noexcept {
    if (!STEE_IsValidAxis(args, std::numeric_limits<std::uint32_t>::max())) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (const auto handler = enable_handler.load(std::memory_order_relaxed)) {
        return handler(static_cast<std::uint32_t>(args[0])) == 0
            ? 0 : std::numeric_limits<double>::quiet_NaN();
    }
    STEE_AxisEnable(args, 1, 0, 0);
    return 0;
}

extern "C" double STEE_AxisReadAST(const double* args) noexcept {
    return STEE_ReadAxisVariable("AST", args);
}

extern "C" double STEE_AxisReadMST(const double* args) noexcept {
    return STEE_ReadAxisVariable("MST", args);
}

extern "C" double STEE_AxisReadFault(const double* args) noexcept {
    return STEE_ReadAxisVariable("FAULT", args);
}

extern "C" double STEE_AxisReadMERR(const double* args) noexcept {
    return STEE_ReadAxisVariable("MERR", args);
}

extern "C" double STEE_AxisReadFPOS(const double* args) noexcept {
    return STEE_ReadAxisVariable("FPOS", args);
}

extern "C" double STEE_AxisReadRPOS(const double* args) noexcept {
    return STEE_ReadAxisVariable("RPOS", args);
}

extern "C" double STEE_AxisReadAPOS(const double* args) noexcept {
    return STEE_ReadAxisVariable("APOS", args);
}

extern "C" double STEE_AxisReadTPOS(const double* args) noexcept {
    return STEE_ReadAxisVariable("TPOS", args);
}

extern "C" double STEE_AxisReadFVEL(const double* args) noexcept {
    return STEE_ReadAxisVariable("FVEL", args);
}

extern "C" double STEE_AxisReadPE(const double* args) noexcept {
    return STEE_ReadAxisVariable("PE", args);
}

extern "C" double STEE_AxisReadRVEL(const double* args) noexcept {
    return STEE_ReadAxisVariable("RVEL", args);
}

extern "C" double STEE_AxisReadMark(const double* args) noexcept {
    return STEE_ReadAxisVariable("MARK", args);
}

extern "C" void STEE_AxisConnect(std::uint32_t axis, const char* formula, std::size_t size) noexcept {
    STEE_PrintMotionFormula("CONNECT", axis, formula, size);
}

extern "C" void STEE_AxisMaster(std::uint32_t axis, const char* formula, std::size_t size) noexcept {
    STEE_PrintMotionFormula("MASTER", axis, formula, size);
}

extern "C" void STEE_AxisMPoint(const double* axes, std::size_t axis_count, const char* name,
    const double* data, std::size_t rows, std::size_t columns, std::size_t used_rows,
    std::size_t points) noexcept {
    STEE_PrintMotionAxes("MPOINT", axes, axis_count, 0);
    std::printf(" array=%s shape=[%zu,%zu] used=[%zu,%zu] first=%.17g last=%.17g\n",
        name, rows, columns, used_rows, points, data[0], data[(used_rows - 1) * columns + points - 1]);
}

extern "C" void STEE_AxisProjection(const double* axes, std::size_t axis_count, const char* name,
    const double* data, std::size_t rows, std::size_t columns) noexcept {
    STEE_PrintMotionAxes("PROJECTION", axes, axis_count, 0);
    std::printf(" array=%s shape=[%zu,%zu] first=%.17g last=%.17g\n",
        name, rows, columns, data[0], data[rows * columns - 1]);
}

extern "C" void STEE_AxisEnable(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("ENABLE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisDisable(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("DISABLE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisFClear(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("FCLEAR", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSS1Reset(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SS1RESET", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSet(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SET", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisHalt(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("HALT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisKill(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("KILL", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisHome(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("HOME", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisGo(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("GO", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("PTP", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisJog(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("JOG", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisBreak(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("BREAK", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisCommut(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("COMMUT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisCSCreate(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("CSCREATE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisCSDestroy(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("CSDESTROY", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisDepends(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("DEPENDS", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisFollow(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("FOLLOW", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisGroup(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("GROUP", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSafetyGroup(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SAFETYGROUP", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSplit(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SPLIT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisUnfollow(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("UNFOLLOW", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisArc1(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("ARC1", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisArc2(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("ARC2", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisBPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("BPTP", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisBSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("BSEG", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisEnds(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("ENDS", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisLine(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("LINE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisMPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("MPTP", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisMSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("MSEG", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisPath(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("PATH", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisPoint(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("POINT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisPVSpline(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("PVSPLINE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSlave(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SLAVE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisStopper(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("STOPPER", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisTrack(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("TRACK", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisWriteTPOS(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("TPOS", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisXSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("XSEG", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisNURBS(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("NURBS", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisNPoint(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("NPOINT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSPath(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SPATH", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSegment(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SEGMENT", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSMove(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SMOVE", values, axis_count, arg_count, switches);
}

extern "C" void STEE_AxisSPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept {
    STEE_PrintAxisCommand("SPTP", values, axis_count, arg_count, switches);
}
