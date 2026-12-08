#pragma once

#include <cstddef>
#include <cstdint>

/// FUNdemo1() 不接收输入，args 为 nullptr，返回 10。
extern "C" double STEE_FunDemo1(const double* args) noexcept;

/// FUNdemo2(x) 接收一个输入，返回 x 的两倍。
extern "C" double STEE_FunDemo2(const double* args) noexcept;

/// FUNdemo3(x, y) 接收两个输入，返回 x - y。
extern "C" double STEE_FunDemo3(const double* args) noexcept;

/// ENABLE(axis) 的单轴表达式入口。args[0] 为轴号，返回 0 表示成功。
/// 有绑定时调用宿主回调，默认进入 STEE_AxisEnable 打印。
extern "C" double STEE_InvokeEnable(const double* args) noexcept;

/// 读取轴状态字，如运动、回零和跟随状态。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadAST(const double* args) noexcept;

/// 读取电机状态字，如使能和到位状态。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadMST(const double* args) noexcept;

/// 读取轴故障状态字。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadFault(const double* args) noexcept;

/// 读取轴上一次运动终止的错误码。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadMERR(const double* args) noexcept;

/// 读取电机的反馈位置。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadFPOS(const double* args) noexcept;

/// 读取电机的参考位置。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadRPOS(const double* args) noexcept;

/// 读取轴的轨迹位置。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadAPOS(const double* args) noexcept;

/// 读取跟踪运动的目标位置。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadTPOS(const double* args) noexcept;

/// 读取电机的反馈速度。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadFVEL(const double* args) noexcept;

/// 读取参考位置与反馈位置的差值。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadPE(const double* args) noexcept;

/// 读取电机的参考速度。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadRVEL(const double* args) noexcept;

/// 读取最近一次 MARK1 信号锁存的轴位置。args[0] 为轴号，打印并返回 0。
extern "C" double STEE_AxisReadMark(const double* args) noexcept;

/// 定义轴的 RPOS 变换公式，默认打印本次请求，无返回值。
/// axis 为目标轴号，formula 为公式文本，size 为字节数。文本在本次调用内有效。
extern "C" void STEE_AxisConnect(std::uint32_t axis, const char* formula, std::size_t size) noexcept;

/// 定义从轴的 MPOS 跟随公式，默认打印本次请求，无返回值。
/// axis 为从轴轴号，formula 为公式文本，size 为字节数。文本在本次调用内有效。
extern "C" void STEE_AxisMaster(std::uint32_t axis, const char* formula, std::size_t size) noexcept;

/// 向多点轨迹添加一批点，默认打印本次请求，无返回值。
/// axes 含 axis_count 个轴号，name 为数组名，data 为只读行优先数据。
/// rows、columns 为声明的行数和列数，columns 也是行跨度。used_rows、points 为本次的行数和点数。
/// axes、name、data 仅在本次调用内有效。
extern "C" void STEE_AxisMPoint(const double* axes, std::size_t axis_count, const char* name,
    const double* data, std::size_t rows, std::size_t columns, std::size_t used_rows,
    std::size_t points) noexcept;

/// 为指定轴组设置平面投影矩阵，默认打印本次请求，无返回值。
/// axes 含 axis_count 个轴号，name 为矩阵名，data 为只读行优先数据。
/// rows 等于轴数，columns 为 2。axes、name、data 仅在本次调用内有效。
extern "C" void STEE_AxisProjection(const double* axes, std::size_t axis_count, const char* name,
    const double* data, std::size_t rows, std::size_t columns) noexcept;

/// 本实现支持的最大轴号。
inline constexpr std::uint32_t ACSPLAxisMaxIndex = 63;

/// BPTP 的 /2 开关。
inline constexpr std::uint32_t ACSPLAxisSwitchBptp2 = std::uint32_t{1} << 26;

/// 无轴参数的 FCLEAR 指令，作用于系统故障。
inline constexpr std::uint32_t ACSPLAxisSwitchSystem = std::uint32_t{1} << 31;

/// 轴控打印入口的公共入参。
/// values 先存 axis_count 个轴号，再存 arg_count 个指令参数。
/// 轴数为 0 时表示 ALL。带 ACSPLAxisSwitchSystem 时作用于系统。
/// switches 的位 0 至 25 对应指令开关 /a 至 /z。values 仅在本次调用内有效。
using ACSPLAxisHandler = void (*)(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 使能指定轴组或全部轴。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisEnable(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 去使能指定轴组或全部轴。
/// 入参：轴号列表及可选的去使能原因。
extern "C" void STEE_AxisDisable(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 清除指定轴组、全部轴或系统的故障记录。
/// 入参：轴号列表或 ACSPLAxisSwitchSystem，无附加参数。
extern "C" void STEE_AxisFClear(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求复位指定单元的 SS1-t A、B 通道最近一次的诊断时间记录。
/// 入参：该单元中任一轴号、可选 /f 开关，无附加参数或返回值。
extern "C" void STEE_AxisSS1Reset(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// SET 指令的目标位置变量。
enum class ACSPLAxisPositionVariable : std::uint32_t { FPOS = 0, RPOS = 1, APOS = 2 };

/// 设置指定轴的反馈位置、电机参考位置或轴的轨迹位置。
/// 入参：单轴轴号，两个参数依次为目标变量 ACSPLAxisPositionVariable 和位置值。
extern "C" void STEE_AxisSet(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求正常减速停止并清除运动队列。
/// 入参：轴号列表及可选的停止原因。
extern "C" void STEE_AxisHalt(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求快速减速停止并清除运动队列。
/// 入参：轴号列表及可选的终止原因。
extern "C" void STEE_AxisKill(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴回零。
/// 入参：轴号及可选的回零方法、速度、限距、偏置等回零参数。
extern "C" void STEE_AxisHome(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 启动指定轴组已排队的运动。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisGo(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求单轴或轴组点到点定位。
/// 入参：轴号列表、对应的绝对位置或相对位移，以及开关指定的速度、末速或延时。
extern "C" void STEE_AxisPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴或轴组点动。
/// 入参：轴号列表、/v 指定的速度及各轴的可选方向，+1 为正向，-1 为反向。
extern "C" void STEE_AxisJog(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 结束当前运动并切换至队列下一项。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisBreak(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴执行换相。
/// 入参：轴号及可选的励磁电流、稳定时间、斜率和龙门延时。
extern "C" void STEE_AxisCommut(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 创建二维或三维局部坐标系。
/// 入参：坐标轴列表、平移量以及可选的旋转轴或旋转角。
extern "C" void STEE_AxisCSCreate(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 撤销活动局部坐标系。
/// 入参：轴号列表及可选的坐标恢复标志。
extern "C" void STEE_AxisCSDestroy(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 为物理轴建立对逻辑轴的依赖。
/// 入参：依次传入物理轴及所依赖的逻辑轴，无附加参数。
extern "C" void STEE_AxisDepends(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 将指定轴切换为外部位置跟随。
/// 入参：单个轴号，无附加参数。
extern "C" void STEE_AxisFollow(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 组建协调运动轴组。
/// 入参：轴号列表，首轴为组中的主导轴。
extern "C" void STEE_AxisGroup(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 组建或修改故障联动的轴组。
/// 入参：参与联动的轴号列表，无附加参数。
extern "C" void STEE_AxisSafetyGroup(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 解散指定或全部轴组。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisSplit(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 将轴恢复为控制器轨迹跟随。
/// 入参：单个轴号，无附加参数。
extern "C" void STEE_AxisUnfollow(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加圆心与终点型圆弧。
/// 入参：轴号列表、圆心、目标坐标、方向以及所选路径的附加参数。
extern "C" void STEE_AxisArc1(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加圆心与旋转角型圆弧。
/// 入参：轴号列表、圆心、旋转角以及所选路径的附加参数。
extern "C" void STEE_AxisArc2(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求使用 MotionBoost 的点到点运动。
/// 入参：轴号列表、目标坐标以及开关指定的时长、末速或延时。
extern "C" void STEE_AxisBPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义 MotionBoost 分段轨迹。
/// 入参：轴号列表、初始位置及分段时长、加速度时间等参数。
extern "C" void STEE_AxisBSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 结束指定轴组的分段或多点轨迹定义。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisEnds(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加直线段。
/// 入参：轴号列表、各轴终点以及所选路径的速度或时间参数。
extern "C" void STEE_AxisLine(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义多点定位序列。
/// 入参：轴号列表及可选的停留时间、启动延时。
extern "C" void STEE_AxisMPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义由直线和圆弧组成的轨迹。
/// 入参：轴号列表与轨迹起始坐标。
extern "C" void STEE_AxisMSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义多点线性插值路径。
/// 入参：轴号列表及可选的时间间隔、启动延时。
extern "C" void STEE_AxisPath(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向当前多点路径追加目标点。
/// 入参：轴号列表、目标坐标以及可选的速度或时间参数。
extern "C" void STEE_AxisPoint(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义位置和速度样条轨迹。
/// 入参：轴号列表及可选的时间间隔、启动延时。
extern "C" void STEE_AxisPVSpline(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求从轴按设定与主轴耦合。
/// 入参：从轴轴号及可选的下限和上限。
extern "C" void STEE_AxisSlave(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向 MSEG 轨迹插入分隔点。
/// 入参：轴号列表，无附加参数。
extern "C" void STEE_AxisStopper(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始可更新目标的跟踪运动。
/// 入参：单个轴号及可选的启动延时。
extern "C" void STEE_AxisTrack(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 设置跟踪运动的目标位置。
/// 入参：单轴轴号及一个目标位置值。
extern "C" void STEE_AxisWriteTPOS(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义扩展多轴分段轨迹。
/// 入参：轴号列表、初始坐标以及相应的运动选项。
extern "C" void STEE_AxisXSeg(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义非均匀有理 B 样条轨迹。
/// 入参：轴号列表及可选的速度、角度、距离、缓存大小和延时。
extern "C" void STEE_AxisNURBS(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向 NURBS 轨迹添加控制点。
/// 入参：轴号列表、控制点坐标以及可选的速度、节点、权重等参数。
extern "C" void STEE_AxisNPoint(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义平滑路径。
/// 入参：轴号列表、起始坐标以及可选的速度、角度、距离、缓存大小和延时。
extern "C" void STEE_AxisSPath(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向平滑路径添加控制点。
/// 入参：轴号列表、坐标以及可选的速度、分段速度和激光标志。
extern "C" void STEE_AxisSegment(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求带分段过渡平滑的运动。
/// 入参：轴号列表、目标坐标及可选速度。
extern "C" void STEE_AxisSMove(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求使用四阶运动曲线的点到点定位。
/// 入参：轴号列表、目标坐标及可选速度。
extern "C" void STEE_AxisSPTP(const double* values, std::size_t axis_count,
    std::size_t arg_count, std::uint32_t switches) noexcept;
