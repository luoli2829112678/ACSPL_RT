#pragma once

#include <cstddef>
#include <cstdint>

/// 轴控接口日志开关。1 开启，0 关闭，修改后重新编译。
#ifndef DEBUG_API
#define DEBUG_API 1
#endif

// 系统变量桥接。非法参数返回 NaN，RT 将其转为脚本故障。
/// 校验脚本写位选择器 args[0]，返回 0..31 的整数位号。
extern "C" double HRAPL_CheckSystemBit(const double* args) noexcept;
/// 读取Buffer 状态字（独立代码占位）。args[0] 为Buffer 编号，默认返回 0。
extern "C" double HRAPL_ReadPST(const double* args) noexcept;
/// 读取电机配置位。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadMFLAGS(const double* args) noexcept;
/// 请求写入电机配置位。args 为 [轴号, 位号或 -1 表示整字, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteMFLAGS(const double* args) noexcept;
/// 读取速度。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadVEL(const double* args) noexcept;
/// 请求写入速度。args 为 [轴号, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteVEL(const double* args) noexcept;
/// 读取加速度。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadACC(const double* args) noexcept;
/// 请求写入加速度。args 为 [轴号, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteACC(const double* args) noexcept;
/// 读取减速度。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadDEC(const double* args) noexcept;
/// 请求写入减速度。args 为 [轴号, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteDEC(const double* args) noexcept;
/// 读取加加速度。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadJERK(const double* args) noexcept;
/// 请求写入加加速度。args 为 [轴号, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteJERK(const double* args) noexcept;
/// 读取快速减速度。args[0] 为轴号，默认返回 0。
extern "C" double HRAPL_ReadKDEC(const double* args) noexcept;
/// 请求写入快速减速度。args 为 [轴号, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteKDEC(const double* args) noexcept;
/// 读取数字输入字。args[0] 为端口号，默认返回 0。
extern "C" double HRAPL_ReadIN(const double* args) noexcept;
/// 读取数字输出字。args[0] 为端口号，默认返回 0。
extern "C" double HRAPL_ReadOUT(const double* args) noexcept;
/// 请求写入数字输出字。args 为 [端口号, 位号或 -1 表示整字, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteOUT(const double* args) noexcept;
/// 读取控制周期（毫秒）。args 为空，默认返回 1。
extern "C" double HRAPL_ReadCTIME(const double* args) noexcept;
/// 请求写入控制周期（毫秒）。args 为 [0, -1, 值]，仅打印，成功返回 0。
extern "C" double HRAPL_WriteCTIME(const double* args) noexcept;

/// FUNdemo1() 不接收输入，args 为 nullptr，返回 10。
extern "C" double HRAPL_FunDemo1(const double* args) noexcept;

/// FUNdemo2(x) 接收一个输入，返回 x 的两倍。
extern "C" double HRAPL_FunDemo2(const double* args) noexcept;

/// FUNdemo3(x, y) 接收两个输入，返回 x - y。
extern "C" double HRAPL_FunDemo3(const double* args) noexcept;

/// ENABLE(axis) 的单轴表达式入口。args[0] 为轴号，返回 0 表示成功。
/// 有绑定时调用宿主回调，默认进入 HRAPL_AxisEnable 打印。
extern "C" double HRAPL_InvokeEnable(const double* args) noexcept;

/// 读取轴状态字，如运动、回零和跟随状态。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadAST(const double* args) noexcept;

/// 读取电机状态字，如使能和到位状态。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadMST(const double* args) noexcept;

/// 读取轴故障状态字。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadFault(const double* args) noexcept;

/// 读取轴上一次运动终止的错误码。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadMERR(const double* args) noexcept;

/// 读取电机的反馈位置。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadFPOS(const double* args) noexcept;

/// 读取电机的参考位置。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadRPOS(const double* args) noexcept;

/// 读取轴的轨迹位置。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadAPOS(const double* args) noexcept;

/// 读取跟踪运动的目标位置。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadTPOS(const double* args) noexcept;

/// 读取电机的反馈速度。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadFVEL(const double* args) noexcept;

/// 读取参考位置与反馈位置的差值。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadPE(const double* args) noexcept;

/// 读取电机的参考速度。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadRVEL(const double* args) noexcept;

/// 读取最近一次 MARK1 信号锁存的轴位置。args[0] 为轴号，打印并返回 0。
extern "C" double HRAPL_AxisReadMark(const double* args) noexcept;

/// 定义轴的 RPOS 变换公式，默认打印本次请求，无返回值。
/// axis 为目标轴号，formula 为公式文本，size 为字节数。文本在本次调用内有效。
extern "C" void HRAPL_AxisConnect(std::uint32_t axis, const char* formula, std::size_t size) noexcept;

/// 定义从轴的 MPOS 跟随公式，默认打印本次请求，无返回值。
/// axis 为从轴轴号，formula 为公式文本，size 为字节数。文本在本次调用内有效。
extern "C" void HRAPL_AxisMaster(std::uint32_t axis, const char* formula, std::size_t size) noexcept;

/// 向多点轨迹添加一批点，默认打印本次请求，无返回值。
/// axes 含 axis_count 个轴号，name 为数组名，data 为只读行优先数据。
/// rows、columns 为声明的行数和列数，columns 也是行跨度。used_rows、points 为本次的行数和点数。
/// axes、name、data 仅在本次调用内有效。
extern "C" void HRAPL_AxisMPoint(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns, std::size_t used_rows, std::size_t points) noexcept;

/// 为指定轴组设置平面投影矩阵，默认打印本次请求，无返回值。
/// axes 含 axis_count 个轴号，name 为矩阵名，data 为只读行优先数据。
/// rows 等于轴数，columns 为 2。axes、name、data 仅在本次调用内有效。
extern "C" void HRAPL_AxisProjection(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns) noexcept;

/// 本实现支持的最大轴号。
inline constexpr std::uint32_t ACSPLAxisMaxIndex = 63;

/// BPTP 的 /2 开关。
inline constexpr std::uint32_t ACSPLAxisSwitchBptp2 = std::uint32_t{1} << 26;

/// 无轴参数的 FCLEAR 指令，作用于系统故障。
inline constexpr std::uint32_t ACSPLAxisSwitchSystem = std::uint32_t{1} << 31;

/// 轴控制回调的公共参数。
/// @param values 只读数组，布局为 [轴号列表, 指令参数列表]，共 axis_count + arg_count 项，仅本次调用有效。
/// @param axis_count 轴号个数。支持 ALL 的指令用 0 表示全部轴。带系统标志时表示系统级请求。
/// @param arg_count 附加指令参数个数，不包含轴号。参数从 values[axis_count] 开始。
/// @param switches 开关位掩码，位 0 至 25 对应 /a 至 /z，0 表示无开关。
/// 位 26 用于 BPTP 的 /2，位 31 用于 FCLEAR 的系统级请求。
using ACSPLAxisHandler = void (*)(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 使能指定轴组或全部轴。
/// 入参：轴号列表，无附加参数。
extern "C" void HRAPL_AxisEnable(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 去使能指定轴组或全部轴。
/// 入参：轴号列表及可选的去使能原因。
extern "C" void HRAPL_AxisDisable(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 清除指定轴组、全部轴或系统的故障记录。
/// 入参：轴号列表或 ACSPLAxisSwitchSystem，无附加参数。
extern "C" void HRAPL_AxisFClear(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求复位指定单元的 SS1-t A、B 通道最近一次的诊断时间记录。
/// 入参：该单元中任一轴号、可选 /f 开关，无附加参数或返回值。
extern "C" void HRAPL_AxisSS1Reset(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// SET 指令的目标位置变量。
enum class ACSPLAxisPositionVariable : std::uint32_t { FPOS = 0, RPOS = 1, APOS = 2 };

/// 设置指定轴的反馈位置、电机参考位置或轴的轨迹位置。
/// 入参：单轴轴号，两个参数依次为目标变量 ACSPLAxisPositionVariable 和位置值。
extern "C" void HRAPL_AxisSet(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求正常减速停止并清除运动队列。
/// 入参：轴号列表及可选的停止原因。
extern "C" void HRAPL_AxisHalt(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求快速减速停止并清除运动队列。
/// 入参：轴号列表及可选的终止原因。
extern "C" void HRAPL_AxisKill(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴回零。
/// 入参：轴号及可选的回零方法、速度、限距、偏置等回零参数。
extern "C" void HRAPL_AxisHome(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 启动指定轴组已排队的运动。
/// GO 2 对应 values = [2]、axis_count = 1、arg_count = 0、switches = 0。
/// GO ALL 对应 axis_count = 0，也没有附加参数或开关。
extern "C" void HRAPL_AxisGo(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// PTP 开关，每个枚举值为该开关的位掩码。未列出的位不属于 PTP。
enum class HRAPLPtpSwitch : std::uint32_t {
    None                  = 0,                      ///< 无开关，使用绝对坐标和默认速度。
    WaitForCompletion     = std::uint32_t{1} << 4,  ///< /e：等待运动结束后继续。
    FinalVelocity         = std::uint32_t{1} << 5,  ///< /f：指定到达目标点时的末速度。
    GroupMotionParameters = std::uint32_t{1} << 12, ///< /m：使用轴组整体的运动参数。
    StartDelay            = std::uint32_t{1} << 16, ///< /q：指定运动启动延时。
    Relative              = std::uint32_t{1} << 17, ///< /r：目标值为相对起点的位移。
    VelocityOverride      = std::uint32_t{1} << 21, ///< /v：指定本次运动的速度。
    WaitForGo             = std::uint32_t{1} << 22, ///< /w：建立运动请求，等 GO 后启动。
    LocalCoordinates      = std::uint32_t{1} << 25  ///< /z：在局部坐标系中解释目标。
};

/// 检查 PTP 回调的 switches 是否包含指定开关。传 None 时检查是否没有开关。
constexpr bool HRAPL_HasPtpSwitch(std::uint32_t switches, HRAPLPtpSwitch option) noexcept
{
    return option == HRAPLPtpSwitch::None ? switches == 0
        : (switches & static_cast<std::uint32_t>(option)) != 0;
}

/// 请求单轴或轴组点到点定位，switches 使用 HRAPLPtpSwitch。
/// 各轴目标按轴号顺序放在参数列表开头。默认是绝对位置，/r 表示相对位移。
/// 目标后按 /v、/f、/q 的顺序附加已指定的速度、末速和延时。
/// PTP/r/v 2, 7, 20 对应 values = [2, 7, 20]、axis_count = 1、arg_count = 2。
/// 此时 switches 的位 17（/r）和位 21（/v）置 1。
extern "C" void HRAPL_AxisPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴或轴组点动。
/// 入参：轴号列表、/v 指定的速度及各轴的可选方向，+1 为正向，-1 为反向。
extern "C" void HRAPL_AxisJog(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 结束当前运动并切换至队列下一项。
/// 入参：轴号列表，无附加参数。
extern "C" void HRAPL_AxisBreak(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求指定轴执行换相。
/// 入参：轴号及可选的励磁电流、稳定时间、斜率和龙门延时。
extern "C" void HRAPL_AxisCommut(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 创建二维或三维局部坐标系。
/// 入参：坐标轴列表、平移量以及可选的旋转轴或旋转角。
extern "C" void HRAPL_AxisCSCreate(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 撤销活动局部坐标系。
/// 入参：轴号列表及可选的坐标恢复标志。
extern "C" void HRAPL_AxisCSDestroy(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 为物理轴建立对逻辑轴的依赖。
/// 入参：依次传入物理轴及所依赖的逻辑轴，无附加参数。
extern "C" void HRAPL_AxisDepends(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 将指定轴切换为外部位置跟随。 
/// 入参：单个轴号，无附加参数。
extern "C" void HRAPL_AxisFollow(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 组建协调运动轴组。
/// 入参：轴号列表，首轴为组中的主导轴。
extern "C" void HRAPL_AxisGroup(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 组建或修改故障联动的轴组。
/// 入参：参与联动的轴号列表，无附加参数。
extern "C" void HRAPL_AxisSafetyGroup(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 解散指定或全部轴组。
/// 入参：轴号列表，无附加参数。
extern "C" void HRAPL_AxisSplit(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 将轴恢复为控制器轨迹跟随。
/// 入参：单个轴号，无附加参数。
extern "C" void HRAPL_AxisUnfollow(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加圆心与终点型圆弧。
/// 入参：轴号列表、圆心、目标坐标、方向以及所选路径的附加参数。
extern "C" void HRAPL_AxisArc1(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加圆心与旋转角型圆弧。
/// 入参：轴号列表、圆心、旋转角以及所选路径的附加参数。
extern "C" void HRAPL_AxisArc2(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求使用 MotionBoost 的点到点运动。
/// 入参：轴号列表、目标坐标以及开关指定的时长、末速或延时。
extern "C" void HRAPL_AxisBPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义 MotionBoost 分段轨迹。
/// 入参：轴号列表、初始位置及分段时长、加速度时间等参数。
extern "C" void HRAPL_AxisBSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 结束指定轴组的分段或多点轨迹定义。
/// 入参：轴号列表，无附加参数。
extern "C" void HRAPL_AxisEnds(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向分段轨迹添加直线段。
/// 入参：轴号列表、各轴终点以及所选路径的速度或时间参数。
extern "C" void HRAPL_AxisLine(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义多点定位序列。
/// 入参：轴号列表及可选的停留时间、启动延时。
extern "C" void HRAPL_AxisMPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义由直线和圆弧组成的轨迹。
/// 入参：轴号列表与轨迹起始坐标。
extern "C" void HRAPL_AxisMSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义多点线性插值路径。
/// 入参：轴号列表及可选的时间间隔、启动延时。
extern "C" void HRAPL_AxisPath(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向当前多点路径追加目标点。
/// 入参：轴号列表、目标坐标以及可选的速度或时间参数。
extern "C" void HRAPL_AxisPoint(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义位置和速度样条轨迹。
/// 入参：轴号列表及可选的时间间隔、启动延时。
extern "C" void HRAPL_AxisPVSpline(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求从轴按设定与主轴耦合。
/// 入参：从轴轴号及可选的下限和上限。
extern "C" void HRAPL_AxisSlave(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向 MSEG 轨迹插入分隔点。
/// 入参：轴号列表，无附加参数。
extern "C" void HRAPL_AxisStopper(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始可更新目标的跟踪运动。
/// 入参：单个轴号及可选的启动延时。
extern "C" void HRAPL_AxisTrack(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 设置跟踪运动的目标位置。
/// 入参：单轴轴号及一个目标位置值。
extern "C" void HRAPL_AxisWriteTPOS(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义扩展多轴分段轨迹。
/// 入参：轴号列表、初始坐标以及相应的运动选项。
extern "C" void HRAPL_AxisXSeg(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义非均匀有理 B 样条轨迹。
/// 入参：轴号列表及可选的速度、角度、距离、缓存大小和延时。
extern "C" void HRAPL_AxisNURBS(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向 NURBS 轨迹添加控制点。
/// 入参：轴号列表、控制点坐标以及可选的速度、节点、权重等参数。
extern "C" void HRAPL_AxisNPoint(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 开始定义平滑路径。
/// 入参：轴号列表、起始坐标以及可选的速度、角度、距离、缓存大小和延时。
extern "C" void HRAPL_AxisSPath(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 向平滑路径添加控制点。
/// 入参：轴号列表、坐标以及可选的速度、分段速度和激光标志。
extern "C" void HRAPL_AxisSegment(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求带分段过渡平滑的运动。
/// 入参：轴号列表、目标坐标及可选速度。
extern "C" void HRAPL_AxisSMove(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;

/// 请求使用四阶运动曲线的点到点定位。
/// 入参：轴号列表、目标坐标及可选速度。
extern "C" void HRAPL_AxisSPTP(const double* values, std::size_t axis_count, std::size_t arg_count, std::uint32_t switches) noexcept;
