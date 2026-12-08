#include "Test.h" // 导入统一测试入口的声明。
#include "ACSPL.hpp" // 导入被测的 C++ 类接口。

#include <algorithm> // 提供排序，用于计算耗时分位数。
#include <array> // 提供固定大小数组，用于保存批量上下文和采样结果。
#include <chrono> // 提供单调计时和纳秒换算。
#include <cstdint> // 提供固定宽度整数类型。
#include <exception> // 提供异常基类，供测试入口捕获。
#include <filesystem> // 提供脚本文件路径拼接。
#include <iomanip> // 提供表格列宽和小数位控制。
#include <iostream> // 提供标准输出和标准错误流。
#include <numeric> // 提供求和，用于计算同一周期的平均耗时。
#include <initializer_list> // 用于传入一组待核对的变量。
#include <optional> // 用于区分回归测试的正常终止和提前失败。
#include <stdexcept>
#include <string_view> // 读取测试名称和脚本路径。
#include <vector> // 提供可变长度采样表和断点列表。

namespace { // 将测试辅助函数限制在本文件。
class TestLog { // 为每个测试统一输出边界。
public:
    TestLog(std::string_view name, std::initializer_list<std::string_view> scripts) : name_(name) {
        std::cout << "\n================ BEGIN Test::" << name_ << " ================\n";
        for (const auto script : scripts) std::cout << "Script: " << script << '\n'; // 列出本测试使用的脚本。
    }

    ~TestLog() { // 正常完成或提前返回时均打印结束标记。
        std::cout << "================ END Test::" << name_ << " ================\n";
    }

private:
    std::string_view name_; // 函数名在测试的整个生命周期内有效。
};

int STEE_Fail(const std::string& message) { // 打印失败原因并返回非零退出码。
    std::cout << "FAIL: " << message << '\n'; // 诊断与分隔符使用同一输出流，保持顺序。
    return 1; // 交给调用方判断是否失败。
} // 结束错误输出。
} // 结束辅助区域。

int Test::STEE_ClassDemo() { // 测试 C++ 类接口的 Buffer 生命周期和状态隔离。
    using Status = ACSPL::Status; // 简化对 Buffer 状态枚举的引用。
    constexpr ACSPL::BufferId motion = 0; // 指定实际启动的 Buffer 编号。
    constexpr ACSPL::BufferId spare = 1; // 指定用于检查状态隔离的备用 Buffer 编号。
    const auto path = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/demo.prg").u8string(); // 从项目目录得到脚本路径字符串。
    const TestLog log(__func__, {path}); // 两个 Buffer 使用同一份脚本。

    ACSPL controller; // 构造被测控制器。
    controller.initialize(); // 初始化控制器并清空已有 Buffer。
    for (auto id : {motion, spare}) { // 两个 Buffer 使用同一脚本，以便比较独立状态。
        controller.addBuffer(id, path); // 读取脚本并创建尚未编译的 Buffer。
    } // 两个 Buffer 均已加载。
    controller.compileProject(); // 一次编译工程中的两个 Buffer。

    controller.setBreakpoint(motion, 7); // 在第 7 行 PTP 执行前设置断点。
    controller.debugBuffer(motion); // 以调试模式启动主 Buffer。
    if (controller.RT(motion).status != Status::running || !controller.isWaiting(motion))
        return STEE_Fail("expected a wait for READY"); // 报告未按预期阻塞的错误。

    controller.pauseBuffer(motion); // 在等待中暂停 Buffer，保留执行位置。
    if (controller.RT(motion).status != Status::suspended)
        return STEE_Fail("expected a suspended buffer");
    controller.setVariableValue(motion, "ready", 1); // 置位 READY，允许 TILL 在恢复后通过。
    controller.setVariableValue(motion, "gain", 3); // 设置计算目标值时使用的增益。
    controller.setVariableValue(motion, "feedback", 4); // 设置模拟位置反馈值。
    controller.resumeBuffer(motion); // 从原等待位置恢复调试运行。

    for (unsigned i = 0; i < 10 && !controller.getBreakpointPosition(motion); ++i) // 最多推进十个周期，以免断点未命中时无限执行。
        controller.RT(motion); // 执行一个周期，命中断点时停在 PTP 之前。

    const auto line = controller.getBreakpointPosition(motion); // 读取当前命中的源码行号。
    const auto target = controller.getVariableValue(motion, "target"); // 读取 PTP 执行前已算出的目标位置。
    const auto sample = controller.getVariableValue(motion, "sample"); // 读取等待前的采样计数。
    if (line != 7 || target != 14 || sample != 1) // 同时验证断点位置、目标值和等待前赋值只执行一次。
        return STEE_Fail("expected breakpoint at line 7, TARGET=14 and SAMPLE=1"); // 报告断点或变量值异常。
    std::cout << "Buffer " << motion << " paused at line " << *line // 输出命中的 Buffer 编号和源码位置。
              << ", TARGET=" << target << ", SAMPLE=" << sample << '\n'; // 附上目标值与采样计数。

    controller.stepBuffer(motion); // 请求在下一个周期单步执行。
    const auto result = controller.RT(motion); // 单步运行 PTP 所在行，提取当前周期结果。
    if (result.status != Status::suspended || !result.move || result.move->axis != 0 || result.move->target != 14)
        return STEE_Fail("expected the motion request"); // 报告运动请求缺失或参数错误。
    // 打印实际发出的模拟运动请求。
    std::cout << "PTP axis=" << result.move->axis << " target=" << result.move->target << '\n';

    controller.startBuffer(motion); // 从单步后的位置恢复连续执行。
    for (unsigned i = 0; i < 10 && controller.getStatus(motion) == Status::running; ++i) // 最多再推进十个周期，等待脚本自然结束。
        controller.RT(motion); // 让执行位置前进一个周期。
    if (controller.getStatus(motion) != Status::compiled || !controller.getFault(motion).empty())
        return STEE_Fail("buffer did not finish: " + controller.getFault(motion)); // 失败时附上运行时返回的诊断。
    if (controller.getStatus(spare) != Status::compiled
        || controller.getVariableValue(spare, "sample") != 0) // 备用 Buffer 的采样计数也应保持初值。
        return STEE_Fail("the second buffer changed unexpectedly"); // 报告不同 Buffer 的状态发生串扰。

    controller.resetBuffer(motion); // 复位主 Buffer，释放编译结果。
    if (controller.getStatus(motion) != Status::not_compiled || controller.getBreakpointPosition(motion))
        return STEE_Fail("reset did not return the buffer to Not Compiled");
    controller.compileBuffer(motion);
    if (controller.getStatus(motion) != Status::compiled || controller.getVariableValue(motion, "target") != 0)
        return STEE_Fail("recompiled buffer did not start with initial variables");
    std::cout << "Buffer " << motion << " reset and recompiled.\n";
    return 0; // 全部类接口检查通过。
} // 类接口用例结束。

namespace { // 将测试加载辅助函数限制在本文件。
void STEE_PrepareTestBuffer(ACSPL& controller, ACSPL::BufferId id, const char* file) { // 通过公开接口加载脚本。
    const auto path = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests" / file).u8string(); // 构造测试脚本路径。
    controller.addBuffer(id, path); // 读入 Buffer 文件。
    controller.compileProject(); // 使用 ACSPL 库统一编译。
} // 结束测试准备。
} // 结束文件内辅助区域。

int Test::STEE_BusDemo() { // 模拟总线周期，验证等待、恢复与运动请求。
    const TestLog log(__func__, {"tests/demo.prg"}); // 标记该测试的脚本。
    using Status = ACSPL::Status; // 简化状态名称。
    constexpr ACSPL::BufferId id = 0; // 声明被调度的 Buffer。
    ACSPL controller; // 创建库提供的控制器。
    STEE_PrepareTestBuffer(controller, id, "demo.prg"); // 从测试脚本编译 Buffer。
    controller.setVariableValue(id, "gain", 3); // 设置模拟增益。
    controller.startBuffer(id); // 启动 Buffer。
    unsigned moves = 0; // 记录实际收到的请求数。
    for (unsigned tick = 0; tick < 12; ++tick) { // 限制总线模拟的周期数。
        controller.setVariableValue(id, "ready", tick >= 2); // 前两个周期不就绪。
        controller.setVariableValue(id, "feedback", 4); // 提供模拟位置反馈。
        const auto result = controller.RT(id); // 通过库执行一个周期。
        std::cout << "tick=" << tick << " line=" << controller.getSourceLine(id); // 打印执行位置。
        if (result.move) { // 处理本周期返回的模拟运动请求。
            ++moves; // 统计请求次数。
            std::cout << " PTP axis=" << result.move->axis << " target=" << result.move->target; // 打印请求参数。
            if (result.move->axis != 0 || result.move->target != 14) // 验证请求参数。
                return STEE_Fail("unexpected PTP request"); // 报告输出偏差。
        } // 结束请求检查。
        std::cout << '\n'; // 结束本周期日志。
        if (tick < 2 && (result.status != Status::running || !controller.isWaiting(id)))
            return STEE_Fail("expected TILL to wait"); // 报告等待状态错误。
        if (result.status == Status::compiled) {
            if (const auto fault = controller.getFault(id); !fault.empty()) return STEE_Fail(fault);
            return moves == 1 && controller.getVariableValue(id, "sample") == 1 ? 0 : 1; // 请求和等待前赋值各执行一次。
        }
    } // 结束总线模拟。
    return STEE_Fail("bus demo exceeded the cycle limit"); // 发现脚本未结束。
} // 结束总线 Demo。

namespace { // 限制计时和控制流测试辅助函数的可见范围。
using Clock = std::chrono::steady_clock; // 测量实际 RT 调用的主机时间。
using Status = ACSPL::Status; // 使用公开的 Buffer 状态枚举。
constexpr std::size_t samples = 1000; // 用一千轮完整脚本采样计算分位数。
constexpr std::size_t warmups = 20; // 在正式采样前完整预热二十轮。
constexpr std::size_t max_ticks = 1024; // 防止修改后的脚本无限循环。
std::uint64_t simulated_ns = 0; // 测试脚本看到的模拟时间，与性能计时器独立。
std::uint64_t STEE_SimulatedClock() { return simulated_ns; } // 为 WAIT 提供可重复的时间基准。

struct CycleSamples { // 按真实执行顺序记录一个周期的统计数据。
    std::size_t line; // RT 实际执行的源码行。
    Status status; // RT 返回的状态。
    std::vector<double> times; // 正式样本，单位为 ns。
}; // 结束单个周期的样本记录。

const char* STEE_TimingStatus(Status status) { // 格式化计时表中的执行状态。
    switch (status) { // 正常轨迹包含运行周期和完成周期。
    case Status::running: return "RUNNING";
    case Status::compiled: return "DONE";
    default: return "OTHER"; // 其他状态由测试循环诊断。
    } // 结束状态转换。
} // 结束计时状态格式化。

std::size_t STEE_TraceRT(ACSPL& controller, ACSPL::BufferId id, std::size_t tick,
                     const char* watch = nullptr) { // 执行一个周期，可同时打印指定的观察变量。
    const auto result = controller.RT(id); // 调用库的 RT 接口。
    const auto line = controller.getSourceLine(id); // 获取刚执行的源码行。
    std::cout << "tick=" << tick << " line=" << line << " " << STEE_TimingStatus(result.status); // 输出周期、行号和状态。
    if (watch) std::cout << ' ' << watch << '=' << controller.getVariableValue(id, watch); // 读取该周期执行后的变量值。
    std::cout << '\n'; // 结束当前周期的日志。
    return line; // 供需要核对执行顺序的用例使用。
} // 结束单周期记录。

struct ExpectedValue { // 一项要核对的脚本变量。
    const char* name; // 变量名称。
    double expected; // 预期值。
}; // 结束预期值定义。

bool STEE_PrintValues(const ACSPL& controller, ACSPL::BufferId id, // 读出变量并逐项显示对比结果。
                  std::initializer_list<ExpectedValue> values) {
    bool passed = true; // 累计各项结果。
    for (const auto& value : values) { // 对比所有变量，某项失败时仍继续打印。
        const auto actual = controller.getVariableValue(id, value.name); // 读脚本变量。
        const bool match = actual == value.expected; // 判断是否符合预期。
        std::cout << value.name << "=" << actual << " expected=" << value.expected
                  << " " << (match ? "PASS" : "FAIL") << '\n'; // 显示实际值、预期值和结果。
        passed = passed && match; // 保留任一失败。
    } // 结束逐项输出。
    return passed; // 返回总体比较结果。
} // 结束变量显示。

bool STEE_RunTrace(ACSPL& controller, ACSPL::BufferId id, std::size_t max_cycles) { // 记录完整的验证流程。
    for (std::size_t tick = 1; tick <= max_cycles && controller.getStatus(id) == Status::running; ++tick)
        STEE_TraceRT(controller, id, tick); // 打印每次 RT 实际执行的行号。
    if (controller.getStatus(id) == Status::compiled && controller.getFault(id).empty()) return true;
    STEE_Fail("script did not finish at line " + std::to_string(controller.getSourceLine(id))
         + ": " + controller.getFault(id)); // 报告故障位置或未正常结束。
    return false; // 返回失败，调用方仍可打印变量。
} // 结束轨迹验证。

void STEE_PrintSamples(std::vector<CycleSamples>& trace) { // 根据实际轨迹输出计时统计。
    std::cout << "Single ACSPL::RT calls (" << samples << " runs; simulated cycle: 1 ms)\n" // 说明采样和模拟时钟单位。
              << " Tick  Line  Status          avg (ns)   p50 (ns)   p99 (ns)   max (ns)\n" // 标明各列含义和单位。
              << std::fixed << std::setprecision(2); // 耗时保留两位小数。
    for (std::size_t tick = 0; tick < trace.size(); ++tick) { // 按真实调用顺序打印各周期。
        auto& row = trace[tick]; // 取得行号、状态和耗时样本。
        const auto avg = std::accumulate(row.times.begin(), row.times.end(), 0.0) / row.times.size(); // 计算平均值。
        std::sort(row.times.begin(), row.times.end()); // 将样本排序以计算分位数。
        std::cout << std::right << std::setw(5) << tick + 1 << std::setw(6) << row.line << "  " // 显示周期和源码行。
                  << std::left << std::setw(12) << STEE_TimingStatus(row.status) // 显示本次调用的实际状态。
                  << std::right << std::setw(11) << avg // 显示平均值。
                  << std::setw(11) << row.times[row.times.size() / 2 - 1] // 显示 p50。
                  << std::setw(11) << row.times[row.times.size() * 99 / 100 - 1] // 显示 p99。
                  << std::setw(11) << row.times.back() << '\n'; // 显示最大单次耗时。
    } // 结束所有周期的结果输出。
} // 结束计时统计输出。
} // 结束文件内辅助区域。

int Test::STEE_LineTiming(const std::string& buffer_file) { // 加载指定的 Buffer 文件，按实际轨迹计时。
    const auto auxiliary_file = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/demo.prg").u8string(); // 定位辅助文件。
    const TestLog log(__func__, {buffer_file, auxiliary_file}); // 开始时列出实际加载的两个脚本。
    try { // 对加载、编译或运行失败给出诊断和非零退出码。
        constexpr ACSPL::BufferId id = 0; // 被测 Buffer。
        constexpr ACSPL::BufferId auxiliary = 1; // 辅助 Buffer，用于验证工程级编译。
        ACSPL controller; // 使用应用公开的控制器接口。
        controller.initialize(4096, STEE_SimulatedClock); // 允许较长的压测行，WAIT 使用模拟时钟。
        controller.addBuffer(id, buffer_file); // 一次添加并加载实际计时文件。
        controller.addBuffer(auxiliary, auxiliary_file); // 加载第二个 Buffer。
        controller.compileProject(); // 一次编译整个工程。
        if (controller.getStatus(auxiliary) != Status::compiled) // 确认辅助 Buffer 同样已编译。
            return STEE_Fail("auxiliary buffer was not compiled"); // 报告工程编译遗漏。
        std::vector<CycleSamples> trace; // 脚本增删语句后可自动调整轨迹长度。
        for (std::size_t run = 0; run < warmups + samples; ++run) { // 每轮运行完整脚本。
            simulated_ns = 0; // 让每轮从相同的模拟时间开始。
            controller.clearBufferVariables(id); // 复用编译结果，每轮从相同的变量初值开始。
            controller.startBuffer(id); // 在计时前启动 Buffer。
            for (std::size_t tick = 0; tick < max_ticks; ++tick) { // 按实际控制流调用 RT，直到正常完成或到达上限。
                simulated_ns += 1000000; // 模拟宿主每 1 ms 调用一次，不让基准测试实际睡眠。
                const auto begin = Clock::now(); // 开始测量单次调用。
                const auto result = controller.RT(id); // 计时区间内只调用一次 RT。
                const auto end = Clock::now(); // 调用返回后立即结束计时。
                const auto line = controller.getSourceLine(id); // 查询实际执行位置，不使用写死的行号。
                if (result.status == Status::compiled) {
                    if (const auto fault = controller.getFault(id); !fault.empty()) return STEE_Fail(fault);
                }
                if (run == 0) trace.push_back({line, result.status, {}}); // 首轮记录实际轨迹。
                if (tick >= trace.size() || trace[tick].line != line || trace[tick].status != result.status) // 确保各轮样本可比较。
                    return STEE_Fail("execution trace changed between runs"); // 报告不同轮次的轨迹偏差。
                if (run >= warmups) // 仅保存正式轮次的单次 RT 耗时。
                    trace[tick].times.push_back(std::chrono::duration<double, std::nano>(end - begin).count()); // 换算为 ns。
                if (result.status == Status::compiled) break; // 脚本已运行到 STOP。
                if (controller.isWaiting(id) && !controller.isTimedWaiting(id)) // TILL 需要模拟外部输入。
                    controller.setVariableValue(id, "ready", 1); // 在计时区间外置位示例脚本的 READY。
                if (tick + 1 == max_ticks) return STEE_Fail("timing script exceeded 1024 RT cycles"); // 退出跑不完的程序。
            } // 结束本轮脚本。
        } // 完成预热和正式测量。
        STEE_PrintSamples(trace); // 根据本次脚本的实际轨迹打印统计。
        return 0; // 源码加载、编译及运行均成功。
    } catch (const std::exception& error) { // 捕获文件、编译和运行错误。
        return STEE_Fail(std::string("Timing failed: ") + error.what()); // 在测试分隔符内输出诊断并返回失败。
    } // 结束错误处理。
} // 结束完整脚本计时入口。

int Test::STEE_ControlFlow() { // 演示控制流、等待和嵌套函数。
    const TestLog log(__func__, {"tests/control_flow.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 使用 0 号 Buffer。
    ACSPL controller; // 创建 ACSPL 控制器。
    simulated_ns = 0; // 将模拟时钟归零。
    controller.initialize(128, STEE_SimulatedClock); // 让 WAIT 使用模拟时钟。
    STEE_PrepareTestBuffer(controller, id, "control_flow.prg"); // 加载、编译并使能脚本。
    controller.startBuffer(id); // 从第一条语句开始。
    for (int tick = 1; tick <= 64; ++tick) { // 限制运行周期，避免脚本一直循环。
        simulated_ns += 1000000; // 每周期让模拟时钟推进 1 ms。
        STEE_TraceRT(controller, id, tick, "hits"); // 打印本周期的行号和执行后的累计值。
        if (controller.getStatus(id) != Status::running) break;
        if (controller.isWaiting(id) && !controller.isTimedWaiting(id)) // TILL 等待宿主输入。
            controller.setVariableValue(id, "ready", 1); // 下一周期允许通过 TILL。
    } // 结束调度。
    const auto values_ok = STEE_PrintValues(controller, id, {{"n", 3}, {"hits", 1113}, {"branch", 7}, {"value", 14}}); // 显示结果。
    return controller.getStatus(id) == Status::compiled && controller.getFault(id).empty() && values_ok ? 0 : 1;
} // 结束控制流演示。

int Test::STEE_MixedNesting() { // 测试 IF、WHILE 和函数混合嵌套的实际行为。
    const TestLog log(__func__, {"tests/mixed_nesting.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用公开的 ACSPL 库接口。
    STEE_PrepareTestBuffer(controller, id, "mixed_nesting.prg"); // 加载脚本。
    controller.startBuffer(id); // 启动 Buffer。
    const auto done = STEE_RunTrace(controller, id, 256); // 打印混合嵌套的执行轨迹。
    const auto values_ok = STEE_PrintValues(controller, id, {{"outer_hits", 3}, {"inner_hits", 9}, {"if_hits", 3},
        {"elseif_hits", 3}, {"else_hits", 3}, {"bonus_hits", 2}, {"total", 29}, {"completed", 1}}); // 对比最终结果。
    return done && values_ok ? 0 : 1; // 返回测试结果。
} // 结束混合嵌套测试。

int Test::STEE_HostFunctions() { // 测试零个、一个和两个输入的外部函数。
    const TestLog log(__func__, {"tests/host_functions.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用公开的 ACSPL 库接口。
    STEE_PrepareTestBuffer(controller, id, "host_functions.prg"); // 加载脚本。
    controller.startBuffer(id); // 启动 Buffer。
    const auto done = STEE_RunTrace(controller, id, 8); // 打印每次 RT 实际调用所在行。
    const auto values_ok = STEE_PrintValues(controller, id,
        {{"zero_input", 10}, {"one_input", 14}, {"two_inputs", 5}, {"nested", 8}}); // 比较各函数的返回值。
    return done && values_ok ? 0 : 1; // 返回测试结果。
} // 结束外部函数测试。

int Test::STEE_BlockSingleCycle() { // 对照普通多行和 BLOCK 合并执行的周期差异。
    const TestLog log(__func__, {"tests/block_single_cycle.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用同一个 ACSPL 库。
    STEE_PrepareTestBuffer(controller, id, "block_single_cycle.prg"); // 加载专用脚本。
    controller.startBuffer(id); // 启动 Buffer。
    constexpr std::array<std::size_t, 6> expected_lines{3, 4, 5, 6, 11, 12}; // 普通三行、BLOCK、后续行和 STOP。
    bool trace_ok = true; // 记录实际周期顺序是否正确。
    for (std::size_t i = 0; i < expected_lines.size(); ++i) { // 按预期的六个周期调度。
        const auto line = STEE_TraceRT(controller, id, i + 1); // 打印实际执行行。
        if (line != expected_lines[i]) { // 行号不符意味着合并或执行顺序异常。
            std::cout << "line=" << line << " expected=" << expected_lines[i] << " FAIL\n"; // 打印预期行号。
            trace_ok = false; // 保存轨迹检查结果。
        } // 结束行号检查。
        if (i == 3) { // 第四次 RT 应完整执行三条 BLOCK 赋值。
            std::cout << "After the single BLOCK call:\n"; // 单独展示 BLOCK 执行完成后的瞬时状态。
            if (!STEE_PrintValues(controller, id, {{"grouped", 12}, {"after_block", 0}})) trace_ok = false; // 后续行要等下一周期。
        } // 结束 BLOCK 单周期检查。
        if (controller.getStatus(id) != Status::running) break; // 遇到结束或故障不再调度。
    } // 结束周期验证。
    std::cout << "Final values:\n"; // 展示普通多行与合并块的最终结果。
    const auto values_ok = STEE_PrintValues(controller, id,
        {{"normal", 12}, {"grouped", 12}, {"after_block", 13}}); // 两种写法最终得到同样的数值。
    return controller.getStatus(id) == Status::compiled && controller.getFault(id).empty()
        && controller.getSourceLine(id) == expected_lines.back()
        && trace_ok && values_ok ? 0 : 1; // 检查最后一次 RT 执行 STOP 并结束。
} // 结束 BLOCK 合并测试。

int Test::STEE_Compatibility() { // 验证同一份脚本中的多项 ACSPL 行为。
    const TestLog log(__func__, {"tests/compatibility.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 固定被测 Buffer 编号。
    ACSPL controller; // 使用应用入口加载和编译工程。
    constexpr std::uint64_t epoch = 10000000; // 定义可控制的模拟时钟起点。
    simulated_ns = epoch; // 让编译产生的运行上下文使用已知时钟原点。
    controller.initialize(128, STEE_SimulatedClock); // 注入单调模拟时钟。
    const auto file = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/compatibility.prg").u8string(); // 定位测试脚本。
    controller.addBuffer(id, file); // 加载包含数组和子程序的 Buffer。
    controller.compileProject(); // 编译脚本并解析前向标签。
    controller.startBuffer(id); // 从首行启动。
    std::size_t moves = 0, interrupts = 0; // 统计实际宿主输出。
    double expected_elapsed = -1; // 保存执行 TIME 时的预期值。
    for (std::size_t tick = 0; tick < 32; ++tick) { // 限制周期数，防止跳转错误导致死循环。
        simulated_ns += 1000000; // 模拟每个周期经过一毫秒。
        const auto result = controller.RT(id); // 执行一个真实的 RT 周期。
        if (controller.getSourceLine(id) == 14) expected_elapsed = (simulated_ns - epoch) / 1000000.0; // 核对 TIME。
        interrupts += result.interrupts; // 累计该周期的宿主中断。
        if (result.move) { // 核对实际发给宿主的运动请求。
            ++moves; // 记录运动请求数量。
            if (result.move->axis != 2 || result.move->target != 7 || !result.move->relative || result.move->velocity != 20)
                return STEE_Fail("incorrect PTP/r/v request"); // 参数错误时立即报告。
        } // 结束本次请求检查。
        if (result.status != Status::running) break; // 结束或故障时退出。
    } // 结束正常执行阶段。
    if (controller.getStatus(id) != Status::compiled || !controller.getFault(id).empty()
        || controller.getVariableValue(id, "result") != 15
        || controller.getVariableValue(id, "meas.count") != 14 || expected_elapsed <= 0
        || controller.getVariableValue(id, "elapsed") != expected_elapsed || moves != 1 || interrupts != 2)
        return STEE_Fail("incorrect data, control flow, TIME or notifications: " + controller.getFault(id));
    controller.setVariableValue(id, "mode", 1); // 让二维数组的第一维下标越界。
    controller.startBuffer(id); // 启动异常场景。
    for (std::size_t tick = 0; tick < 8 && controller.getStatus(id) == Status::running; ++tick)
        controller.RT(id); // 有界调度直到越界赋值。
    if (controller.getStatus(id) != Status::compiled || controller.getSourceLine(id) != 19
        || controller.getFault(id).find("invalid array index") == std::string::npos)
        return STEE_Fail("out-of-range array index did not fail at the assignment");
    std::cout << "Arrays, STRUCT fields, CALL/RET/GOTO, TIME, INTERRUPT and PTP/r/v passed\n"; // 打印验证结果。
    return 0; // 所有断言成功。
} // 结束兼容测试。

int Test::STEE_LoadTiming() { // 使用 ACSPL 库逐次测量同一行中的十条赋值和 STOP。
    const TestLog log(__func__, {"tests/load.prg"}); // 标记该测试的脚本。
    constexpr unsigned samples = 100000; // 采集十万次独立样本。
    constexpr ACSPL::BufferId id = 0; // 指定负载 Buffer。
    std::vector<std::int64_t> ns(samples); // 预分配采样空间。
    ACSPL controller; // 使用与应用相同的库接口。
    STEE_PrepareTestBuffer(controller, id, "load.prg"); // 在计时外加载并编译脚本一次。
    for (unsigned i = 0; i < samples; ++i) { // 每轮重新启动并测量脚本的一次 RT 调用。
        for (auto name : {"a", "c", "d", "e", "f", "g", "h", "i"}) controller.setVariableValue(id, name, 0);
        controller.setVariableValue(id, "b", i); // 为该次运行设置输入。
        controller.startBuffer(id); // 在计时区间外启动。
        const auto begin = Clock::now(); // 开始计时。
        const auto result = controller.RT(id); // 执行脚本的唯一一行。
        const auto end = Clock::now(); // 停止计时。
        if (result.status != Status::compiled || !controller.getFault(id).empty()
            || controller.getVariableValue(id, "x") != i)
            return STEE_Fail("single-line load produced an incorrect result"); // 报告状态或赋值错误。
        ns[i] = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count(); // 保存耗时。
    } // 采样结束。
    std::sort(ns.begin(), ns.end()); // 排序后提取分位数和最大值。
    std::cout << samples << " ACSPL::RT calls: p50=" << ns[49999] << " ns, p99=" << ns[98999] // 显示分位数。
              << " ns, max=" << ns.back() << " ns\n"; // 显示最大值和单位。
    return 0; // 负载计时通过。
} // 结束单行负载测试。

namespace {
int STEE_DebugCycles() {
    constexpr ACSPL::BufferId id = 0;
    ACSPL controller;
    const auto rejects = [&](void (ACSPL::*command)(ACSPL::BufferId)) {
        try {
            (controller.*command)(id);
        } catch (const std::logic_error&) {
            return true;
        }
        return false;
    };
    const auto idle_cycles = [&](Status expected) {
        for (unsigned tick = 0; tick < 4; ++tick) {
            const auto result = controller.RT(id);
            if (result.status != expected || result.move || result.interrupts) return false;
        }
        return true;
    };

    if (!idle_cycles(Status::not_compiled) || controller.getProgramState(id) != 0x00)
        return STEE_Fail("RT before buffer registration");
    simulated_ns = 0;
    controller.initialize(128, STEE_SimulatedClock);
    const auto path = std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/debug_cycles.prg";
    controller.addBuffer(id, path.u8string());
    controller.pauseBuffer(id);
    controller.resumeBuffer(id);
    controller.setBreakpoint(id, 2);
    if (!idle_cycles(Status::not_compiled) || controller.getProgramState(id) != 0x00
        || controller.getBreakpoints(id) != std::vector<std::size_t>{2})
        return STEE_Fail("RT before compilation");
    controller.compileBuffer(id);
    controller.pauseBuffer(id);
    controller.resumeBuffer(id);
    if (!idle_cycles(Status::compiled) || controller.getProgramState(id) != 0x01)
        return STEE_Fail("RT before start");
    controller.setVariableValue(id, "count", 99);
    controller.compileBuffer(id);
    if (!idle_cycles(Status::compiled) || controller.getVariableValue(id, "count") != 0)
        return STEE_Fail("C did not reinitialize local variables when compiling again");

    controller.setBreakpoint(id, 3);
    controller.stepBuffer(id);
    if (!idle_cycles(Status::suspended) || controller.getVariableValue(id, "count") != 0)
        return STEE_Fail("first XS from Compiled did not suspend before executing the first line");
    controller.startBuffer(id);
    const auto normal = controller.RT(id);
    if (normal.status != Status::running || !normal.move || normal.interrupts != 1)
        return STEE_Fail("X without prior XD did not run through the first breakpoint");
    controller.stopBuffer(id);
    controller.compileBuffer(id);

    controller.debugBuffer(id);
    if (controller.getProgramState(id) != 0x03 || !rejects(&ACSPL::startBuffer)
        || !rejects(&ACSPL::stepBuffer) || !rejects(&ACSPL::compileBuffer))
        return STEE_Fail("debug running PST or rejection of X/C was incorrect");
    if (!idle_cycles(Status::suspended) || controller.getBreakpointPosition(id) != 2
        || controller.getSourceLine(id) != 0 || controller.getVariableValue(id, "count") != 0)
        return STEE_Fail("RT advanced past a breakpoint without a debug command");
    if (controller.getProgramState(id) != 0x07 || !rejects(&ACSPL::compileBuffer))
        return STEE_Fail("suspended PST or rejection of C was incorrect");

    controller.stepBuffer(id);
    const auto motion = controller.RT(id);
    if (motion.status != Status::suspended || !motion.move || motion.move->axis != 0
        || motion.move->target != 1 || motion.interrupts != 1 || controller.getSourceLine(id) != 2
        || controller.getBreakpointPosition(id) || !idle_cycles(Status::suspended)
        || controller.getVariableValue(id, "count") != 1)
        return STEE_Fail("step at breakpoint did not yield one cycle and pause");

    controller.startBuffer(id);
    if (!idle_cycles(Status::suspended) || controller.getBreakpointPosition(id) != 3)
        return STEE_Fail("continue after stepping did not honor the next breakpoint");

    const auto step_and_check = [&](Status expected, std::size_t line, double count) {
        controller.stepBuffer(id);
        const auto result = controller.RT(id);
        return result.status == expected && !result.move && !result.interrupts
            && controller.getSourceLine(id) == line && controller.getVariableValue(id, "count") == count;
    };
    if (!step_and_check(Status::suspended, 3, 2) || !controller.isWaiting(id))
        return STEE_Fail("step did not stop at TILL inside BLOCK");
    controller.setVariableValue(id, "ready", 1);
    if (!idle_cycles(Status::suspended) || controller.isTimedWaiting(id)) return STEE_Fail("suspended TILL advanced");
    if (!step_and_check(Status::suspended, 3, 2) || !controller.isTimedWaiting(id))
        return STEE_Fail("step did not resume at TILL and reach WAIT");
    simulated_ns = 2000000;
    if (!idle_cycles(Status::suspended) || controller.getVariableValue(id, "count") != 2)
        return STEE_Fail("suspended WAIT advanced when its timer elapsed");
    if (!step_and_check(Status::suspended, 3, 3) || controller.isWaiting(id))
        return STEE_Fail("step did not complete the waiting BLOCK exactly once");

    if (!step_and_check(Status::suspended, 9, 13) || !idle_cycles(Status::suspended)
        || !step_and_check(Status::compiled, 10, 13) || !idle_cycles(Status::compiled))
        return STEE_Fail("stepping did not preserve execution position or completion");

    controller.startBuffer(id);
    if (!idle_cycles(Status::suspended) || controller.getBreakpointPosition(id) != 2
        || controller.getVariableValue(id, "count") != 13)
        return STEE_Fail("X did not preserve the XD mode and variables after STOP");
    controller.startBuffer(id);
    const auto restarted = controller.RT(id);
    if (restarted.status != Status::running || !restarted.move || restarted.interrupts != 1
        || controller.getProgramState(id) != 0x03 || controller.getSourceLine(id) != 2
        || controller.getVariableValue(id, "ready") != 1)
        return STEE_Fail("X did not resume from the first breakpoint and retain variables");
    if (!idle_cycles(Status::suspended) || controller.getBreakpointPosition(id) != 3)
        return STEE_Fail("X after a breakpoint did not suspend at the adjacent breakpoint");
    controller.startBuffer(id);
    if (controller.RT(id).status != Status::running || !controller.isTimedWaiting(id))
        return STEE_Fail("X did not run until WAIT after resuming a breakpoint");
    controller.pauseBuffer(id);
    if (!idle_cycles(Status::suspended)) return STEE_Fail("RT advanced while paused");
    controller.resumeBuffer(id);
    const auto waiting = controller.RT(id);
    if (waiting.status != Status::running || waiting.move || waiting.interrupts
        || !controller.isTimedWaiting(id) || controller.getSourceLine(id) != 3)
        return STEE_Fail("RESUME reissued outputs or did not preserve the run mode");
    controller.stopBuffer(id);
    if (!idle_cycles(Status::compiled) || controller.getProgramState(id) != 0x01 || controller.isWaiting(id)
        || controller.getVariableValue(id, "count") != 2)
        return STEE_Fail("S did not return to Compiled with variables retained and WAIT cancelled");

    controller.resetBuffer(id);
    if (!idle_cycles(Status::not_compiled) || controller.getProgramState(id) != 0x00)
        return STEE_Fail("SR did not return to Not Compiled");
    controller.startBuffer(id);
    if (!idle_cycles(Status::suspended) || controller.getBreakpointPosition(id) != 2
        || controller.getVariableValue(id, "ready") != 0)
        return STEE_Fail("X did not auto-compile with initial values and the retained XD mode");
    controller.startBuffer(id);
    controller.disableBuffer(id);
    if (controller.isBufferEnabled(id) || !idle_cycles(Status::suspended) || !rejects(&ACSPL::resumeBuffer))
        return STEE_Fail("disabled buffer advanced while suspended");
    controller.enableBuffer(id);
    if (!controller.isBufferEnabled(id) || !idle_cycles(Status::suspended))
        return STEE_Fail("host permission resumed a suspended buffer without a command");
    controller.stopBuffer(id);
    if (!idle_cycles(Status::compiled)) return STEE_Fail("S did not stop a suspended buffer");

    controller.initialize();
    if (!idle_cycles(Status::not_compiled)) return STEE_Fail("RT after clearing all buffers");
    controller.addBuffer(id, path.u8string());
    controller.stepBuffer(id);
    if (!idle_cycles(Status::suspended) || controller.getProgramState(id) != 0x07
        || controller.getVariableValue(id, "count") != 0)
        return STEE_Fail("first XS from Not Compiled did not compile and suspend before the first line");
    controller.stepBuffer(id);
    const auto first = controller.RT(id);
    if (first.status != Status::suspended || !first.move || first.interrupts != 1
        || controller.getVariableValue(id, "count") != 1)
        return STEE_Fail("second XS did not execute the first line and suspend");
    return 0;
}

int STEE_MissingStop() {
    constexpr ACSPL::BufferId id = 0;
    ACSPL controller;
    STEE_PrepareTestBuffer(controller, id, "missing_stop.prg");
    controller.startBuffer(id);
    for (unsigned tick = 0; tick < 2 && controller.getStatus(id) == Status::running; ++tick)
        controller.RT(id);
    if (controller.getStatus(id) != Status::compiled || controller.getFault(id).find("3114") == std::string::npos
        || controller.getVariableValue(id, "count") != 1)
        return STEE_Fail("falling through the last program line did not report ACSPL+ error 3114");
    const auto idle = controller.RT(id);
    if (idle.status != Status::compiled || idle.move || idle.interrupts)
        return STEE_Fail("RT re-executed a buffer after falling past the last line");
    return 0;
}
} // namespace

int Test::STEE_RuntimeRegression() { // 通过 ACSPL 库验证等待恢复、分支和数值故障锁存。
    const TestLog log(__func__, {"tests/runtime.prg", "tests/debug_cycles.prg", "tests/missing_stop.prg"});
    if (STEE_DebugCycles() || STEE_MissingStop()) return 1;
    constexpr ACSPL::BufferId id = 0; // 固定被测 Buffer。
    ACSPL controller; // 创建库实例。
    STEE_PrepareTestBuffer(controller, id, "runtime.prg"); // 运行时编译回归脚本。
    auto run_until_terminal = [&]() -> std::optional<Status> { // 有界运行，直到 Buffer 不再返回运行中。
        for (unsigned tick = 0; tick < 20; ++tick) { // 防止错误的分支导致无限运行。
            const auto result = controller.RT(id); // 调度一个真实周期。
            if (result.move) return std::nullopt; // 后续周期不应重复发出运动请求。
            if (result.status != Status::running) return result.status; // 返回实际终止状态。
        } // 超出预期周期数。
        return std::nullopt; // 未在上限内结束。
    }; // 结束周期辅助函数。
    controller.startBuffer(id); // 开始等待与恢复测试。
    for (unsigned tick = 0; tick < 2; ++tick) { // 两次调用均应停在 TILL。
        if (controller.RT(id).status != Status::running || !controller.isWaiting(id)
            || controller.getVariableValue(id, "x") != 1)
            return STEE_Fail("BLOCK repeated the assignment before TILL or did not wait"); // 确认等待前的赋值只执行一次。
    } // 结束等待检查。
    controller.setVariableValue(id, "ready", 1); // 允许 BLOCK 继续。
    const auto resumed = controller.RT(id); // 运行 TILL 后面的语句。
    if (resumed.status != Status::running || !resumed.move || resumed.move->axis != 1 || resumed.move->target != -10)
        return STEE_Fail("incorrect motion after TILL"); // 检查请求及其参数。
    if (run_until_terminal() != Status::compiled || !controller.getFault(id).empty()
        || controller.getVariableValue(id, "y") != 10)
        return STEE_Fail("normal branch produced an incorrect result"); // 核对正常控制流的最终值。
    const auto done = controller.RT(id); // 在结束后再调度一次。
    if (done.status != Status::compiled || done.move || done.interrupts)
        return STEE_Fail("finished buffer reissued outputs");

    controller.setVariableValue(id, "x", 0); // 恢复除零测试的循环起始值。
    controller.setVariableValue(id, "ready", 2); // 选择进入除零分支。
    controller.startBuffer(id); // 从起点启动故障场景。
    if (!controller.RT(id).move) return STEE_Fail("expected the initial PTP in the fault scenario"); // 第一轮 BLOCK 仍会生成运动。
    if (run_until_terminal() != Status::compiled || controller.getSourceLine(id) != 18
        || controller.getVariableValue(id, "y") != 10
        || controller.getFault(id).find("division by zero") == std::string::npos)
        return STEE_Fail("division-by-zero fault did not preserve Y or identify the failing line"); // 检查故障行和旧值。
    const auto faulted = controller.RT(id);
    if (faulted.status != Status::compiled || faulted.move || faulted.interrupts
        || controller.getFault(id).find("division by zero") == std::string::npos)
        return STEE_Fail("numeric fault was not latched or reissued outputs");

    controller.setVariableValue(id, "ready", 1); // 立即通过 TILL。
    controller.setVariableValue(id, "x", 4); // 使 WHILE 和 IF 条件均为假。
    controller.startBuffer(id); // 执行 ELSE 测试。
    if (!controller.RT(id).move) return STEE_Fail("expected the initial PTP in the ELSE scenario"); // 消费起始运动请求。
    if (run_until_terminal() != Status::compiled || !controller.getFault(id).empty()
        || controller.getVariableValue(id, "y") != 999)
        return STEE_Fail("ELSE branch produced an incorrect result"); // 验证 ELSE 写入的值。
    std::cout << "Runtime library regression passed\n"; // 输出回归结果。
    return 0; // 所有检查通过。
} // 结束运行时库回归测试。
