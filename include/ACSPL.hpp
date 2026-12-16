#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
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
    /// 普通 Buffer 编号列表。省略或传空列表表示全部已注册的普通 Buffer，重复编号只处理一次。
    using BufferIds = std::vector<BufferId>;
    /// 可选的单调纳秒时钟。默认使用主机单调时钟，用于 WAIT。
    using Clock = std::uint64_t (*)();
    /// ACSPL+ Buffer 状态，数值对应 PST 的 #COMPILED、#RUN 和 #SUSPEND 位。
    enum class Status : std::uint8_t {
        not_compiled = 0x00, ///< 尚未编译。
        compiled = 0x01,     ///< 已编译，当前未执行。
        running = 0x03,      ///< 正在执行，包括 TILL 或 WAIT 等待期间。
        suspended = 0x07    ///< 暂停、命中断点或完成单步，执行位置保留。
    };
    /// 按编号记录所有已注册普通 Buffer 在系统周期结束时的状态，不包含 D-Buffer。
    using ProjectTick = std::map<BufferId, Status>;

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
    /// 编译已停止的指定 Buffer，并链接其他已编译 Buffer 的 GLOBAL。
    void HRAPL_CompileBuffer(BufferId id);
    /// 编译 ids 指定的 Buffer，空列表表示全部。所选项须停止，全部成功才替换结果。
    /// 保留未选项的执行位置及共享值。编译错误用 HRAPL_GetFault(id) 查询。
    void HRAPL_CompileProject(const BufferIds& ids = {});

    /// 启动或继续指定 Buffer，按需编译，沿用它的断点启用设置。
    void HRAPL_StartBuffer(BufferId id);
    /// 调试启动指定 Buffer，启用它的断点。
    void HRAPL_DebugBuffer(BufferId id);
    /// 单步指定 Buffer。停止时定位首行并挂起，挂起时请求下一次 RT 执行一步。
    void HRAPL_StepBuffer(BufferId id);
    /// 挂起指定的运行中 Buffer，保留执行位置。
    void HRAPL_PauseBuffer(BufferId id);
    /// 恢复指定的挂起项，越过当前断点一次。
    void HRAPL_ResumeBuffer(BufferId id);
    /// 停止指定 Buffer，取消等待，保留编译结果和变量。
    void HRAPL_StopBuffer(BufferId id);

    /// 启动或继续 ids 指定的 Buffer，默认全部。按需编译，运行中的保持位置。
    void HRAPL_StartProject(const BufferIds& ids = {});
    /// 调试启动 ids 指定的 Buffer，默认全部。断点按编号独立生效。
    void HRAPL_DebugProject(const BufferIds& ids = {});
    /// 对 ids 指定的 Buffer 申请单步，默认全部。若所选项中有运行项，整组拒绝。
    void HRAPL_StepProject(const BufferIds& ids = {});
    /// 挂起 ids 范围内正在运行的 Buffer，默认全部。
    void HRAPL_PauseProject(const BufferIds& ids = {});
    /// 恢复 ids 范围内已挂起的 Buffer，默认全部。已停止的主程序不会重启。
    void HRAPL_ResumeProject(const BufferIds& ids = {});
    /// 停止 ids 指定的 Buffer，默认全部。保留编译结果及变量，ON 例程仍能响应条件。
    void HRAPL_StopProject(const BufferIds& ids = {});

    /// 宿主每个系统周期调用一次。共用一次时钟采样，按编号升序调度全部普通 Buffer。
    /// 未编译或挂起的 Buffer 不推进。返回各 Buffer 的周期末状态，空工程返回空表。
    /// 状态表由控制器持有，下次调用时复用。
    const ProjectTick& RT();

    /// 标记源码行上的断点。行号从 1 开始，在执行单元首行命中。
    void HRAPL_SetBreakpoint(BufferId id, std::size_t source_line);
    /// 清除指定源码行上的断点。
    void HRAPL_ClearBreakpoint(BufferId id, std::size_t source_line);
    /// 返回指定 Buffer 的全部断点行号副本，按升序排列且不重复，无断点时返回空列表。
    /// 注册后即可查询，无需启动调试。编号未注册时抛出 std::out_of_range。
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
