#include "ACSPLHostFunctions.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

extern "C" double HRAPL_FunDemo1(const double* args) noexcept
{
    return args == nullptr ? 10.0 : std::numeric_limits<double>::quiet_NaN();
}

extern "C" double HRAPL_FunDemo2(const double* args) noexcept
{
    return args[0] * 2.0;
}

extern "C" double HRAPL_FunDemo3(const double* args) noexcept
{
    return args[0] - args[1];
}

namespace {
using EnableHandler = int (*)(std::uint32_t axis) noexcept;
std::atomic<EnableHandler> enable_handler{nullptr};

bool HRAPL_IsValidAxis(const double* args, double maximum) noexcept
{
    if (!args) return false;
    const auto axis = args[0];
    return std::isfinite(axis) && axis >= 0 && axis <= maximum && std::trunc(axis) == axis;
}

void HRAPL_PrintMotionAxes(const char* name, const double* values, std::size_t axis_count,
                       std::uint32_t switches) noexcept
{
    std::printf("ACSPL %s", name);
    if (switches & ACSPLAxisSwitchBptp2) std::printf("/2");
    for (unsigned bit = 0; bit < 26; ++bit) {
        if (switches & (std::uint32_t{1} << bit)) std::printf("/%c", 'a' + static_cast<int>(bit));
    }
    if (switches & ACSPLAxisSwitchSystem) {
        std::printf(" 目标轴=系统级");
    } else if (axis_count == 0) {
        std::printf(" 目标轴=全部");
    } else {
        std::printf(" 目标轴=[");
        for (std::size_t i = 0; i < axis_count; ++i) {
            std::printf("%s%.17g", i == 0 ? "" : ",", values[i]);
        }
        std::printf("]");
    }
}

// 按脚本顺序读取附加参数，字段名由各指令决定。
class HRAPL_MotionArguments {
public:
    HRAPL_MotionArguments(const double* values, std::size_t axes, std::size_t count, std::uint32_t switches) noexcept
        : values_(count ? values + axes : nullptr), remaining_(count), switches_(switches)
    {
    }

    bool Has(char option) const noexcept
    {
        return (switches_ & (std::uint32_t{1} << (option - 'a'))) != 0;
    }

    std::size_t Remaining() const noexcept
    {
        return remaining_;
    }

    double Take() noexcept
    {
        --remaining_;
        return *values_++;
    }

    void Value(const char* name) noexcept
    {
        if (remaining_) std::printf(" %s=%.17g", name, Take());
    }

    void Option(char option, const char* name) noexcept
    {
        if (Has(option)) Value(name);
    }

    void List(const char* name, std::size_t count) noexcept
    {
        if (!count || count > remaining_) return;
        std::printf(" %s=[", name);
        for (std::size_t i = 0; i < count; ++i) {
            std::printf("%s%.17g", i ? "," : "", Take());
        }
        std::putchar(']');
    }

    void Flag(char option, const char* name) const noexcept
    {
        std::printf(" %s=%s", name, Has(option) ? "是" : "否");
    }

    void Velocity() noexcept
    {
        Flag('v', "指定速度");
        Option('v', "速度");
    }

    void CoordinateSystem() const noexcept
    {
        std::printf(" 坐标系=%s", Has('z') ? "局部坐标系" : "机械坐标系");
    }

private:
    const double* values_;
    std::size_t remaining_;
    std::uint32_t switches_;
};

// 直线和圆弧共享分段运动的可选参数顺序。
void HRAPL_PrintSegmentOptions(HRAPL_MotionArguments& args, std::uint32_t switches) noexcept
{
    args.Option('v', "速度");
    args.Option('f', "段末速度");
    args.Option('t', "分段处理时间");
    if (args.Has('b')) {
        args.Value("外部回路类型");
        args.Value("最小段长");
        args.Value("最大允许偏差");
    }
    args.Option('p', "LCI分段触发");
    args.Option('m', "段时长(毫秒)");
    args.Option('a', "加速时间(毫秒)");
    args.Option('s', "加加速度阶段时长(毫秒)");
    args.Option('d', "停留时间(毫秒)");
    if (switches == 0) args.Value("速度");
}

// 打印矩阵实际使用的行列，按原矩阵的列数跨行。
void HRAPL_PrintMatrix(const double* data, std::size_t stride, std::size_t rows, std::size_t columns) noexcept
{
    std::printf(" 数据=[");
    for (std::size_t row = 0; row < rows; ++row) {
        std::printf("%s[", row ? "," : "");
        for (std::size_t column = 0; column < columns; ++column) {
            std::printf("%s%.17g", column ? "," : "", data[row * stride + column]);
        }
        std::putchar(']');
    }
    std::putchar(']');
}

double HRAPL_ReadAxisVariable(const char* name, const double* args) noexcept
{
    if (!HRAPL_IsValidAxis(args, ACSPLAxisMaxIndex)) return std::numeric_limits<double>::quiet_NaN();
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes(name, args, 1, 0);
        std::printf(" 读取值=0\n");
    }
    return 0;
}

void HRAPL_PrintMotionFormula(const char* name, std::uint32_t axis, const char* formula, std::size_t size) noexcept
{
    std::printf("ACSPL %s 目标轴=[%lu] 公式=[", name, static_cast<unsigned long>(axis));
    if (size != 0) std::fwrite(formula, 1, size, stdout);
    std::printf("]\n");
}
} // namespace

namespace acspl::host {

void HRAPL_SetEnableHandler(EnableHandler handler) noexcept
{
    enable_handler.store(handler, std::memory_order_relaxed);
}

} // namespace acspl::host

extern "C" double HRAPL_InvokeEnable(const double* args) noexcept
{
    if (!HRAPL_IsValidAxis(args, std::numeric_limits<std::uint32_t>::max())) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (const auto handler = enable_handler.load(std::memory_order_relaxed)) {
        return handler(static_cast<std::uint32_t>(args[0])) == 0
            ? 0 : std::numeric_limits<double>::quiet_NaN();
    }
    HRAPL_AxisEnable(args, 1, 0, 0);
    return 0;
}

extern "C" double HRAPL_AxisReadAST(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("AST", args);
}

extern "C" double HRAPL_AxisReadMST(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("MST", args);
}

extern "C" double HRAPL_AxisReadFault(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("FAULT", args);
}

extern "C" double HRAPL_AxisReadMERR(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("MERR", args);
}

extern "C" double HRAPL_AxisReadFPOS(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("FPOS", args);
}

extern "C" double HRAPL_AxisReadRPOS(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("RPOS", args);
}

extern "C" double HRAPL_AxisReadAPOS(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("APOS", args);
}

extern "C" double HRAPL_AxisReadTPOS(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("TPOS", args);
}

extern "C" double HRAPL_AxisReadFVEL(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("FVEL", args);
}

extern "C" double HRAPL_AxisReadPE(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("PE", args);
}

extern "C" double HRAPL_AxisReadRVEL(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("RVEL", args);
}

extern "C" double HRAPL_AxisReadMark(const double* args) noexcept
{
    return HRAPL_ReadAxisVariable("MARK", args);
}

extern "C" void HRAPL_AxisConnect(std::uint32_t axis, const char* formula, std::size_t size) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionFormula("CONNECT", axis, formula, size);
    }
}

extern "C" void HRAPL_AxisMaster(std::uint32_t axis, const char* formula, std::size_t size) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionFormula("MASTER", axis, formula, size);
    }
}

extern "C" void HRAPL_AxisMPoint(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns, std::size_t used_rows, std::size_t points) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("MPOINT", axes, axis_count, 0);
        std::printf(" 数组名=%s 尺寸=[%zu,%zu] 使用行数=%zu 点数=%zu", name, rows, columns, used_rows, points);
        HRAPL_PrintMatrix(data, columns, used_rows, points);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisProjection(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("PROJECTION", axes, axis_count, 0);
        std::printf(" 数组名=%s 尺寸=[%zu,%zu]", name, rows, columns);
        HRAPL_PrintMatrix(data, columns, rows, columns);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisEnable(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("ENABLE", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisDisable(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("DISABLE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Value("原因代码");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisFClear(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("FCLEAR", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSS1Reset(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SS1RESET", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSet(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SET", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        if (args.Remaining() == 2) {
            const auto variable = args.Take();
            const char* name = "未知";
            if (variable == static_cast<double>(ACSPLAxisPositionVariable::FPOS)) name = "FPOS";
            if (variable == static_cast<double>(ACSPLAxisPositionVariable::RPOS)) name = "RPOS";
            if (variable == static_cast<double>(ACSPLAxisPositionVariable::APOS)) name = "APOS";
            std::printf(" 位置变量=%s", name);
            args.Value("位置");
        }
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisHalt(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("HALT", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Flag('e', "等待完成");
        args.Value("原因代码");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisKill(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("KILL", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Flag('e', "等待完成");
        args.Value("原因代码");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisHome(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("HOME", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Flag('e', "等待完成");
        for (const auto* field : {"回零方法", "速度", "最大行程", "回零偏移", "电流限制",
                                  "硬限位阈值", "偏摆轴切换开环", "偏斜量", "查找两个限位",
                                  "查找两个索引脉冲", "超时"}) {
            args.Value(field);
        }
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisGo(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("GO", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("PTP", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.CoordinateSystem();
        args.Flag('e', "等待完成");
        args.Flag('w', "等待GO启动");
        args.List(args.Has('r') ? "目标位移" : "目标位置", axis_count);
        args.Velocity();
        args.Option('f', "目标点末速度");
        args.Option('q', "启动延时(微秒)");
        args.Flag('m', "使用轴组运动参数");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisJog(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("JOG", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Velocity();
        args.Flag('w', "等待GO启动");
        std::printf(" 方向=");
        if (!args.Remaining()) {
            std::printf("默认");
        } else {
            std::putchar('[');
            for (std::size_t i = 0; args.Remaining(); ++i) {
                std::printf("%s%s", i ? "," : "", args.Take() < 0 ? "反向" : "正向");
            }
            std::putchar(']');
        }
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisBreak(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("BREAK", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisCommut(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("COMMUT", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Value("励磁电流(%)");
        args.Value("稳定时间(毫秒)");
        args.Value("斜率");
        args.Value("龙门换相延时");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisCSCreate(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("CSCREATE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("平移量", axis_count);
        if (axis_count == 3) args.Value("旋转轴");
        args.Value("旋转角(弧度)");
        std::printf(" 参考坐标系=%s", args.Has('r') ? "当前局部坐标系" : "机械坐标系");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisCSDestroy(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("CSDESTROY", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Value("恢复坐标系标志");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisDepends(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("DEPENDS", values, axis_count, switches);
        if (axis_count != 0) {
            std::printf(" 物理轴=%.17g", values[0]);
            HRAPL_MotionArguments logical_axes(values, 1, axis_count - 1, 0);
            logical_axes.List("逻辑轴", axis_count - 1);
        }
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisFollow(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("FOLLOW", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisGroup(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("GROUP", values, axis_count, switches);
        if (axis_count != 0) std::printf(" 主导轴=%.17g", values[0]);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSafetyGroup(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SAFETYGROUP", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSplit(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SPLIT", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisUnfollow(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("UNFOLLOW", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisArc1(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("ARC1", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("圆心坐标", 2);
        args.List("目标位置", std::max(axis_count, std::size_t{2}));
        if (args.Remaining()) std::printf(" 旋转方向=%s", args.Take() < 0 ? "反向" : "正向");
        HRAPL_PrintSegmentOptions(args, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisArc2(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("ARC2", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("圆心坐标", 2);
        args.Value("旋转角(弧度)");
        if (axis_count > 2) args.List("其余轴目标位置", axis_count - 2);
        HRAPL_PrintSegmentOptions(args, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisBPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("BPTP", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.CoordinateSystem();
        args.Flag('e', "等待完成");
        args.Flag('w', "等待GO启动");
        args.List(args.Has('r') ? "目标位移" : "目标位置", axis_count);
        args.Option('t', "最短运动时间(秒)");
        args.Option('d', "指定运动时间(秒)");
        args.Velocity();
        args.Option('f', "目标点末速度");
        args.Option('q', "启动延时(微秒)");
        args.Flag('m', "使用轴组运动参数");
        std::printf(" 启用20千赫模式=%s", (switches & ACSPLAxisSwitchBptp2) ? "是" : "否");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisBSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("BSEG", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("起始位置", 2);
        args.Option('q', "启动延时(微秒)");
        args.Value("段时长(毫秒)");
        args.Value("加速时间(毫秒)");
        args.Value("加加速度阶段时长(毫秒)");
        args.Value("停留时间(毫秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisEnds(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("ENDS", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisLine(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("LINE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("目标位置", std::max(axis_count, std::size_t{2}));
        HRAPL_PrintSegmentOptions(args, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisMPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("MPTP", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        if (args.Remaining() > static_cast<std::size_t>(args.Has('q'))) args.Value("停留时间(毫秒)");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisMSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("MSEG", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("起始位置", 2);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisPath(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("PATH", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        if (!args.Has('t')) args.Value("时间间隔(毫秒)");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisPoint(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("POINT", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("目标位置", axis_count);
        // 单个附加值取决于轨迹类型，POINT 回调只收到数值。
        if (args.Remaining() == 1) {
            args.Value("速度或时间间隔");
        } else if (args.Remaining() >= axis_count) {
            args.List("目标速度", axis_count);
            args.Value("时间间隔(毫秒)");
        } else {
            args.List("附加点参数", args.Remaining());
        }
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisPVSpline(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("PVSPLINE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        if (!args.Has('t')) args.Value("时间间隔(毫秒)");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSlave(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SLAVE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        std::printf(" 锁定方式=%s", args.Has('p') ? "位置锁定" : "速度锁定");
        args.Flag('w', "等待GO启动");
        args.Value("下限");
        args.Value("上限");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisStopper(const double* values, std::size_t axis_count, std::size_t, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("STOPPER", values, axis_count, switches);
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisTrack(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("TRACK", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Flag('w', "等待GO启动");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisWriteTPOS(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("TPOS", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Value("目标位置");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisXSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("XSEG", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("起始位置", axis_count);
        args.Velocity();
        args.Option('f', "段末速度");
        args.Option('j', "衔接速度");
        args.Option('a', "衔接角度");
        args.Option('d', "曲率变化处速度");
        args.Option('g', "允许偏差");
        args.Option('u', "圆滑过渡半径");
        args.Option('h', "平滑处理最大段长");
        args.Option('q', "启动延时(微秒)");
        if (args.Has('b')) {
            args.Value("外部回路类型");
            args.Value("最小段长");
            args.Value("最大允许偏差");
        }
        if (args.Has('s')) {
            args.Value("输出索引");
            args.Value("输出位");
            args.Value("输出极性");
        }
        // 项目中的 XSEG 数值接口将可选的缺段预警余量放在最后。
        args.Value("缺段预警余量(毫秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisNURBS(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("NURBS", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.Velocity();
        args.Option('a', "样条例外角度");
        args.Option('l', "样条例外长度");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisNPoint(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("NPOINT", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("控制点", axis_count);
        args.Velocity();
        args.Option('k', "节点");
        args.Option('w', "权重");
        args.Option('f', "段速度");
        args.Option('p', "LCI分段触发");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSPath(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SPATH", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("起始位置", axis_count);
        args.Velocity();
        args.Option('a', "样条例外角度");
        args.Option('l', "样条例外长度");
        args.Option('q', "启动延时(微秒)");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSegment(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SEGMENT", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("坐标", axis_count);
        args.Velocity();
        args.Option('f', "段速度");
        args.Option('p', "LCI分段触发");
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSMove(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SMOVE", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.CoordinateSystem();
        args.List("目标位置", axis_count);
        args.Velocity();
        std::putchar('\n');
    }
}

extern "C" void HRAPL_AxisSPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept
{
    if constexpr (DEBUG_API != 0)
    {
        HRAPL_PrintMotionAxes("SPTP", values, axis_count, switches);
        HRAPL_MotionArguments args(values, axis_count, arg_count, switches);
        args.List("目标位置", axis_count);
        args.Velocity();
        args.CoordinateSystem();
        args.Flag('e', "等待完成");
        args.Flag('w', "等待GO启动");
        std::putchar('\n');
    }
}
