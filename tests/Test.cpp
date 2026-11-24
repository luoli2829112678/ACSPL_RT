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

int fail(const std::string& message) { // 打印失败原因并返回非零退出码。
    std::cout << "FAIL: " << message << '\n'; // 诊断与分隔符使用同一输出流，保持顺序。
    return 1; // 交给调用方判断是否失败。
} // 结束错误输出。
} // 结束辅助区域。

int Test::classDemo() { // 测试 C++ 类接口的 Buffer 生命周期和状态隔离。
    using Status = ACSPL::Status; // 简化对 Buffer 状态枚举的引用。
    constexpr ACSPL::BufferId motion = 0; // 指定实际启动的 Buffer 编号。
    constexpr ACSPL::BufferId spare = 1; // 指定用于检查状态隔离的备用 Buffer 编号。
    const auto path = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/demo.prg").u8string(); // 从项目目录得到脚本路径字符串。
    const TestLog log(__func__, {path}); // 两个 Buffer 使用同一份脚本。

    ACSPL controller; // 构造被测控制器。
    controller.initialize(); // 初始化控制器并清空已有 Buffer。
    for (auto id : {motion, spare}) { // 两个 Buffer 使用同一脚本，以便比较独立状态。
        controller.addBuffer(id, path); // 读取脚本并创建尚未使能的 Buffer。
    } // 两个 Buffer 均已加载。
    controller.compileProject(); // 一次编译工程中的两个 Buffer。

    controller.setBreakpoint(motion, 7); // 在第 7 行 PTP 执行前设置断点。
    controller.enableBuffer(motion); // 使能主 Buffer，允许启动。
    controller.startBuffer(motion); // 将执行位置置于待调度状态。
    if (controller.RT(motion).status != Status::waiting) // READY 初始为 0，第一次调度应返回等待。
        return fail("expected a wait for READY"); // 报告未按预期阻塞的错误。

    controller.disableBuffer(motion); // 在等待中去使能 Buffer，保留执行位置。
    if (controller.RT(motion).status != Status::paused) // 检查去使能后调度仍保持暂停。
        return fail("expected a paused buffer"); // 报告去使能后未暂停的错误。
    controller.setVariableValue(motion, "ready", 1); // 置位 READY，允许 TILL 在恢复后通过。
    controller.setVariableValue(motion, "gain", 3); // 设置计算目标值时使用的增益。
    controller.setVariableValue(motion, "feedback", 4); // 设置模拟位置反馈值。
    controller.enableBuffer(motion); // 重新使能原 Buffer。
    controller.startBuffer(motion); // 从原等待位置恢复调度。

    for (unsigned i = 0; i < 10 && !controller.getBreakpointPosition(motion); ++i) // 最多推进十个周期，以免断点未命中时无限执行。
        controller.RT(motion); // 执行一个周期，命中断点时停在 PTP 之前。

    const auto line = controller.getBreakpointPosition(motion); // 读取当前命中的源码行号。
    const auto target = controller.getVariableValue(motion, "target"); // 读取 PTP 执行前已算出的目标位置。
    const auto sample = controller.getVariableValue(motion, "sample"); // 读取等待前的采样计数。
    if (line != 7 || target != 14 || sample != 1) // 同时验证断点位置、目标值和等待前赋值只执行一次。
        return fail("expected breakpoint at line 7, TARGET=14 and SAMPLE=1"); // 报告断点或变量值异常。
    std::cout << "Buffer " << motion << " paused at line " << *line // 输出命中的 Buffer 编号和源码位置。
              << ", TARGET=" << target << ", SAMPLE=" << sample << '\n'; // 附上目标值与采样计数。

    controller.startBuffer(motion); // 从命中的断点继续执行。
    const auto result = controller.RT(motion); // 单步运行 PTP 所在行，提取当前周期结果。
    if (!result.move || result.move->axis != 0 || result.move->target != 14) // 校验应收到轴 0、目标值 14 的请求。
        return fail("expected the motion request"); // 报告运动请求缺失或参数错误。
    // 打印实际发出的模拟运动请求。
    std::cout << "PTP axis=" << result.move->axis << " target=" << result.move->target << '\n';

    for (unsigned i = 0; i < 10 && controller.getStatus(motion) == Status::running; ++i) // 最多再推进十个周期，等待脚本自然结束。
        controller.RT(motion); // 让执行位置前进一个周期。
    if (controller.getStatus(motion) != Status::done) // 检查主 Buffer 已进入结束状态。
        return fail("buffer did not finish: " + controller.getFault(motion)); // 失败时附上运行时返回的诊断。
    // 备用 Buffer 应保持已编译且未使能的状态。
    if (controller.getStatus(spare) != Status::ready || controller.isBufferEnabled(spare)
        || controller.getVariableValue(spare, "sample") != 0) // 备用 Buffer 的采样计数也应保持初值。
        return fail("the second buffer changed unexpectedly"); // 报告不同 Buffer 的状态发生串扰。

    controller.resetBuffer(motion); // 复位主 Buffer，清除运行状态与变量。
    if (controller.getStatus(motion) != Status::ready // 复位后应回到可启动状态。
        || controller.getVariableValue(motion, "target") != 0 // 目标变量应恢复为零。
        || controller.getBreakpointPosition(motion) // 当前命中的断点位置应清除。
        || controller.getBreakpoints(motion) != std::vector<std::size_t>{7}) // 第 7 行的已设置断点应保留。
        return fail("reset did not restore the expected state"); // 报告复位后状态不符合预期。
    std::cout << "Buffer " << motion << " reset. Line 7 breakpoint preserved.\n"; // 提示复位成功并说明保留的断点。
    return 0; // 全部类接口检查通过。
} // 类接口用例结束。

namespace { // 将测试加载辅助函数限制在本文件。
void prepare_test_buffer(ACSPL& controller, ACSPL::BufferId id, const char* file) { // 通过公开接口加载脚本。
    const auto path = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests" / file).u8string(); // 构造测试脚本路径。
    controller.addBuffer(id, path); // 读入 Buffer 文件。
    controller.compileProject(); // 使用 ACSPL 库统一编译。
    controller.enableBuffer(id); // 使能待运行的 Buffer。
} // 结束测试准备。
} // 结束文件内辅助区域。

int Test::busDemo() { // 模拟总线周期，验证等待、恢复与运动请求。
    const TestLog log(__func__, {"tests/demo.prg"}); // 标记该测试的脚本。
    using Status = ACSPL::Status; // 简化状态名称。
    constexpr ACSPL::BufferId id = 0; // 声明被调度的 Buffer。
    ACSPL controller; // 创建库提供的控制器。
    prepare_test_buffer(controller, id, "demo.prg"); // 从测试脚本编译 Buffer。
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
                return fail("unexpected PTP request"); // 报告输出偏差。
        } // 结束请求检查。
        std::cout << '\n'; // 结束本周期日志。
        if (tick < 2 && result.status != Status::waiting) // 检查 TILL 确实等待外部输入。
            return fail("expected TILL to wait"); // 报告等待状态错误。
        if (result.status == Status::done) // 检查脚本退出后的状态。
            return moves == 1 && controller.getVariableValue(id, "sample") == 1 ? 0 : 1; // 请求和等待前赋值各执行一次。
        if (result.status == Status::fault) return fail(controller.getFault(id)); // 保留库返回的故障诊断。
    } // 结束总线模拟。
    return fail("bus demo exceeded the cycle limit"); // 发现脚本未结束。
} // 结束总线 Demo。

namespace { // 限制计时和控制流测试辅助函数的可见范围。
using Clock = std::chrono::steady_clock; // 测量实际 RT 调用的主机时间。
using Status = ACSPL::Status; // 使用公开的 Buffer 状态枚举。
constexpr std::size_t samples = 1000; // 用一千轮完整脚本采样计算分位数。
constexpr std::size_t warmups = 20; // 在正式采样前完整预热二十轮。
constexpr std::size_t max_ticks = 1024; // 防止修改后的脚本无限循环。
std::uint64_t simulated_ns = 0; // 测试脚本看到的模拟时间，与性能计时器独立。
std::uint64_t simulated_clock() { return simulated_ns; } // 为 WAIT 提供可重复的时间基准。

struct CycleSamples { // 按真实执行顺序记录一个周期的统计数据。
    std::size_t line; // RT 实际执行的源码行。
    Status status; // RT 返回的状态。
    std::vector<double> times; // 正式样本，单位为 ns。
}; // 结束单个周期的样本记录。

const char* timing_status(Status status) { // 格式化计时表中的执行状态。
    switch (status) { // 正常轨迹只包含运行、等待和完成。
    case Status::running: return "RUNNING"; // 已推进到下一执行单元。
    case Status::waiting: return "WAITING"; // 正在等待条件或时间。
    case Status::done: return "DONE"; // 当前 Buffer 已执行完毕。
    default: return "OTHER"; // 其他状态由测试循环诊断。
    } // 结束状态转换。
} // 结束计时状态格式化。

std::size_t trace_rt(ACSPL& controller, ACSPL::BufferId id, std::size_t tick,
                     const char* watch = nullptr) { // 执行一个周期，可同时打印指定的观察变量。
    const auto result = controller.RT(id); // 调用库的 RT 接口。
    const auto line = controller.getSourceLine(id); // 获取刚执行的源码行。
    std::cout << "tick=" << tick << " line=" << line << " " << timing_status(result.status); // 输出周期、行号和状态。
    if (watch) std::cout << ' ' << watch << '=' << controller.getVariableValue(id, watch); // 读取该周期执行后的变量值。
    std::cout << '\n'; // 结束当前周期的日志。
    return line; // 供需要核对执行顺序的用例使用。
} // 结束单周期记录。

struct ExpectedValue { // 一项要核对的脚本变量。
    const char* name; // 变量名称。
    double expected; // 预期值。
}; // 结束预期值定义。

bool print_values(const ACSPL& controller, ACSPL::BufferId id, // 读出变量并逐项显示对比结果。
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

bool run_trace(ACSPL& controller, ACSPL::BufferId id, std::size_t max_cycles) { // 记录完整的验证流程。
    for (std::size_t tick = 1; tick <= max_cycles && controller.getStatus(id) == Status::running; ++tick)
        trace_rt(controller, id, tick); // 打印每次 RT 实际执行的行号。
    if (controller.getStatus(id) == Status::done) return true; // 正常结束。
    fail("script did not finish at line " + std::to_string(controller.getSourceLine(id))
         + ": " + controller.getFault(id)); // 报告故障位置或未正常结束。
    return false; // 返回失败，调用方仍可打印变量。
} // 结束轨迹验证。

void print_samples(std::vector<CycleSamples>& trace) { // 根据实际轨迹输出计时统计。
    std::cout << "Single ACSPL::RT calls (" << samples << " runs; simulated cycle: 1 ms)\n" // 说明采样和模拟时钟单位。
              << " Tick  Line  Status          avg (ns)   p50 (ns)   p99 (ns)   max (ns)\n" // 标明各列含义和单位。
              << std::fixed << std::setprecision(2); // 耗时保留两位小数。
    for (std::size_t tick = 0; tick < trace.size(); ++tick) { // 按真实调用顺序打印各周期。
        auto& row = trace[tick]; // 取得行号、状态和耗时样本。
        const auto avg = std::accumulate(row.times.begin(), row.times.end(), 0.0) / row.times.size(); // 计算平均值。
        std::sort(row.times.begin(), row.times.end()); // 将样本排序以计算分位数。
        std::cout << std::right << std::setw(5) << tick + 1 << std::setw(6) << row.line << "  " // 显示周期和源码行。
                  << std::left << std::setw(12) << timing_status(row.status) // 显示本次调用的实际状态。
                  << std::right << std::setw(11) << avg // 显示平均值。
                  << std::setw(11) << row.times[row.times.size() / 2 - 1] // 显示 p50。
                  << std::setw(11) << row.times[row.times.size() * 99 / 100 - 1] // 显示 p99。
                  << std::setw(11) << row.times.back() << '\n'; // 显示最大单次耗时。
    } // 结束所有周期的结果输出。
} // 结束计时统计输出。
} // 结束文件内辅助区域。

int Test::lineTiming(const std::string& buffer_file) { // 加载指定的 Buffer 文件，按实际轨迹计时。
    const auto auxiliary_file = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/demo.prg").u8string(); // 定位辅助文件。
    const TestLog log(__func__, {buffer_file, auxiliary_file}); // 开始时列出实际加载的两个脚本。
    try { // 对加载、编译或运行失败给出诊断和非零退出码。
        constexpr ACSPL::BufferId id = 0; // 被测 Buffer。
        constexpr ACSPL::BufferId auxiliary = 1; // 辅助 Buffer，用于验证工程级编译。
        ACSPL controller; // 使用应用公开的控制器接口。
        controller.initialize(4096, simulated_clock); // 允许较长的压测行，WAIT 使用模拟时钟。
        controller.addBuffer(id, buffer_file); // 一次添加并加载实际计时文件。
        controller.addBuffer(auxiliary, auxiliary_file); // 加载第二个 Buffer。
        controller.compileProject(); // 一次编译整个工程。
        if (controller.getStatus(auxiliary) != Status::ready) // 确认辅助 Buffer 同样已编译。
            return fail("auxiliary buffer was not compiled"); // 报告工程编译遗漏。
        controller.enableBuffer(id); // 只调度需要计时的 Buffer。
        std::vector<CycleSamples> trace; // 脚本增删语句后可自动调整轨迹长度。
        for (std::size_t run = 0; run < warmups + samples; ++run) { // 每轮运行完整脚本。
            simulated_ns = 0; // 让每轮从相同的模拟时间开始。
            controller.resetBuffer(id); // 在计时前复位 Buffer，不重新编译。
            controller.startBuffer(id); // 在计时前启动 Buffer。
            for (std::size_t tick = 0; tick < max_ticks; ++tick) { // 按实际控制流调用 RT，直到正常完成或到达上限。
                simulated_ns += 1000000; // 模拟宿主每 1 ms 调用一次，不让基准测试实际睡眠。
                const auto begin = Clock::now(); // 开始测量单次调用。
                const auto result = controller.RT(id); // 计时区间内只调用一次 RT。
                const auto end = Clock::now(); // 调用返回后立即结束计时。
                const auto line = controller.getSourceLine(id); // 查询实际执行位置，不使用写死的行号。
                if (result.status == Status::fault) return fail(controller.getFault(id)); // 输出运行时故障。
                if (run == 0) trace.push_back({line, result.status, {}}); // 首轮记录实际轨迹。
                if (tick >= trace.size() || trace[tick].line != line || trace[tick].status != result.status) // 确保各轮样本可比较。
                    return fail("execution trace changed between runs"); // 报告不同轮次的轨迹偏差。
                if (run >= warmups) // 仅保存正式轮次的单次 RT 耗时。
                    trace[tick].times.push_back(std::chrono::duration<double, std::nano>(end - begin).count()); // 换算为 ns。
                if (result.status == Status::done) break; // 脚本已运行到 STOP 或文件末尾。
                if (result.status == Status::waiting && !controller.isTimedWaiting(id)) // TILL 需要模拟外部输入。
                    controller.setVariableValue(id, "ready", 1); // 在计时区间外置位示例脚本的 READY。
                if (tick + 1 == max_ticks) return fail("timing script exceeded 1024 RT cycles"); // 退出跑不完的程序。
            } // 结束本轮脚本。
        } // 完成预热和正式测量。
        print_samples(trace); // 根据本次脚本的实际轨迹打印统计。
        return 0; // 源码加载、编译及运行均成功。
    } catch (const std::exception& error) { // 捕获文件、编译和运行错误。
        return fail(std::string("Timing failed: ") + error.what()); // 在测试分隔符内输出诊断并返回失败。
    } // 结束错误处理。
} // 结束完整脚本计时入口。

int Test::controlFlow() { // 演示控制流、等待和嵌套函数。
    const TestLog log(__func__, {"tests/control_flow.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 使用 0 号 Buffer。
    ACSPL controller; // 创建 ACSPL 控制器。
    simulated_ns = 0; // 将模拟时钟归零。
    controller.initialize(128, simulated_clock); // 让 WAIT 使用模拟时钟。
    prepare_test_buffer(controller, id, "control_flow.prg"); // 加载、编译并使能脚本。
    controller.startBuffer(id); // 从第一条语句开始。
    for (int tick = 1; tick <= 64; ++tick) { // 限制运行周期，避免脚本一直循环。
        simulated_ns += 1000000; // 每周期让模拟时钟推进 1 ms。
        trace_rt(controller, id, tick, "hits"); // 打印本周期的行号和执行后的累计值。
        const auto status = controller.getStatus(id); // 读取周期结束时的状态。
        if (status == Status::done || status == Status::fault) break; // 到结束或故障即停止。
        if (status == Status::waiting && !controller.isTimedWaiting(id)) // TILL 等待宿主输入。
            controller.setVariableValue(id, "ready", 1); // 下一周期允许通过 TILL。
    } // 结束调度。
    const auto values_ok = print_values(controller, id, {{"n", 3}, {"hits", 1113}, {"branch", 7}, {"value", 14}}); // 显示结果。
    return controller.getStatus(id) == Status::done && values_ok ? 0 : 1; // 返回演示结果。
} // 结束控制流演示。

int Test::mixedNesting() { // 测试 IF、WHILE 和函数混合嵌套的实际行为。
    const TestLog log(__func__, {"tests/mixed_nesting.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用公开的 ACSPL 库接口。
    prepare_test_buffer(controller, id, "mixed_nesting.prg"); // 加载脚本。
    controller.startBuffer(id); // 启动 Buffer。
    const auto done = run_trace(controller, id, 256); // 打印混合嵌套的执行轨迹。
    const auto values_ok = print_values(controller, id, {{"outer_hits", 3}, {"inner_hits", 9}, {"if_hits", 3},
        {"elseif_hits", 3}, {"else_hits", 3}, {"bonus_hits", 2}, {"total", 29}, {"completed", 1}}); // 对比最终结果。
    return done && values_ok ? 0 : 1; // 返回测试结果。
} // 结束混合嵌套测试。

int Test::hostFunctions() { // 测试零个、一个和两个输入的外部函数。
    const TestLog log(__func__, {"tests/host_functions.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用公开的 ACSPL 库接口。
    prepare_test_buffer(controller, id, "host_functions.prg"); // 加载脚本。
    controller.startBuffer(id); // 启动 Buffer。
    const auto done = run_trace(controller, id, 8); // 打印每次 RT 实际调用所在行。
    const auto values_ok = print_values(controller, id,
        {{"zero_input", 10}, {"one_input", 14}, {"two_inputs", 5}, {"nested", 8}}); // 比较各函数的返回值。
    return done && values_ok ? 0 : 1; // 返回测试结果。
} // 结束外部函数测试。

int Test::blockSingleCycle() { // 对照普通多行和 BLOCK 合并执行的周期差异。
    const TestLog log(__func__, {"tests/block_single_cycle.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 选择测试 Buffer。
    ACSPL controller; // 使用同一个 ACSPL 库。
    prepare_test_buffer(controller, id, "block_single_cycle.prg"); // 加载专用脚本。
    controller.startBuffer(id); // 启动 Buffer。
    constexpr std::array<std::size_t, 6> expected_lines{3, 4, 5, 6, 11, 12}; // 普通三行、BLOCK、后续行和 STOP。
    bool trace_ok = true; // 记录实际周期顺序是否正确。
    for (std::size_t i = 0; i < expected_lines.size(); ++i) { // 按预期的六个周期调度。
        const auto line = trace_rt(controller, id, i + 1); // 打印实际执行行。
        if (line != expected_lines[i]) { // 行号不符意味着合并或执行顺序异常。
            std::cout << "line=" << line << " expected=" << expected_lines[i] << " FAIL\n"; // 打印预期行号。
            trace_ok = false; // 保存轨迹检查结果。
        } // 结束行号检查。
        if (i == 3) { // 第四次 RT 应完整执行三条 BLOCK 赋值。
            std::cout << "After the single BLOCK call:\n"; // 单独展示 BLOCK 执行完成后的瞬时状态。
            if (!print_values(controller, id, {{"grouped", 12}, {"after_block", 0}})) trace_ok = false; // 后续行要等下一周期。
        } // 结束 BLOCK 单周期检查。
        if (controller.getStatus(id) != Status::running) break; // 遇到结束或故障不再调度。
    } // 结束周期验证。
    std::cout << "Final values:\n"; // 展示普通多行与合并块的最终结果。
    const auto values_ok = print_values(controller, id,
        {{"normal", 12}, {"grouped", 12}, {"after_block", 13}}); // 两种写法最终得到同样的数值。
    return controller.getStatus(id) == Status::done && controller.getSourceLine(id) == expected_lines.back()
        && trace_ok && values_ok ? 0 : 1; // 检查最后一次 RT 执行 STOP 并结束。
} // 结束 BLOCK 合并测试。

int Test::compatibility() { // 验证同一份脚本中的多项 ACSPL 行为。
    const TestLog log(__func__, {"tests/compatibility.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 固定被测 Buffer 编号。
    ACSPL controller; // 使用应用入口加载和编译工程。
    constexpr std::uint64_t epoch = 10000000; // 定义可控制的模拟时钟起点。
    simulated_ns = epoch; // 让编译产生的运行上下文使用已知时钟原点。
    controller.initialize(128, simulated_clock); // 注入单调模拟时钟。
    const auto file = (std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/compatibility.prg").u8string(); // 定位测试脚本。
    controller.addBuffer(id, file); // 加载包含数组和子程序的 Buffer。
    controller.compileProject(); // 编译脚本并解析前向标签。
    controller.enableBuffer(id); // 使能 Buffer。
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
                return fail("incorrect PTP/r/v request"); // 参数错误时立即报告。
        } // 结束本次请求检查。
        if (result.status != Status::running) break; // 结束、等待或故障时退出。
    } // 结束正常执行阶段。
    if (controller.getStatus(id) != Status::done || controller.getVariableValue(id, "result") != 15
        || controller.getVariableValue(id, "meas.count") != 14 || expected_elapsed <= 0
        || controller.getVariableValue(id, "elapsed") != expected_elapsed || moves != 1 || interrupts != 2)
        return fail("incorrect data, control flow, TIME or notifications: " + controller.getFault(id));
    controller.resetBuffer(id); // 从头运行数组下标异常场景。
    controller.setVariableValue(id, "mode", 1); // 让二维数组的第一维下标越界。
    controller.startBuffer(id); // 启动异常场景。
    for (std::size_t tick = 0; tick < 8 && controller.getStatus(id) == Status::running; ++tick)
        controller.RT(id); // 有界调度直到越界赋值。
    if (controller.getStatus(id) != Status::fault || controller.getSourceLine(id) != 19
        || controller.getFault(id).find("invalid array index") == std::string::npos)
        return fail("out-of-range array index did not fail at the assignment");
    std::cout << "Arrays, STRUCT fields, CALL/RET/GOTO, TIME, INTERRUPT and PTP/r/v passed\n"; // 打印验证结果。
    return 0; // 所有断言成功。
} // 结束兼容测试。

int Test::loadTiming() { // 使用 ACSPL 库逐次测量一行 10 条指令的负载。
    const TestLog log(__func__, {"tests/load.prg"}); // 标记该测试的脚本。
    constexpr unsigned samples = 100000; // 采集十万次独立样本。
    constexpr ACSPL::BufferId id = 0; // 指定负载 Buffer。
    std::vector<std::int64_t> ns(samples); // 预分配采样空间。
    ACSPL controller; // 使用与应用相同的库接口。
    prepare_test_buffer(controller, id, "load.prg"); // 在计时外加载并编译脚本一次。
    for (unsigned i = 0; i < samples; ++i) { // 每轮复位并测量脚本的一次 RT 调用。
        controller.resetBuffer(id); // 将变量和执行位置恢复到初始状态。
        controller.setVariableValue(id, "b", i); // 为该次运行设置输入。
        controller.startBuffer(id); // 在计时区间外启动。
        const auto begin = Clock::now(); // 开始计时。
        const auto result = controller.RT(id); // 执行脚本的唯一一行。
        const auto end = Clock::now(); // 停止计时。
        if (result.status != Status::done || controller.getVariableValue(id, "x") != i) // 核对结果。
            return fail("single-line load produced an incorrect result"); // 报告状态或赋值错误。
        ns[i] = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count(); // 保存耗时。
    } // 采样结束。
    std::sort(ns.begin(), ns.end()); // 排序后提取分位数和最大值。
    std::cout << samples << " ACSPL::RT calls: p50=" << ns[49999] << " ns, p99=" << ns[98999] // 显示分位数。
              << " ns, max=" << ns.back() << " ns\n"; // 显示最大值和单位。
    return 0; // 负载计时通过。
} // 结束单行负载测试。

int Test::runtimeRegression() { // 通过 ACSPL 库验证等待恢复、分支和数值故障锁存。
    const TestLog log(__func__, {"tests/runtime.prg"}); // 标记该测试的脚本。
    constexpr ACSPL::BufferId id = 0; // 固定被测 Buffer。
    ACSPL controller; // 创建库实例。
    prepare_test_buffer(controller, id, "runtime.prg"); // 运行时编译回归脚本。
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
        if (controller.RT(id).status != Status::waiting || controller.getVariableValue(id, "x") != 1)
            return fail("BLOCK repeated the assignment before TILL or did not wait"); // 确认等待前的赋值只执行一次。
    } // 结束等待检查。
    controller.setVariableValue(id, "ready", 1); // 允许 BLOCK 继续。
    const auto resumed = controller.RT(id); // 运行 TILL 后面的语句。
    if (resumed.status != Status::running || !resumed.move || resumed.move->axis != 1 || resumed.move->target != -10)
        return fail("incorrect motion after TILL"); // 检查请求及其参数。
    if (run_until_terminal() != Status::done || controller.getVariableValue(id, "y") != 10)
        return fail("normal branch produced an incorrect result"); // 核对正常控制流的最终值。
    const auto done = controller.RT(id); // 在结束后再调度一次。
    if (done.status != Status::done || done.move) return fail("finished buffer reissued a motion"); // 检查结束状态。

    controller.resetBuffer(id); // 开始除零故障场景。
    controller.setVariableValue(id, "ready", 2); // 选择进入除零分支。
    controller.startBuffer(id); // 从起点启动故障场景。
    if (!controller.RT(id).move) return fail("expected the initial PTP in the fault scenario"); // 第一轮 BLOCK 仍会生成运动。
    if (run_until_terminal() != Status::fault || controller.getSourceLine(id) != 18
        || controller.getVariableValue(id, "y") != 10
        || controller.getFault(id).find("division by zero") == std::string::npos)
        return fail("division-by-zero fault did not preserve Y or identify the failing line"); // 检查故障行和旧值。
    if (controller.RT(id).status != Status::fault) return fail("numeric fault was not latched"); // 确认故障锁存。

    controller.resetBuffer(id); // 复位清除故障，进入 ELSE 场景。
    controller.setVariableValue(id, "ready", 1); // 立即通过 TILL。
    controller.setVariableValue(id, "x", 4); // 使 WHILE 和 IF 条件均为假。
    controller.startBuffer(id); // 执行 ELSE 测试。
    if (!controller.RT(id).move) return fail("expected the initial PTP in the ELSE scenario"); // 消费起始运动请求。
    if (run_until_terminal() != Status::done || controller.getVariableValue(id, "y") != 999)
        return fail("ELSE branch produced an incorrect result"); // 验证 ELSE 写入的值。
    std::cout << "Runtime library regression passed\n"; // 输出回归结果。
    return 0; // 所有检查通过。
} // 结束运行时库回归测试。
