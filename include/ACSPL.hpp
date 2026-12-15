#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace acspl::host {
/// 标准 ENABLE 指令的宿主回调，接收轴号并返回 0 表示成功。
using EnableHandler = int (*)(std::uint32_t axis) noexcept;

/// 绑定标准 ENABLE 指令的驱动，传 nullptr 解除绑定。
void HRAPL_SetEnableHandler(EnableHandler handler) noexcept;
} // namespace acspl::host

/// ACSPL 编译和执行系统。由宿主串行调用，每个 Buffer 的运行状态相互独立。
class ACSPL {
public:
    /// 由宿主指定的 Buffer 编号。
    using BufferId = unsigned;
    /// 可选的单调纳秒时钟。默认使用主机单调时钟，用于 WAIT。
    using Clock = std::uint64_t (*)();
    /// ACSPL+ Buffer 状态，数值对应 PST 的 #COMPILED、#RUN 和 #SUSPEND 位。
    enum class Status : std::uint8_t {
        not_compiled = 0x00, ///< 尚未编译。
        compiled = 0x01,     ///< 已编译，当前未执行。
        running = 0x03,      ///< 正在执行，包括 TILL 或 WAIT 等待期间。
        suspended = 0x07    ///< 暂停、命中断点或完成单步，执行位置保留。
    };
    /// 脚本生成的一次点到点运动请求，由宿主处理。
    struct Move {
        std::size_t axis; ///< 轴编号。
        double target;    ///< 目标位置，单位由应用约定。
        bool relative = false; ///< /r 表示目标值是相对运动的位移。
        std::optional<double> velocity{}; ///< /v 指定的速度，省略时由宿主决定。
    };
    /// 单次周期执行的结果。
    struct TickResult {
        Status status;            ///< 周期返回时的 Buffer 状态。
        std::optional<Move> move; ///< 本周期产生的运动请求，没有请求时为空。
        std::size_t interrupts = 0; ///< 当前周期的 INTERRUPT 次数，由宿主分发。
    };

    /// 创建空系统，使用默认的编译上限。
    ACSPL();
    /// 销毁系统并释放全部 Buffer。
    ~ACSPL();
    /// 禁止复制构造。
    ACSPL(const ACSPL&) = delete;
    /// 禁止复制赋值。
    ACSPL& operator=(const ACSPL&) = delete;

    /// 清空全部 Buffer，并设置后续编译中单行或整个 BLOCK 的词法单元上限。
    void HRAPL_Initialize(std::size_t max_line_tokens = 128, Clock clock = nullptr);
    /// 通过 UTF-8 路径读取文件快照并新增未编译的 Buffer。编号不得重复，读取失败时不添加。
    void HRAPL_AddBuffer(BufferId id, const std::string& path);
    /// 通过 UTF-8 路径读取一份公共声明快照。每个工程一个 D-Buffer，无需编号或 RT。
    void HRAPL_AddDBuffer(const std::string& path);
    /// 宿主模拟终端声明。传入一行 GLOBAL 声明，之后编译的 Buffer 可访问，值保留到 Initialize。
    void HRAPL_DeclareGlobal(const std::string& declaration);
    /// 编译指定 Buffer（#C）。失败时保留原编译结果，原因通过 HRAPL_GetFault(id) 查询。
    void HRAPL_CompileBuffer(BufferId id);
    /// 停止各 Buffer 后调用，统一检查并编译全部已添加的 Buffer。
    /// 全部成功后才替换编译结果。失败时保留原有状态，原因通过 HRAPL_GetFault(id) 查询。
    void HRAPL_CompileProject();

    /// 打开宿主的执行许可。新增 Buffer 默认允许执行。
    void HRAPL_EnableBuffer(BufferId id);
    /// 关闭宿主的执行许可，同时挂起正在运行的 Buffer。
    void HRAPL_DisableBuffer(BufferId id);
    /// 查询 Buffer 是否使能。
    bool HRAPL_IsBufferEnabled(BufferId id) const;

    /// 运行 Buffer（#X）。按需编译，挂起时从当前位置恢复，沿用该 Buffer 的调试设置。
    void HRAPL_StartBuffer(BufferId id);
    /// 调试运行（#XD）。按需编译，为该 Buffer 启用断点。
    void HRAPL_DebugBuffer(BufferId id);
    /// 单步（#XS）。停止时定位首行并挂起，挂起时请求下一次 RT 执行一步。
    void HRAPL_StepBuffer(BufferId id);
    /// 挂起正在运行的 Buffer（#P）。
    void HRAPL_PauseBuffer(BufferId id);
    /// 按挂起前的执行方式恢复 Buffer（RESUME）。
    void HRAPL_ResumeBuffer(BufferId id);
    /// 停止执行（#S），保留编译结果和变量。
    void HRAPL_StopBuffer(BufferId id);
    /// 执行一个调度周期。分号组合和 BLOCK 共享一个周期，TILL 可暂停并在下一周期继续。
    /// 未注册的编号返回 not_compiled。未调度执行的 Buffer 返回当前状态和空输出。
    TickResult RT(BufferId id);

    /// 标记源码行上的断点。行号从 1 开始，在执行单元首行命中。
    void HRAPL_SetBreakpoint(BufferId id, std::size_t source_line);
    /// 清除指定源码行上的断点。
    void HRAPL_ClearBreakpoint(BufferId id, std::size_t source_line);
    /// 返回当前设置的全部断点，按源码行号升序排列。
    std::vector<std::size_t> HRAPL_GetBreakpoints(BufferId id) const;
    /// 返回当前命中的断点行号，没有命中时返回空。
    std::optional<std::size_t> HRAPL_GetBreakpointPosition(BufferId id) const;
    /// 查询当前执行状态。
    Status HRAPL_GetStatus(BufferId id) const;
    /// 查询 Buffer 的 PST 位掩码。
    std::uint32_t HRAPL_GetProgramState(BufferId id) const;
    /// 查询执行位置是否处于 TILL 或 WAIT。
    bool HRAPL_IsWaiting(BufferId id) const;
    /// 查询是否正在等待 WAIT 的时间到期。
    bool HRAPL_IsTimedWaiting(BufferId id) const;
    /// 返回最近执行的源码行号，尚未执行时返回 0。
    std::size_t HRAPL_GetSourceLine(BufferId id) const;
    /// 返回编译或运行故障的行号和原因。编译成功、启动已有程序或重置 Buffer 后清除编译故障。
    /// 无故障时返回空字符串。没有 Buffer 关联的工程编译错误可用任一编号查询。
    std::string HRAPL_GetFault(BufferId id) const;

    /// 读取已声明变量。变量名大小写不敏感。
    double HRAPL_GetVariableValue(BufferId id, std::string_view name) const;
    /// 写入已声明变量。INT 值先向零截断，再检查 32 位有符号范围。
    void HRAPL_SetVariableValue(BufferId id, std::string_view name, double value);
    /// 将已编译且已停止的 Buffer 的局部变量（含数组）清零。
    void HRAPL_ClearBufferVariables(BufferId id);
    /// 停止并取消编译（#SR），丢弃局部变量并保留源码。
    void HRAPL_ResetBuffer(BufferId id);

private:
    /// 私有实现，保存编译设置与 Buffer。
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
