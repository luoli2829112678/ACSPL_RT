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
void setEnableHandler(EnableHandler handler) noexcept;
} // namespace acspl::host

/// ACSPL 编译和执行系统。由宿主串行调用，每个 Buffer 的运行状态相互独立。
class ACSPL {
public:
    /// 由宿主指定的 Buffer 编号。
    using BufferId = unsigned;
    /// 可选的单调纳秒时钟。默认使用主机单调时钟，用于 WAIT。
    using Clock = std::uint64_t (*)();
    /// Buffer 的生命周期及运行状态。
    enum class Status {
        loaded,     ///< 已加载源码，尚未编译。
        ready,      ///< 已编译或已复位，等待启动。
        running,    ///< 已启动，可运行下一个周期。
        waiting,    ///< 等待 TILL 条件或 WAIT 延时。
        paused,     ///< 因去使能暂停，执行位置保留。
        breakpoint, ///< 在源码行执行前命中断点。
        done,       ///< 执行完成，再次启动前须复位。
        fault       ///< 执行故障，可用 getFault 查询原因。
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
    void initialize(std::size_t max_line_tokens = 128, Clock clock = nullptr);
    /// 通过 UTF-8 路径读取文件快照并新增去使能的 Buffer。编号不得重复，读取失败时不添加。
    void addBuffer(BufferId id, const std::string& path);
    /// 停止各 Buffer 后调用，统一检查并编译全部已添加的 Buffer。
    /// 全部成功后才替换编译结果并复位各 Buffer。失败时抛出异常并保留原有状态。
    void compileProject();

    /// 使能指定 Buffer，随后可调用 startBuffer。
    void enableBuffer(BufferId id);
    /// 去使能并保留执行位置。重新使能后通过 startBuffer 恢复。
    void disableBuffer(BufferId id);
    /// 查询 Buffer 是否使能。
    bool isBufferEnabled(BufferId id) const;

    /// 启动已编译且使能的 Buffer，或继续已暂停的 Buffer。
    void startBuffer(BufferId id);
    /// 执行一个调度周期。分号组合和 BLOCK 共享一个周期，TILL 可暂停并在下一周期继续。
    TickResult RT(BufferId id);

    /// 设置执行前断点。源码行号从 1 开始，BLOCK 断点设在块首行。
    void setBreakpoint(BufferId id, std::size_t source_line);
    /// 清除指定源码行上的断点。
    void clearBreakpoint(BufferId id, std::size_t source_line);
    /// 返回当前设置的全部断点，按源码行号升序排列。
    std::vector<std::size_t> getBreakpoints(BufferId id) const;
    /// 返回当前命中的断点行号，没有命中时返回空。
    std::optional<std::size_t> getBreakpointPosition(BufferId id) const;
    /// 查询当前执行状态。
    Status getStatus(BufferId id) const;
    /// 查询是否正在等待 WAIT 的时间到期。
    bool isTimedWaiting(BufferId id) const;
    /// 返回最近执行的源码行号，尚未执行时返回 0。
    std::size_t getSourceLine(BufferId id) const;
    /// 返回故障行号和原因。无故障时返回空字符串。
    std::string getFault(BufferId id) const;

    /// 读取已声明变量。变量名大小写不敏感。
    double getVariableValue(BufferId id, std::string_view name) const;
    /// 写入已声明变量。INT 值先向零截断，再检查 32 位有符号范围。
    void setVariableValue(BufferId id, std::string_view name, double value);
    /// 停止并清零运行状态及变量，保留已编译程序、断点和使能状态。
    void resetBuffer(BufferId id);

private:
    /// 私有实现，保存编译设置与 Buffer。
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
